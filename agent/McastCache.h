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

#include "Types.h"
#include "ipp2/CircularBuffer.h"
#include "ipp2/Properties.h"
#include "ipp2/api/mcast/Types.h"
#include <condition_variable>
#include <list>
#include <mutex>
#include <unordered_map>

namespace mcast {

class McastCache final
{
  public:
    McastCache(ipp2::Properties const& cfg);

    void setup(McastTracks const& mcTracks);

    void addFileInProgress(TrackId const& trackId, std::string const& path);
    void skipFileInProgress(TrackId const& trackId, std::string const& path);

    void clear(TrackId const& trackId);
    void write(TrackId const& trackId, FilePtr file);
    bool read(TrackId const& trackId, std::string const& path, DataBuffer& file);

  private:
    struct CacheData;
    bool read(std::string const& path, CacheData const& cacheData, DataBuffer& file) const;
    File* find(std::string const& path, CacheData const& cacheData) const;

    void dump(TrackId const& trackId, File const& file) const;

  private:
    mutable std::mutex mutex;

    struct CacheData
    {
        CacheData(unsigned int cacheSize);

        std::list<std::string> filesInProgress;
        std::condition_variable filesInProgressCond;

        ipp2::CircularBuffer<FilePtr> files;
    };
    std::unordered_map<TrackId, CacheData> cache;

    // config
    std::size_t const cacheSize;
    std::chrono::milliseconds const requestTimeout;

    // for debugging
    std::string const dumpDir;
};

} // namespace mcast
