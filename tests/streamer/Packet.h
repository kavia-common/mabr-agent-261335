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
#include "Config.h"

namespace mcast {
namespace streamer {

class Packet final
{
  public:
    Packet() = default;
    Packet(Packet&&) = default;
    Packet& operator=(Packet&&) = default;

    size_t append(unsigned int data, size_t size);
    size_t append(char const* buff, size_t size);
    void reset();
    char const* data() const;
    size_t size() const;

  private:
    constexpr static size_t MAX_PACKET_SIZE = config::rtpHeaderSize + config::msyncChunkHeaderSize + config::chunkSize;
    using Buffer = std::array<char, MAX_PACKET_SIZE>;

    Buffer buffer;
    size_t offset{};
};

} // namespace streamer
} // namespace mcast
