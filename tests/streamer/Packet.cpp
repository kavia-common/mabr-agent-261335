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

#include "Packet.h"
#include "ipp2/Utils.h"
#include <algorithm>

namespace mcast {
namespace streamer {

size_t Packet::append(unsigned int data, size_t size)
{
    if (offset + size > buffer.size()) {
        throw std::runtime_error("No space left in packet's buffer");
    }
    for (size_t i = 0; i < size; ++i) {
        buffer[offset] = (data >> (8 * (size - i - 1)));
        ++offset;
    }
    return size;
}

size_t Packet::append(char const* buff, size_t size)
{
    auto const spaceLeft = buffer.size() - offset;
    auto const copySize = std::min({spaceLeft, size, config::chunkSize});
    ipp2::copy(buffer.data() + offset, buff, copySize);
    offset += copySize;
    return copySize;
}

void Packet::reset()
{
    offset = 0;
}

char const* Packet::data() const
{
    return buffer.data();
}

size_t Packet::size() const
{
    return offset;
}

} // namespace streamer
} // namespace mcast
