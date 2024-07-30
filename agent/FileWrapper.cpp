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

#include "FileWrapper.h"
#include "ipp2/Utils.h"
#include "ipp2/clients/Url.h"
#include "ipp2/EnumSerializer.h"
#include <cassert>

namespace mcast {

namespace {
// default size of a buffer used for receiving new file;
//  default value is needed before file header (carrying precise file size) is received
constexpr std::size_t initBufferSize = 1500 * 125;     // [bytes], 1500 is standard MTU value
}

FileChunk::FileChunk(unsigned int o, unsigned int s)
    : offset{o}
    , size{s}
{
}

FileWrapper::FileWrapper(ipp::logger::DebugCtx const& _dbgCtx, unsigned int fId, McastGroupId const& group, TrackId const& track, std::string const& fBaseUrl)
    : dbgCtx{_dbgCtx}
    , groupId{group}
    , trackId{track}
    , id{fId}
    , path{fBaseUrl}
    , file{std::make_unique<File>()}
{
    file->data.reserve(initBufferSize);
}

void FileWrapper::init(unsigned int fId, std::string const& fPath, unsigned int fSize, unsigned int fNoOfChunks, FileType fType, std::uint32_t fVersion)
{
    // init data for a given file might be received more than once

    assert(id == fId);
    if (!size) {
        path.append(fPath);
        ipp2::urlproc::toAbsoluteUrl(path);
        size = fSize;
        noOfChunks = fNoOfChunks;
        type = fType;
        version = fVersion;

        file->path = path;
        file->data.resize(size);

        log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "[" << groupId << "] file initialized: " << id << " -> " << fPath << ", size/chunks: " << size << "/" << noOfChunks << ", type: " << type << ", version: " << version);
    } else {
        // just do some sanity checks
        assert(size == fSize);
        assert(noOfChunks == fNoOfChunks);
    }
}

void FileWrapper::append(char const* buffer, std::size_t bufferSize, unsigned int offset)
{
    assert(file);
    if (!size) {
        // file info has not been received yet, so calculate temporary space to allocate
        // (that's only the case for first segment after join)
        auto const minSize = offset + bufferSize;
        if (minSize > file->data.size()) {
            file->data.resize(minSize * 2);
        }
    }

    auto const isDelayedData = (offset < dataOffset);
    auto const isDuplicatedData = isDelayedData && !removeMissingChunk(offset, bufferSize);
    if (isDuplicatedData) {
        // most probably unexpected duplicated packet has been received, which can happen for UDP
        //  see: https://wiki.wireshark.org/DuplicatePackets
        log_cat_warning(dbgCtx.cat, dbgCtx.ctx << "[" << groupId << "] duplicated packet detected: " << bufferSize << "@" << offset << ", current offset/bytes: " << dataOffset << " / " << rcvSize);

        // make additional check if current receiving state is consistent
        //  if there are no missing chunks at this point, received bytes count must be equal to current offset,
        //  otherwise it mustn't be greater than current offset
        assert((missingChunks.empty() ? (dataOffset == rcvSize) : (dataOffset >= rcvSize)));
    }

    auto const isDataMissing = (offset > dataOffset);
    if (isDataMissing) {
        // lost packets detected
        missingChunks.emplace_back(FileChunk{dataOffset, offset - dataOffset});
        dataOffset = offset;
    }

    if (!isDuplicatedData) {
        // copy data always with 'offset', not 'dataOffset'
        //  ('dataOffset' never goes back and 'offset' will be before 'dataOffset' for delayed packets)
        ipp2::copy(&file->data[offset], buffer, bufferSize);
        if (!isDelayedData) {
            dataOffset += bufferSize;
        }
        ++rcvChunks;
        rcvSize += bufferSize;
        assert(rcvChunks <= noOfChunks);
    }
}

void FileWrapper::complete()
{
    assert(size);
    auto const fileEndMissing = dataOffset < size;
    if (fileEndMissing) {
        missingChunks.emplace_back(FileChunk{dataOffset, size - dataOffset});
        dataOffset = size;
    }
}

bool FileWrapper::isInitialized() const
{
    return size != 0;
}

bool FileWrapper::completed() const
{
    return noOfChunks == rcvChunks;
}

FileType FileWrapper::getType() const
{
    return type;
}

TrackId const& FileWrapper::getTrackId() const
{
    return trackId;
}

unsigned int FileWrapper::getId() const
{
    return id;
}

std::string const& FileWrapper::getPath() const
{
    return path;
}

unsigned int FileWrapper::getSize() const
{
    return size;
}

std::list<FileChunk> const& FileWrapper::getMissingChunks() const
{
    return missingChunks;
}

void FileWrapper::appendMissingChunk(ipp2::HttpRange const& chunk)
{
    assert(!missingChunks.empty());
    auto const& firstMissingChunk = missingChunks.front();
    assert(firstMissingChunk.offset == chunk.start);
    assert(firstMissingChunk.size == chunk.size);
    assert(file);
    ipp2::copy(&file->data[chunk.start], chunk.data.data() + chunk.offset, chunk.size);

    missingChunks.pop_front();
    if (missingChunks.empty()) {
        // since all missing chunks has been appended, update internal state to represent completed file
        rcvChunks = noOfChunks;
        dataOffset = size;
    }
}

std::uint32_t FileWrapper::getVersion() const
{
    return version;
}

FilePtr FileWrapper::getFile()
{
    return std::move(file);
}

bool FileWrapper::removeMissingChunk(unsigned int offset, std::size_t size)
{
    // remove input chunk from missing chunks;
    //  even though this method shall be called only for delayed packets,
    //  in some cases it won't remove any missing chunk (when delayed duplicated packet is received)
    auto missingChunkRemoved = false;

    // start looking from last missing chunk - packet delay is expected to be small
    for(auto it = missingChunks.rbegin(); it != missingChunks.rend(); ++it) {
        auto& chunk = *it;
        auto chunkEnd = chunk.offset + chunk.size;
        if (offset >= chunk.offset && offset < chunkEnd) {
            assert((offset + size <= chunkEnd) && "exceeding range of single missing chunk");
            if (offset == chunk.offset) {
                if (size == chunk.size) {
                    // just remove whole missing chunk
                    it = decltype(it)(missingChunks.erase(std::next(it).base()));
                } else {
                    // trim missing chunk start
                    chunk.offset += size;
                    chunk.size -= size;
                }
            } else if (offset + size == chunkEnd) {
                // trim missing chunk end
                chunk.size -= size;
            } else {
                // split missing chunk
                auto newChunkIt = missingChunks.insert(it.base(), chunk);
                newChunkIt->offset = offset+size;
                newChunkIt->size = chunkEnd - newChunkIt->offset;
                chunk.size = offset - chunk.offset;
            }
            missingChunkRemoved = true;
            break;
        }
    }
    return missingChunkRemoved;
}


namespace {
auto const fileTypes = ipp2::EnumSerializer<FileType>({
    {"unknown", FileType::unknown},
    {"manifest", FileType::manifest},
    {"segment", FileType::segment},
    {"config", FileType::config},
});
} // namespace anonymous

std::ostream& operator<<(std::ostream& out, FileType type)
{
    return out << fileTypes.toString(type);
}

std::ostream& operator<<(std::ostream& out, FileChunk const& chunk)
{
    return out << chunk.size << "@" << chunk.offset;
}

} // namespace mcast
