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

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <queue>
#include "agent/Types.h"
#include "File.h"
#include "ManifestDownloader.h"
#include "ipp2/Properties.h"
#include "ipp2/clients/CurlClient.h"
#include "ipp2/api/mcast/Types.h"

namespace mcast {
namespace streamer {

class FileDownloaderListener
{
  public:
    virtual void onFile(File file) = 0;
};

namespace detail {
struct DownloaderTask final
{
    File file;
    std::string url;
};
} // namespace detail

class FileDownloader final : public ManifestDownloaderListener, private ipp2::CurlListener
{
  public:
    FileDownloader(ipp2::Properties const& cfg, FileDownloaderListener& listener);
    ~FileDownloader();

    void onManifest(std::unique_ptr<mpd::Manifest> manifest, DataBuffer data) override;

  private:
    void onAdaptationSet(mpd::AdaptationSet const& as, std::string const& periodBaseUrl,
        std::size_t& layersToStreamCnt, std::vector<Track> const& layers);
    void queueFile(FileType type, std::string const& mimeType, mpd::RepresentationParameters const& repParams,
                   std::string const& mediaTemplate, uint64_t time, std::string const& downloadBaseUrl, std::string const& periodBaseUrl);
    void pushQueue(detail::DownloaderTask DownloaderTask);

    void run();
    bool onData(char const* data, size_t size) override;
    void clearData() override;
    bool continueDownload() override;

  private:
    std::size_t noOfVideoLayersToStream;
    std::size_t noOfAudioLayersToStream;
    std::vector<Track> selectedVideoLayers;
    std::vector<Track> selectedAudioLayers;

    std::unordered_map<std::string, std::uint64_t> lastSegmentTimeMap;
    std::queue<detail::DownloaderTask> queue;
    DataBuffer buffer;
    FileDownloaderListener& listener;
    std::unique_ptr<ipp2::CurlClient> curl;
    std::atomic_bool active{true};
    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
};

} // namespace streamer
} // namespace mcast
