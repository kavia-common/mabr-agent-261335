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

#include "RtpParser.h"
#include "ipp2/Logger.h"
#include "ipp2/Utils.h"
#include <cassert>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.RTPPRS");
} // namespace

namespace rtp {
std::size_t const flagsSize = 2;
std::size_t const sequenceSize = 2;
std::size_t const timestampSize = 4;
std::size_t const ssrcSize = 4;

std::uint8_t const ccMask = 0x0F;

std::size_t const packetSize = flagsSize + sequenceSize + timestampSize + ssrcSize;
}

ParseResult RtpParser::parse(char const* data, std::size_t dataSize)
{
    ParseResult res;

    if (dataSize >= rtp::packetSize) {
        auto const cc = ipp2::readBytes<std::uint8_t>(data + res.parsedSize) & rtp::ccMask;
        res.parsedSize += rtp::flagsSize;

        auto const oldSequence = sequence;
        sequence = ipp2::readBytes<std::uint16_t>(data + res.parsedSize);

        res.parsedSize += rtp::sequenceSize;
        res.parsedSize += rtp::timestampSize;   // skip timestamp
        res.parsedSize += rtp::ssrcSize;        // skip SSRC
        assert(cc == 0);                // CSRC is not expected

        if (sequence != oldSequence + 1) {
            // RTP sequence number might be useful for tracking packet loss/delay;
            //  logging every received packet would be overkill, so log only sequence inconsistencies
            log_trace("RTP sequence disco: " << oldSequence << " => " << sequence);
        }
    } else {
        // this happens e.g. when stopping the socket waiting for data - empty/incomplete data buffer might be returned then
        res.status = ParseStatus::error;
    }

    return res;
}

} // namespace mcast
