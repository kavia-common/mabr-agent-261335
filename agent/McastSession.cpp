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

#include "FileRepairer.h"
#include "McastCache.h"
#include "McastSession.h"
#include "SourcesMgr.h"
#include "ipp2/EnumSerializer.h"
#include "ipp2/Logger.h"
#include "ipp2/McastProperties.h"
#include "ipp2/PlaybackProperties.h"
#include "ipp2/Utils.h"
#include "ipp2/cfg/IppDefaultCfg.h"
#include <algorithm>
#include <cassert>
#include <numeric>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.MCSESS");

enum TimeoutId
{
    timeout_join,
    timeout_joined,
    timeout_monitor,
};

auto const stateChanges = ipp2::EnumSerializer<McastSessionListener::StateChange>({
    {"session stopped", McastSessionListener::StateChange::session_stopped},
    {"source activated", McastSessionListener::StateChange::source_activated},
    {"source deactivated", McastSessionListener::StateChange::source_deactivated},
    {"source switching", McastSessionListener::StateChange::source_switching},
});

bool shouldCacheFile(FileWrapper const& file)
{
    // manifest files received over multicast shall not be cached
    return file.getType() == FileType::segment;
}

McastState stopReasonToMcastState(McastLeaveReason leaveReason)
{
    auto ret = McastState::pending;
    switch (leaveReason) {
        case McastLeaveReason::mcastDisabled:
        case McastLeaveReason::packetLoss:
        case McastLeaveReason::flooding:
        case McastLeaveReason::invalidMcastData:
            ret = McastState::disabled;
            break;
        default:
            break;
    }
    return ret;
}

}

std::ostream& operator<<(std::ostream& out, McastSessionListener::StateChange stateChange)
{
    return out << stateChanges.toString(stateChange);
}


McastSession::McastSession(ipp2::Properties const& cfg, SourcesMgr& sourcesMgr, McastCache& mcastCache, FileRepairer& fileRepairer, McastSessionListener& mcLstnr, MabrReporter& rptr)
    : mcSessLstnr{mcLstnr}
    , reporter{rptr}
    , config{cfg}
    , tp{ipp::logger::DebugCtx{DEFAULT_CAT, "mcsess"}, {ipp2::cfg::callTimeout, [this](std::string const& errStr){ doAbort(errStr); }}}
    , srcMgr{sourcesMgr}
    , cache{mcastCache}
    , repairer{fileRepairer}
    , sourceMonitor{[this](int timeoutId){ executeTaskAsync("onSourceMonitorTimeout", [this, timeoutId](){ doOnSourceMonitorTimeout(timeoutId); });}}
    , fallbackThreshold{config.get<unsigned int>(ipp2::McastProperty::fallback_threshold)}
    , permanentFallbackThreshold{config.get<unsigned int>(ipp2::McastProperty::permanent_fallback_threshold)}
    , permanentFallbackWindowSize{config.get<std::size_t>(ipp2::McastProperty::permanent_fallback_window_size)}
    , packetLossMinFileSize{config.get<std::size_t>(ipp2::McastProperty::packet_loss_min_file_size)}
    , packetLoss{permanentFallbackWindowSize}
{
    log_debug("creating session " << ipp2::getSessionId(config));

    // always notify new session state
    reporter.onMcastStateChanged(ipp2::getSessionId(config), ipp2::IpAddress{}, McastState::pending, McastLeaveReason::notUsed);
}

McastSession::~McastSession()
{
    log_debug("destroying session " << ipp2::getSessionId(config));
    assert(!active);
}

void McastSession::start(McastSessionInfo const& sessInfo)
{
    executeTask("API start", [this, &sessInfo]() {
        doStart(sessInfo);
    });
}

void McastSession::stop(McastLeaveReason reason)
{
    executeTask("API stop", [this, reason]() {
        doStop(false, "stop", reason);
    }, ipp2::TaskPriority::high);
}

void McastSession::activate()
{
    executeTaskAsync("API activate", [this]() {
        doActivate();
    });
}

