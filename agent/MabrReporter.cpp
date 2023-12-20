/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2018 Liberty Global B.V.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "MabrReporter.h"
#include "ipp2/api/McastTypes.h"
#include "ipp2/api/IpPlayerApi.h"
#include "ipp2/Serializer.h"
#include "ipp2/clients/WsClient.h"
#include "ipp2/JsonHelper.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/StringUtils.h"
#include <algorithm>
#include <cassert>
#include <memory>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.REPORT");

auto const mcastStateReportingInterval = std::chrono::seconds{2};
} // anonymous

MabrReporter::MabrReporter(ipp2::WsClientProxy& ippClnt)
    : ippClient{ippClnt}
    , reportTimer{[this](int){ reportMcastState(); }}
{
}

MabrReporter::~MabrReporter()
{
    reportTimer.stop();
}

void MabrReporter::clear()
{
    reportMcastState(true);
    reportTimer.reset();

    ipp2::LockGuard lock{reportMtx};
    tracksStats.clear();
    mcastState.clear();
    mcastPacketLoss = 0;
    sendFullReport = false;
    mcastSessionId.clear();
}

void MabrReporter::updateTracks(std::string const& sessionId, TracksInfo const& allTracks, McastTracks const& mcTracks)
{
    // tracks info is availabe after playback session has already been created,
    //  so some entries in stats might already exist for already received player requests;
    //  update them with missing track info and add entries for not yet requested tracks

    ipp2::LockGuard lock{reportMtx};
    if (mcastSessionId.empty()) {
        mcastSessionId = sessionId;
    } else {
        assert(mcastSessionId == sessionId);
    }
    for (auto const& track : allTracks) {
        auto& st = tracksStats[track.filesPrefix];
        st.trackId = track.track.id;
        st.mcGroupId = ipp2::to_string(ipp2::IpAddress{});
    }
    for (auto const& track : mcTracks) {
        // single track could be related to both ipv4 and ipv6 groups - by default choose ipv6 one
        auto const prefIpFamily = (track.mcGroups.at(ipp2::IpFamily::v6).valid() ? ipp2::IpFamily::v6 : ipp2::IpFamily::v4);
        auto const isTrackGroupAssigned = !tracksStats[track.filesPrefix].mcGroupId.empty();
        if (prefIpFamily == ipp2::IpFamily::v6 || !isTrackGroupAssigned) {
            tracksStats[track.filesPrefix].mcGroupId = ipp2::to_string(track.mcGroups.at(prefIpFamily));
        }
    }

    reportTimer.setInterval(mcastStateReportingInterval);
}

void MabrReporter::onFileRequested(std::string const& path, bool updateMcStats, bool hit)
{
    ipp2::LockGuard lock{reportMtx};
    auto& statsToUpdate = tracksStats[getFilesPrefix(path)];
    ++statsToUpdate.all;

    // 'updateMcStats' is expected to be set only if mcast is active and only for mcast-enabled tracks;
    //  in other cases updating hit/miss stats shall be suspended
    if (updateMcStats) {
        auto& statToIncrement = (hit ? statsToUpdate.hits : statsToUpdate.misses);
        ++statToIncrement;
    }
}

void MabrReporter::onFileRepairRequested(Track const& track)
{
    ipp2::LockGuard lock{reportMtx};
    auto statsToUpdateIt = std::find_if(tracksStats.begin(), tracksStats.end(), [&track](auto const& stats){ return stats.second.trackId == track.id; });
    assert(statsToUpdateIt != tracksStats.end());
    ++statsToUpdateIt->second.toRepair;
}

void MabrReporter::onFileRepaired(Track const& track)
{
    ipp2::LockGuard lock{reportMtx};
    auto statsToUpdateIt = std::find_if(tracksStats.begin(), tracksStats.end(), [&track](auto const& stats){ return stats.second.trackId == track.id; });
    assert(statsToUpdateIt != tracksStats.end());
    ++statsToUpdateIt->second.repairs;
}

void MabrReporter::onFileSkipped(Track const& track)
{
    ipp2::LockGuard lock{reportMtx};
    auto statsToUpdateIt = std::find_if(tracksStats.begin(), tracksStats.end(), [&track](auto const& stats){ return stats.second.trackId == track.id; });
    assert(statsToUpdateIt != tracksStats.end());
    ++statsToUpdateIt->second.skips;
}

