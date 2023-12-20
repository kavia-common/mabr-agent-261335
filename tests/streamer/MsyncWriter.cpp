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

#include "MsyncWriter.h"
#include "Config.h"
#include "ipp2/Utils.h"
#include <random>
#include <zlib.h>

namespace mcast {
namespace streamer {

namespace {

constexpr std::uint16_t SEQ_NEXT_SEGMENT_MASK{0xFF00};
constexpr std::uint16_t SEQ_NEXT_SEGMENT_OFFSET{0x1000};
constexpr unsigned int MSYNC_VERSION{1};
constexpr unsigned int MSYNC_TYPE_INFO_INITIAL{1};
constexpr unsigned int MSYNC_TYPE_INFO_REDUNDANT{2};
constexpr unsigned int MSYNC_TYPE_DATA{3};
constexpr unsigned int FILE_TYPE_MANIFEST{1};
constexpr unsigned int FILE_TYPE_MP4{4};
constexpr unsigned int FILE_TYPE_CONFIG{5};
constexpr size_t VERSION_SIZE{1};
constexpr size_t TYPE_SIZE{1};
constexpr size_t SEQUENCE_SIZE{2};
constexpr size_t FILE_SIZE_SIZE{4};
constexpr size_t NUMBER_OF_CHUNKS_SIZE{4};
constexpr size_t FILE_CRC_SIZE{4};
constexpr size_t FILE_TYPE_SIZE{1};
constexpr size_t UNUSED_FILE_INFO_SIZE{3};
constexpr size_t MEDIA_SEQUENCE_SIZE{4};
constexpr size_t CHUNK_OFFSET_SIZE{4};

std::uint16_t random()
{
    static std::mt19937 generator{std::random_device{}()};
    return std::uniform_int_distribution<std::uint16_t>{}(generator);
}

} // namespace

MsyncWriter::MsyncWriter()
    : sequence(random())
{
}

void MsyncWriter::setFile(File const& file)
{
    if (file.name.size() > path.size()) {
        throw std::runtime_error("File path exceeds msync limit of " + std::to_string(path.size()) + " characters.");
    }

    switch (file.type) {
        case FileType::header:
            ++sequence;
            fileType = FILE_TYPE_MP4;
            break;
        case FileType::manifest:
            ++sequence;
            fileType = FILE_TYPE_MANIFEST;
            break;
        case FileType::segment:
            sequence &= SEQ_NEXT_SEGMENT_MASK;
            sequence += SEQ_NEXT_SEGMENT_OFFSET;
            fileType = FILE_TYPE_MP4;
            break;
        case FileType::config:
            ++sequence;
            fileType = FILE_TYPE_CONFIG;
            mediaSequence = file.version;
            break;
        default:
            throw std::runtime_error("Unexpected file type: " + std::to_string(static_cast<int>(file.type)));
    }

    path.fill(0);
    ipp2::copy(path.data(), file.name.data(), file.name.size());
    size = file.data.size();
    numberOfChunks = size / config::chunkSize + (size % config::chunkSize != 0);
    crc = crc32(0u, reinterpret_cast<unsigned char const*>(file.data.data()), file.data.size());
    initialInfoSent = false;
}

void MsyncWriter::writeInfoHeader(Packet& packet)
{
    packet.append(MSYNC_VERSION, VERSION_SIZE);
    if (!initialInfoSent) {
        packet.append(MSYNC_TYPE_INFO_INITIAL, TYPE_SIZE);
        initialInfoSent = true;
    } else {
        packet.append(MSYNC_TYPE_INFO_REDUNDANT, TYPE_SIZE);
    }
    packet.append(sequence, SEQUENCE_SIZE);
    packet.append(path.data(), path.size());
    packet.append(size, FILE_SIZE_SIZE);
    packet.append(numberOfChunks, NUMBER_OF_CHUNKS_SIZE);
    packet.append(crc, FILE_CRC_SIZE);
    packet.append(fileType, FILE_TYPE_SIZE);
    packet.append(0u, UNUSED_FILE_INFO_SIZE); // |playlist index|0|0|
    packet.append(mediaSequence, MEDIA_SEQUENCE_SIZE);   // TODO media sequence
}

void MsyncWriter::writeChunkHeader(size_t position, Packet& packet)
{
    packet.append(MSYNC_VERSION, VERSION_SIZE);
    packet.append(MSYNC_TYPE_DATA, TYPE_SIZE);
    packet.append(sequence, SEQUENCE_SIZE);
    packet.append(position, CHUNK_OFFSET_SIZE);
}

} // namespace streamer
} // namespace mcast
