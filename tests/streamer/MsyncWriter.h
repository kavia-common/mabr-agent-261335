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

#include <array>
#include "File.h"
#include "Packet.h"

namespace mcast {
namespace streamer {

class MsyncWriter final
{
  public:
    MsyncWriter(unsigned int _msyncVersion);
    void setFile(File const& file);
    void writeInfoHeader(Packet& packet);
    void writeChunkHeader(size_t position, Packet& packet);

  private:
    void writeInfoSubHeaderV2(Packet& packet);
    void writeInfoSubHeaderV3(Packet& packet);

  private:
    constexpr static auto PATH_SIZE{300u};

    unsigned int const msyncVersion;
    std::uint16_t sequence;
    std::array<char, PATH_SIZE> path;
    unsigned int pathSize{};
    unsigned int fileSize{};
    unsigned int numberOfChunks{};
    unsigned int crc{};
    unsigned int fileType{};
    std::uint32_t mediaSequence{};
    bool initialInfoSent{false};
};

} // namespace streamer
} // namespace mcast
