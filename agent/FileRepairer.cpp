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

#include "FileRepairer.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/McastProperties.h"
#include "ipp2/StringUtils.h"
#include "ipp2/TimeTracker.h"
#include "ipp2/clients/CurlProperties.h"
#include <cassert>


namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.FLREPR");

std::size_t const initBufferSize = 1500;
}

FileRepairer::FileRepairer(ipp2::Properties const& cfg)
    : ucSource{cfg.get<std::string>(ipp2::McastProperty::ucast_source)}
{
    auto cfgCp = cfg;
    cfgCp.set(ipp2::CurlProperty::ranges_supported, true);
    curl = ipp2::makeCurlClient(ipp2::CurlClientType::simple, DEFAULT_CAT, cfgCp, *this);

    headerBuffer.reserve(initBufferSize);
    dataBuffer.reserve(initBufferSize);
}

void FileRepairer::updateRedirection(ipp2::Redirection const& redirect)
{
    ipp2::LockGuard lock{mtx};
    redirection = redirect;
}

bool FileRepairer::repair(FileWrapper& file)
{
    auto repairSucceeded = false;

    auto const& missingChunks = file.getMissingChunks();
    if (!missingChunks.empty()) {
        ipp2::TimeTracker tt{DEFAULT_CAT, "file repair"};

        ipp2::ByteRanges missingRanges;
        unsigned int missingBytesCnt{};
        for (auto const& chunk : missingChunks) {
            missingRanges.emplace_back(ipp2::ByteRange{chunk.offset, chunk.offset + chunk.size - 1});
            missingBytesCnt += chunk.size;
        }
        log_debug("missing chunks detected in " << file.getPath() << " (" << missingBytesCnt << "/" << file.getSize() << "): "
            << ipp2::StdVectorPrinter<ipp2::ByteRange>(missingRanges));

        auto repairUrl = ucSource + file.getPath();
        {
            ipp2::LockGuard lock{mtx};
            ipp2::urlproc::applyRedirection(redirection, repairUrl);
        }

        if (missingRanges.size() > 1) {
            // try multipart range repair
            multipartRangeRequestInProgress = true;
            auto res = curl->getRanges(repairUrl, missingRanges);
            repairSucceeded = (res.curlStatus == ipp2::CurlResult::ok
                // TODO : the following condition shall not be needed after CDN-709 is resolved (see comment in onData)
                || (res.curlStatus == ipp2::CurlResult::ignore && !stopDownload.load(std::memory_order_consume)));
            ipp2::HttpRanges rcvRanges;
            if (repairSucceeded) {
                rcvRanges = ipp2::curlhelper::getMultipartRanges(dataBuffer, multipartBoundary);

                // verify received ranges
                repairSucceeded = (rcvRanges.size() == missingRanges.size());
                for (std::size_t i = 0; repairSucceeded && i < rcvRanges.size(); ++i) {
                    repairSucceeded = (missingRanges[i].start == rcvRanges[i].start && missingRanges[i].end == rcvRanges[i].end);
                }
                if (!repairSucceeded) {
                    rcvRanges.clear();
                    log_debug("multipart range repair failed, received data size: " << dataBuffer.size());
                }
            }
            for (auto const& rcvRange : rcvRanges) {
                file.appendMissingChunk(rcvRange);
            }
            multipartRangeRequestInProgress = false;
        }

        if (!repairSucceeded) {
            // try singlepart range repair
            for (auto const& range : missingRanges) {
                auto res = curl->getRanges(repairUrl, ipp2::ByteRanges{range});
                repairSucceeded = (res.curlStatus == ipp2::CurlResult::ok);

                //
                // TODO: single byte range behaviour depends on packager;
                //  in CACHE MISS scenario for NEA full file shall be returned instead of a range (see HZN4PD-95622);
                //  in such case requested range could be extracted from full file
                //

                auto const repairedChunk = ipp2::HttpRange{range.start, range.end, dataBuffer, 0};
                if (repairSucceeded && dataBuffer.size() == repairedChunk.size) {
                    file.appendMissingChunk(repairedChunk);
                } else {
                    // failing to repair a single chunk makes file corrupt anyway
                    log_error("failed repairing " << file.getPath()
                        << ", received/expected data size: " << dataBuffer.size() << "/" << repairedChunk.size);
                    break;
                }
            }
        }
    }

    return repairSucceeded;
}

void FileRepairer::stop()
{
    log_debug("stopping");

    stopDownload.store(true, std::memory_order_release);
}

bool FileRepairer::onHeader(char const* data, size_t size)
{
    if (multipartRangeRequestInProgress) {
        headerBuffer.append(data, size);
    }
    return !stopDownload.load(std::memory_order_consume);
}

bool FileRepairer::onData(char const* data, size_t size)
{
    dataBuffer.append(data, size);

    auto stop = stopDownload.load(std::memory_order_consume);
    if (!stop && multipartRangeRequestInProgress) {

        //
        // TODO: detecting if multipart ranges payload ends with boundary is needed here to notify curl downloader,
        //  that transfer is completed; this should be temporary workaround until CDN-709 is completed -
        //  currently CDN multipart reply does not include Content-Length, which is needed by curl to discover
        //  if whole reply has already been received from server.
        //

        if (multipartBoundary.empty()) {
            multipartBoundary = ipp2::curlhelper::getMultipartBoundary(headerBuffer);
        }
        stop = multipartBoundary.empty() || ipp2::endsWith(dataBuffer, ipp2::to_string(multipartBoundary, ipp2::http_multipart_boundary_affix, ipp2::http_crlf));
        log_trace("multipart payload completed: " << stop << ", boundary present: " << multipartBoundary.empty() << ", payload size: " << size);
    }
    return !stop;
}

void FileRepairer::clearData()
{
    multipartBoundary.clear();
    headerBuffer.clear();
    dataBuffer.clear();
}

bool FileRepairer::continueDownload()
{
    return !stopDownload.load(std::memory_order_consume);
}

} // namespace mcast