void MabrReporter::onPacketLossUpdated(unsigned loss)
{
    ipp2::LockGuard lock{reportMtx};
    mcastPacketLoss = loss;
}

void MabrReporter::onSessionRejected(std::string const& sessionId, McastLeaveReason reason)
{
    ipp2::JsonHelper jsonHelper;
    jsonHelper.put("reason", ipp2::to_string(reason));

    auto odhReport = McastOdhReport{ipp2::to_string(MabrReportEventType::mcastSessionRejected), ipp2::to_string(jsonHelper)};
    auto const reportSerialized = ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport);
    ippClient.send(reportSerialized);
}

void MabrReporter::onGroupJoin(std::string const& sessionId, Track const& track, ipp2::McastAddress const& mcGroup)
{
    {
        ipp2::LockGuard lock{reportMtx};
        auto trackIt = std::find_if(tracksStats.begin(), tracksStats.end(), [&track](auto const& stats){ return stats.second.trackId == track.id; });
        assert(trackIt != tracksStats.end());
        // update group id (important when both ipv4/ipv6 groups are assigned to given track)
        trackIt->second.mcGroupId = ipp2::to_string(mcGroup.group);
        trackIt->second.mcGroupJoined = true;
        ++trackIt->second.joinsCnt;
        trackIt->second.lastJoinStart = ipp2::timestamp_start(DEFAULT_CAT, {});
    }

    ipp2::JsonHelper jsonHelper;
    jsonHelper.put("groupIp", mcGroup.group.getIp());
    jsonHelper.put("sourceIp", mcGroup.source.getIp());
    jsonHelper.put("component", ipp2::to_string(track.stream));

    auto odhReport = McastOdhReport{ipp2::to_string(MabrReportEventType::groupJoin), ipp2::to_string(jsonHelper)};
    auto const reportSerialized = ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport);
    ippClient.send(reportSerialized);
}

void MabrReporter::onGroupLeave(std::string const& sessionId, Track const& track, ipp2::McastAddress const& mcGroup, McastLeaveReason leaveReason)
{
    ipp2::JsonHelper jsonHelper;
    jsonHelper.put("groupIp", mcGroup.group.getIp());
    jsonHelper.put("sourceIp", mcGroup.source.getIp());
    jsonHelper.put("component", ipp2::to_string(track.stream));
    jsonHelper.put("reason", ipp2::to_string(leaveReason));

    {
        ipp2::LockGuard lock{reportMtx};
        auto trackIt = std::find_if(tracksStats.begin(), tracksStats.end(), [&track](auto const& stats){ return stats.second.trackId == track.id; });
        assert(trackIt != tracksStats.end());
        trackIt->second.mcGroupJoined = false;
        trackIt->second.lastJoinStart = ipp2::HRTimePoint{};

        jsonHelper.put("hit", trackIt->second.hits);
        jsonHelper.put("missed", trackIt->second.misses);
        jsonHelper.put("toRepair", trackIt->second.toRepair);
        jsonHelper.put("repaired", trackIt->second.repairs);
        jsonHelper.put("skipped", trackIt->second.skips);
    }

    auto odhReport = McastOdhReport{ipp2::to_string(MabrReportEventType::groupLeave), ipp2::to_string(jsonHelper)};
    auto const reportSerialized = ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport);
    ippClient.send(reportSerialized);
}