void McastSession::deactivate()
{
    executeTaskAsync("API deactivate", [this]() {
        // source might be already inactive when leaving live window
        if (currSrc.state != McastState::inactive) {
            leaveAllTracks(McastLeaveReason::outOfCacheRange);
            changeSourceState(McastState::deactivated, "mcast deactivating", McastLeaveReason::outOfCacheRange);
        }
    });
}

void McastSession::setTrack(Track const& track)
{
    executeTask("API setTrack", [this, track]() {
        doSetTrack(track);
    });
}

void McastSession::onFileStarted(FileWrapper const& file)
{
    if (shouldCacheFile(file)) {
        cache.addFileInProgress(file.getTrackId(), file.getPath());
    }

    executeTaskAsync("file started", [this, trackId = file.getTrackId()](){
        doOnFileStarted(trackId);
    });
}

void McastSession::onFileReceived(FileWrapperPtr file)
{
    if (shouldCacheFile(*file)) {
        std::shared_ptr<FileWrapper> fileSptr = std::move(file);
        executeTaskAsync("file received", [this, file = std::move(fileSptr)](){
            doOnFileReceived(*file);
        });
    };
}

void McastSession::onFileInvalid()
{
    executeTaskAsync("file invalid", [this]() {
        doStop(true, "invalid file", McastLeaveReason::invalidMcastData);
    }, ipp2::TaskPriority::high);
}

void McastSession::doStart(McastSessionInfo const& sessInfo)
{
    log_debug("starting");

    assert(!sessInfo.mcTracks.empty());
    filesBaseUrl = sessInfo.filesBaseUrl;
    mcTracks = sessInfo.mcTracks;

    if (!joinNextSource(false)) {
        changeSourceState(McastState::inactive, "start", McastLeaveReason::noMoreSources);
    }
}

void McastSession::doStop(bool notify, std::string const& origin, McastLeaveReason leaveReason)
{
    log_debug("stopping on " << origin << ", reason: " << leaveReason);

    assert(active.load(std::memory_order_consume));
    active.store(false, std::memory_order_release);

    // make sure that no monitor callback will be executed after stopping the session
    sourceMonitor.stop();

    leaveAllTracks(leaveReason);

    changeSourceState(stopReasonToMcastState(leaveReason), "stop", leaveReason);
    if (notify) {
        mcSessLstnr.onStateChange(McastSessionListener::StateChange::session_stopped);
    }

    log_debug("stopping done");

    // notify task processor to stop, no matter why stoping session was called
    throw ipp2::TaskProcessor::Interrupt("MCAST SESSION STOPPED");
}

void McastSession::doAbort(std::string const& reason)
{
    auto leaveReason = McastLeaveReason::unknown;
    try {
        leaveReason = ipp2::from_string<McastLeaveReason>(reason);
    } catch (...) {
        log_error("aborting mcast session on error: " << reason);
    }

    doStop(true, "abort", leaveReason);
}

void McastSession::doActivate()
{
    if (currSrc.state == McastState::inactive) {
        joinNextSource(false);
    } else if (currSrc.state == McastState::deactivated) {
        joinAllTracks();
        if (!allTracksLeft()) {
            changeSourceState(McastState::joining, "mcast activating");
        } else {
            changeSourceState(McastState::pending, "mcast activating", McastLeaveReason::notUsed);
        }
    }
}

void McastSession::doSetTrack(Track const& track)
{
    auto& currTrack = selTracks.at(ipp2::enum_to_int(track.stream));
    auto const trackChanged = currTrack.track.id != track.id;
    if (trackChanged) {
        log_debug("changing track: " << currTrack.track.id << " => " << track.id);

        auto const wereAllTracksLeft = allTracksLeft();

        leaveTrack(currTrack, McastLeaveReason::notUsed);
        currTrack.track = track;
        currTrack.notifyMcState = true;

        auto trackJoined = false;
        if (currSrc.state != McastState::inactive && currSrc.state != McastState::deactivated) {
            trackJoined = joinTrack(currTrack);

            auto const areAllTracksLeft = allTracksLeft();

            if (areAllTracksLeft) {
                changeSourceState(McastState::pending, "track setting", McastLeaveReason::notUsed);
            } else if (wereAllTracksLeft) {
                changeSourceState(McastState::joining, "track setting");
            }

        }
        if (!trackJoined) {
            // this is ucast-only track (most probable case) or joining track failed
            notifyTrackMcState(currTrack, false, "track setting");
        }
    }
}

