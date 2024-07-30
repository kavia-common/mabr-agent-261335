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

#include "FileWrapper.h"
#include "MsyncParser.h"
#include "RtpParser.h"
#include "SocketSrc.h"
#include "ipp2/Logger.h"
#include "ipp2/api/mcast/Types.h"
#include "ipp2/clients/IpAddress.h"
#include "ipp2/CircularBuffer.h"
#include <atomic>
#include <memory>
#include <thread>

namespace mcast {

class FileListener
{
  public:
    virtual ~FileListener() = default;

    virtual void onFileStarted(FileWrapper const& file) = 0;
    virtual void onFileReceived(FileWrapperPtr file) = 0;
    virtual void onFileInvalid() = 0;
};

class FileReceiver final
{
  public:
    FileReceiver(ipp::logger::DebugCtx const& _dbgCtx, FileListener& lstnr, ipp2::McastAddress const& mcGroup, TrackId const& track, std::string const& baseUrl);
    FileReceiver(FileReceiver const&) = delete;
    ~FileReceiver();

    bool testAndClearMcastActive();

  private:
    void rcvLoop();

  private:
    ipp::logger::DebugCtx dbgCtx;

    RtpParser rtpParser;
    MsyncParser msyncParser;

    FileWrapperPtr currFile;
    FileListener& fileLstnr;
    ipp2::CircularBuffer<unsigned int> previousFiles;

    McastGroupId const mcGroupId;
    TrackId const trackId;
    std::string const fileBaseUrl;    // base url needed to assemble full path for received mcast files

    SocketSrc socket;
    std::atomic_flag mcastActive{ATOMIC_FLAG_INIT};

    std::atomic_bool active{true};
    std::thread rcvThread;
};


using FileRcvUptr = std::unique_ptr<FileReceiver>;
FileRcvUptr createFileReceiver(ipp::logger::DebugCtx const& dbgCtx, FileListener& lstnr, bool ssmEnabled, ipp2::McastAddress const& mcGroup, TrackId const& track = {}, std::string const& baseUrl = {});

} // namespace mcast
