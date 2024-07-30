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

#include "Period.h"

namespace mcast {
namespace mpd {

void PeriodParameters::setBitstreamSwitching(bool _bitstreamSwitching)
{
    bitstreamSwitching = _bitstreamSwitching;
}

void PeriodParameters::setDuration(ipp2::Duration _duration)
{
    duration = _duration;
}

void PeriodParameters::setId(std::string const& _id)
{
    id = _id;
}

void PeriodParameters::setOriginalId(std::string const& _originalId)
{
    originalId = _originalId;
}

void PeriodParameters::setStart(ipp2::Duration _start)
{
    start = _start;
}

std::string const& PeriodParameters::getId() const
{
    return id;
}

std::string const& PeriodParameters::getOriginalId() const
{
    return originalId;
}

ipp2::Duration PeriodParameters::getStart() const
{
    return start;
}

bool PeriodParameters::getBitstreamSwitching() const
{
    return bitstreamSwitching;
}

ipp2::Duration PeriodParameters::getDuration() const
{
    return duration;
}

Period::Period(PeriodParameters _params)
    : params{std::move(_params)}
{
}

PeriodParameters const& Period::getParams() const
{
    return params;
}

void Period::addAdaptationSet(AdaptationSet adaptationSet)
{
    aSets.emplace_back(std::move(adaptationSet));
}

AdaptationSets const& Period::getAdaptationSets() const
{
    return aSets;
}

void Period::setBaseUrl(std::string const& url)
{
    baseUrl = url;
}

std::string const& Period::getBaseUrl() const
{
    return baseUrl;
}

} // namespace mpd
} // namespace mcast
