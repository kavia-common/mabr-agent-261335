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

#include "RtpWriter.h"
#include <random>

namespace mcast {
namespace streamer {

namespace {

constexpr unsigned int RTP_VERSION{2};
constexpr unsigned int RTP_VERSION_BIT_OFFSET{6};
constexpr unsigned int MPEG_STREAM_PAYLOAD_TYPE{33};
constexpr size_t VERSION_SIZE{1};
constexpr size_t PAYLOAD_TYPE_SIZE{1};
constexpr size_t SEQUENCE_SIZE{2};
constexpr size_t TIMESTAMP_SIZE{4};
constexpr size_t SSRC_SIZE{4};

std::uint32_t random()
{
    static std::mt19937 generator{std::random_device{}()};
    return std::uniform_int_distribution<std::uint32_t>{}(generator);
}

} // namespace

RtpWriter::RtpWriter()
    : ssrc{random()}
{
}

void RtpWriter::write(Packet& packet)
{
    packet.append(RTP_VERSION << RTP_VERSION_BIT_OFFSET, VERSION_SIZE);
    packet.append(MPEG_STREAM_PAYLOAD_TYPE, PAYLOAD_TYPE_SIZE);
    packet.append(sequence, SEQUENCE_SIZE);
    packet.append(timestamp, TIMESTAMP_SIZE);
    packet.append(ssrc, SSRC_SIZE);

    sequence += 1;
    timestamp += 10;
}

} // namespace streamer
} // namespace mcast
