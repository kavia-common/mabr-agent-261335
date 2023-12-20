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

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include "agent/Types.h"
#include "mpd-parser/Manifest.h"
#include "ipp2/Properties.h"
#include "ipp2/clients/CurlClient.h"

namespace mcast {
namespace streamer {

class ManifestDownloaderListener
{
  public:
    virtual void onManifest(std::unique_ptr<mpd::Manifest> manifest, DataBuffer data) = 0;
};

class ManifestDownloader final : private ipp2::CurlListener
{
  public:
    ManifestDownloader(ipp2::Properties const& props, ManifestDownloaderListener& listener);
    ~ManifestDownloader();

  private:
    void run();
    bool onData(char const* data, size_t size) override;
    void clearData() override;
    bool continueDownload() override;

  private:
    ManifestDownloaderListener& listener;
    std::string const url;
    std::unique_ptr<ipp2::CurlClient> curl;
    DataBuffer buffer;
    std::atomic_bool active{true};
    std::thread thread;
};

} // namespace streamer
} // namespace mcast
