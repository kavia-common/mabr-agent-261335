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

#include "SegmentTimeline.h"

namespace mcast {
namespace mpd {

void SegmentBase::setTimescale(unsigned _timescale)
{
    timescale = _timescale;
}
void SegmentBase::setPresentationTimeOffset(std::uint64_t _presentationTimeOffset)
{
    presentationTimeOffset = _presentationTimeOffset;
}
void SegmentBase::setIndexRange(std::string const& _indexRange)
{
    indexRange = _indexRange;
}
void SegmentBase::setIndexRangeExact(bool _indexRangeExact)
{
    indexRangeExact = _indexRangeExact;
}
void SegmentBase::setAvailabilityTimeOffset(double _availabilityTimeOffset)
{
    availabilityTimeOffset = _availabilityTimeOffset;
}
void SegmentBase::setAvailabilityTimeComplete(bool _availabilityTimeComplete)
{
    availabilityTimeComplete = _availabilityTimeComplete;
}

unsigned SegmentBase::getTimescale() const
{
    return timescale;
}
std::uint64_t SegmentBase::getPresentationTimeOffset() const
{
    return presentationTimeOffset;
}
std::string const& SegmentBase::getIndexRange() const
{
    return indexRange;
}
bool SegmentBase::getIndexRangeExact() const
{
    return indexRangeExact;
}
double SegmentBase::getAvailabilityTimeOffset() const
{
    return availabilityTimeOffset;
}
bool SegmentBase::getAvailabilityTimeComplete() const
{
    return availabilityTimeComplete;
}
///////////////////////////////////////////////////////////////////////////////////////////////////////

void MultipleSegmentBase::setDuration(unsigned _duration)
{
    duration = _duration;
}

void MultipleSegmentBase::setStartNumber(unsigned _startNumber)
{
    startNumber = _startNumber;
}

unsigned MultipleSegmentBase::getDuration() const
{
    return duration;
}

unsigned MultipleSegmentBase::getStartNumber() const
{
    return startNumber;
}

///////////////////////////////////////////////////////////////////////////////////////////////////////

Segment::Segment(std::uint64_t _time, std::uint64_t _duration, unsigned _repeat)
    : time{_time}
    , duration{_duration}
    , count{_repeat + 1}
{
}

std::uint64_t Segment::getTime() const
{
    return time;
}

std::uint64_t Segment::getDuration() const
{
    return duration;
}

unsigned Segment::getCount() const
{
    return count;
}

void SegmentTemplateParameters::setInitialization(std::string const& _initializationPattern)
{
    initializationPattern = _initializationPattern;
}
void SegmentTemplateParameters::setMedia(std::string const& _mediaPattern)
{
    mediaPattern = _mediaPattern;
}
void SegmentTemplateParameters::setIndex(std::string const& _index)
{
    index = _index;
}
void SegmentTemplateParameters::setBitstreamSwitching(std::string const& _bitstreamSwitching)
{
    bitstreamSwitching = _bitstreamSwitching;
}

std::string const& SegmentTemplateParameters::getInitialization() const
{
    return initializationPattern;
}
std::string const& SegmentTemplateParameters::getMedia() const
{
    return mediaPattern;
}
std::string const& SegmentTemplateParameters::getIndex() const
{
    return index;
}
std::string const& SegmentTemplateParameters::getBitstreamSwitching() const
{
    return bitstreamSwitching;
}

} // namespace mpd
} // namespace mcast
