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

#include "MsyncParser.h"
#include "ipp2/Utils.h"
#include <cassert>
#include <cstring>

namespace mcast {

namespace msync {

// header fields
std::size_t const versionSize = 1;
std::size_t const typeSize = 1;
std::size_t const sequenceSize = 2;

// file info fields
std::size_t const filePathSize = 300;
std::size_t const fileSizeSize = 4;
std::size_t const noOfChunksSize = 4;
std::size_t const fileCrcSize = 4;
std::size_t const fileTypeSize = 1;
std::size_t const playlistIndexSize = 1;
std::size_t const reservedSize = 2;
std::size_t const mediaSequenceSize = 4;

// file chunk fields
std::size_t const chunkOffsetSize = 4;

std::uint8_t const supportedVersion = 1;

std::uint8_t const fileIdOffset = versionSize + typeSize;


enum class DataType
{
    unknown,
    info,
    data,
    http_headers,
};

enum class FileType
{
    unknown,
    manifest,
    mp2_ts,
    mp4,
    config,
};

// based on latest msync 1.3 draft: https://datatracker.ietf.org/doc/draft-bichot-msync/
DataType toDataType(std::uint8_t type)
{
    auto dataType = DataType::unknown;
    switch (type) {
        case 1:
        case 2:
            dataType = DataType::info;
            break;
        case 3:
            dataType = DataType::data;
            break;
        case 5:
            dataType = DataType::http_headers;
            break;
        default:
            break;
    }
    return dataType;
}

// based on latest msync 1.3 draft: https://datatracker.ietf.org/doc/draft-bichot-msync/
FileType toFileType(std::uint8_t type)
{
    auto fileType = FileType::unknown;
    switch (type) {
        case 1:
            fileType = FileType::manifest;
            break;
        case 3:
            fileType = FileType::mp2_ts;
            break;
        case 4:
            fileType = FileType::mp4;
            break;
        case 5:
            fileType = FileType::config;
            break;
        default:
            break;
    }
    return fileType;
}

}

namespace {

FileType toFileType(msync::FileType type)
{
    auto fileType = FileType::unknown;
    switch (type) {
        case msync::FileType::manifest:
            fileType = FileType::manifest;
            break;
        case msync::FileType::mp4:
            fileType = FileType::segment;
            break;
        case msync::FileType::config:
            fileType = FileType::config;
            break;
        default:
            break;
    }
    return fileType;
}

}


ParseResult MsyncParser::parse(char const* data, std::size_t dataSize, FileWrapper& file)
{
    std::size_t offset = 0;

    auto const version = ipp2::readBytes<std::uint8_t>(data + offset);
    offset += msync::versionSize;

    if (version != msync::supportedVersion) {
        throw std::runtime_error(ipp2::to_string("invalid msync version - ", (int)version));
    }

    auto const type = msync::toDataType(ipp2::readBytes<std::uint8_t>(data + offset));
    offset += msync::typeSize;
    auto const sequence = ipp2::readBytes<std::uint16_t>(data + offset);
    offset += msync::sequenceSize;

    switch (type) {
        case msync::DataType::info: {
            auto path = std::string{data + offset, msync::filePathSize};
            path.resize(strlen(path.data()));
            offset += msync::filePathSize;
            auto const size = ipp2::readBytes<std::uint32_t>(data + offset);
            offset += msync::fileSizeSize;
            auto const noOfChunks = ipp2::readBytes<std::uint32_t>(data + offset);
            offset += msync::noOfChunksSize;

            // CRC currently not used
            // crc = ipp2::readBytes<std::uint32_t>(data + offset);
            offset += msync::fileCrcSize;

            auto const fileType = toFileType(msync::toFileType(ipp2::readBytes<std::uint8_t>(data + offset)));
            offset += msync::fileTypeSize;

            offset += msync::playlistIndexSize;
            offset += msync::reservedSize;
            auto mediaSequence = ipp2::readBytes<std::uint32_t>(data + offset);
            offset += msync::mediaSequenceSize;

            file.init(sequence, path, size, noOfChunks, fileType, mediaSequence);
            break;
        }

        case msync::DataType::data: {
            auto const chunkOffset = ipp2::readBytes<std::uint32_t>(data + offset);
            offset += msync::chunkOffsetSize;
            file.append(data + offset, dataSize - offset, chunkOffset);
            break;
        }

        default:
            break;
    }

    return {dataSize};
}

unsigned int MsyncParser::getFileId(char const* data, std::size_t dataSize)
{
    auto static const minSize = msync::fileIdOffset + msync::sequenceSize;

    auto fileId = FileWrapper::invalid;
    if (dataSize > minSize) {
        fileId = ipp2::readBytes<std::uint16_t>(data + msync::fileIdOffset);
    }
    return fileId;
}

} // namespace mcast