void McastSession::notifyTrackMcState(SelTrack& track, bool mcActive, std::string const& origin)
{
    if (track.notifyMcState) {
        log_debug("[" << track.mcGroupId << "][" << origin << "] mcast state for track " << track.track.id << ": " << mcActive);
        mcSessLstnr.onTrackMcastState(track.track, mcActive);

        // mcast state for given track shall be notified just once (see McastEvent::track_mcast_state for reference)
        track.notifyMcState = false;
    }
}

void McastSession::doOnSourceMonitorTimeout(int timeoutId)
{
    assert(currSrc.state != McastState::inactive);

    if (timeoutId == timeout_join) {
        // leave tracks with no mcast flowing
        for (auto& track : selTracks) {
            if (track.mcReceiver && !track.mcReceiver->testAndClearMcastActive()) {
                notifyTrackMcState(track, false, "join timeout");
                leaveTrack(track, McastLeaveReason::joinTimeout);
            }
        }

        if (currSrc.state == McastState::joining) {
            // no mcast data was received
            changeSourceState(McastState::inactive, "join timeout", McastLeaveReason::joinTimeout);
        } else if (currSrc.state == McastState::active) {
            log_debug("[" << currSrc.source << "] source monitor start");
            sourceMonitor.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::packets_monitor_timeout), timeout_monitor);
        }
        // else this is pending/deactivated state - monitor will be restarted in join mode if any group is rejoined
    } else if (timeoutId == timeout_joined) {
        if (currSrc.state == McastState::active) {
            log_debug("[" << currSrc.source << "] all groups joined, source monitor start");
            sourceMonitor.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::packets_monitor_timeout), timeout_monitor);
        }
    } else if (timeoutId == timeout_monitor && currSrc.state == McastState::active) {
        // check mcast state and leave inactive groups
        auto mcActive = false;
        for (auto& track : selTracks) {
            auto const trackMcastActive = track.mcReceiver && track.mcReceiver->testAndClearMcastActive();
            mcActive = mcActive || trackMcastActive;
            if (!trackMcastActive) {
                leaveTrack(track, McastLeaveReason::dataStoppedFlowing);
            }
        }

        if (!mcActive) {
            changeSourceState(McastState::inactive, "source monitor timeout", McastLeaveReason::dataStoppedFlowing);
        } else {
            // one-off timer (not interval) is set to make sure, that timer callbacks don't accumulate in the tasks queue;
            //  example issue: using interval could lead to situation that before timer callback is completed, another callback
            //  is added to the queue, even though after executing the first callback session state is different than expected by the callback
            sourceMonitor.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::packets_monitor_timeout), timeout_monitor);
        }
    }

    if (currSrc.state == McastState::inactive) {
        assert(!mcTracks.empty());
        srcMgr.deactivateSource(config, currSrc.source);

        auto const switchingFromActiveSrc = (timeoutId == timeout_monitor);
        joinNextSource(switchingFromActiveSrc);
    }
}

void McastSession::doOnFileStarted(TrackId const& trackId)
{
    // check if the source is still active (packets might have been received during source deactivation)
    if (currSrc.state != McastState::inactive) {
        // check if received file is related to any selected tracks (related track could have been already left)
        auto trackIt = std::find_if(selTracks.begin(), selTracks.end(), [&trackId](auto const& selTrack){ return selTrack.track.id == trackId; });
        if (trackIt != selTracks.end()) {
            notifyTrackMcState(*trackIt, true, "file started");
            changeSourceState(McastState::active, "file started");
        }

        if (sourceMonitor.getUserParam() == timeout_join) {
            // check if all requested groups have been joined successfully
            auto allGroupsJoined = true;
            for (std::size_t i = 0; i < selTracks.size() && allGroupsJoined; ++i) {
                if (selTracks[i].mcReceiver) {
                    allGroupsJoined = allGroupsJoined && selTracks[i].mcReceiver->testAndClearMcastActive();
                }
            }
            if (allGroupsJoined) {
                sourceMonitor.setTimeout(ipp2::noDelay, timeout_joined);
            }
        }
    }
}

