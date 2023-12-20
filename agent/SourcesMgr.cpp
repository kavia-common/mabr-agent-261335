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

#include "SourcesMgr.h"
#include "mabr/api/MabrProperties.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include <algorithm>
#include <cassert>

namespace mcast {

SourcesMgr::SourcesMgr(ipp::logger::DebugCategory& cat, SourceStateListener& _srcStateLstnr, std::string const& ctx)
    : dbgCat{cat}
    , srcStateLstnr{_srcStateLstnr}
    , context{ctx}
{
}

SourcesMgr::~SourcesMgr()
{
    // make sure that no callback is called when destruction is already in progress
    primarySrcMonitor.reset();
}

void SourcesMgr::updateSources(ipp2::Properties const& cfg, ipp2::McastAddresses const& sources)
{
    ipp2::LockGuard lock{sourcesMtx};
    assert(!sources.empty());

    preferredIpFamily = cfg.get<ipp2::IpFamily>(MabrProperty::preferred_ip_family);

    // locate new primary source considering preferred IP mode (v6 or v4)
    //  (primary source is always the first source from input list matching preferred IP mode)
    auto newPrimarySrcIt = std::find_if(sources.begin(), sources.end(), [&](auto const& src){ return preferredIpFamily == src.source.getIpFamily(); });
    if (newPrimarySrcIt == sources.end()) {
        newPrimarySrcIt = sources.begin();
    }
    auto const primarySrcChanged = (primarySrcIt == currSources.end() || primarySrcIt->source.source != newPrimarySrcIt->source);

    if (primarySrcChanged) {
        // don't reset primary source monitor if primary source has not changed;
        //  this is especially important for scenarios with single mcast source - if source monitor was reset on each channel zapping
        //  without spending some time being joined to one of primary source mcast groups, detecting source reactivation could be heavily delayed
        primarySrcMonitor.reset();
    }

    // get status of new primary source from current sources status, if available
    //  (it is expected that primary source does not change often between sessions);
    //  if new primary source is inactive, new session will use one of secondary sources and primary source monitor will be started
    auto const primarySrcStatusIt = std::find_if(currSources.begin(), currSources.end(), [&newPrimarySrcIt](auto const& src){ return src.source.source == newPrimarySrcIt->source; });
    auto const primarySrcActive = (primarySrcStatusIt != currSources.end() ? primarySrcStatusIt->active : true);
    log_cat_debug(dbgCat, "[" << context << "] primary source: " << newPrimarySrcIt->source << (primarySrcChanged ? " (changed)" : "") << ", active: " << primarySrcActive << ", preferred ip family: " << preferredIpFamily);

    // update sources
    currSources.clear();
    std::for_each(sources.begin(), sources.end(), [&](auto const& src){
        // skip duplicated sources
        if (std::find_if(currSources.begin(), currSources.end(), [&src](auto const& s){ return s.source.source == src.source; }) == currSources.end()) {
            currSources.emplace_back(SourceData{src});
        }
    });
    primarySrcIt = std::find_if(currSources.begin(), currSources.end(), [&newPrimarySrcIt](auto const& src){ return src.source.source == newPrimarySrcIt->source; });
    assert(primarySrcIt != currSources.end());

    primarySrcIt->active = primarySrcActive;
    if (!primarySrcMonitor && !primarySrcActive) {
        // even if primary source has not been changed, restart source monitor with updated control group
        primarySrcMonitor = std::make_unique<SourceMonitor>(dbgCat, cfg, primarySrcIt->source, *this, context);
    }
}

void SourcesMgr::clearSources()
{
    ipp2::LockGuard lock{sourcesMtx};

    log_cat_debug(dbgCat, "[" << context << "] cleaning sources");
    primarySrcMonitor.reset();
    currSources.clear();
}

ipp2::IpAddress SourcesMgr::getNextSource(ipp2::IpFamily ipFamily)
{
    ipp2::LockGuard lock{sourcesMtx};

    auto requestedIpFamily = ipFamily;
    if (requestedIpFamily == ipp2::IpFamily::unspecified || requestedIpFamily == ipp2::IpFamily::v6 && preferredIpFamily != ipp2::IpFamily::v6) {
        requestedIpFamily = preferredIpFamily;
    }

    ipp2::IpAddress newSource;
    auto newSrcIt = std::find_if(currSources.begin(), currSources.end(), [requestedIpFamily](auto const& src){ return src.active && src.source.source.getIpFamily() == requestedIpFamily; });
    if (newSrcIt == currSources.end() && requestedIpFamily == ipp2::IpFamily::v6) {
        // fallback to v4 sources
        newSrcIt = std::find_if(currSources.begin(), currSources.end(), [](auto const& src){ return src.active && src.source.source.getIpFamily() == ipp2::IpFamily::v4; });
    }
    if (newSrcIt != currSources.end()) {
        newSource = newSrcIt->source.source;
    }
    return newSource;
}

void SourcesMgr::deactivateSource(ipp2::Properties const& cfg, ipp2::IpAddress const& src)
{
    ipp2::LockGuard lock{sourcesMtx};
    assert(!currSources.empty());

    auto srcIt = std::find_if(currSources.begin(), currSources.end(), [&src](auto const& s){ return s.source.source == src; });
    assert(srcIt != currSources.end());

    auto const isPrimarySrc = (srcIt == primarySrcIt);
    log_cat_debug(dbgCat, "[" << context << "] deactivating " << (isPrimarySrc ? "primary" : "secondary") << " source " << srcIt->source.source);

    assert(srcIt->active);
    srcIt->active = false;

    if (isPrimarySrc) {
        // detected primary source inactivity, start source monitor
        assert(!primarySrcMonitor);
        primarySrcMonitor = std::make_unique<SourceMonitor>(dbgCat, cfg, primarySrcIt->source, *this, context);
    }
}

void SourcesMgr::reactivateSource(ipp2::IpAddress const& src)
{
    ipp2::LockGuard lock{sourcesMtx};

    primarySrcMonitor.reset();

    auto srcIt = std::find_if(currSources.begin(), currSources.end(), [&src](auto const& s){ return s.source.source == src; });
    assert(srcIt != currSources.end());

    log_cat_debug(dbgCat, "[" << context << "] reactivating source " << srcIt->source.source << ", was active: " << srcIt->active);
    srcIt->active = true;
}

void SourcesMgr::onSourceReactivated(ipp2::IpAddress const& src)
{
    log_cat_debug(dbgCat, "[" << context << "] detected activity of source " << src);
    srcStateLstnr.onSourceReactivated(src);
}

} // namespace mcast
