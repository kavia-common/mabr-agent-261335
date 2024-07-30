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

#include <random>
#include "Config.h"
#include "File.h"
#include "Packet.h"

namespace mcast {
namespace streamer {

struct PacketManglerConfig final
{
    size_t dropFront{};
    size_t dropBack{};
    size_t randomDropRate{};
    size_t reorderRate{};
};

class PacketMangler final
{
  public:
    PacketMangler(PacketManglerConfig const& conf);
    PacketMangler(PacketMangler&&) = default;

    void setFile(File const& file);
    void mangle(Packet& packet);

    // If reordering occurs, a packet is pulled from its original position and pushed in a place of some other packet,
    // because of that, the whole packets sequence is effectively delayed by one. This method can be used
    // to get the delayed packet in order to properly finish sending a file.
    Packet getDelayedPacket();

  private:
    bool shouldDropFront() const;
    bool shouldDropBack() const;
    bool shouldDropRandom();
    void reorder(Packet& packet);

  private:
    size_t const dropFront;
    size_t const dropBack;
    size_t const randomDropRate;
    size_t const reorderRate;

    std::mt19937 generator{std::random_device{}()};
    std::uniform_int_distribution<unsigned> rateDistribution{1, 100};
    std::uniform_int_distribution<unsigned> reorderRangeDistribution{1, config::reorderRange};

    FileType fileType{FileType::unknown};
    size_t packetNumber{0};
    size_t dropFromPacket{0};
    int reordering{-1};
    Packet delayedPacket;
};

} // namespace streamer
} // namespace mcast
