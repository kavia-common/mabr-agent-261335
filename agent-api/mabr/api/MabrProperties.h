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

#include <ostream>

namespace mcast {

enum class MabrProperty
{
    mcast_enabled,                      // [bool]                  flag telling if multicast support should be enabled; if not, all requests shall be redirected to unicast
    agent_location_port,                // [unsigned short]        agent location: port
    join_timeout,                       // [chrono::milliseconds]  timeout for waiting for mcast data after join
    leave_timeout,                      // [chrono::milliseconds]  timeout to leave unused mcast groups or remove unused mcast session
    request_timeout,                    // [chrono::milliseconds]  timeout for handling player requests
    cache_size,                         // [size_t -> segments]    mcast cache size for a single mcast group
    fallback_threshold,                 // [unsigned int -> %]     max packet loss when repair is still preferred over fallback
    permanent_fallback_threshold,       // [unsigned int -> %]     max packet loss in defined window; when exceeded, permanent fallback to unicast will happen for current mcast session
    permanent_fallback_window_size,     // [size_t -> segments]    size of window for packet loss monitoring (set 0 to disable packet loss monitoring)
    packet_loss_min_file_size,          // [size_t -> bytes]       packet loss shall be measured only for files big enough
    source_monitor_timeout,             // [chrono::milliseconds]  timeout for checking if mcast source is still active
    source_monitor_period,              // [chrono::milliseconds]  period of checking mcast primary source after switching to secondary source
    ctrl_channels,                      // [std::string -> std::vector<ipp2::McastAddress>] serialized list of control channels
    mcast_cfg_file,                     // [std::string] name of the file sent over control channel, carrying mcast channels configuration
    ssm_enabled,                        // [bool]                  should Source State Multicast be supported
    preferred_ip_family,                // [ipp2::IpFamily]        IP family preferred by the device, shall be used to selected between IPv4 and IPv6 groups/sources/ctrl channels

    ucast_source,                       // [std::string] unicast source for the session

    // for debugging
    dump_dir,                           // [std::string] directory to dump mcast data to
};

std::ostream& operator<<(std::ostream& os, MabrProperty prop);

} // namespace mcast
