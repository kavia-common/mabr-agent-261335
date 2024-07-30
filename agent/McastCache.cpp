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

#include "McastCache.h"
#include "ipp2/FileSystem.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/McastProperties.h"
#include "ipp2/StringUtils.h"
#include "ipp2/TimeTracker.h"
#include "ipp2/clients/Url.h"
#include <algorithm>
#include <cassert>
#include <cctype>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.MCACHE");
}

McastCache::CacheData::CacheData(unsigned int cacheSize)
    : files{cacheSize}
{
}

McastCache::McastCache(ipp2::Properties const& cfg)
    : cacheSize{cfg.get<std::size_t>(ipp2::McastProperty::cache_size)}
    , requestTimeout{cfg.get<std::chrono::milliseconds>(ipp2::McastProperty::request_timeout)}
    , dumpDir{cfg.get<std::string>(ipp2::McastProperty::dump_dir)}
{
}

void McastCache::setup(McastTracks const& mcTracks)
{
    ipp2::LockGuard lock{mutex};

    for (auto const& mcTrack : mcTracks) {
        cache.emplace(std::piecewise_construct,
            std::forward_as_tuple(mcTrack.track.id),
            std::forward_as_tuple(cacheSize));
    }
}

void McastCache::addFileInProgress(TrackId const& trackId, std::string const& path)
{
    ipp2::LockGuard lock{mutex};

    assert(!path.empty());
    auto cacheIt = cache.find(trackId);
    assert(cacheIt != cache.end());
    cacheIt->second.filesInProgress.emplace_back(path);
}

void McastCache::skipFileInProgress(TrackId const& trackId, std::string const& path)
{
    ipp2::LockGuard lock{mutex};

    assert(!path.empty());
    auto cacheIt = cache.find(trackId);
    assert(cacheIt != cache.end());

    auto& cacheData = cacheIt->second;

    // it could happen that file in progress was not completed, because related mcast group was left,
    //  but then the group is rejoined - in such a case currently processed file will not be the
    //  first file in the list, but it still should be there
    while (cacheData.filesInProgress.front() != path) {
        cacheData.filesInProgress.pop_front();
    }
    assert(!cacheData.filesInProgress.empty());

    log_debug("[" << trackId << "] skipped file: " << path);
    cacheData.filesInProgress.pop_front();
    cacheData.filesInProgressCond.notify_one();
}

void McastCache::clear(TrackId const& trackId)
{
    ipp2::LockGuard lock{mutex};

    auto cacheIt = cache.find(trackId);
    if (cacheIt != cache.end()) {
        auto& cacheData = cacheIt->second;
        cacheData.files.clear();

        cacheData.filesInProgress.clear();
        cacheData.filesInProgressCond.notify_one();
    }
}

void McastCache::write(TrackId const& trackId, FilePtr file)
{
    ipp2::LockGuard lock{mutex};

    auto cacheIt = cache.find(trackId);
    assert(cacheIt != cache.end());
    auto& cacheData = cacheIt->second;

    // see related comment in skipFileInProgress
    while (cacheData.filesInProgress.front() != file->path) {
        cacheData.filesInProgress.pop_front();
    }
    assert(!cacheData.filesInProgress.empty());

    dump(trackId, *file);

    cacheData.files.push_back(std::move(file));
    cacheData.filesInProgress.pop_front();
    cacheData.filesInProgressCond.notify_one();
}

bool McastCache::read(TrackId const& trackId, std::string const& path, DataBuffer& file)
{
    auto fileFound = false;

    ipp2::UniqueLock lock{mutex};

    auto groupCacheIt = cache.find(trackId);
    if (groupCacheIt != cache.end()) {
        auto& cacheData = groupCacheIt->second;

        fileFound = read(path, cacheData, file);
        if (!fileFound) {
            // if requested file is not yet cached, but it's currently being received - wait

            auto isFileInProgressFn = [&cacheData, &path](){
                return std::find(cacheData.filesInProgress.begin(), cacheData.filesInProgress.end(), path) != cacheData.filesInProgress.end();
            };

            auto waitSuccess = false;
            if (isFileInProgressFn()) {
                auto const ttStart = ipp2::timeTrackerStart();
                waitSuccess = cacheData.filesInProgressCond.wait_for(lock, requestTimeout, [&isFileInProgressFn](){ return !isFileInProgressFn(); });
                log_debug("[" << trackId << "] waiting for file " << path << " duration: " << (waitSuccess ? ipp2::to_string(ipp2::timeTrackerStop(ttStart).count(), "[ms]") : "TIMEOUT"));
            }
            if (waitSuccess) {
                fileFound = read(path, cacheData, file);
            }
        }
    }

    return fileFound;
}

bool McastCache::read(std::string const& path, CacheData const& cacheData, DataBuffer& file) const
{
    auto f = find(path, cacheData);
    if (f) {
        file = f->data;
    }
    return (f != nullptr);
}

File* McastCache::find(std::string const& path, CacheData const& cacheData) const
{
    File* file{};
    auto fileIt = std::find_if(cacheData.files.begin(), cacheData.files.end(), [&path](auto const& f){
        return f && f->path == path;
    });
    if (fileIt != cacheData.files.end()) {
        file = fileIt->get();
    }
    return file;
}

void McastCache::dump(TrackId const& trackId, File const& file) const
{
    static int cnt = 0;

    if (!dumpDir.empty()) {
        try {
            auto const fileUrl = ipp2::fs::write(dumpDir, ipp2::to_string("mc_", cnt++, '_', ipp2::urlproc::extractPathAndFile(file.path).second), file.data);
            log_debug("[" << trackId << "] dumped file: " << fileUrl);
        } catch (std::system_error const& e) {
            log_error("[" << trackId << "] dumping file failed with error [" << e.code() << "]: " << e.what());
        }
    }
}

} // namespace mcast
