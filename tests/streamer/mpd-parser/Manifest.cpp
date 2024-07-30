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

#include "Manifest.h"

namespace mcast {
namespace mpd {

void ManifestParameters::setId(std::string const& _id)
{
    id = _id;
}

void ManifestParameters::setMaxSubsegmentDuration(ipp2::Duration _maxSubsegmentDuration)
{
    maxSubsegmentDuration = _maxSubsegmentDuration;
}

void ManifestParameters::setMaxSegmentDuration(ipp2::Duration _time)
{
    maxSegmentDuration = _time;
}

void ManifestParameters::setMediaPresentationDuration(ipp2::Duration _time)
{
    mediaPresentationDuration = _time;
}

void ManifestParameters::setMinBufferTime(ipp2::Duration _time)
{
    minBufferTime = _time;
}

void ManifestParameters::setTimeShiftBufferDepth(ipp2::Duration _timeShiftBufferDepth)
{
    timeShiftBufferDepth = _timeShiftBufferDepth;
}

void ManifestParameters::setMinimumUpdatePeriod(ipp2::Duration _minimumUpdatePeriod)
{
    minimumUpdatePeriod = _minimumUpdatePeriod;
}

void ManifestParameters::setSuggestedPresentationDelay(ipp2::Duration _suggestedPresentationDelay)
{
    suggestedPresentationDelay = _suggestedPresentationDelay;
}

void ManifestParameters::setAvailabilityStartTime(ipp2::Timepoint _time)
{
    availabilityStartTime = _time;
}

void ManifestParameters::setAvailabilityEndTime(ipp2::Timepoint _time)
{
    availabilityEndTime = _time;
}

void ManifestParameters::setPublishTime(ipp2::Timepoint _time)
{
    publishTime = _time;
}

void ManifestParameters::setType(MpdManifestType _type)
{
    manifestType = _type;
}

void ManifestParameters::setProfiles(std::string const& _profiles)
{
    profiles = _profiles;
}

std::string const& ManifestParameters::getId() const
{
    return id;
}

ipp2::Duration ManifestParameters::getMinimumUpdatePeriod() const
{
    return minimumUpdatePeriod;
}

ipp2::Duration ManifestParameters::getTimeShiftBufferDepth() const
{
    return timeShiftBufferDepth;
}

ipp2::Duration ManifestParameters::getSuggestedPresentationDelay() const
{
    return suggestedPresentationDelay;
}

ipp2::Duration ManifestParameters::getMaxSubsegmentDuration() const
{
    return maxSubsegmentDuration;
}

ipp2::Duration ManifestParameters::getMaxSegmentDuration() const
{
    return maxSegmentDuration;
}

ipp2::Duration ManifestParameters::getMediaPresentationDuration() const
{
    return mediaPresentationDuration;
}

ipp2::Duration ManifestParameters::getMinBufferTime() const
{
    return minBufferTime;
}

ipp2::Timepoint ManifestParameters::getAvailabilityStartTime() const
{
    return availabilityStartTime;
}

ipp2::Timepoint ManifestParameters::getAvailabilityEndTime() const
{
    return availabilityEndTime;
}

ipp2::Timepoint ManifestParameters::getPublishTime() const
{
    return publishTime;
}

MpdManifestType ManifestParameters::getType() const
{
    return manifestType;
}

std::string const& ManifestParameters::getProfiles() const
{
    return profiles;
}



Manifest::Manifest(ManifestParameters _params)
    : params{std::move(_params)}
{
}

ManifestParameters const& Manifest::getParams() const
{
    return params;
}

void Manifest::addPeriod(Period period)
{
    periods.emplace_back(std::move(period));
}

Periods const& Manifest::getPeriods() const
{
    return periods;
}

} // namespace mpd
} // namespace mcast
