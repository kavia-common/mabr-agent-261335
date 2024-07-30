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

#include "MsyncWriter.h"
#include "Config.h"
#include "ipp2/Utils.h"
#include <cassert>
#include <random>
#include <zlib.h>

namespace mcast {
namespace streamer {

namespace {

std::uint16_t const sequenceNextSegmentMask = 0xFF00;
std::uint16_t const sequenceNextSegmentOffset = 0x1000;

namespace msync {
    unsigned int const v2 = 1;
    unsigned int const v3 = 3;

    namespace packetType {
        unsigned int const infoInit = 1;
        unsigned int const infoRedundant = 2;
        unsigned int const data = 3;
    };

    namespace fileType {
        unsigned int const manifest = 1;
        unsigned int const config = 5;
        namespace v2 {
            unsigned int const mp4 = 4;
        } // namespace v2
        namespace v3 {
            unsigned int const mp4 = 3;
        } // namespace v3
    } // namespace fileType

    namespace size {
        std::size_t const version = 1;
        std::size_t const type = 1;
        std::size_t const sequence = 2;
        std::size_t const fileSize = 4;
        std::size_t const noOfChunks = 4;
        std::size_t const crc = 4;
        std::size_t const fileType = 1;
        std::size_t const mediaSequence = 4;
        std::size_t const chunkOffset = 4;
        std::size_t const reserved = 1;

        namespace v3 {
            std::size_t const filePathSize = 2;
        } // namespace v3
    } // namespace size
} // namespace msync


std::uint16_t random()
{
    static std::mt19937 generator{std::random_device{}()};
    return std::uniform_int_distribution<std::uint16_t>{}(generator);
}

} // namespace

MsyncWriter::MsyncWriter(unsigned int _msyncVersion)
    : msyncVersion{_msyncVersion}
    , sequence(random())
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
            fileType = (msyncVersion == msync::v3 ? msync::fileType::v3::mp4 : msync::fileType::v2::mp4);
            break;
        case FileType::manifest:
            ++sequence;
            fileType = msync::fileType::manifest;
            break;
        case FileType::segment:
            sequence &= sequenceNextSegmentMask;
            sequence += sequenceNextSegmentOffset;
            fileType = (msyncVersion == msync::v3 ? msync::fileType::v3::mp4 : msync::fileType::v2::mp4);
            break;
        case FileType::config:
            ++sequence;
            fileType = msync::fileType::config;
            mediaSequence = file.version;
            break;
        default:
            throw std::runtime_error("Unexpected file type: " + std::to_string(static_cast<int>(file.type)));
    }

    path.fill(0);
    ipp2::copy(path.data(), file.name.data(), file.name.size());
    pathSize = file.name.size();
    fileSize = file.data.size();
    numberOfChunks = fileSize / config::chunkSize + (fileSize % config::chunkSize != 0);
    crc = crc32(0u, reinterpret_cast<unsigned char const*>(file.data.data()), file.data.size());
    initialInfoSent = false;
}

void MsyncWriter::writeInfoHeader(Packet& packet)
{
    packet.append(msyncVersion, msync::size::version);
    if (!initialInfoSent) {
        packet.append(msync::packetType::infoInit, msync::size::type);
        initialInfoSent = true;
    } else {
        packet.append(msync::packetType::infoRedundant, msync::size::type);
    }
    packet.append(sequence, msync::size::sequence);

    if (msyncVersion == msync::v2) {
        writeInfoSubHeaderV2(packet);
    } else if (msyncVersion == msync::v3) {
        writeInfoSubHeaderV3(packet);
    } else {
        assert(false && "unknown msync version");
    }
}

void MsyncWriter::writeChunkHeader(size_t position, Packet& packet)
{
    packet.append(msyncVersion, msync::size::version);
    packet.append(msync::packetType::data, msync::size::type);
    packet.append(sequence, msync::size::sequence);
    packet.append(position, msync::size::chunkOffset);
}

void MsyncWriter::writeInfoSubHeaderV2(Packet& packet)
{
    packet.append(path.data(), path.size());
    packet.append(fileSize, msync::size::fileSize);
    packet.append(numberOfChunks, msync::size::noOfChunks);
    packet.append(crc, msync::size::crc);
    packet.append(fileType, msync::size::fileType);
    packet.append(0u, msync::size::reserved);       // playlist index - not used
    packet.append(0u, msync::size::reserved);
    packet.append(0u, msync::size::reserved);
    packet.append(mediaSequence, msync::size::mediaSequence);
}

void MsyncWriter::writeInfoSubHeaderV3(Packet& packet)
{
    packet.append(fileSize, msync::size::fileSize);
    packet.append(numberOfChunks, msync::size::noOfChunks);
    packet.append(crc, msync::size::crc);
    packet.append(fileType, msync::size::fileType);
    packet.append(0u, msync::size::reserved);
    packet.append(pathSize, msync::size::v3::filePathSize);
    packet.append(mediaSequence, msync::size::mediaSequence);
    packet.append(path.data(), pathSize);
}

} // namespace streamer
} // namespace mcast
