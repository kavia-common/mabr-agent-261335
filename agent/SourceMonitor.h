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

#include "FileReceiver.h"
#include "Types.h"
#include "ipp2/Properties.h"
#include "ipp2/Timer.h"
#include "ipp2/clients/IpAddress.h"

namespace ipp {
namespace logger {
    class DebugCategory;
} // namespace logger
} // namespace ipp

namespace mcast {

class SourceMonitorListener
{
  public:
    virtual ~SourceMonitorListener() = default;

    virtual void onSourceReactivated(ipp2::IpAddress const& src) = 0;
};

class SourceMonitor final : public FileListener
{
  public:
    SourceMonitor(ipp::logger::DebugCategory& cat, ipp2::Properties const& cfg, ipp2::McastAddress const& ctrlGroup, SourceMonitorListener& listener, std::string const& ctx);
    ~SourceMonitor();

  private:
    void onFileStarted(FileWrapper const&) override;
    void onFileReceived(FileWrapperPtr) override {};

    void onTimeout(int timeoutId);

  private:
    ipp::logger::DebugCategory& dbgCat;

    SourceMonitorListener& lstnr;

    ipp2::Properties const config;
    std::string const context;

    ipp2::McastAddress mcGroup;
    FileRcvUptr receiver;

    ipp2::Timer timer;
};

} // namespace mcast
