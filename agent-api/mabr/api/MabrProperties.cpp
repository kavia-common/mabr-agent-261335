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

#include "MabrProperties.h"
#include "ipp2/EnumSerializer.h"

namespace mcast {

namespace {

auto const props = ipp2::EnumSerializer<MabrProperty>({
    {"mcast_enabled", MabrProperty::mcast_enabled},
    {"agent_locaton_port", MabrProperty::agent_location_port},
    {"join_timeout", MabrProperty::join_timeout},
    {"leave_timeout", MabrProperty::leave_timeout},
    {"request_timeout", MabrProperty::request_timeout},
    {"cache_size", MabrProperty::cache_size},
    {"fallback_threshold", MabrProperty::fallback_threshold},
    {"permanent_fallback_threshold", MabrProperty::permanent_fallback_threshold},
    {"permanent_fallback_window_size", MabrProperty::permanent_fallback_window_size},
    {"packet_loss_min_file_size", MabrProperty::packet_loss_min_file_size},
    {"source_monitor_timeout", MabrProperty::source_monitor_timeout},
    {"source_monitor_period", MabrProperty::source_monitor_period},
    {"ctrl_channels", MabrProperty::ctrl_channels},
    {"mcast_cfg_file", MabrProperty::mcast_cfg_file},
    {"ssm_enabled", MabrProperty::ssm_enabled},
    {"preferred_ip_family", MabrProperty::preferred_ip_family},
    {"ucast_source", MabrProperty::ucast_source},
    {"dump_dir", MabrProperty::dump_dir},
});

} // namespace anonymous

std::ostream& operator<<(std::ostream& out, MabrProperty prop)
{
    return out << props.toString(prop);
}

} // namespace mcast
