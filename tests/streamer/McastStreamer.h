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

#include "FileDownloader.h"
#include "FileStreamer.h"
#include "ManifestDownloader.h"
#include "ipp2/Properties.h"
#include "ipp2/Timer.h"
#include "ipp2/clients/IpAddress.h"
#include <unordered_map>

namespace mcast {
namespace streamer {

class McastStreamer final : private FileDownloaderListener
{
  public:
    McastStreamer(ipp2::Properties const& _cfg, PacketManglerConfig const& manglerConfig);
    ~McastStreamer();

  private:
    void onFile(File file) override;
    void onHeader(File file);

    void sendCtrlChannelConfig();

  private:
    ipp2::Properties const& cfg;

    std::map<ipp2::StreamType, ipp2::IpAddress> streamersCfg;
    std::unordered_map<std::string, FileStreamer> streamers;

    FileStreamer ctrlChannelStreamer;
    ipp2::Timer ctrlChannelTimer;
    File ctrlChannelConfig;

    PacketManglerConfig manglerConfig;
    FileDownloader fileDownloader;
    ManifestDownloader manifestDownloader;
};

} // namespace streamer
} // namespace mcast
