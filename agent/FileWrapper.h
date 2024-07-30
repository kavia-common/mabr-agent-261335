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
#include "ipp2/Logger.h"
#include "ipp2/api/mcast/Types.h"
#include "ipp2/clients/CurlHelper.h"
#include <list>

namespace mcast {

enum class FileType
{
    unknown,
    manifest,
    segment,
    config,
};

struct FileChunk
{
    FileChunk(unsigned int o, unsigned int s);

    unsigned int offset{};
    unsigned int size{};
};

class FileWrapper final
{
  public:
    static unsigned int const invalid = -1;

  public:
    FileWrapper(ipp::logger::DebugCtx const& _dbgCtx, unsigned int fId, McastGroupId const& group, TrackId const& track, std::string const& fBaseUrl);

    void init(unsigned int fId, std::string const& fPath, unsigned int fSize, unsigned int fNoOfChunks, FileType fType, std::uint32_t fVersion);
    void append(char const* buffer, std::size_t bufferSize, unsigned int offset);
    void complete();

    bool isInitialized() const;
    bool completed() const;

    FileType getType() const;
    TrackId const& getTrackId() const;
    unsigned int getId() const;
    std::string const& getPath() const;
    unsigned int getSize() const;

    std::list<FileChunk> const& getMissingChunks() const;
    void appendMissingChunk(ipp2::HttpRange const& chunk);

    std::uint32_t getVersion() const;
    FilePtr getFile();

  private:
    bool removeMissingChunk(unsigned int offset, std::size_t size);

  private:
    ipp::logger::DebugCtx dbgCtx;

    McastGroupId groupId;   // id of multicast group the file was received from
    TrackId trackId;        // id of track the file is related to

    unsigned int id{invalid};

    // file path assembled from file base url and mcast path
    //  example:
    //  - base url          : live/disk1/CI-E2E-CPE-LIVE-ZiggoSportSelect/stb-dash-fhd
    //  - mcast file path   : ../_shared123/video1.mp4
    //  - full path         : live/disk1/CI-E2E-CPE-LIVE-ZiggoSportSelect/_shared123/video1.mp4
    std::string path;

    unsigned int size{};
    unsigned int noOfChunks{invalid};  // expected number of chunks
    unsigned int rcvChunks{};          // number of received chunks
    unsigned int rcvSize{};            // number of received bytes (redundant data, used for some edge cases verification)

    FileType type{FileType::unknown};

    std::uint32_t version{};

    FilePtr file;
    unsigned int dataOffset{};      // offset representing position right after last appended chunk

    std::list<FileChunk> missingChunks;
};

using FileWrapperPtr = std::unique_ptr<FileWrapper>;

std::ostream& operator<<(std::ostream& out, FileType type);
std::ostream& operator<<(std::ostream& out, FileChunk const& chunk);

} // namespace mcast
