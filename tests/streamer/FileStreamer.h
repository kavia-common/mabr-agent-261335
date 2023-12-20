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

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <queue>

#include "File.h"
#include "MsyncWriter.h"
#include "Packet.h"
#include "PacketMangler.h"
#include "RtpWriter.h"
#include "UdpSocket.h"
#include "ipp2/api/Types.h"
#include "ipp2/clients/IpAddress.h"

namespace mcast {
namespace streamer {

class FileStreamer final
{
  public:
    FileStreamer(ipp2::StreamType stream, ipp2::IpAddress const& mcastGroup, PacketMangler mangler);
    ~FileStreamer();

    ipp2::StreamType type() const;
    void push(File file);

  private:
    void run();
    void onSegment(File segment);
    void send(File const& file, std::chrono::milliseconds delayBetweenChunks = std::chrono::milliseconds::zero());
    void sendInfo();
    size_t sendChunk(File const& file, size_t offset);
    void sendEmptyPackets();
    size_t writePayload(File const& file, size_t offset, Packet& packet) const;

  private:
    ipp2::StreamType streamType;
    ipp2::IpAddress const mcGroup;
    bool const skipManifest;
    File header;
    File manifest;
    Packet packet;
    RtpWriter rtpWriter;
    MsyncWriter msyncWriter;
    PacketMangler mangler;
    UdpSocket socket;
    std::queue<File> queue;
    std::atomic_bool active{true};
    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
};

} // namespace streamer
} // namespace mcast
