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

#include "MabrMgr.h"
#include "mabr/api/MabrProperties.h"
#include "ipp2/Logger.h"
#include "ipp2/PlaybackProperties.h"
#include "ipp2/Serializer.h"
#include "ipp2/clients/ClientsDefaultCfg.h"
#include "ipp2/servers/HttpServer.h"
#include "ipp2/api/IpPlayerApi.h"
#include "ipp2/api/IpPlayerDefaultCfg.h"
#include <cassert>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.MANAGR");
}

MabrMgr::MabrMgr()
    : tp{DEFAULT_CAT, {ipp2::defcfg::callTimeout}}
    , srcMgr{DEFAULT_CAT, *this, "playback"}
    , ippClient{DEFAULT_CAT, *this, ipp2::WsClientCfg{ipp2::servers::ippws + ipp2::endpoints::mcast, "mabr-ipp", ipp2::clients::cfg::dataAcqTimeout}}
    , ippClientProxy{ippClient}
    , mabrReporter{ippClientProxy}
{
    // default mcast state, until proper configuration is received
    cfg.set(MabrProperty::mcast_enabled, false);

    ippClient.start();
}

MabrMgr::~MabrMgr()
{
    tp.executeTask([this](){
        doStop();

        // notify task processor to stop
        throw ipp2::TaskProcessor:: Interrupt("MABR MGR STOPPED");
    }, "stop mabr mgr", ipp2::TaskPriority::high);
}

void MabrMgr::onWsMsg(std::string const& msg)
{
    log_debug("msg from player: " << msg);

    tp.addTaskAsync([this, msg](){
        std::istringstream in{msg};
        auto const cmd = ipp2::serializer::deserialize<ipp2::api::mcast::PlayerEvent>(in);
        auto const sessionId = ipp2::serializer::deserialize<std::string>(in);
        switch (cmd) {
            case ipp2::api::mcast::PlayerEvent::power_state_changed:
                currPwrState = ipp2::serializer::deserialize<ipp2::PowerStateHelper::PowerState>(in);
                updateCfg();
                break;
            case ipp2::api::mcast::PlayerEvent::mabr_config:
                updateCfg(ipp2::serializer::deserialize<ipp2::Properties::Map>(in));
                doStart();
                break;
            case ipp2::api::mcast::PlayerEvent::session_started: {
                auto baseSessCfg = ipp2::serializer::deserialize<SessionCfg>(in);
                auto sessCfg = cfg;
                sessCfg.set(ipp2::PlaybackProperty::playback_session_id, sessionId);
                sessCfg.set(MabrProperty::ucast_source, baseSessCfg.ucSource);
                sessCfg.set(MabrProperty::dump_dir, baseSessCfg.dumpDir);
                mabrReporter.clear();
                mabrAgent.start(sessCfg, srcMgr, *this, mabrReporter);
                if (!mcastEnabled) {
                    auto const reason = (floodingRiskDetected ? McastLeaveReason::flooding : McastLeaveReason::mcastDisabled);
                    mabrAgent.disableMcast(reason);
                    if (floodingRiskDetected) {
                        mabrReporter.onSessionRejected(ipp2::getSessionId(sessCfg), reason);
                    }
                }
                break;
            }
            case ipp2::api::mcast::PlayerEvent::session_info:
                if (mcastEnabled) {
                    sessInfoCache.sessId = sessionId;
                    sessInfoCache.sessInfo = ipp2::serializer::deserialize<SessionInfo>(in);
                    doSetupMcastSession();
                }
                break;
            case ipp2::api::mcast::PlayerEvent::session_stopped:
                mabrAgent.stop(sessionId);
                mabrReporter.clear();
                sessInfoCache.clear();
                break;
            case ipp2::api::mcast::PlayerEvent::track_change_request:
                mabrAgent.setTrack(sessionId, ipp2::serializer::deserialize<Track>(in));
                break;
            case ipp2::api::mcast::PlayerEvent::playback_in_live_window: {
                if (mcastEnabled) {
                    sessInfoCache.playbackInLiveWindow = ipp2::serializer::deserialize<bool>(in);
                    if (sessInfoCache.playbackInLiveWindow) {
                        mabrAgent.reactivateMcast(sessionId);
                    } else {
                        mabrAgent.deactivateMcast(sessionId);
                    }
                }
                break;
            }
            case ipp2::api::mcast::PlayerEvent::network_flooding_risk:
                floodingRiskDetected = ipp2::serializer::deserialize<bool>(in);
                log_debug("network flooding risk updated: " << floodingRiskDetected);
                updateCfg();
                break;
        }
    }, "handle player msg");
}

void MabrMgr::onMcastStateChange(std::string const& sessionId, bool active)
{
    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::mcast_active, sessionId, active));
}

void MabrMgr::onTrackMcastState(std::string const& sessionId, Track const& track, bool mcastActive)
{
    ippClient.send(ipp2::serializer::serialize(ipp2::api::mcast::McastEvent::track_mcast_state, sessionId, track, mcastActive));
}

void MabrMgr::onMappingUpdated()
{
    tp.addTaskAsync([this](){
        doSetupMcastSession();
    }, "mapping updated");
}

void MabrMgr::onSourceReactivated(ipp2::IpAddress const& source)
{
    tp.addTaskAsync([this, source](){
        srcMgr.reactivateSource(source);
        if (sessInfoCache.playbackInLiveWindow) {
            mabrAgent.reactivateMcast(sessInfoCache.sessId);
        }
    }, "source reactivated");
}

