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

#include "Types.h"
#include "ipp2/Timer.h"
#include "ipp2/TimeTracker.h"
#include "ipp2/clients/IpAddress.h"
#include "ipp2/api/Types.h"
#include <map>

namespace ipp2 {
    class WsClientProxy;
}

namespace mcast {

class MabrReporter final
{
  public:
    MabrReporter(ipp2::WsClientProxy& ippClnt);
    ~MabrReporter();

    void clear();
    void updateTracks(std::string const& sessionId, TracksInfo const& allTracks, McastTracks const& mcTracks);
    void onFileRequested(std::string const& path, bool updateMcStats, bool hit);
    void onFileRepairRequested(Track const& track);
    void onFileRepaired(Track const& track);
    void onFileSkipped(Track const& track);
    void onPacketLossUpdated(unsigned loss);

    void onSessionRejected(std::string const& sessionId, McastLeaveReason reason);

    void onGroupJoin(std::string const& sessionId, Track const& track, ipp2::McastAddress const& mcGroup);
    void onGroupLeave(std::string const& sessionId, Track const& track, ipp2::McastAddress const& mcGroup, McastLeaveReason leaveReason);

    void onMcastStateChanged(std::string const& sessionId, ipp2::IpAddress const& source, McastState mcState, McastLeaveReason reason);
    void onSourceJoin(ipp2::IpAddress const& source);
    void onSourceJoined(std::string const& sessionId, ipp2::IpAddress const& source);

  private:
    void reportMcastState(bool logAllTracks = false) const;


  private:
    ipp2::WsClientProxy& ippClient;
    ipp2::HRTimePoint sourceJoinStart;


    struct TrackStats
    {
        std::string trackId;
        std::string mcGroupId;

        bool mcGroupJoined{};   // is related group joined?
        unsigned joinsCnt{};    // how many times related group was joined
        ipp2::HRTimePoint lastJoinStart{};

        unsigned all{};         // number of all requests related to given track
        unsigned hits{};        // number of requests successfully handled by mabr agent
        unsigned misses{};      // number of requests redirected to unicast source
        unsigned toRepair{};    // number of file repair requests
        unsigned repairs{};     // number of repaired files
        unsigned skips{};       // number of skipped files
    };
    std::map<std::string, TrackStats> tracksStats;      // track prefix -> stats
    std::string mcastState;
    unsigned mcastPacketLoss{};
    bool sendFullReport{};      // full mcast state report shall be sent only when mcast is enabled
    std::string mcastSessionId;
    std::mutex mutable reportMtx;
    ipp2::Timer reportTimer;
};

}// namespace mcast
