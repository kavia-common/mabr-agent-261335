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

#include "McastCache.h"
#include "mabr/api/MabrProperties.h"
#include "ipp2/FileSystem.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/StringUtils.h"
#include "ipp2/TimeTracker.h"
#include "ipp2/clients/Url.h"
#include "ipp2/api/IpPlayerApi.h"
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
    : cacheSize{cfg.get<std::size_t>(MabrProperty::cache_size)}
    , requestTimeout{cfg.get<std::chrono::milliseconds>(MabrProperty::request_timeout)}
    , dumpDir{cfg.get<std::string>(MabrProperty::dump_dir)}
{
}

void McastCache::setup(McastTracks const& mcTracks)
{
    ipp2::LockGuard lock{mutex};

    for (auto const& mcTrack : mcTracks) {
        auto it = cache.emplace(std::piecewise_construct,
            std::forward_as_tuple(mcTrack.track.id),
            std::forward_as_tuple(cacheSize)).first;
        it->second.filesPrefix = mcTrack.filesPrefix;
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
    if (!ipp2::startsWith(file->path, cacheData.filesPrefix)) {
        log_error("[" << trackId << "] unexpected file path: " << file->path << ", expected prefix: " << cacheData.filesPrefix);
        throw std::runtime_error(ipp2::to_string(McastLeaveReason::invalidMcastMapping));
    }

    dump(trackId, *file);

    // update header info:
    // assume that header file is the file which is received multiple times (is already cached)
    auto const isHeaderName = (cacheData.header && cacheData.header->path == file->path);
    auto const isHeader = isHeaderName || find(file->path, cacheData);
    if (isHeader) {
        if (!isHeaderName) {
            log_debug("[" << trackId << "] header info updated: " << file->path);
        }
        cacheData.header = std::move(file);
    } else {
        cacheData.files.push_back(std::move(file));
    }

    cacheData.filesInProgress.pop_front();
    cacheData.filesInProgressCond.notify_one();
}

bool McastCache::read(std::string const& path, TrackId& trackId, DataBuffer& file)
{
    auto fileFound = false;

    ipp2::UniqueLock lock{mutex};

    // find a group with files prefix matching requested path
    auto groupCacheIt = std::find_if(cache.begin(), cache.end(), [&path](auto const& cacheEntry){
        return ipp2::startsWith(path, cacheEntry.second.filesPrefix);
    });
    if (groupCacheIt != cache.end()) {
        auto& cacheData = groupCacheIt->second;

        // notify track related to file request, no matter if requested file is found in cache or not
        trackId = groupCacheIt->first;

        auto const isHeaderRequest = (cacheData.header && cacheData.header->path == path);
        if (isHeaderRequest) {
            assert(cacheData.header);
            file = cacheData.header->data;
            fileFound = true;
        } else {
            fileFound = read(path, cacheData, file);
        }
        if (!fileFound) {
            // if requested file is not yet cached, but it's already being received - wait

            auto isFileInProgressFn = [&cacheData, &path](){
                return std::find(cacheData.filesInProgress.begin(), cacheData.filesInProgress.end(), path) != cacheData.filesInProgress.end();
            };

            auto waitSuccess = false;
            if (isFileInProgressFn()) {
                ipp2::TimeTracker tt{DEFAULT_CAT, ipp2::to_string("waiting for file ", path)};
                waitSuccess = cacheData.filesInProgressCond.wait_for(lock, requestTimeout, [&isFileInProgressFn](){ return !isFileInProgressFn(); });
                if (!waitSuccess) {
                    tt.append(" - TIMEOUT");
                }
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
