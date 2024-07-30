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

#include "FileReceiver.h"
#include "ipp2/StringUtils.h"
#include "ipp2/TimeTracker.h"
#include <algorithm>
#include <cassert>

namespace mcast {

namespace {
// number of files that could be affected by packets reordering;
//  file sequence in video mcast group: data - header - manifest,
//  where header and manifest files are small (occupy just few packets in total) and data is big (over 200 packets);
//  reordered packets are delayed packets related either to current file or one of previous files
//  (example observed reordered RTP sequence numbers: E0ED, E0EE, E0EF, E0F0, E0F4, E0F1, E0F2, E0F5, E0F3, E0F6, E0F7, E0F8, E0F9, E0FA)
//  let's assume that keeping track of 3 previous files is more than enough to find out that some packet with unexpected sequence number
//  belongs to one of the previous files and not to the file which is about to be received
//  - probability of receiving the packet delayed by over 200 packets is small;
//  if that happens however, data would probably be corrupted anyway and another mechanisms (repair/fallback) should kick in
std::size_t const monitoredFilesNo = 3;
}

FileReceiver::FileReceiver(ipp::logger::DebugCtx const& _dbgCtx, FileListener& lstnr, ipp2::McastAddress const& mcGroup, TrackId const& track, std::string const& baseUrl)
    : dbgCtx{_dbgCtx}
    , fileLstnr{lstnr}
    , previousFiles{monitoredFilesNo}
    , mcGroupId{ipp2::to_string(mcGroup.group)}
    , trackId{track}
    , fileBaseUrl{baseUrl}
    , socket{_dbgCtx, mcGroup}
    , rcvThread{&FileReceiver::rcvLoop, this}
{
}

FileReceiver::~FileReceiver()
{
    socket.shutdown();

    active.store(false, std::memory_order_release);
    if (rcvThread.joinable()) {
        rcvThread.join();
    }
}

bool FileReceiver::testAndClearMcastActive()
{
    auto const mcActive = mcastActive.test_and_set(std::memory_order_acquire);
    mcastActive.clear(std::memory_order_release);
    return mcActive;
}

void FileReceiver::rcvLoop()
{
    ipp2::HRTimePoint fileRcvStartTime;
    auto notifyNewFile = false;

    try {
        while (active.load(std::memory_order_consume)) {

            auto const rcvData = socket.recv();
            mcastActive.test_and_set(std::memory_order_acquire);

            auto dataToParse = rcvData.data();
            auto sizeToParse = rcvData.size();
            auto rtpRes = rtpParser.parse(dataToParse, sizeToParse);
            if (!rcvData.empty() && rtpRes.status == ParseStatus::error) {
                log_cat_warning(dbgCtx.cat, dbgCtx.ctx << "[" << mcGroupId << "] packet parsing error, packet size: " << rcvData.size());
                continue;
            }
            dataToParse += rtpRes.parsedSize;
            sizeToParse -= rtpRes.parsedSize;

            if (sizeToParse) {
                auto const fileId = msyncParser.getFileId(dataToParse, sizeToParse);
                auto const isCurrFilePacket = (currFile && currFile->getId() == fileId);
                auto const isPrevFilePacket = (!isCurrFilePacket && std::find(previousFiles.begin(), previousFiles.end(), fileId) != previousFiles.end());
                auto const isNewFilePacket = (!isCurrFilePacket && !isPrevFilePacket);

                if (currFile && isNewFilePacket) {
                    // new file started even though current file seems incomplete;
                    // finish processing current file before appending latest received data to a new file
                    log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "[" << mcGroupId << "] saving on file id change: " << currFile->getId() << " -> " << currFile->getPath()
                        << ", reception time: " << ipp2::timeTrackerStop(fileRcvStartTime).count() << "[ms]");
                    previousFiles.push_back(currFile->getId());
                    if (currFile->isInitialized()) {
                        currFile->complete();
                        fileLstnr.onFileReceived(std::move(currFile));
                    }
                    currFile.reset();
                } else if (isPrevFilePacket) {
                    // TODO: delayed packets from previous files are not supported yet
                    log_cat_warning(dbgCtx.cat, dbgCtx.ctx << "[" << mcGroupId << "] delayed packet detected for file: " << fileId);
                    continue;
                }

                if (!currFile) {
                    currFile = std::make_unique<FileWrapper>(dbgCtx, fileId, mcGroupId, trackId, fileBaseUrl);
                    notifyNewFile = true;
                    fileRcvStartTime = ipp2::timeTrackerStart();
                }

                auto msyncRes = msyncParser.parse(dataToParse, sizeToParse, *currFile);
                dataToParse += msyncRes.parsedSize;
                sizeToParse -= msyncRes.parsedSize;
                assert(sizeToParse == 0);

                if (notifyNewFile && currFile->isInitialized()) {
                    fileLstnr.onFileStarted(*currFile);
                    notifyNewFile = false;
                }

            } else {
                // empty RTP packet received - which means a break between consecutive segments
                assert(rtpRes.parsedSize == rcvData.size());
            }

            if (currFile && currFile->completed()) {
                log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "[" << mcGroupId << "] saving on completed: " << currFile->getId() << " -> " << currFile->getPath()
                    << ", reception time: " << ipp2::timeTrackerStop(fileRcvStartTime).count() << "[ms]");
                previousFiles.push_back(currFile->getId());
                currFile->complete();
                fileLstnr.onFileReceived(std::move(currFile));
                currFile.reset();
            }
        }
    } catch (std::exception const& e) {
        log_cat_error(dbgCtx.cat, dbgCtx.ctx << "invalid mcast data: " << e.what());
        fileLstnr.onFileInvalid();
    }
}


FileRcvUptr createFileReceiver(ipp::logger::DebugCtx const& dbgCtx, FileListener& lstnr, bool ssmEnabled, ipp2::McastAddress const& mcGroup, TrackId const& track, std::string const& baseUrl)
{
    // creating receiver might fail in some network-related scenarios (like switching between eth and wifi)

    FileRcvUptr rcv;
    try {
        assert(mcGroup.source.getIpFamily() == mcGroup.group.getIpFamily());
        rcv = std::make_unique<FileReceiver>(dbgCtx, lstnr, (ssmEnabled ? mcGroup : ipp2::McastAddress{{}, mcGroup.group}), track, baseUrl);
    } catch (std::exception const& e) {
        log_cat_error(dbgCtx.cat, dbgCtx.ctx << "failed creating receiver for group " << mcGroup.group << " => " << e.what());
    }
    return rcv;
}

} // namespace mcast
