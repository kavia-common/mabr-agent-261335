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

#include "ManifestDownloader.h"
#include "mpd-parser/ManifestParser.h"
#include "mpd-parser/Types.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/PlaybackProperties.h"
#include "ipp2/clients/Url.h"
#include <chrono>
#include <tinyxml2.h>

namespace mcast {
namespace streamer {

namespace {
DEFINE_DEFAULT_CAT("MABR.STRMR.MNDOWN");

std::chrono::nanoseconds const DEFAULT_UPDATE_PERIOD = std::chrono::seconds{2};

std::unique_ptr<mpd::Manifest> parseManifest(std::string const& url, std::string const& manifest)
{
    tinyxml2::XMLDocument doc{true, tinyxml2::COLLAPSE_WHITESPACE};
    doc.Parse(manifest.c_str(), manifest.size());
    auto const root = doc.RootElement();
    if (!root) {
        throw std::runtime_error("Manifest is not a valid XML file.");
    }
    auto const manBaseUrl = ipp2::urlproc::extractPathAndFile(url).first;
    return std::make_unique<mpd::Manifest>(mpd::parseMPD(manBaseUrl, *root));
}

} // namespace

ManifestDownloader::ManifestDownloader(ipp2::Properties const& props, ManifestDownloaderListener& listener_)
    : listener{listener_}
    , url{props.get<std::string>(ipp2::PlaybackProperty::manifest_url)}
    , curl{ipp2::makeCurlClient(ipp2::CurlClientType::simple, DEFAULT_CAT, props, *this)}
    , thread{&ManifestDownloader::run, this}
{
}

ManifestDownloader::~ManifestDownloader()
{
    {
        ipp2::LockGuard lock{mtx};
        active = false;
    }
    cond.notify_one();
    if (thread.joinable()) {
        thread.join();
    }
}

void ManifestDownloader::run()
{
    ipp2::UniqueLock lock{mtx};
    while (active) {
        auto updatePeriod = DEFAULT_UPDATE_PERIOD;
        {
            auto unlock = ipp2::make_unlocker(lock);
            auto const res = curl->get(url);
            if (res.curlStatus == ipp2::CurlResult::ok) {
                auto manifest = parseManifest(url, buffer);
                auto const& params = manifest->getParams();
                updatePeriod = params.getMinimumUpdatePeriod();
                log_debug("Downloaded manifest published at: " << params.getPublishTime().time_since_epoch().count());

                listener.onManifest(std::move(manifest), std::move(buffer));
            } else {
                log_error("Download of " << url << " failed with " << res.curlStatus);
            }
        }
        cond.wait_for(lock, updatePeriod, [this](){ return !active; });
    }
}

bool ManifestDownloader::onData(char const* data, size_t size)
{
    buffer.append(data, size);
    return true;
}

void ManifestDownloader::clearData()
{
    buffer.clear();
}

bool ManifestDownloader::continueDownload()
{
    ipp2::LockGuard lock{mtx};
    return active;
}

} // namespace streamer
} // namespace mcast
