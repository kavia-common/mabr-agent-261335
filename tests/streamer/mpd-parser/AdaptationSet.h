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
#include <vector>

#include "ipp2/clients/Url.h"
#include "Representation.h"
#include "SegmentTimeline.h"
#include "Types.h"

namespace mcast {
namespace mpd {

class AdaptationSetParameters final : public RepresentationBase
{
  public:
    void setId(std::int64_t id);
    void setGroup(std::int64_t group);
    void setLang(std::string const& lang);
    void setContentType(std::string const& type);
    void setMinBandwidth(unsigned bandwidth);
    void setMaxBandwidth(unsigned bandwidth);
    void setMinWidth(unsigned width);
    void setMaxWidth(unsigned width);
    void setMinHeight(unsigned height);
    void setMaxHeight(unsigned height);
    void setSegmentAlignment(bool segmentAlignment);
    void setSubsegmentAlignment(bool segmentAlignment);
    void setSubsegmentStartWithSAP(unsigned sap);
    void setBitstreamSwitching(bool bitstreamSwitching);

    std::int64_t getId() const;
    std::int64_t getGroup() const;
    std::string const& getLang() const;
    std::string const& getContentType() const;
    unsigned getMinBandwidth() const;
    unsigned getMaxBandwidth() const;
    unsigned getMinWidth() const;
    unsigned getMaxWidth() const;
    unsigned getMinHeight() const;
    unsigned getMaxHeight() const;
    bool getSegmentAlignment() const;
    bool getSubsegmentAlignment() const;
    unsigned getSubsegmentStartWithSAP() const;
    bool getBitstreamSwitching() const;

   private:
    std::int64_t id{0};
    std::int64_t group{0};
    std::string lang;
    std::string contentType;
    unsigned minBandwidth{};
    unsigned maxBandwidth{};
    unsigned minWidth{};
    unsigned maxWidth{};
    unsigned minHeight{};
    unsigned maxHeight{};
    bool segmentAlignment{};
    bool subsegmentAlignment{};
    unsigned subsegmentStartWithSAP{};
    bool bitstreamSwitching{};
};

struct AdaptationSetAuxParameters
{
    ipp2::Url url;
    Representations representations;
    std::int64_t essentialPropertyValue{-1};
    std::string role;
    std::string accessibility;

    void setUrl(ipp2::Url _url);
    void addRepresentation(Representation representation);
    void setEssentialPropertyValue(std::int64_t value);
    void setRole(std::string const& _role);
    void setAccessibility(std::string const& accessibility);
};

struct AsInfo
{
    std::string periodId;
    AdaptationSetParameters asParams;
    AdaptationSetAuxParameters asAuxParams;

    SegmentTemplateParameters stParams;

    std::deque<SegmentTimeline> timelines;
};

class AdaptationSet final
{
  public:
    AdaptationSet(AdaptationSetParameters _params, AdaptationSetAuxParameters _auxParams,
        SegmentTemplateParameters _stParams, SegmentTimeline _segTimeline);
    AdaptationSet(AdaptationSet&&) = default;
    AdaptationSet(AdaptationSet const&) = delete;

    AdaptationSetParameters const& getParams() const;
    SegmentTemplateParameters const& getSegTemplateParams() const;

    SegmentTimeline const& getSegmentTimeline() const;
    Representations const& getRepresentations() const;

    ipp2::Url const& getUrl() const;
    std::int64_t getEssentialPropertyValue() const;
    std::string const& getRole() const;
    std::string const& getAccessibility() const;

  private:
    AdaptationSetParameters params;
    AdaptationSetAuxParameters auxParams;

    SegmentTemplateParameters stParams;
    SegmentTimeline segTimeline;
};

using AdaptationSets = std::deque<AdaptationSet>;

} // namespace mpd
} // namespace mcast
