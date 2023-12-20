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

#include "SourceMonitor.h"
#include "Types.h"
#include "ipp2/Lock.h"
#include "ipp2/Properties.h"
#include "ipp2/clients/IpAddress.h"

namespace ipp {
namespace logger {
    class DebugCategory;
} // namespace logger
} // namespace ipp

namespace mcast {

class SourceStateListener
{
  public:
    virtual ~SourceStateListener() = default;

    virtual void onSourceReactivated(ipp2::IpAddress const& source) = 0;
};

class SourcesMgr final : public SourceMonitorListener
{
  public:
    SourcesMgr(ipp::logger::DebugCategory& cat, SourceStateListener& _srcStateLstnr, std::string const& ctx);
    ~SourcesMgr();

    void updateSources(ipp2::Properties const& cfg, ipp2::McastAddresses const& sources);
    void clearSources();

    ipp2::IpAddress getNextSource(ipp2::IpFamily ipFamily = ipp2::IpFamily::unspecified);
    void deactivateSource(ipp2::Properties const& cfg, ipp2::IpAddress const& src);
    void reactivateSource(ipp2::IpAddress const& src);

  private:
    void onSourceReactivated(ipp2::IpAddress const& src) override;

  private:
    ipp::logger::DebugCategory& dbgCat;

    SourceStateListener& srcStateLstnr;

    // source mgr might be used in various scenarios (to manage playback source, control channel sources, ...),
    //  context shall be used to distinguish logs from those scenarios
    std::string const context;

    struct SourceData
    {
        ipp2::McastAddress source;
        bool active{true};
    };
    using Sources = std::vector<SourceData>;
    Sources currSources;
    Sources::iterator primarySrcIt{currSources.end()};
    std::mutex sourcesMtx;

    ipp2::IpFamily preferredIpFamily{ipp2::IpFamily::unspecified};

    std::unique_ptr<SourceMonitor> primarySrcMonitor;
};

} // namespace mcast
