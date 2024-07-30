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

#include "PacketMangler.h"

namespace mcast {
namespace streamer {

PacketMangler::PacketMangler(PacketManglerConfig const& conf)
    : dropFront(conf.dropFront),
      dropBack(conf.dropBack),
      randomDropRate(conf.randomDropRate),
      reorderRate(conf.reorderRate)
{
}

void PacketMangler::setFile(File const& file)
{
    fileType = file.type;
    packetNumber = 0u;

    if (dropBack) {
        auto const dataPackets = file.data.size() / config::chunkSize + (file.data.size() % config::chunkSize != 0);
        auto const infoPackets = 1u + dataPackets / config::fileInfoRedundancyPacketFrequency;
        auto const allPackets = dataPackets + infoPackets;
        dropFromPacket = ((allPackets > dropBack) ? (allPackets - dropBack) : 0u);
    }

    reordering = -1;
    delayedPacket.reset();
}

void PacketMangler::mangle(Packet& packet)
{
    if (fileType == FileType::segment) {
        if (shouldDropFront() || shouldDropBack() || shouldDropRandom()) {
            packet.reset();
        } else if (reorderRate) {
            reorder(packet);
        }
        ++packetNumber;
    }
}

Packet PacketMangler::getDelayedPacket()
{
    return std::move(delayedPacket);
}

bool PacketMangler::shouldDropFront() const
{
    return packetNumber < dropFront;
}

bool PacketMangler::shouldDropBack() const
{
    return dropBack && packetNumber >= dropFromPacket;
}

bool PacketMangler::shouldDropRandom()
{
    return randomDropRate && rateDistribution(generator) <= randomDropRate;
}

void PacketMangler::reorder(Packet& packet)
{
    if (reordering >= 0) {
        if (reordering == 0) {
            std::swap(packet, delayedPacket);
        }
        --reordering;
    } else if (rateDistribution(generator) <= reorderRate) {
        reordering = reorderRangeDistribution(generator);
        std::swap(packet, delayedPacket);
    } else if (delayedPacket.size()) {
        std::swap(packet, delayedPacket);
    }
}

} // namespace streamer
} // namespace mcast
