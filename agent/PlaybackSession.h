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

#include "FileRepairer.h"
#include "McastCache.h"
#include "McastSession.h"
#include "SourcesMgr.h"
#include "Types.h"
#include "ipp2/Atomic.h"
#include "ipp2/clients/CurlHelper.h"
#include <atomic>

namespace mcast {

class PlaybackSessionListener
{
  public:
    virtual ~PlaybackSessionListener() = default;
    virtual void onMcastStateChange(std::string const& sessionId, bool active) = 0;
    virtual void onTrackMcastState(std::string const& sessionId, Track const& track, bool mcastActive) = 0;
};

class PlaybackSession final : public McastSessionListener
{
  public:
    PlaybackSession(ipp2::Properties const& cfg, SourcesMgr& sourcesMgr, PlaybackSessionListener& sessLstnr, MabrReporter& rptr);
    ~PlaybackSession();

  public:
    std::string const& getId() const;

    //////////////////////////////////////////////////////////////
    // session control methods must be synchronized by the caller (are not thread-safe)

    // stop whole playback session
    void stop();

    // enable/disable mcast functionality; once disabled, cannot be enabled again, as mcast state is destroyed
    void enableMcast(McastSessionInfo const& sessInfo);
    void disableMcast(McastLeaveReason reason);

    // temporarily deactivate/reactivate mcast functionality (e.g. when entering review buffer, where mcast is not used anyway)
    void deactivateMcast();
    void reactivateMcast();

    void setTrack(Track const& track);

    //////////////////////////////////////////////////////////////

    //
    // the method is thread-safe (which is crucial, since acquiring files is done from multiple http server worker-threads)
    void getFile(TrackId const& trackId, std::string const& path, ipp2::HttpResponse& response);
    //

  private:
    void onStateChange(McastSessionListener::StateChange stateChange) override;
    void onTrackMcastState(Track const& track, bool mcastActive) override;

  private:
    PlaybackSessionListener& sessionLstnr;
    MabrReporter& reporter;
    std::string const sessionId;

    enum class McastSessionState
    {
        pending,    // created, waiting for activation, mcast cannot flow yet
        active,     // ready to use mcast data
        inactive,   // not using mcast data
    };
    ipp2::Atomic<McastSessionState> mcastSessionState;
    std::atomic_bool mcastSourceActive{false};
    std::atomic_bool mcastSourceSwitching{false};

    std::string const ucSource;  // see SessionInfo for details

    McastCache cache;
    FileRepairer repairer;
    McastSession mcastSession;
};

} // namespace mcast
