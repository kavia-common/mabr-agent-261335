/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2018 Liberty Global B.V.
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

#include <chrono>
#include <string>

namespace mcast {
namespace streamer {
namespace config {

constexpr size_t rtpHeaderSize{12};
constexpr size_t msyncChunkHeaderSize{8};

// Max size of "data" field of File Chunk sub-header.
constexpr size_t chunkSize{1400};

// Defines how many data packets should be emitted before File Info Redundancy packet will be retransmitted.
//
// In Msync, file transmission begins with File Info packet (type=1), after which streamer sends *N* File Chunk packets,
// each containing subsequent part of the file. Then streamer sends a copy of File Info packet with type=2 (redundancy
// packet), next *N* chunks, File Info Redundancy packet and so on until the end of file.
constexpr size_t fileInfoRedundancyPacketFrequency{200};

constexpr size_t reorderRange{5};

constexpr std::chrono::milliseconds emptyPacketsDuration{500};
constexpr std::chrono::milliseconds emptyPacketDelay{10};

constexpr char const* audioMimeType{"audio/mp4"};
constexpr char const* videoMimeType{"video/mp4"};
constexpr char const* manifestName{"GlobalManifest.mpd"};

std::string const cfgFilePath = "./";
std::string const cfgFileName = "streamer.cfg";

// config file keys
namespace key {
    std::string const manUrl = "MAN_URL";
    std::string const videoIpBase = "VIDEO_IP_BASE";
    std::string const audioIpBase = "AUDIO_IP_BASE";
    std::string const videoIpPort = "VIDEO_IP_PORT";
    std::string const audioIpPort = "AUDIO_IP_PORT";
    std::string const videoMaxStreams = "VIDEO_MAX_STREAMS";
    std::string const audioMaxStreams = "AUDIO_MAX_STREAMS";
    std::string const selVideoLayers = "SELECTED_VIDEO_LAYERS";
    std::string const selAudioLayers = "SELECTED_AUDIO_LAYERS";
    std::string const ctrlChannelIp = "CTRL_CHANNEL_IP";
    std::string const ctrlChannelPort = "CTRL_CHANNEL_PORT";
    std::string const ctrlChannelConfig = "CTRL_CHANNEL_CONFIG";
    std::string const ctrlChannelConfigVersion = "CTRL_CHANNEL_CONFIG_VERSION";
    std::string const ctrlChannelIntervalMs = "CTRL_CHANNEL_INTERVAL_MS";
} // namespace key

} // namespace config
} // namespace streamer
} // namespace mcast
