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

#include "ipp2/clients/IpAddress.h"
#include "ipp2/api/mcast/Types.h"
#include <map>
#include <set>

namespace mcast {

struct LayersInfo final
{
    ipp2::IpAddress baseIp;         // base ip used to calculate ip for particular layer
    bool ipAddrIncrement{false};    // info if ip should be incremented for consecutive layers
    bool ipPortIncrement{false};    // info if port should be incremented for consecutive layers
    unsigned availableIps{0};       // number of IPs available for given stream (depends on IP distance between streams)

    using Layers =  std::vector<Track>;
    Layers selLayers;               // layers selected for streaming over mast (if empty, all layers shall be treated as selected)
};

struct Channel
{
    std::string url;
    std::string id;
    std::map<ipp2::StreamType, LayersInfo> streams;

    bool operator<(Channel const& rhs) const;
};

using Channels = std::set<Channel>;


namespace liveCatalogParser {

Channels parse(std::string const& liveCatalog);

} // namespace liveCatalogParser

} // namespace mcast
