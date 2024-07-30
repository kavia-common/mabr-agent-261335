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

#include "McastStreamer.h"
#include "ipp2/FileSystem.h"
#include "ipp2/Logger.h"
#include "ipp2/PlaybackProperties.h"

namespace mcast {
namespace streamer {

namespace {
DEFINE_DEFAULT_CAT("MABR.STRMR.MCSTRM");

// Manifest is the only file we need to copy and share between streamers, so in order to prevent accidental copy
// operation, File was declared move-only and can only be cloned by explicit use of the below function.
File clone(File const& file)
{
    return File{file.name, file.data, file.type, file.version, file.representationId, file.mimeType};
}

} // namespace

McastStreamer::McastStreamer(ipp2::Properties const& _cfg, PacketManglerConfig const& _manglerConfig)
    : cfg{_cfg}
    , ctrlChannelStreamer{cfg, ipp2::StreamType::unknown, ipp2::IpAddress{cfg.get<std::string>(config::key::ctrlChannelIp), cfg.get<std::uint16_t>(config::key::ctrlChannelPort)}, PacketMangler{PacketManglerConfig{}}}
    , ctrlChannelTimer{[this](int){ sendCtrlChannelConfig(); }}
    , manglerConfig{_manglerConfig}
    , fileDownloader{cfg, *this}
    , manifestDownloader{cfg, fileDownloader}
{
    streamersCfg[ipp2::StreamType::video] = ipp2::IpAddress{cfg.get<std::string>(config::key::videoIpBase, ""), cfg.get<std::uint16_t>(config::key::videoIpPort, 0)};
    streamersCfg[ipp2::StreamType::audio] = ipp2::IpAddress{cfg.get<std::string>(config::key::audioIpBase, ""), cfg.get<std::uint16_t>(config::key::audioIpPort, 0)};

    ctrlChannelConfig.name = cfg.get<std::string>(config::key::liveCatalogFile);
    ctrlChannelConfig.data = ipp2::fs::read(config::cfgFilePath, ctrlChannelConfig.name);
    ctrlChannelConfig.type = FileType::config;
    ctrlChannelConfig.version = cfg.get<std::uint32_t>(config::key::liveCatalogVersion);
    ctrlChannelTimer.setInterval(std::chrono::milliseconds(cfg.get<std::size_t>(config::key::liveCatalogSendIntervalMs)));

    log_debug("Started with manifest " << cfg.get<std::string>(ipp2::PlaybackProperty::manifest_url));
}

McastStreamer::~McastStreamer()
{
    // make sure that no callback is called when streamer destruction is in progress
    ctrlChannelTimer.stop();
}

void McastStreamer::onFile(File file)
{
    switch (file.type) {
        case FileType::manifest:
            for (auto& streamer : streamers) {
                if (streamer.second.type() == ipp2::StreamType::video) {
                    streamer.second.push(clone(file));
                }
            }
            break;
        case FileType::header:
            onHeader(std::move(file));
            break;
        case FileType::segment:
            if (streamers.count(file.representationId)) {
                streamers.at(file.representationId).push(std::move(file));
            } else {
                log_warning("Received segment for unknown representation " << file.representationId);
            }
            break;
        default:
            log_warning("Unexpected file type " << static_cast<int>(file.type));
            break;
    }
}

void McastStreamer::onHeader(File file)
{
    auto const stream = ipp2::from_string<ipp2::StreamType>(file.mimeType);
    if (stream == ipp2::StreamType::audio || stream == ipp2::StreamType::video) {
        auto streamerIt = streamers.find(file.representationId);
        if (streamerIt == streamers.end()) {
            auto& streamIp = streamersCfg.at(stream);
            log_debug("Starting [" << file.representationId << "] multicast stream on group " << streamIp);
            streamerIt = streamers.emplace(std::piecewise_construct,
                std::make_tuple(file.representationId),
                std::make_tuple(cfg, stream, streamIp, PacketMangler{manglerConfig})).first;
            streamIp.incrementIp();
        }
        if (streamerIt != streamers.end()) {
            streamerIt->second.push(std::move(file));
        }
    }
}

void McastStreamer::sendCtrlChannelConfig()
{
    ctrlChannelStreamer.push(clone(ctrlChannelConfig));
}

} // namespace streamer
} // namespace mcast
