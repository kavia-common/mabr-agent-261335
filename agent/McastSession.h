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

#pragma once

#include "FileReceiver.h"
#include "MabrReporter.h"
#include "Types.h"
#include "ipp2/CircularBuffer.h"
#include "ipp2/Properties.h"
#include "ipp2/TaskProcessor.h"
#include "ipp2/Timer.h"
#include "ipp2/Utils.h"
#include "ipp2/clients/IpAddress.h"
#include <array>
#include <atomic>
#include <unordered_map>

namespace mcast {

class FileRepairer;
class McastCache;
class SourcesMgr;


struct McastSessionInfo final
{
    McastTracks mcTracks;
    std::string filesBaseUrl;
};

class McastSessionListener
{
  public:
    enum class StateChange
    {
        session_stopped,        // sent when session stopped on internal triggers, not sent on API stop call
        source_activated,       // sent when source state changes to active
        source_deactivated,     // sent when source state changes from active to any other state
        source_switching,       // sent when switching from so-far-active source to another source
    };

  public:
    virtual ~McastSessionListener() = default;
    virtual void onStateChange(StateChange stateChange) = 0;
    virtual void onTrackMcastState(Track const& track, bool mcastActive) = 0;
};


class McastSession final : public FileListener
{
  public:
    McastSession(ipp2::Properties const& cfg, SourcesMgr& sourcesMgr, McastCache& mcastCache, FileRepairer& fileRepairer, McastSessionListener& mcLstnr, MabrReporter& rptr);
    ~McastSession();

  public:
    void start(McastSessionInfo const& sessInfo);
    void stop(McastLeaveReason reason);

    void activate();
    void deactivate();

    void setTrack(Track const& track);

  private:
    struct SelTrack final
    {
        Track track;
        bool notifyMcState{false};

        McastGroupId mcGroupId;
        ipp2::IpAddress mcGroup;
        FileRcvUptr mcReceiver;
    };

    struct SourceData
    {
        ipp2::IpAddress source;
        McastState state{McastState::pending};
    };

  private:
    void onFileStarted(FileWrapper const& file) override;
    void onFileReceived(FileWrapperPtr file) override;
    void onFileInvalid() override;

    void doStart(McastSessionInfo const& sessInfo);
    void doStop(bool notify, std::string const& origin, McastLeaveReason leaveReason);
    void doAbort(std::string const& reason);

    void doActivate();

    void doSetTrack(Track const& track);
    void notifyTrackMcState(SelTrack& track, bool mcActive, std::string const& origin);

    void doOnSourceMonitorTimeout(int);

    void doOnFileStarted(TrackId const& trackId);
    void doOnFileReceived(FileWrapper& file);

    void changeSourceState(McastState newState, std::string const& origin, McastLeaveReason leaveReason = McastLeaveReason::unknown);
    bool joinNextSource(bool fromActiveSrc);

    void joinAllTracks();
    bool joinTrack(SelTrack& track);
    void leaveAllTracks(McastLeaveReason reason);
    void leaveTrack(SelTrack& track, McastLeaveReason reason);
    bool allTracksLeft() const;

    // @return True if packet loss is so big that further file processing should be skipped
    bool updatePacketLoss(FileWrapper const& file);

    void executeTask(std::string const& name, std::function<void()>&& task, ipp2::TaskPriority prio = ipp2::TaskPriority::normal);
    void executeTaskAsync(std::string const& name, std::function<void()>&& task, ipp2::TaskPriority prio = ipp2::TaskPriority::normal);

  private:
    McastSessionListener& mcSessLstnr;
    MabrReporter& reporter;

    std::atomic_bool active{true};
    ipp2::Properties const config;

    std::string filesBaseUrl; // see SessionInfo for details
    McastTracks mcTracks;
    std::array<SelTrack, ipp2::enum_to_int(ipp2::StreamType::unknown)> selTracks;

    ipp2::TaskProcessor tp;

    SourcesMgr& srcMgr;
    McastCache& cache;
    FileRepairer& repairer;

    SourceData currSrc;
    ipp2::Timer sourceMonitor;

    // ============
    // packet loss related config (extracted from config for performance)
    unsigned int const fallbackThreshold;
    unsigned int const permanentFallbackThreshold;
    std::size_t const permanentFallbackWindowSize;
    std::size_t const packetLossMinFileSize;
    // ============
    ipp2::CircularBuffer<unsigned int, true> packetLoss;
};

std::ostream& operator<<(std::ostream& out, McastSessionListener::StateChange stateChange);

} // namespace mcast