void McastSession::doOnFileReceived(FileWrapper& file)
{
    auto trackIt = std::find_if(mcTracks.begin(), mcTracks.end(), [&file](auto const& track){ return track.track.id == file.getTrackId(); });
    assert(trackIt != mcTracks.end());

    auto const skipFile = updatePacketLoss(file);
    auto repairDone = false;
    if (!skipFile && !file.completed()) {
        reporter.onFileRepairRequested(trackIt->track);
        repairDone = repairer.repair(file);
    }
    if (!skipFile && file.completed()) {
        cache.write(file.getTrackId(), file.getFile());
        if (repairDone) {
            reporter.onFileRepaired(trackIt->track);
        }
    } else {
        cache.skipFileInProgress(file.getTrackId(), file.getPath());
        log_warning("invalid file: " << file.getPath());
        reporter.onFileSkipped(trackIt->track);
    }
}

void McastSession::changeSourceState(McastState newState, std::string const& origin, McastLeaveReason leaveReason)
{
    if (currSrc.state != newState) {
        log_debug("[" << currSrc.source << "][" << origin << "] source state changed: " << currSrc.state << " => " << newState << (leaveReason != McastLeaveReason::unknown ? ipp2::to_string(" (leave reason: ", leaveReason, ")") : ""));

        auto const isJoining = (newState == McastState::joining);
        auto const wasJoining = (currSrc.state == McastState::joining);
        auto const wasActive = (currSrc.state == McastState::active);
        auto const isActive = (newState == McastState::active);
        auto const isActivated = !wasActive && isActive;
        auto const isDeactivated = (wasActive || wasJoining) && !isActive;

        currSrc.state = newState;

        reporter.onMcastStateChanged(ipp2::getSessionId(config), currSrc.source, newState, leaveReason);

        if (isJoining) {
            reporter.onSourceJoin(currSrc.source);
        } else if (isActivated) {
            mcSessLstnr.onStateChange(McastSessionListener::StateChange::source_activated);
            reporter.onSourceJoined(ipp2::getSessionId(config), currSrc.source);
        } else if (isDeactivated) {
            mcSessLstnr.onStateChange(McastSessionListener::StateChange::source_deactivated);
        }
    }
}

bool McastSession::joinNextSource(bool fromActiveSrc)
{
    auto nextSource = srcMgr.getNextSource();
    if (nextSource.valid()) {
        // check if there are any mcast groups with corresponding IP family
        auto const srcUsable = std::find_if(mcTracks.begin(), mcTracks.end(), [&nextSource](auto const& track){ return track.mcGroups.at(nextSource.getIpFamily()).valid(); }) != mcTracks.end();
        if (!srcUsable) {
            if (nextSource.getIpFamily() == ipp2::IpFamily::v6) {
                // try fallback to IPv4 source;
                //  if we are already trying IPv4 source it makes no sense to try IPv6 - either it has already been tried (since IPv6 priority is higher than IPv4) or it shouldn't be used
                log_debug("fallback to IPv4 source");
                nextSource = srcMgr.getNextSource(ipp2::IpFamily::v4);
            } else {
                nextSource = ipp2::IpAddress{};
            }
        }
    }
    if (nextSource.valid()) {
        log_debug("switching source: " << currSrc.source << " => " << nextSource);
        if (fromActiveSrc) {
            mcSessLstnr.onStateChange(McastSessionListener::StateChange::source_switching);
        }
        currSrc.source = nextSource;

        if (currSrc.state != McastState::deactivated) {
            joinAllTracks();
            if (!allTracksLeft()) {
                changeSourceState(McastState::joining, "source switching");
            } else {
                changeSourceState(McastState::pending, "source switching", McastLeaveReason::notUsed);
            }
        }
    } else {
        log_debug("no active sources found");
    }
    return nextSource.valid();
}

void McastSession::joinAllTracks()
{
    std::for_each(selTracks.begin(), selTracks.end(), [&](auto& track){ joinTrack(track); });
}

