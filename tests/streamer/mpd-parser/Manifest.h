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
#include "Types.h"
#include "Period.h"
#include "ipp2/Time.h"

namespace mcast {
namespace mpd {

using Periods = std::deque<Period>;

class ManifestParameters final
{
  public:
    void setId(std::string const& _id);
    void setProfiles(std::string const& _profiles);
    void setType(MpdManifestType _type);
    void setAvailabilityStartTime(ipp2::Timepoint _time);
    void setAvailabilityEndTime(ipp2::Timepoint _time);
    void setPublishTime(ipp2::Timepoint _time);
    void setMediaPresentationDuration(ipp2::Duration _time);
    void setMinimumUpdatePeriod(ipp2::Duration _minimumUpdatePeriod);
    void setMinBufferTime(ipp2::Duration _minBufferTime);
    void setTimeShiftBufferDepth(ipp2::Duration _timeShiftBufferDepth);
    void setSuggestedPresentationDelay(ipp2::Duration _suggestedPresentationDelay);
    void setMaxSegmentDuration(ipp2::Duration _maxSegmentDuration);
    void setMaxSubsegmentDuration(ipp2::Duration _maxSubsegmentDuration);

    std::string const& getId() const;
    ipp2::Duration getMaxSegmentDuration() const;
    ipp2::Duration getMediaPresentationDuration() const;
    ipp2::Duration getMinBufferTime() const;
    ipp2::Timepoint getAvailabilityStartTime() const;
    ipp2::Timepoint getAvailabilityEndTime() const;
    ipp2::Timepoint getPublishTime() const;
    MpdManifestType getType() const;
    std::string const& getProfiles() const;
    ipp2::Duration getMinimumUpdatePeriod() const;
    ipp2::Duration getTimeShiftBufferDepth() const;
    ipp2::Duration getSuggestedPresentationDelay() const;
    ipp2::Duration getMaxSubsegmentDuration() const;

  private:
    std::string id;
    ipp2::Duration maxSegmentDuration;
    ipp2::Duration mediaPresentationDuration;
    ipp2::Duration minBufferTime;
    ipp2::Duration timeShiftBufferDepth;
    ipp2::Duration suggestedPresentationDelay{std::chrono::seconds(6)};
    ipp2::Duration maxSubsegmentDuration;
    ipp2::Duration minimumUpdatePeriod;
    ipp2::Timepoint availabilityStartTime;
    ipp2::Timepoint availabilityEndTime;
    ipp2::Timepoint publishTime;
    MpdManifestType manifestType{MpdManifestType::unknown};
    std::string profiles;
};

struct ManifestInfo
{
    std::string manifestBaseUrl;
    std::string mpdBaseUrl;
    ipp2::Duration defaultPeriodStart;
};

class Manifest final
{
  public:
    Manifest(ManifestParameters _params);
    Manifest(Manifest&&) = default;
    Manifest(Manifest const&) = delete;

    ManifestParameters const& getParams() const;

    void addPeriod(Period period);
    Periods const& getPeriods() const;

  private:
    ManifestParameters params;
    Periods periods;
};

} // namespace mpd
} // namespace mcast
