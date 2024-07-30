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

#include <string>
#include <vector>

namespace mcast {
namespace mpd {

class Segment final
{
  public:
    Segment(std::uint64_t _time, std::uint64_t _duration, unsigned _repeat);

    std::uint64_t getTime() const;
    std::uint64_t getDuration() const;
    unsigned getCount() const;

  private:
    std::uint64_t time;     // timestamp from manifest
    std::uint64_t duration;
    unsigned count;
};

using SegmentTimeline = std::vector<Segment>;

class SegmentBase
{
  public:
    virtual ~SegmentBase() = default;

    void setTimescale(unsigned timescale);
    void setPresentationTimeOffset(std::uint64_t presentationTimeOffset);
    void setIndexRange(std::string const& indexRange);
    void setIndexRangeExact(bool indexRangeExact);
    void setAvailabilityTimeOffset(double availabilityTimeOffset);
    void setAvailabilityTimeComplete(bool availabilityTimeComplete);

    unsigned getTimescale() const;
    std::uint64_t getPresentationTimeOffset() const;
    std::string const& getIndexRange() const;
    bool getIndexRangeExact() const;
    double getAvailabilityTimeOffset() const;
    bool getAvailabilityTimeComplete() const;

  private:
    unsigned timescale{1};
    std::uint64_t presentationTimeOffset{};
    std::string indexRange{};
    bool indexRangeExact{};
    double availabilityTimeOffset{};
    bool availabilityTimeComplete{};
};


class MultipleSegmentBase : public SegmentBase
{
  public:
    void setDuration(unsigned duration);
    void setStartNumber(unsigned startNumber);
    unsigned getDuration() const;
    unsigned getStartNumber() const;

  private:
    unsigned startNumber{};
    unsigned duration{};
};


class SegmentTemplateParameters final : public MultipleSegmentBase
{
  public:
    void setInitialization(std::string const& initializationPattern);
    void setMedia(std::string const& mediaPattern);
    void setIndex(std::string const& index);
    void setBitstreamSwitching(std::string const& bitstreamSwitching);

    std::string const& getInitialization() const;
    std::string const& getMedia() const;
    std::string const& getIndex() const;
    std::string const& getBitstreamSwitching() const;

  private:
    std::string initializationPattern;
    std::string mediaPattern;
    std::string index;
    std::string bitstreamSwitching;
};

} // namespace mpd
} // namespace mcast
