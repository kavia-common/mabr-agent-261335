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

#include "Representation.h"

namespace mcast {
namespace mpd {

void RepresentationBase::setProfiles(std::string const& _profiles)
{
    profiles = _profiles;
}
void RepresentationBase::setWidth(unsigned _width)
{
    width = _width;
}
void RepresentationBase::setHeight(unsigned _height)
{
    height = _height;
}
void RepresentationBase::setAudioSamplingRate(unsigned _samplingRate)
{
    audioSamplingRate = _samplingRate;
}
void RepresentationBase::setMimeType(std::string const& _mimeType)
{
    mimeType = _mimeType;
}

void RepresentationBase::setSegmentProfiles(std::string const& _segmentProfiles)
{
    segmentProfiles = _segmentProfiles;
}
void RepresentationBase::setCodecs(std::string const& _codecs)
{
    codecs = _codecs;
}
void RepresentationBase::setMinimumSAPPeriod(double _sapPeriod)
{
    minimumSAPPeriod = _sapPeriod;
}
void RepresentationBase::setStartWithSAP(unsigned _startWithSap)
{
    startWithSAP = _startWithSap;
}
void RepresentationBase::setMaxPlayoutRate(double _playoutRate)
{
    maxPlayoutRate = _playoutRate;
}
void RepresentationBase::setCodingDependency(bool _codingDependency)
{
    codingDependency = _codingDependency;
}

std::string const& RepresentationBase::getProfiles() const
{
    return profiles;
}
unsigned RepresentationBase::getWidth() const
{
    return width;
}
unsigned RepresentationBase::getHeight() const
{
    return height;
}
unsigned RepresentationBase::getAudioSamplingRate() const
{
    return audioSamplingRate;
}
std::string const& RepresentationBase::getMimeType() const
{
    return mimeType;
}
std::string const& RepresentationBase::getSegmentProfiles() const
{
    return segmentProfiles;
}
std::string const& RepresentationBase::getCodecs() const
{
    return codecs;
}
double RepresentationBase::getMinimumSAPPeriod() const
{
    return minimumSAPPeriod;
}
unsigned RepresentationBase::getStartWithSAP() const
{
    return startWithSAP;
}
double RepresentationBase::getMaxPlayoutRate() const
{
    return maxPlayoutRate;
}
bool RepresentationBase::getCodingDependency() const
{
    return codingDependency;
}

void RepresentationParameters::setId(std::string const& _id)
{
    id = _id;
}
void RepresentationParameters::setBandwidth(unsigned _bandwidth)
{
    bandwidth = _bandwidth;
}
void RepresentationParameters::setQualityRanking(unsigned _qualityRank)
{
    qualityRank = _qualityRank;
}

std::string const& RepresentationParameters::getId() const
{
    return id;
}
unsigned RepresentationParameters::getBandwidth() const
{
    return bandwidth;
}
unsigned RepresentationParameters::getQualityRanking() const
{
    return qualityRank;
}


Representation::Representation(RepresentationParameters _params)
    : params{std::move(_params)}
{
}

RepresentationParameters const& Representation::getParams() const
{
    return params;
}

} // namespace mpd
} // namespace mcast
