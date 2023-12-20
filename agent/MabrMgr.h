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

#pragma once

#include "MabrAgent.h"
#include "MabrReporter.h"
#include "McastMapper.h"
#include "PlaybackSession.h"
#include "ipp2/Properties.h"
#include "ipp2/TaskProcessor.h"
#include "ipp2/clients/PowerMgrHelpers.h"
#include "ipp2/clients/WsClient.h"
#include <memory>

namespace ipp2 {
    class AsListener;
    class HttpServer;
}

namespace mcast {

class MabrMgr final : public ipp2::WsClientListener, public PlaybackSessionListener, public MapperListener, public SourceStateListener
{
  public:
    MabrMgr();
    ~MabrMgr();

  private:
    void onWsMsg(std::string const& msg) override;

    void onMcastStateChange(std::string const& sessionId, bool active) override;
    void onTrackMcastState(std::string const& sessionId, Track const& track, bool mcastActive) override;
    void onMappingUpdated() override;
    void onSourceReactivated(ipp2::IpAddress const& source) override;

    void doStart();
    void doStop();
    void doSetupMcastSession();
    void doOnConfigUpdate(bool ctrlChannelsUpdated, bool preferredIpFamilyUpdated);
    void updateCfg(ipp2::Properties::Map const& newCfg = {});

  private:
    ipp2::TaskProcessor tp;

    ipp2::Properties cfg;
    ipp2::PowerStateHelper::PowerState currPwrState{ipp2::PowerStateHelper::PowerState::unknown};

    bool mcastEnabled{false};
    bool floodingRiskDetected{false};

    struct SessionInfoCache {
        std::string sessId;
        SessionInfo sessInfo;
        bool playbackInLiveWindow{true};

        void clear();
    } sessInfoCache;

    std::unique_ptr<McastMapper> mapper;
    SourcesMgr srcMgr;
    MabrAgent mabrAgent;
    std::unique_ptr<ipp2::HttpServer> httpSrv;

    ipp2::WsClient ippClient;
    ipp2::WsClientProxy ippClientProxy;

    MabrReporter mabrReporter;
};

} // namespace mcast
