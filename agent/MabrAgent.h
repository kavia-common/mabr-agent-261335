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

#include "PlaybackSession.h"
#include "ipp2/Properties.h"
#include "ipp2/servers/HttpServer.h"
#include "ipp2/api/mcast/Types.h"
#include <memory>
#include <mutex>

namespace mcast {

class SourcesMgr;

class MabrAgent final : public ipp2::HttpServerListener
{
  public:
    // start playback session (without mcast functionality yet)
    //  (playback session needs to be started first to handle initial player requests
    //  before all data needed to setup mcast session is available)
    void start(ipp2::Properties const& sessCfg, SourcesMgr& srcMgr, PlaybackSessionListener& sessLstnr, MabrReporter& rptr);
    // stop session with specified session id (or just current session if no session id was specified)
    void stop(std::string const& sessionId = {});

    void enableMcast(std::string const& sessionId, McastSessionInfo const& sessInfo);
    void disableMcast(McastLeaveReason reason);

    void setTrack(std::string const& sessionId, Track const& track);

    void deactivateMcast(std::string const& sessionId);
    void reactivateMcast(std::string const& sessionId);

  private:
    ipp2::HttpResponse onHttpGet(ipp2::HttpRequest const& request) override;

  private:
    using SessionSptr = std::shared_ptr<PlaybackSession>;
    SessionSptr currSession;
    std::mutex sessionMtx;
    std::condition_variable sessionCond;
};

} // namespace mcast
