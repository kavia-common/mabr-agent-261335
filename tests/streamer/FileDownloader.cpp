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

#include "Config.h"
#include "FileDownloader.h"
#include "ipp2/Logger.h"
#include <algorithm>
#include <cassert>

namespace mcast {
namespace streamer {

namespace {
DEFINE_DEFAULT_CAT("MABR.FLDOWN");

constexpr char const* REPRESENTATIONID_PATTERN{"$RepresentationID$"};
constexpr char const* BANDWIDTH_PATTERN{"$Bandwidth$"};
constexpr char const* TIME_PATTERN{"$Time$"};
std::string const EMPTY_URL{};

void replace(std::string& str, std::string const& pattern, std::string const& to)
{
    size_t pos = 0;
    while ((pos = str.find(pattern, pos)) != std::string::npos) {
        str.replace(pos, pattern.size(), to);
        pos += pattern.size();
    }
}

std::string getMediaPath(std::string const& mediaTemplate, std::string const& repId, unsigned bandwidth,
                         std::uint64_t time)
{
    auto result = mediaTemplate;
    replace(result, REPRESENTATIONID_PATTERN, repId);
    replace(result, BANDWIDTH_PATTERN, std::to_string(bandwidth));
    replace(result, TIME_PATTERN, std::to_string(time));
    return result;
}

bool isTrickAdaptationSet(mpd::AdaptationSet const& as)
{
    return as.getEssentialPropertyValue() != -1;
}

bool shouldStreamRepresentation(mpd::AdaptationSet const& as, mpd::Representation const& rep, std::size_t layersToStreamCnt, std::vector<Track> const& selLayers)
{
    auto shouldStream = (layersToStreamCnt > 0);
    if (shouldStream && !selLayers.empty()) {
        auto layerIt = std::find_if(selLayers.begin(), selLayers.end(), [&as, &rep](auto const& l){
            return l.aSetGroup == as.getParams().getGroup() && rep.getParams().getId() == l.repId;
        });
        shouldStream = layerIt != selLayers.end();
    }
    return shouldStream;
}

std::vector<mpd::AdaptationSet const*> getAdaptationSetsForStreaming(mpd::AdaptationSets const& sets, std::string const& mimeType)
{
    std::vector<mpd::AdaptationSet const*> aSets;
    for (auto const& as : sets) {
        if (!isTrickAdaptationSet(as) && as.getParams().getMimeType() == mimeType) {
            aSets.push_back(&as);
        }
    }
    return aSets;
}

File makeManifest(DataBuffer&& data)
{
    return File{config::manifestName, std::move(data), FileType::manifest, 0, "", ""};
}

void parseLayers(ipp2::StreamType stream, std::string const& selLayersStr, std::vector<Track>& layers)
{
    // example: 0+video2;0+video3

    ipp2::Tokens layersStr;
    ipp2::tokenize(selLayersStr, ipp2::defaultSeparator, layersStr, true);

    for (auto const& layerStr : layersStr) {
        Track layer;
        layer.stream = stream;
        std::string aSetGroupStr;
        ipp2::getPart(layerStr, 0, "+", aSetGroupStr, layer.repId);
        layer.aSetGroup = ipp2::from_string<std::uint32_t>(aSetGroupStr);
        layers.emplace_back(std::move(layer));
    }
};

} // namespace

FileDownloader::FileDownloader(ipp2::Properties const& cfg, FileDownloaderListener& listener_)
    : noOfVideoLayersToStream{cfg.get<std::size_t>(config::key::videoMaxStreams, 0)}
    , noOfAudioLayersToStream{cfg.get<std::size_t>(config::key::audioMaxStreams, 0)}
    , listener{listener_}
    , curl{ipp2::makeCurlClient(ipp2::CurlClientType::simple, DEFAULT_CAT, cfg, *this)}
    , thread{&FileDownloader::run, this}
{
    parseLayers(ipp2::StreamType::video, cfg.get<std::string>(config::key::selVideoLayers), selectedVideoLayers);
    parseLayers(ipp2::StreamType::audio, cfg.get<std::string>(config::key::selAudioLayers), selectedAudioLayers);
}

FileDownloader::~FileDownloader()
{
    active.store(false);
    cv.notify_one();
    if (thread.joinable()) {
        thread.join();
    }
}

void FileDownloader::onManifest(std::unique_ptr<mpd::Manifest> manifest, DataBuffer data)
{
    // Pass already downloaded manifest to the inner thread in order to make all listener calls on the same thread.
    pushQueue({makeManifest(std::move(data)), EMPTY_URL});

    if (!manifest->getPeriods().empty()) {
        auto const& period = manifest->getPeriods().front();
        auto const& sets = period.getAdaptationSets();
        auto const audioASets = getAdaptationSetsForStreaming(sets, config::audioMimeType);
        auto audioLayersToStream = noOfAudioLayersToStream;
        for (auto const audioAs : audioASets) {
            onAdaptationSet(*audioAs, period.getBaseUrl(), audioLayersToStream, selectedAudioLayers);
        }
        auto const videoASets = getAdaptationSetsForStreaming(sets, config::videoMimeType);
        auto videoLayersToStream = noOfVideoLayersToStream;
        for (auto const videoAs : videoASets) {
            onAdaptationSet(*videoAs, period.getBaseUrl(), videoLayersToStream, selectedVideoLayers);
        }
    }
}

void FileDownloader::onAdaptationSet(mpd::AdaptationSet const& as, std::string const& periodBaseUrl,
    std::size_t& layersToStreamCnt, std::vector<Track> const& selLayers)
{
    auto const& reps = as.getRepresentations();
    for (auto const& rep : reps) {
        if (shouldStreamRepresentation(as, rep, layersToStreamCnt, selLayers)) {
            auto const& downloadBaseUrl = as.getUrl().getUrl();
            auto const& repParams = rep.getParams();
            auto const& repId = repParams.getId();

            if (lastSegmentTimeMap.count(repId)) {
                for (auto const& segment : as.getSegmentTimeline()) {
                    for (size_t i = 0; i < segment.getCount(); ++i) {
                        auto const segmentTime = segment.getTime() + (i * segment.getDuration());
                        if (segmentTime > lastSegmentTimeMap[repId]) {
                            queueFile(FileType::segment, as.getParams().getMimeType(), repParams,
                                as.getSegTemplateParams().getMedia(), segmentTime, downloadBaseUrl, periodBaseUrl);
                            lastSegmentTimeMap[repId] = segmentTime;
                        }
                    }
                }
            } else {
                assert(!as.getSegmentTimeline().empty());
                auto const& segment = as.getSegmentTimeline().back();
                auto const lastSegmentTime = segment.getTime() + ((segment.getCount() - 1) * segment.getDuration());
                queueFile(FileType::header, as.getParams().getMimeType(), repParams,
                    as.getSegTemplateParams().getInitialization(), 0u, downloadBaseUrl, periodBaseUrl);
                queueFile(FileType::segment, as.getParams().getMimeType(), repParams,
                    as.getSegTemplateParams().getMedia(), lastSegmentTime, downloadBaseUrl, periodBaseUrl);
                lastSegmentTimeMap[repId] = lastSegmentTime;
            }

            --layersToStreamCnt;
        }
    }
}

void FileDownloader::queueFile(FileType type, std::string const& mimeType, mpd::RepresentationParameters const& repParams,
                               std::string const& mediaTemplate, uint64_t time,
                               std::string const& downloadBaseUrl, std::string const& periodBaseUrl)
{
    auto const path = getMediaPath(mediaTemplate, repParams.getId(), repParams.getBandwidth(), time);
    auto const downloadUrl = downloadBaseUrl + path;
    auto const mcastFilePath = periodBaseUrl + path;
    log_debug("Queueing file to download: " << mcastFilePath << " -> " << downloadUrl);
    File file{mcastFilePath, {}, type, 0, repParams.getId(), mimeType};
    pushQueue({std::move(file), downloadUrl});
}

void FileDownloader::pushQueue(detail::DownloaderTask task)
{
    {
        std::lock_guard<std::mutex> lk(mutex);
        queue.push(std::move(task));
    }
    cv.notify_one();
}

void FileDownloader::run()
{
    while (continueDownload()) {
        detail::DownloaderTask request;
        {
            std::unique_lock<std::mutex> lk(mutex);
            cv.wait(lk, [this] { return !continueDownload() || !queue.empty(); });
            if (!queue.empty()) {
                request = std::move(queue.front());
                queue.pop();
            }
        }
        if (request.file.type == FileType::manifest) {
            listener.onFile(std::move(request.file));
        } else if (!request.url.empty()) {
            log_debug("Starting download of: " << request.url);
            auto const res = curl->get(request.url);
            if (res.curlStatus == ipp2::CurlResult::ok) {
                request.file.data = std::move(buffer);
                log_debug("Downloaded " << request.file.name << "; size: " << request.file.data.size());
                listener.onFile(std::move(request.file));
            } else {
                log_error("Download of " << request.url << " failed with " << res.curlStatus);
            }
        }
    }
}

bool FileDownloader::onData(char const* data, size_t size)
{
    buffer.append(data, size);
    return true;
}

void FileDownloader::clearData()
{
    buffer.clear();
}

bool FileDownloader::continueDownload()
{
    return active.load();
}

} // namespace streamer
} // namespace mcast
