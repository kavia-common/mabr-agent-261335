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

#include "PlaybackSession.h"
#include "mabr/api/MabrProperties.h"
#include "ipp2/Logger.h"
#include "ipp2/PlaybackProperties.h"
#include <cassert>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.PLSESS");
}

PlaybackSession::PlaybackSession(ipp2::Properties const& cfg, SourcesMgr& sourcesMgr, PlaybackSessionListener& sessLstnr, MabrReporter& rptr)
    : sessionLstnr{sessLstnr}
    , reporter{rptr}
    , sessionId{ipp2::getSessionId(cfg)}
    , ucSource{cfg.get<std::string>(MabrProperty::ucast_source)}
    , cache{cfg}
    , repairer{cfg}
    , mcastSession{cfg, sourcesMgr, cache, repairer, *this, rptr}
{
    log_debug("creating session " << sessionId);
    mcastSessionState.store(McastSessionState::pending);
}

PlaybackSession::~PlaybackSession()
{
    log_debug("destroying session " << sessionId);
}

std::string const& PlaybackSession::getId() const
{
    return sessionId;
}

void PlaybackSession::stop()
{
    log_debug("stopping");
    repairer.stop();

    mcastSessionState.store(McastSessionState::inactive);
    mcastSession.stop(McastLeaveReason::sessionStop);
}

void PlaybackSession::enableMcast(McastSessionInfo const& sessInfo)
{
    log_debug("enabling mcast");
    cache.setup(sessInfo.mcTracks);
    mcastSession.start(sessInfo);
    mcastSessionState.store(McastSessionState::active);
}

void PlaybackSession::disableMcast(McastLeaveReason reason)
{
    log_debug("disabling mcast: " << reason);
    mcastSessionState.store(McastSessionState::inactive);
    mcastSession.stop(reason);
}

void PlaybackSession::deactivateMcast()
{
    if (mcastSessionState.load() != McastSessionState::inactive) {
        log_debug("deactivating mcast");
        mcastSession.deactivate();
    }
}

void PlaybackSession::reactivateMcast()
{
    if (mcastSessionState.load() != McastSessionState::inactive) {
        log_debug("reactivating mcast");
        mcastSession.activate();
    }
}

void PlaybackSession::setTrack(Track const& track)
{
    if (mcastSessionState.load() != McastSessionState::inactive) {
        mcastSession.setTrack(track);
    } else {
        onTrackMcastState(track, false);
    }
}

void PlaybackSession::getFile(std::string const& path, ipp2::HttpResponse& response)
{
    // mcast part of statistics shall be updated only when using mcast cache data is expected (mcast source is active and track is mcast-enabled)
    auto updateMcStats = false;
    auto mcCacheHit = false;

    if (mcastSessionState.load() == McastSessionState::active) {
        TrackId trackId;
        mcCacheHit = cache.read(path, trackId, response.data);
        if (mcCacheHit) {
            response.httpStatus = ipp2::HttpStatusCode::success_ok;
        } else {
            response.httpStatus = ipp2::HttpStatusCode::redirection_temporary_redirect;
        }
        updateMcStats = mcastSourceActive.load(std::memory_order_consume) && !trackId.empty();
    } else if (mcastSessionState.load() == McastSessionState::pending) {
        // waiting for session config, apply temporary redirect
        response.httpStatus = ipp2::HttpStatusCode::redirection_temporary_redirect;
    } else {
        response.httpStatus = ipp2::HttpStatusCode::redirection_permanent_redirect;
    }

    reporter.onFileRequested(path, updateMcStats, mcCacheHit);

    if (response.httpStatus != ipp2::HttpStatusCode::success_ok) {
        if (mcastSourceSwitching.load(std::memory_order_consume)) {
            // during switching from so-far-active source to new source, player shall not be redirected
            //  to unicast to prevent unicast storm on CDN side
            response.httpStatus = ipp2::HttpStatusCode::server_error_service_unavailable;
        } else {
            response.redirectUrl = ucSource + path;
        }
    }
}

void PlaybackSession::onStateChange(McastSessionListener::StateChange stateChange)
{
    log_debug("mcast session state change notified: " << stateChange);

    bool mcastActive{};
    switch (stateChange) {
        case McastSessionListener::StateChange::session_stopped:
            mcastSourceSwitching.store(false, std::memory_order_release);
            mcastSessionState.store(McastSessionState::inactive);
            mcastActive = false;
            break;
        case McastSessionListener::StateChange::source_activated:
            mcastActive = true;
            mcastSourceSwitching.store(false, std::memory_order_release);
            break;
        case McastSessionListener::StateChange::source_deactivated:
            mcastSourceSwitching.store(false, std::memory_order_release);
            mcastActive = false;
            break;
        case McastSessionListener::StateChange::source_switching:
            assert(!mcastSourceActive.load(std::memory_order_consume));
            mcastActive = false;
            mcastSourceSwitching.store(true, std::memory_order_release);
            break;
        default:
            break;
    };

    auto expActive = !mcastActive;
    if (mcastSourceActive.compare_exchange_strong(expActive, mcastActive)) {
        log_debug("mcast state changed to: " << mcastActive);
        sessionLstnr.onMcastStateChange(sessionId, mcastActive);
    }
}

void PlaybackSession::onTrackMcastState(Track const& track, bool mcastActive)
{
    sessionLstnr.onTrackMcastState(sessionId, track, mcastActive);
}

} // namespace mcast