void MabrReporter::onMcastStateChanged(std::string const& sessionId, ipp2::IpAddress const& source, McastState mcState, McastLeaveReason reason)
{
    std::string mcastStateStr;

    log_debug("mcast state changed: " << mcState << ", reason: " << reason << ", sessionId: " << sessionId);
    if (mcState == McastState::joining || mcState == McastState::active) {
        mcastStateStr = ipp2::to_string("active (", source, ")");
    } else if (mcState == McastState::disabled) {
        mcastStateStr = "disabled (";
        switch (reason) {
            case McastLeaveReason::mcastDisabled:
                mcastStateStr.append("mcast disabled");
                break;
            case McastLeaveReason::packetLoss:
                mcastStateStr.append("high packet loss");
                break;
            case McastLeaveReason::flooding:
                mcastStateStr.append("flooding");
                break;
            default:
                // not expected
                mcastStateStr.append(ipp2::to_string(reason));
                break;
        }
        mcastStateStr.append(")");
    } else {
        mcastStateStr = "inactive (";
        switch (reason) {
            case McastLeaveReason::joinTimeout:
            case McastLeaveReason::noMoreSources:
            case McastLeaveReason::dataStoppedFlowing:
                mcastStateStr.append("no mcast");
                break;
            case McastLeaveReason::outOfCacheRange:
                mcastStateStr.append("out of mcast cache range");
                break;
            case McastLeaveReason::notUsed:
                mcastStateStr.append("mcast not used");
                break;
            case McastLeaveReason::sessionStop:
                mcastStateStr.append("stopped");
                break;
            default:
                // not expected
                mcastStateStr.append(ipp2::to_string(reason));
                break;
        }
        mcastStateStr.append(")");
    }

    {
        ipp2::LockGuard lock{reportMtx};
        mcastState = mcastStateStr;
        if (mcastSessionId.empty()) {
            mcastSessionId = sessionId;
        } else {
            assert(mcastSessionId == sessionId);
        }
        sendFullReport = (mcState != McastState::disabled);
    }
    reportMcastState();
}

void MabrReporter::onSourceJoin(ipp2::IpAddress const& source)
{
    sourceJoinStart = ipp2::timestamp_start(DEFAULT_CAT, ipp2::to_string("Source join ",  source));
}

void MabrReporter::onSourceJoined(std::string const& sessionId, ipp2::IpAddress const& source)
{
    auto const sourceJoinDur = ipp2::timestamp_end(DEFAULT_CAT, ipp2::to_string("Source joined: ", source), sourceJoinStart);
    ipp2::JsonHelper jsonHelper;
    jsonHelper.put("sourceIp", source.getIp());
    jsonHelper.put("duration", sourceJoinDur.count());

    auto odhReport = McastOdhReport{ipp2::to_string(MabrReportEventType::mcastJoined), ipp2::to_string(jsonHelper)};
    auto const reportSerialized = ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport);
    ippClient.send(reportSerialized);
}

void MabrReporter::reportMcastState(bool logAllTracks) const
{
    static auto const mcastStateHeader = std::string{"Mcast state: "};
    static auto const packetLossHeader = std::string{"Mcast packet loss: "};
    static auto const tracksStateHeader = std::string{"Tracks info: (track id: group, joins cnt, active for, stats: all/hits/misses, to repair/repaired/skipped):"};

    auto mcastStateReport = mcastStateHeader;
    auto tracksStatelogStr = tracksStateHeader;
    {
        ipp2::LockGuard lock{reportMtx};

        mcastStateReport.append(mcastState);
        if (sendFullReport && !tracksStats.empty() && !tracksStats.begin()->second.trackId.empty()) {
            mcastStateReport.append(ipp2::to_string("\n", packetLossHeader, mcastPacketLoss, "[%]\n", tracksStateHeader));

            for (auto const& stats : tracksStats) {
                auto const& st = stats.second;
                auto lastJoinDur = std::chrono::seconds::zero();
                if (st.mcGroupJoined) {
                    lastJoinDur = std::chrono::duration_cast<std::chrono::seconds>(ipp2::timestamp_end(DEFAULT_CAT, {}, st.lastJoinStart, false));
                }
                auto trackStr = ipp2::to_string("\n", (st.mcGroupJoined ? "  * " : "    "), st.trackId, ": ", st.mcGroupId, ", ", st.joinsCnt, ", ", lastJoinDur.count(), "[s], ",
                    "stats: ", st.all, "/", st.hits, "/", st.misses, ", ", st.toRepair, "/", st.repairs, "/", st.skips);
                if (logAllTracks || st.mcGroupJoined) {
                    tracksStatelogStr.append(trackStr);
                }
                mcastStateReport.append(std::move(trackStr));
            }
        }
    }

    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::mcast_state_report, mcastSessionId, mcastStateReport));
    if (tracksStatelogStr.size() > tracksStateHeader.size()) {
        log_debug(tracksStatelogStr);
    }
}

}// namespace mcast