void MabrMgr::doStart()
{
    if (!httpSrv) {
        // HTTP server shall be active regardless if agent is active or not;
        //  agent can be disabled at any time (via CPE config, on flooding, etc); disabled agent
        //  should still be able to handle incoming mcast requests, otherwise playback session would fail
        httpSrv = std::make_unique<ipp2::HttpServer>(cfg.get<unsigned short>(MabrProperty::agent_location_port), mabrAgent);
        httpSrv->start();
    }
};

void MabrMgr::doSetupMcastSession()
{
    if (!sessInfoCache.sessId.empty() && mapper && mapper->mappingAvailable()) {
        McastSessionInfo mcSessInfo;
        mcSessInfo.mcTracks = mapper->getMapping(sessInfoCache.sessInfo);
        mcSessInfo.filesBaseUrl = sessInfoCache.sessInfo.filesBaseUrl;

        mabrReporter.updateTracks(sessInfoCache.sessId, sessInfoCache.sessInfo.tracksInfo, mcSessInfo.mcTracks);

        if (!mcSessInfo.mcTracks.empty()) {
            auto const srcCtrlGroupV4 = mapper->getAnyGroup(ipp2::IpFamily::v4);
            auto const srcCtrlGroupV6 = mapper->getAnyGroup(ipp2::IpFamily::v6);

            ipp2::McastAddresses sources;
            for (auto const& src : sessInfoCache.sessInfo.mcSources) {
                if (src.getIpFamily() == ipp2::IpFamily::v6 && srcCtrlGroupV6.valid() || src.getIpFamily() == ipp2::IpFamily::v4 && srcCtrlGroupV4.valid()) {
                    sources.emplace_back(ipp2::McastAddress{src, src.getIpFamily() == ipp2::IpFamily::v6 ? srcCtrlGroupV6 : srcCtrlGroupV4});
                }
            }
            srcMgr.updateSources(cfg, sources);
            mabrAgent.enableMcast(sessInfoCache.sessId, mcSessInfo);

            // clear only that part of session info cache, which is not going to be used anymore for current session
            sessInfoCache.sessInfo.clear();
        } else {
            // wait for another mcast config update
            log_warning("could not find mcast data for any manifest track");
        }
    }
}

void MabrMgr::doStop()
{
    ippClient.stop();

    mabrAgent.stop();

    // make sure that no callback from src mgr is called from now on
    srcMgr.clearSources();

    if (httpSrv) {
        httpSrv->stop();
    }
}

void MabrMgr::doOnConfigUpdate(bool ctrlChannelsUpdated, bool preferredIpFamilyUpdated)
{
    auto const wasMcastEnabled = mcastEnabled;
    mcastEnabled = cfg.get<bool>(MabrProperty::mcast_enabled) && currPwrState == ipp2::PowerStateHelper::PowerState::operational;

    auto const mcastStateChanged = (wasMcastEnabled != mcastEnabled);
    if (mcastStateChanged) {
        if (mcastEnabled) {
            assert(!mapper);
            mapper = std::make_unique<McastMapper>(cfg, *this);
        } else {
            mapper.reset();
            mabrAgent.disableMcast(floodingRiskDetected ? McastLeaveReason::flooding : McastLeaveReason::mcastDisabled);
            srcMgr.clearSources();
        }
    } else if (mcastEnabled) {
        if (ctrlChannelsUpdated || preferredIpFamilyUpdated) {
            log_debug("restarting mapper on " << (ctrlChannelsUpdated ? "control channels" : "preferred IP mode") << " update");
            // don't use old mapping anymore, restart mapper with updated control channels
            mapper.reset();     // make sure that old mapper is removed and related groups are left before creating new one
            mapper = std::make_unique<McastMapper>(cfg, *this);
        }
    }
}

void MabrMgr::updateCfg(ipp2::Properties::Map const& newCfg)
{
    ipp2::Properties updatedCfg;
    updatedCfg.insertOrAssign(newCfg);

    // check what changed
    auto const ctrlChannelsUpdated = !updatedCfg.empty()
        && cfg.get<std::string>(MabrProperty::ctrl_channels, "") != updatedCfg.get<std::string>(MabrProperty::ctrl_channels);
    auto const ipFamilyUpdated = !updatedCfg.empty()
        && cfg.get<ipp2::IpFamily>(MabrProperty::preferred_ip_family, ipp2::IpFamily::unspecified) != updatedCfg.get<ipp2::IpFamily>(MabrProperty::preferred_ip_family);

    // update config
    if (!updatedCfg.empty()) {
        cfg = updatedCfg;
    }

    if(floodingRiskDetected) {
        cfg.set(MabrProperty::mcast_enabled, false);
    }

    // default config: packet loss monitoring
    cfg.set(MabrProperty::permanent_fallback_window_size, 10);
    cfg.set(MabrProperty::packet_loss_min_file_size, 4*1024);   // 4 KB


    // notify potential config update
    doOnConfigUpdate(ctrlChannelsUpdated, ipFamilyUpdated);
}

void MabrMgr::SessionInfoCache::clear()
{
    sessId.clear();
    sessInfo.clear();
    playbackInLiveWindow = true;
}

} // namespace mcast
