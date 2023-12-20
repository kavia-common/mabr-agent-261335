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

#include "Types.h"
#include "ipp2/StringUtils.h"
#include "ipp2/EnumSerializer.h"

namespace mcast {

namespace {

auto const static mcastStates = ipp2::EnumSerializer<McastState>({
    {"pending", McastState::pending},
    {"joining", McastState::joining},
    {"active", McastState::active},
    {"inactive", McastState::inactive},
    {"deactivated", McastState::deactivated},
    {"disabled", McastState::disabled},
});

auto const mcastLeaveReasons = ipp2::EnumSerializer<McastLeaveReason>({
    {"joinTimeout", McastLeaveReason::joinTimeout},
    {"noMoreSources", McastLeaveReason::noMoreSources},
    {"dataStoppedFlowing", McastLeaveReason::dataStoppedFlowing},
    {"outOfCacheRange", McastLeaveReason::outOfCacheRange},
    {"notUsed", McastLeaveReason::notUsed},
    {"sessionStop", McastLeaveReason::sessionStop},
    {"mcastDisabled", McastLeaveReason::mcastDisabled},
    {"packetLoss", McastLeaveReason::packetLoss},
    {"flooding", McastLeaveReason::flooding},
    {"invalidMcastMapping", McastLeaveReason::invalidMcastMapping},
    {"unknown", McastLeaveReason::unknown},
});

//The string used here will be passed to ODH - before modifying check McastReport.ctx definition
auto const reportEventTypes = ipp2::EnumSerializer<MabrReportEventType>({
    {"GroupJoin", MabrReportEventType::groupJoin},
    {"GroupLeave", MabrReportEventType::groupLeave},
    {"McastJoined", MabrReportEventType::mcastJoined},
    {"McastSessionRejected", MabrReportEventType::mcastSessionRejected},
    {"unknown", MabrReportEventType::unknown},
});

} //anonymous

std::ostream& operator<<(std::ostream& out, McastState state)
{
    return out << mcastStates.toString(state);
}

std::ostream& operator<<(std::ostream& out, McastLeaveReason reason)
{
    return out << mcastLeaveReasons.toString(reason);
}

std::istream& operator>>(std::istream& in, McastLeaveReason& reason)
{
    reason = mcastLeaveReasons.fromString(in);
    return in;
}

std::ostream& operator<<(std::ostream& out, MabrReportEventType reportEventType)
{
    return out << reportEventTypes.toString(reportEventType);
}

} // namespace mcast
