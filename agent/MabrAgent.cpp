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

#include "MabrAgent.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/McastProperties.h"
#include "ipp2/PlaybackProperties.h"
#include <algorithm>
#include <cassert>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.MAGENT");
}

void MabrAgent::start(ipp2::Properties const& sessCfg, SourcesMgr& srcMgr, PlaybackSessionListener& sessLstnr, MabrReporter& reporter)
{
    {
        ipp2::LockGuard lock{sessionMtx};
        if (currSession) {
            // remove current session now - to leave all the groups before joining new ones
            //  (safety mechanism, e.g. when player died and session stop notification was not received)
            currSession->stop();    // see comment in stop
            currSession.reset();
        }
        currSession = std::make_shared<PlaybackSession>(sessCfg, srcMgr, sessLstnr, reporter);
    }
    sessionCond.notify_all();
}

void MabrAgent::stop(std::string const& sessionId)
{
    // notify current session to stop any download in progress
    ipp2::LockGuard lock{sessionMtx};
    if (currSession && (sessionId.empty() || currSession->getId() == sessionId)) {
        log_debug("stopping session " << sessionId);

        // since currSession is shared_ptr, its destructor doesn't need to be called now, so call session stop explicitely
        currSession->stop();
        currSession.reset();
    }
}

void MabrAgent::enableMcast(std::string const& sessionId, McastSessionInfo const& sessInfo)
{
    ipp2::LockGuard lock{sessionMtx};
    if (currSession && currSession->getId() == sessionId) {
        currSession->enableMcast(sessInfo);
    }
}

void MabrAgent::disableMcast(McastLeaveReason reason)
{
    ipp2::LockGuard lock{sessionMtx};
    if (currSession) {
        currSession->disableMcast(reason);
    }
}

void MabrAgent::setTrack(std::string const& sessionId, Track const& track)
{
    ipp2::LockGuard lock{sessionMtx};
    if (currSession && currSession->getId() == sessionId) {
        currSession->setTrack(track);
    }
}

void MabrAgent::deactivateMcast(std::string const& sessionId)
{
    ipp2::LockGuard lock{sessionMtx};
    if (currSession && currSession->getId() == sessionId) {
        log_debug("deactivating mcast for session " << sessionId);
        currSession->deactivateMcast();
    }
}

void MabrAgent::reactivateMcast(std::string const& sessionId)
{
    ipp2::LockGuard lock{sessionMtx};
    if (currSession && currSession->getId() == sessionId) {
        log_debug("reactivating mcast for session " << sessionId);
        currSession->reactivateMcast();
    }
}

ipp2::HttpResponse MabrAgent::onHttpGet(ipp2::HttpRequest const& request)
{
    std::string sessionId;
    auto const sessionIdPresent = request.headers.getHeader(ipp2::HttpHeaders::Field::playbackSessionId, sessionId);
    assert(sessionIdPresent);

    SessionSptr session;
    {
        //
        // GET shall be called from multiple threads
        //  lock sessions mutex for as short as possible, not to block parallel manifest/data requests from player
        //
        ipp2::UniqueLock lock{sessionMtx};
        if (!currSession) {
            // This can happen on new session start:
            //  session is created as a result of receiving some data over websockets,
            //  and here we are handling HTTP requests, which are not synchronized at all with websockets;
            //  as a result it might happen that HTTP request comes slightly before websockets data.
            auto const waitTimeout = std::chrono::seconds{1};
            sessionCond.wait_for(lock, waitTimeout, [this]{ return currSession != nullptr; });
        }

        // check if incoming request matches current session
        if (currSession && currSession->getId() == sessionId) {
            session = currSession;
        }
    }

    ipp2::HttpResponse response;
    if (session) {
        TrackId trackId;
        request.headers.getHeader(ipp2::HttpHeaders::Field::mcastTrackId, trackId);
        session->getFile(trackId, request.path, response);
    } else {
        log_error("no session found for " << request.path);
    }

    return response;
}

} // namespace mcast
