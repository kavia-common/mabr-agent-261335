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

#include "Types.h"
#include "ipp2/api/McastTypes.h"
#include "ipp2/CircularBuffer.h"
#include "ipp2/Properties.h"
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

    void write(TrackId const& trackId, FilePtr file);
    bool read(std::string const& path, TrackId& trackId, DataBuffer& file);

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

        // header file is received frequently, store it separately
        FilePtr header;

        // files prefix: part of file path common for all files in given mcast group
        //  example:
        //    file name:   /live/disk1/CI-LIVE-NPO1/_shared_213550/CI-NPO1-hvc1_5500000=10002-2405659952800000.mp4
        //    prefix:      /live/disk1/CI-LIVE-NPO1/_shared_213550/CI-NPO1-hvc1_5500000=10002-
        std::string filesPrefix;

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
