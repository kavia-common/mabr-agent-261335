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

#include "SourceMonitor.h"
#include "Types.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/Properties.h"
#include "ipp2/clients/IpAddress.h"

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
    SourcesMgr(ipp::logger::DebugCtx const& _dbgCtx, SourceStateListener& _srcStateLstnr);
    ~SourcesMgr();

    void updateSources(ipp2::Properties const& cfg, ipp2::McastAddresses const& sources);
    void clearSources();

    ipp2::IpAddress getNextSource(ipp2::IpFamily ipFamily = ipp2::IpFamily::unspecified);
    void deactivateSource(ipp2::Properties const& cfg, ipp2::IpAddress const& src);
    void reactivateSources();

  private:
    void onSourceReactivated(ipp2::IpAddress const& src) override;

  private:
    ipp::logger::DebugCtx dbgCtx;

    SourceStateListener& srcStateLstnr;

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
