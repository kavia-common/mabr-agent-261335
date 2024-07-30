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

#include "ManifestParser.h"
#include "Types.h"
#include "ipp2/StringUtils.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <tinyxml2.h>
#include <tuple>

namespace mcast {
namespace mpd {

namespace {

using tinyxml2::XMLDocument;
using tinyxml2::XMLElement;
using tinyxml2::XMLNode;
using tinyxml2::XMLAttribute;

template <class CB>
void iterateAttributes(XMLElement const& element, CB cb)
{
    for (auto attribute = element.FirstAttribute(); attribute != nullptr; attribute = attribute->Next()) {
        auto cname = attribute->Name();
        auto cvalue = attribute->Value();
        if (cname && cvalue) {
            std::string name{cname};
            std::string value{cname};
            cb(name, value);
        }
    }
}

template <class CB>
void iterateElements(XMLElement const& element, std::string const& name, CB cb)
{
    for (auto elem = element.FirstChildElement(name.c_str()); elem; elem = elem->NextSiblingElement(name.c_str())) {
        cb(*elem);
    }
}

using std::to_string;
using ipp2::from_string;

template <class T>
std::pair<T, bool> getOptionalAttribute(XMLElement const& xml, const char* name, T defval = {})
{
    auto attr = xml.FindAttribute(name);
    const char* value = nullptr;
    if (attr && ((value = attr->Value()) != nullptr)) {
        return {from_string<T>(value), true};
    }
    return {defval, false};
}

template <class C, class A, class R>
bool setAttributeParameter(XMLElement const& xml, std::string const& attrName, C& object, R (C::*fun)(A))
{
    auto ret = false;
    auto attr = xml.FindAttribute(attrName.c_str());
    if (attr) {
        auto cvalue = attr->Value();
        if (cvalue) {
            (object.*fun)(from_string<std::decay_t<A>>(std::string{cvalue}));
        }
        ret = true;
    }
    return ret;
}

template <class C, class A, class R>
void setAttributeParameter(XMLElement const& xml, std::string const& attrName, C& object, R (C::*fun)(A), A defval)
{
    if (!setAttributeParameter(xml, attrName, object, fun)) {
        (object.*fun)(defval);
    }
}


void handlePeriodAttribute(XMLElement const& xml, ManifestInfo& manInfo, PeriodParameters& params)
{
    setAttributeParameter(xml, "bitstreamSwitching", params, &PeriodParameters::setBitstreamSwitching);
    setAttributeParameter(xml, "duration", params, &PeriodParameters::setDuration);
    setAttributeParameter(xml, "id", params, &PeriodParameters::setId);
    setAttributeParameter(xml, "id", params, &PeriodParameters::setOriginalId);
    setAttributeParameter(xml, "start", params, &PeriodParameters::setStart, manInfo.defaultPeriodStart);

    manInfo.defaultPeriodStart = params.getStart() + params.getDuration();
}

void handleSegmentBaseAttributes(XMLElement const& xml, SegmentBase& params)
{
    setAttributeParameter(xml, "timescale", params, &SegmentBase::setTimescale);
    setAttributeParameter(xml, "presentationTimeOffset", params, &SegmentBase::setPresentationTimeOffset);
    setAttributeParameter(xml, "indexRange", params, &SegmentBase::setIndexRange);
    setAttributeParameter(xml, "indexRangeExact", params, &SegmentBase::setIndexRangeExact);
    setAttributeParameter(xml, "availabilityTimeOffset", params, &SegmentBase::setAvailabilityTimeOffset);
    setAttributeParameter(xml, "availabilityTimeComplete", params, &SegmentBase::setAvailabilityTimeComplete);
}

void handleMultipleSegmentBaseAttributes(XMLElement const& xml, MultipleSegmentBase& params)
{
    handleSegmentBaseAttributes(xml, params);

    setAttributeParameter(xml, "duration", params, &MultipleSegmentBase::setDuration);
    setAttributeParameter(xml, "startNumber", params, &MultipleSegmentBase::setStartNumber);
}

void handleRepresentationBaseAttributes(XMLElement const& xml, RepresentationBase& params)
{
    setAttributeParameter(xml, "profiles", params, &RepresentationBase::setProfiles);
    setAttributeParameter(xml, "width", params, &RepresentationBase::setWidth);
    setAttributeParameter(xml, "height", params, &RepresentationBase::setHeight);
    setAttributeParameter(xml, "audioSamplingRate", params, &RepresentationBase::setAudioSamplingRate);
    setAttributeParameter(xml, "mimeType", params, &RepresentationBase::setMimeType);
    setAttributeParameter(xml, "segmentProfiles", params, &RepresentationBase::setSegmentProfiles);
    setAttributeParameter(xml, "codecs", params, &RepresentationBase::setCodecs);
    setAttributeParameter(xml, "minimumSAPPeriod", params, &RepresentationBase::setMinimumSAPPeriod);
    setAttributeParameter(xml, "startWithSAP", params, &RepresentationBase::setStartWithSAP);
    setAttributeParameter(xml, "maxPlayoutRate", params, &RepresentationBase::setMaxPlayoutRate);
    setAttributeParameter(xml, "codingDependency", params, &RepresentationBase::setCodingDependency);
}

void handleAdaptationSetAttribute(XMLElement const& xml, AdaptationSetParameters& params)
{
    handleRepresentationBaseAttributes(xml, params);

    setAttributeParameter(xml, "id", params, &AdaptationSetParameters::setId);
    setAttributeParameter(xml, "group", params, &AdaptationSetParameters::setGroup);
    setAttributeParameter(xml, "lang", params, &AdaptationSetParameters::setLang);
    setAttributeParameter(xml, "contentType", params, &AdaptationSetParameters::setContentType);
    setAttributeParameter(xml, "minBandwidwidth", params, &AdaptationSetParameters::setMinBandwidth);
    setAttributeParameter(xml, "maxBandwidth", params, &AdaptationSetParameters::setMaxBandwidth);
    setAttributeParameter(xml, "minWidth", params, &AdaptationSetParameters::setMinWidth);
    setAttributeParameter(xml, "maxWidth", params, &AdaptationSetParameters::setMaxWidth);
    setAttributeParameter(xml, "minHeight", params, &AdaptationSetParameters::setMinHeight);
    setAttributeParameter(xml, "maxHeight", params, &AdaptationSetParameters::setMaxHeight);
    setAttributeParameter(xml, "segmentAlignment", params, &AdaptationSetParameters::setSegmentAlignment);
    setAttributeParameter(xml, "subsegmentAligment", params, &AdaptationSetParameters::setSubsegmentAlignment);
    setAttributeParameter(xml, "subsegmentStartWithSAP", params, &AdaptationSetParameters::setSubsegmentStartWithSAP);
    setAttributeParameter(xml, "bitstreamSwitching", params, &AdaptationSetParameters::setBitstreamSwitching);
}

void handleSegmentTemplateAttributes(XMLElement const& xml, SegmentTemplateParameters& params)
{
    handleMultipleSegmentBaseAttributes(xml, params);

    setAttributeParameter(xml, "initialization", params, &SegmentTemplateParameters::setInitialization);
    setAttributeParameter(xml, "media", params, &SegmentTemplateParameters::setMedia);
    setAttributeParameter(xml, "index", params, &SegmentTemplateParameters::setIndex);
    setAttributeParameter(xml, "bitstreamSwitching", params, &SegmentTemplateParameters::setBitstreamSwitching);
}

void handleRepresentationAttributes(XMLElement const& xml, RepresentationParameters& params)
{
    handleRepresentationBaseAttributes(xml, params);
    setAttributeParameter(xml, "id", params, &RepresentationParameters::setId);
    setAttributeParameter(xml, "bandwidth", params, &RepresentationParameters::setBandwidth);
    setAttributeParameter(xml, "qualityRanking", params, &RepresentationParameters::setQualityRanking);
}

void handleSegmentTimeline(XMLElement const& xml, AsInfo& asInfo)
{
    std::int64_t lastPts{-1};

    auto segmentcb = [&asInfo, &lastPts](XMLElement const& segment) {
        std::int64_t t{}, d{};
        unsigned r{};
        auto hasT = false;
        std::tie(t, hasT) = getOptionalAttribute<std::int64_t>(segment, "t");
        std::tie(d, std::ignore) = getOptionalAttribute<std::int64_t>(segment, "d");
        std::tie(r, std::ignore) = getOptionalAttribute<unsigned>(segment, "r");

        if (lastPts < 0) {
            asInfo.timelines.emplace_back();
            lastPts = t;
        }

        if (hasT) {
            asInfo.timelines.back().emplace_back(t, d, r);
            lastPts = t + d * (r + 1);
        } else {
            asInfo.timelines.back().emplace_back(lastPts, d, r);
            lastPts += d * (r + 1);
        }
    };

    iterateElements(xml, "S", segmentcb);
}

void handleSegmentTemplate(XMLElement const& xml, AsInfo& asInfo)
{
    auto timelineXML = xml.FirstChildElement("SegmentTimeline");
    if (timelineXML) {
        handleSegmentTimeline(*timelineXML, asInfo);
    }
}

void handleRepresentation(XMLElement const& xml, AsInfo& asInfo)
{
    RepresentationParameters repParams;
    handleRepresentationAttributes(xml, repParams);
    asInfo.asAuxParams.addRepresentation(Representation{std::move(repParams)});
}

void handleEssentialProperty(XMLElement const& xml, AsInfo& asInfo)
{
    auto schemedUriAttrib = xml.FindAttribute("schemeIdUri");
    static const std::string SCHEME_ID_URI_VALUE = "http://dashif.org/guidelines/trickmode";
    if (schemedUriAttrib && (SCHEME_ID_URI_VALUE.compare(schemedUriAttrib->Value()) == 0)) {
        setAttributeParameter(xml, "value", asInfo.asAuxParams, &AdaptationSetAuxParameters::setEssentialPropertyValue);
    }
}

void handleRole(XMLElement const& xml, AsInfo& asInfo)
{
    auto schemedUriAttrib = xml.FindAttribute("schemeIdUri");
    static const std::string SCHEME_ID_URI_VALUE = "urn:mpeg:dash:role:2011";
    if (schemedUriAttrib && (SCHEME_ID_URI_VALUE.compare(schemedUriAttrib->Value()) == 0)) {
        setAttributeParameter(xml, "value", asInfo.asAuxParams, &AdaptationSetAuxParameters::setRole);
    }
}

void handleAccessibility(XMLElement const& xml, AsInfo& asInfo)
{
    auto schemedUriAttrib = xml.FindAttribute("schemeIdUri");
    static const std::string SCHEME_ID_URI_VALUE_MPEG = "urn:tva:metadata:cs:AudioPurposeCS:2007";
    static const std::string SCHEME_ID_URI_VALUE_DASHIF = "urn:mpeg:dash:role:2011";
    if (schemedUriAttrib && (SCHEME_ID_URI_VALUE_MPEG.compare(schemedUriAttrib->Value()) == 0
            || SCHEME_ID_URI_VALUE_DASHIF.compare(schemedUriAttrib->Value()) == 0)) {
        setAttributeParameter(xml, "value", asInfo.asAuxParams, &AdaptationSetAuxParameters::setAccessibility);
    }
}

void handleBaseUrl(XMLElement const& xml, std::string& baseUrl)
{
    auto url = xml.GetText();
    if (url) {
        baseUrl = url;
    }
}

void handleAdaptationSet(XMLElement const& xml, AsInfo& asInfo, ipp2::Url const& periodBaseUrl)
{
    handleAdaptationSetAttribute(xml, asInfo.asParams);
    iterateElements(xml, "SegmentTemplate", [&asInfo](auto const& xml){
        handleSegmentTemplateAttributes(xml, asInfo.stParams);
    });

    auto reprcb = [&asInfo](XMLElement const& xml) { handleRepresentation(xml, asInfo); };
    auto essentialcb = [&asInfo](XMLElement const& xml) { handleEssentialProperty(xml, asInfo); };
    auto rolecb = [&asInfo](XMLElement const& xml) { handleRole(xml, asInfo); };
    auto accessibilitycb = [&asInfo](XMLElement const& xml) { handleAccessibility(xml, asInfo); };

    iterateElements(xml, "Representation", reprcb);
    iterateElements(xml, "EssentialProperty", essentialcb);
    iterateElements(xml, "Role", rolecb);
    iterateElements(xml, "Accessibility", accessibilitycb);

    {
        std::string baseUrl;
        iterateElements(xml, "BaseURL", [&baseUrl](auto const& xml){ handleBaseUrl(xml, baseUrl); });

        auto asBaseUrl = periodBaseUrl;
        asBaseUrl.addSegment(baseUrl);
        asInfo.asAuxParams.setUrl(std::move(asBaseUrl));
    }

    iterateElements(xml, "SegmentTemplate", [&asInfo](auto const& xml){ handleSegmentTemplate(xml, asInfo); });
}

void handlePeriod(XMLElement const& xml, ManifestInfo& manInfo, Manifest& manifest)
{
    PeriodInfo pInfo{manInfo.manifestBaseUrl, manInfo.mpdBaseUrl};
    handlePeriodAttribute(xml, manInfo, pInfo.pParams);

    auto baseUrlCb = [&pInfo](XMLElement const& baseUrlXml) { handleBaseUrl(baseUrlXml, pInfo.baseUrl); };

    iterateElements(xml, "BaseURL", baseUrlCb);

    ipp2::Url periodBaseUrl;
    periodBaseUrl.addSegment(pInfo.manifestBaseUrl);
    periodBaseUrl.addSegment(pInfo.mpdBaseUrl);
    periodBaseUrl.addSegment(pInfo.baseUrl);

    auto asCb = [&pInfo, &periodBaseUrl](XMLElement const& asXml) {
        AsInfo asInfo;
        asInfo.periodId = pInfo.pParams.getId();
        handleAdaptationSet(asXml, asInfo, periodBaseUrl);
        pInfo.aSets.emplace_back(std::move(asInfo));
    };
    iterateElements(xml, "AdaptationSet", asCb);

    Period period{std::move(pInfo.pParams)};
    period.setBaseUrl(pInfo.baseUrl);
    for (auto& asInfo : pInfo.aSets) {
        AdaptationSet aSet{std::move(asInfo.asParams), std::move(asInfo.asAuxParams),
            std::move(asInfo.stParams), std::move(asInfo.timelines.front())};
        period.addAdaptationSet(std::move(aSet));
    }
    manifest.addPeriod(std::move(period));
}

} // namespace


Manifest parseMPD(std::string const& manifestBaseUrl, XMLElement const& mpd)
{
    ManifestParameters manParams;
    setAttributeParameter(mpd, "profiles", manParams, &ManifestParameters::setProfiles);
    setAttributeParameter(mpd, "mediaPresentationDuration", manParams, &ManifestParameters::setMediaPresentationDuration);
    setAttributeParameter(mpd, "minBufferTime", manParams, &ManifestParameters::setMinBufferTime);
    setAttributeParameter(mpd, "availabilityStartTime", manParams, &ManifestParameters::setAvailabilityStartTime);
    setAttributeParameter(mpd, "availabilityEndTime", manParams, &ManifestParameters::setAvailabilityEndTime);
    setAttributeParameter(mpd, "publishTime", manParams, &ManifestParameters::setPublishTime);
    setAttributeParameter(mpd, "type", manParams, &ManifestParameters::setType);
    setAttributeParameter(mpd, "maxSegmentDuration", manParams, &ManifestParameters::setMaxSegmentDuration);
    setAttributeParameter(mpd, "maxSubsegmentDuration", manParams, &ManifestParameters::setMaxSubsegmentDuration);
    setAttributeParameter(mpd, "minimumUpdatePeriod", manParams, &ManifestParameters::setMinimumUpdatePeriod);
    setAttributeParameter(mpd, "timeShiftBufferDepth", manParams, &ManifestParameters::setTimeShiftBufferDepth);
    setAttributeParameter(mpd, "suggestedPresentationDelay", manParams, &ManifestParameters::setSuggestedPresentationDelay);

    ManifestInfo manInfo;
    manInfo.manifestBaseUrl = manifestBaseUrl;

    Manifest manifest{std::move(manParams)};
    auto baseUrlCb = [&manInfo](XMLElement const& baseUrl) { handleBaseUrl(baseUrl, manInfo.mpdBaseUrl); };
    auto periodCb = [&manifest, &manInfo](XMLElement const& period) { handlePeriod(period, manInfo, manifest); };
    iterateElements(mpd, "BaseURL", baseUrlCb);
    iterateElements(mpd, "Period", periodCb);

    return manifest;
}

} // namespace mpd
} // namespace mcast
