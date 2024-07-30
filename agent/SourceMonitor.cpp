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

#include "SourceMonitor.h"
#include "ipp2/McastProperties.h"

namespace mcast {

namespace {

enum TimeoutId
{
    timeout_join,
    timeout_monitor_period,
    timeout_notify,
};

} // namespace

SourceMonitor::SourceMonitor(ipp::logger::DebugCtx const& _dbgCtx, ipp2::Properties const& cfg, ipp2::McastAddress const& ctrlGroup, SourceMonitorListener& listener)
    : dbgCtx{_dbgCtx}
    , lstnr{listener}
    , config{cfg}
    , mcGroup{ctrlGroup}
    , timer([this](int timeoutId){ onTimeout(timeoutId); })
{
    log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "[" << mcGroup << "] starting");

    // Don't wait with initial source verification for monitor period time
    //  - this is to speed up source verification in some scenarios,
    //  where monitor is started based on data which might not be very fresh
    //  (e.g. source status stored during one of previous mcast sessions)
    timer.setTimeout(ipp2::noDelay, timeout_monitor_period);
}

SourceMonitor::~SourceMonitor()
{
    log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "[" << mcGroup << "] stopping");
    timer.stop();
    receiver.reset();
}

void SourceMonitor::onFileStarted(FileWrapper const&)
{
    timer.setTimeout(ipp2::noDelay, timeout_notify);
}

void SourceMonitor::onTimeout(int timeoutId)
{
    if (timeoutId == timeout_join) {
        receiver.reset();
        timer.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::source_monitor_period), timeout_monitor_period);
    } else if (timeoutId == timeout_monitor_period) {
        receiver = createFileReceiver(dbgCtx, *this, config.get<bool>(ipp2::McastProperty::ssm_enabled), mcGroup);
        timer.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::join_timeout), timeout_join);
    } else if (timeoutId == timeout_notify) {
        receiver.reset();
        lstnr.onSourceReactivated(mcGroup.source);
    }
}

} // namespace mcast
