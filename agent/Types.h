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

#include "ipp2/clients/IpAddress.h"
#include "ipp2/api/McastTypes.h"
#include "ipp2/api/Types.h"
#include <map>
#include <memory>
#include <ostream>
#include <vector>

namespace mcast {

using McastGroupId = std::string;

enum class McastState
{
    pending,                // mcast state verification pending (e.g. not yet joined, already left, waiting for mcast data, ...)
    joining,                // mcast join requested
    active,                 // mcast flowing
    inactive,               // mcast inactive (no mcast data was received)
    deactivated,            // mcast temporarily deactivated (e.g. as a result of entering review buffer)
    disabled,               // mcast permanently disabled for given session (e.g. via config or as a result of flooding)
};

enum class McastLeaveReason
{
    joinTimeout,
    noMoreSources,
    dataStoppedFlowing,
    outOfCacheRange,
    notUsed,
    sessionStop,
    mcastDisabled,
    packetLoss,
    flooding,
    invalidMcastMapping,
    unknown,
};

enum class MabrReportEventType
{
    groupJoin,
    groupLeave,
    mcastJoined,
    mcastSessionRejected,
    unknown,
};


enum class ParseStatus
{
    ok,
    error,
};

struct ParseResult
{
    std::size_t parsedSize{};
    ParseStatus status{ParseStatus::ok};
};

using DataBuffer = std::string;

struct File
{
    std::string path;   // full file path, assembled from base url and mcast file path
    DataBuffer data;
};

using FilePtr = std::unique_ptr<File>;

struct McastTrack final
{
    Track track;
    std::string filesPrefix;    // prefix of files related to given track
    std::map<ipp2::IpFamily, ipp2::IpAddress> mcGroups{{ipp2::IpFamily::v4, {}}, {ipp2::IpFamily::v6, {}}};
};
using McastTracks = std::vector<McastTrack>;


std::ostream& operator<<(std::ostream& out, McastState state);

std::ostream& operator<<(std::ostream& out, McastLeaveReason reason);
std::istream& operator>>(std::istream& in, McastLeaveReason& reason);

std::ostream& operator<<(std::ostream& out, MabrReportEventType reportEventType);

} // namespace mcast