bool McastSession::joinTrack(SelTrack& track)
{
    assert(!track.mcReceiver);

    auto const ipFamily = currSrc.source.getIpFamily();
    auto joined = false;
    auto mcTrackIt = std::find_if(mcTracks.begin(), mcTracks.end(), [&](auto const& mcTrack){ return mcTrack.track.id == track.track.id && mcTrack.mcGroups.at(ipFamily).valid(); });
    if (mcTrackIt != mcTracks.end()) {
        track.mcGroupId = ipp2::to_string(mcTrackIt->mcGroups.at(ipFamily));
        track.mcGroup = mcTrackIt->mcGroups.at(ipFamily);
        // even if creating receiver fails, continue with regular flow - join timer will detect missing mcast flow
        track.mcReceiver = createFileReceiver(ipp::logger::DebugCtx{DEFAULT_CAT, "mcsess"}, *this, config.get<bool>(ipp2::McastProperty::ssm_enabled), ipp2::McastAddress{currSrc.source, track.mcGroup}, mcTrackIt->track.id, filesBaseUrl);
        joined = true;
    }
    if (joined) {
        sourceMonitor.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::join_timeout), timeout_join);
        reporter.onGroupJoin(ipp2::getSessionId(config), track.track, ipp2::McastAddress{currSrc.source, track.mcGroup});
    };
    return joined;
}

void McastSession::leaveAllTracks(McastLeaveReason leaveReason)
{
    std::for_each(selTracks.begin(), selTracks.end(), [this, leaveReason](auto& track){ leaveTrack(track, leaveReason); });
}

void McastSession::leaveTrack(SelTrack& track, McastLeaveReason reason)
{
    if (track.mcReceiver) {
        reporter.onGroupLeave(ipp2::getSessionId(config), track.track, ipp2::McastAddress{currSrc.source, track.mcGroup}, reason);
    }

    track.notifyMcState = false;
    track.mcGroupId.clear();
    track.mcGroup = ipp2::IpAddress{};
    track.mcReceiver.reset();

    cache.clear(track.track.id);
}

bool McastSession::allTracksLeft() const
{
    auto allTracksLeft = true;
    for (auto const& track : selTracks) {
        if (track.mcReceiver) {
            allTracksLeft = false;
            break;
        }
    }
    return allTracksLeft;
}

bool McastSession::updatePacketLoss(FileWrapper const& file)
{
    auto skipFile = false;

    // small files shall not be considered for packet loss calculations,
    //  since the probability of lost packets for small files is considerably
    //  lower than for bigger packets, so considering small packets with zero
    //  packet loss would significantly influence average packet loss
    if (permanentFallbackWindowSize && file.getSize() >= packetLossMinFileSize) {
        auto const& missingChunks = file.getMissingChunks();
        auto const missingBytesCnt = std::accumulate(missingChunks.cbegin(), missingChunks.cend(), 0,
            [](unsigned int sum, FileChunk const& chunk) { return sum + chunk.size; });

        assert(file.getSize());
        auto const loss = (missingBytesCnt * 100) / file.getSize();
        packetLoss.push_back(loss);

        // if too much data is missing, prefer fallback over repair (don't cache the file)
        skipFile = (loss >= fallbackThreshold);
        if (skipFile) {
            log_warning("high packet loss detected: " << loss << "%");
        }

        if (packetLoss.size() == permanentFallbackWindowSize) {
            auto const packetLossLevel = packetLoss.getRunningTotal() / packetLoss.size();
            reporter.onPacketLossUpdated(packetLossLevel);
            if (packetLossLevel > permanentFallbackThreshold) {
                doStop(true, ipp2::to_string("high packet loss: ", packetLossLevel, "%"), McastLeaveReason::packetLoss);
            }
        }
    }
    return skipFile;
}

void McastSession::executeTask(std::string const& name, std::function<void()>&& task, ipp2::TaskPriority prio)
{
    if (active.load(std::memory_order_consume)) {
        tp.executeTask(std::move(task), name, prio, false);
    } else {
        log_warning("session already stopped when trying to execute: " << name);
    }
}

void McastSession::executeTaskAsync(std::string const& name, std::function<void()>&& task, ipp2::TaskPriority prio)
{
    if (active.load(std::memory_order_consume)) {
        tp.addTaskAsync(std::move(task), name, prio, true);
    } else {
        log_warning("session already stopped when trying to execute: " << name);
    }
}

} // namespace mcast
