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

#include "AdaptationSet.h"

namespace mcast {
namespace mpd {

void AdaptationSetParameters::setId(std::int64_t _id)
{
    id = _id;
}
void AdaptationSetParameters::setGroup(std::int64_t _group)
{
    group = _group;
}
void AdaptationSetParameters::setLang(std::string const& _lang)
{
    lang = _lang;
}
void AdaptationSetParameters::setContentType(std::string const& _type)
{
    contentType = _type;
}
void AdaptationSetParameters::setMinBandwidth(unsigned _bandwidth)
{
    minBandwidth = _bandwidth;
}
void AdaptationSetParameters::setMaxBandwidth(unsigned _bandwidth)
{
    maxBandwidth = _bandwidth;
}
void AdaptationSetParameters::setMinWidth(unsigned _minWidth)
{
    minWidth = _minWidth;
}
void AdaptationSetParameters::setMaxWidth(unsigned _maxWidth)
{
    maxWidth = _maxWidth;
}
void AdaptationSetParameters::setMinHeight(unsigned _minHeight)
{
    minHeight = _minHeight;
}
void AdaptationSetParameters::setMaxHeight(unsigned _maxHeight)
{
    maxHeight = _maxHeight;
}
void AdaptationSetParameters::setSegmentAlignment(bool _segmentAlignment)
{
    segmentAlignment = _segmentAlignment;
}
void AdaptationSetParameters::setSubsegmentAlignment(bool _segmentAlignment)
{
    segmentAlignment = _segmentAlignment;
}
void AdaptationSetParameters::setSubsegmentStartWithSAP(unsigned _startWithSap)
{
    subsegmentStartWithSAP = _startWithSap;
}

void AdaptationSetParameters::setBitstreamSwitching(bool _bitstreamSwitching)
{
    bitstreamSwitching = _bitstreamSwitching;
}

std::int64_t AdaptationSetParameters::getId() const
{
    return id;
}
std::int64_t AdaptationSetParameters::getGroup() const
{
    return group;
}
std::string const& AdaptationSetParameters::getLang() const
{
    return lang;
}
std::string const& AdaptationSetParameters::getContentType() const
{
    return contentType;
}
unsigned AdaptationSetParameters::getMinBandwidth() const
{
    return minBandwidth;
}
unsigned AdaptationSetParameters::getMaxBandwidth() const
{
    return maxBandwidth;
}
unsigned AdaptationSetParameters::getMinWidth() const
{
    return minWidth;
}
unsigned AdaptationSetParameters::getMaxWidth() const
{
    return maxWidth;
}
unsigned AdaptationSetParameters::getMinHeight() const
{
    return minHeight;
}
unsigned AdaptationSetParameters::getMaxHeight() const
{
    return maxHeight;
}
bool AdaptationSetParameters::getSegmentAlignment() const
{
    return segmentAlignment;
}
bool AdaptationSetParameters::getSubsegmentAlignment() const
{
    return subsegmentAlignment;
}
unsigned AdaptationSetParameters::getSubsegmentStartWithSAP() const
{
    return subsegmentStartWithSAP;
}
bool AdaptationSetParameters::getBitstreamSwitching() const
{
    return bitstreamSwitching;
}


void AdaptationSetAuxParameters::setUrl(ipp2::Url _url)
{
    url = std::move(_url);
}

void AdaptationSetAuxParameters::addRepresentation(Representation representation)
{
    representations.emplace_back(std::move(representation));
}

void AdaptationSetAuxParameters::setEssentialPropertyValue(std::int64_t value)
{
    essentialPropertyValue = value;
}

void AdaptationSetAuxParameters::setRole(std::string const& _role)
{
    role = _role;
}

void AdaptationSetAuxParameters::setAccessibility(std::string const& _accessibility)
{
    accessibility = _accessibility;
}



AdaptationSet::AdaptationSet(AdaptationSetParameters _params, AdaptationSetAuxParameters _auxParams,
    SegmentTemplateParameters _stParams, SegmentTimeline _segTimeline)
    : params{std::move(_params)}
    , auxParams{std::move(_auxParams)}
    , stParams{std::move(_stParams)}
    , segTimeline{std::move(_segTimeline)}
{
}

AdaptationSetParameters const& AdaptationSet::getParams() const
{
    return params;
}

SegmentTemplateParameters const& AdaptationSet::getSegTemplateParams() const
{
    return stParams;
}

SegmentTimeline const& AdaptationSet::getSegmentTimeline() const
{
    return segTimeline;
}

Representations const& AdaptationSet::getRepresentations() const
{
    return auxParams.representations;
}

ipp2::Url const& AdaptationSet::getUrl() const
{
    return auxParams.url;
}

std::int64_t AdaptationSet::getEssentialPropertyValue() const
{
    return auxParams.essentialPropertyValue;
}

std::string const& AdaptationSet::getRole() const
{
    return auxParams.role;
}

std::string const& AdaptationSet::getAccessibility() const
{
    return auxParams.accessibility;
}

} // namespace mpd
} // namespace mcast
