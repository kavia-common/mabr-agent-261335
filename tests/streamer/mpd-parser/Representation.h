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

class RepresentationBase
{
  public:
    virtual ~RepresentationBase() = default;

    void setProfiles(std::string const& profiles);
    void setWidth(unsigned width);
    void setHeight(unsigned width);
     void setAudioSamplingRate(unsigned samplingRate);
    void setMimeType(std::string const& mimeType);
    void setSegmentProfiles(std::string const& segmentProfiles);
    void setCodecs(std::string const& codecs);
    void setMinimumSAPPeriod(double sapPeriod);
    void setStartWithSAP(unsigned startWithSap);
    void setMaxPlayoutRate(double playoutRate);
    void setCodingDependency(bool codingDependency);

    std::string const& getProfiles() const;
    unsigned getWidth() const;
    unsigned getHeight() const;
     unsigned getAudioSamplingRate() const;
    std::string const& getMimeType() const;
    std::string const& getSegmentProfiles() const;
    std::string const& getCodecs() const;
    double getMinimumSAPPeriod() const;
    unsigned getStartWithSAP() const;
    double getMaxPlayoutRate() const;
    bool getCodingDependency() const;

  private:
    std::string profiles;
    unsigned width{};
    unsigned height{};
    unsigned audioSamplingRate{};
    std::string mimeType;
    std::string segmentProfiles;
    std::string codecs{"empty"};
    double minimumSAPPeriod{};
    unsigned startWithSAP{};
    double maxPlayoutRate{};
    bool codingDependency{};
};

class RepresentationParameters final : public RepresentationBase
{
  public:
    void setId(std::string const& id);
    void setBandwidth(unsigned bandwidth);
    void setQualityRanking(unsigned qualityRank);

    std::string const& getId() const;
    unsigned getBandwidth() const;
    unsigned getQualityRanking() const;

  private:
    std::string id{"empty"};
    unsigned qualityRank{};
    unsigned bandwidth{};
};


class Representation final
{
  public:
    Representation(RepresentationParameters _params);
    RepresentationParameters const& getParams() const;

  private:
    RepresentationParameters params;
};

using Representations = std::vector<Representation>;

} // namespace mpd
} // namespace mcast
