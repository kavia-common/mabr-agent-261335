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

#include <deque>
#include <string>
#include "AdaptationSet.h"
#include "Types.h"
#include "ipp2/Time.h"

namespace mcast {
namespace mpd {

class PeriodParameters final
{
  public:
    void setBitstreamSwitching(bool bitstreamSwitching = false);
    void setDuration(ipp2::Duration duration);
    void setId(std::string const& _id);
    void setOriginalId(std::string const& _originalId);
    void setStart(ipp2::Duration _start);

    std::string const& getId() const;
    std::string const& getOriginalId() const;
    ipp2::Duration getStart() const;
    bool getBitstreamSwitching() const;
    ipp2::Duration getDuration() const;

  public:
    std::string id{"empty"};
    std::string originalId{"empty"};    // original id is different from id when period is split into subperiods
    bool bitstreamSwitching{};
    ipp2::Duration start{ipp2::Duration::max()};
    ipp2::Duration duration;
};

struct PeriodInfo
{
    PeriodInfo(std::string const& manUrl, std::string const& mpdUrl)
        : manifestBaseUrl{manUrl}
        , mpdBaseUrl{mpdUrl}
    {
    }

    std::string const& manifestBaseUrl;
    std::string const& mpdBaseUrl;
    std::string baseUrl;

    PeriodParameters pParams;
    std::deque<AsInfo> aSets;
};

class Period final
{
  public:
    Period(PeriodParameters _params);
    Period(Period&&) = default;
    Period(Period const&) = delete;

    PeriodParameters const& getParams() const;

    void addAdaptationSet(AdaptationSet adaptationSet);
    AdaptationSets const& getAdaptationSets() const;

    void setBaseUrl(std::string const& url);
    std::string const& getBaseUrl() const;

  private:
    PeriodParameters params;
    AdaptationSets aSets;
    std::string baseUrl;
};

} // namespace mpd
} // namespace mcast
