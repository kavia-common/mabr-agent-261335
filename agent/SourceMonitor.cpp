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

#include "SourceMonitor.h"
#include "mabr/api/MabrProperties.h"
#include "ipp2/Logger.h"

namespace mcast {

namespace {

enum TimeoutId
{
    timeout_join,
    timeout_monitor_period,
    timeout_notify,
};

auto const srcStatusNotifyTimeout = std::chrono::milliseconds{1000};

// Delay of initial source verification.
auto const initJoinDelay = std::chrono::milliseconds{1000};

} // namespace

SourceMonitor::SourceMonitor(ipp::logger::DebugCategory& cat, ipp2::Properties const& cfg, ipp2::McastAddress const& ctrlGroup, SourceMonitorListener& listener, std::string const& ctx)
    : dbgCat{cat}
    , lstnr{listener}
    , config{cfg}
    , context{ctx}
    , mcGroup{ctrlGroup}
    , timer([this](int timeoutId){ onTimeout(timeoutId); })
{
    log_cat_debug(dbgCat, "[" << context << "] starting for " << mcGroup);

    // Don't wait with initial source verification for monitor period time
    //  - this is to speed up source verification in some scenarios,
    //  where monitor is started based on data which might not be very fresh
    //  (e.g. source status stored during one of previous mcast sessions)
    timer.setTimeout(initJoinDelay, timeout_monitor_period);
}

SourceMonitor::~SourceMonitor()
{
    log_cat_debug(dbgCat, "[" << context << "] stopping");
    timer.stop();
    receiver.reset();
}

void SourceMonitor::onFileStarted(FileWrapper const&)
{
    timer.setTimeout(srcStatusNotifyTimeout, timeout_notify);
}

void SourceMonitor::onTimeout(int timeoutId)
{
    std::string const timeoutStr = (timeoutId == timeout_join ? "join" : (timeoutId == timeout_monitor_period ? "monitor" : "notify"));
    log_cat_debug(dbgCat, "[" << context << "] " << timeoutStr << " timeout");

    if (timeoutId == timeout_join) {
        receiver.reset();
        timer.setTimeout(config.get<std::chrono::milliseconds>(MabrProperty::source_monitor_period), timeout_monitor_period);
    } else if (timeoutId == timeout_monitor_period) {
        receiver = createFileReceiver(dbgCat, *this, config.get<bool>(MabrProperty::ssm_enabled), mcGroup);
        timer.setTimeout(config.get<std::chrono::milliseconds>(MabrProperty::join_timeout), timeout_join);
    } else if (timeoutId == timeout_notify) {
        receiver.reset();
        lstnr.onSourceReactivated(mcGroup.source);
    }
}

} // namespace mcast
