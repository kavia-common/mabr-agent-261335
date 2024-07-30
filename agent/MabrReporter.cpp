/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2023 Liberty Global Service B.V.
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
#include "ipp2/JsonHelper.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/Serializer.h"
#include "ipp2/StringUtils.h"
#include "ipp2/clients/WsClient.h"
#include "ipp2/api/mcast/IppMcastApi.h"
#include <cassert>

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

void MabrReporter::updateNetworkIface(std::string const& iface)
{
    networkIface.store(iface);
}

void MabrReporter::updateTracks(std::string const& sessionId, Tracks const& allTracks, McastTracks const& mcTracks)
{
    // tracks info is available after playback session has already been created,
    //  so some entries in stats might already exist for already received player requests;
    //  update them with missing track info and add entries for not yet requested tracks

    ipp2::LockGuard lock{reportMtx};
    if (mcastSessionId.empty()) {
        mcastSessionId = sessionId;
    } else {
        assert(mcastSessionId == sessionId);
    }
    for (auto const& track : mcTracks) {
        // single track could be related to both ipv4 and ipv6 groups - by default choose ipv6 one
        auto const prefIpFamily = (track.mcGroups.at(ipp2::IpFamily::v6).valid() ? ipp2::IpFamily::v6 : ipp2::IpFamily::v4);
        tracksStats[track.track.id].mcGroupId = ipp2::to_string(track.mcGroups.at(prefIpFamily));
    }
    for (auto const& track : allTracks) {
        auto& st = tracksStats[track.id];
        if (st.mcGroupId.empty()) {
            st.mcGroupId = ipp2::to_string(ipp2::IpAddress{});
        }
    }

    reportTimer.setInterval(mcastStateReportingInterval);
}

void MabrReporter::onFileRequested(TrackId const& trackId, bool mcastActive, bool hit)
{
    ipp2::LockGuard lock{reportMtx};

    // here it is intentional to insert empty stats for trackId if they don't yet exist;
    //  this is to keep track of file requests received before mcast mapping is available
    auto& statsToUpdate = tracksStats[trackId];
    ++statsToUpdate.all;

    if (mcastActive && !statsToUpdate.mcGroupId.empty()) {
        auto& statToIncrement = (hit ? statsToUpdate.hits : statsToUpdate.misses);
        ++statToIncrement;
    }
}

void MabrReporter::onFileRepairRequested(Track const& track)
{
    ipp2::LockGuard lock{reportMtx};
    ++tracksStats.at(track.id).toRepair;
}

void MabrReporter::onFileRepaired(Track const& track)
{
    ipp2::LockGuard lock{reportMtx};
    ++tracksStats.at(track.id).repairs;
}

void MabrReporter::onFileSkipped(Track const& track)
{
    ipp2::LockGuard lock{reportMtx};
    ++tracksStats.at(track.id).skips;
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

    auto const odhReport = McastOdhReport{networkIface.load(), ipp2::to_string(MabrReportEventType::mcastSessionRejected), ipp2::to_string(jsonHelper)};
    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport));
}

void MabrReporter::onGroupJoin(std::string const& sessionId, Track const& track, ipp2::McastAddress const& mcGroup)
{
    {
        ipp2::LockGuard lock{reportMtx};
        auto& trackStats = tracksStats.at(track.id);
        // update group id (important when both ipv4/ipv6 groups are assigned to given track)
        trackStats.mcGroupId = ipp2::to_string(mcGroup.group);
        trackStats.mcGroupJoined = true;
        ++trackStats.joinsCnt;
        trackStats.lastJoinStart = ipp2::timeTrackerStart();
    }

    ipp2::JsonHelper jsonHelper;
    jsonHelper.put("groupIp", mcGroup.group.getIp());
    jsonHelper.put("sourceIp", mcGroup.source.getIp());
    jsonHelper.put("component", ipp2::to_string(track.stream));

    auto const odhReport = McastOdhReport{networkIface.load(), ipp2::to_string(MabrReportEventType::groupJoin), ipp2::to_string(jsonHelper)};
    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport));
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
        auto& trackStats = tracksStats.at(track.id);
        trackStats.mcGroupJoined = false;
        trackStats.lastJoinStart = {};

        jsonHelper.put("hit", trackStats.hits);
        jsonHelper.put("missed", trackStats.misses);
        jsonHelper.put("toRepair", trackStats.toRepair);
        jsonHelper.put("repaired", trackStats.repairs);
        jsonHelper.put("skipped", trackStats.skips);
    }

    auto const odhReport = McastOdhReport{networkIface.load(), ipp2::to_string(MabrReportEventType::groupLeave), ipp2::to_string(jsonHelper)};
    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport));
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
            case McastLeaveReason::invalidMcastData:
                mcastStateStr.append("invalid data");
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
    sourceJoinStart = ipp2::timeTrackerStart();
}

void MabrReporter::onSourceJoined(std::string const& sessionId, ipp2::IpAddress const& source)
{
    auto const sourceJoinDur = ipp2::timeTrackerStop(sourceJoinStart);
    log_debug("source " << source << " joining duration: " << sourceJoinDur.count() << "[ms]");
    ipp2::JsonHelper jsonHelper;
    jsonHelper.put("sourceIp", source.getIp());
    jsonHelper.put("duration", sourceJoinDur.count());

    auto const odhReport = McastOdhReport{networkIface.load(), ipp2::to_string(MabrReportEventType::mcastJoined), ipp2::to_string(jsonHelper)};
    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::odh_report, sessionId, odhReport));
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
        if (sendFullReport && !tracksStats.empty() && !tracksStats.begin()->second.mcGroupId.empty()) {
            mcastStateReport.append(ipp2::to_string("\n", packetLossHeader, mcastPacketLoss, "[%]\n", tracksStateHeader));

            for (auto const& stats : tracksStats) {
                auto const& st = stats.second;
                auto lastJoinDur = std::chrono::seconds::zero();
                if (st.mcGroupJoined) {
                    lastJoinDur = ipp2::timeTrackerStop<std::chrono::seconds>(st.lastJoinStart);
                }
                auto trackStr = ipp2::to_string("\n", (st.mcGroupJoined ? "  * " : "    "), stats.first, ": ", st.mcGroupId, ", ", st.joinsCnt, ", ", lastJoinDur.count(), "[s], ",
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
