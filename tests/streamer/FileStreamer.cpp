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

#include "FileStreamer.h"
#include "Config.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/TimeTracker.h"
#include <cassert>

namespace mcast {
namespace streamer {

namespace {
DEFINE_DEFAULT_CAT("MABR.STRMR.FLSTRM");

bool isValid(File const& file)
{
    return !file.name.empty();
}


struct SendFreq
{
    std::size_t seriesCnt{};                   // number of packets to be sent as a series without any breaks
    std::chrono::milliseconds interBreak{0};   // break between sending consecutive packets series
};

SendFreq getSendFreq(std::size_t fileSize, std::chrono::milliseconds sendTime)
{
    int const expectedChunksNo = fileSize / config::chunkSize + 1;

    SendFreq freq;
    freq.seriesCnt = (expectedChunksNo < 100 ? 1 : 10);      // 10 for bigger files to limit amount of sleeps
    if (sendTime != std::chrono::milliseconds::zero() && expectedChunksNo < sendTime.count()) {
        freq.interBreak = std::chrono::milliseconds{(sendTime.count() - expectedChunksNo / freq.seriesCnt) / (expectedChunksNo / freq.seriesCnt)};
    }
    return freq;
};

} // namespace

FileStreamer::FileStreamer(ipp2::Properties const& _cfg, ipp2::StreamType _stream, ipp2::IpAddress const& mcastGroup, PacketMangler _mangler)
    : cfg{_cfg}
    , stream{_stream}
    , mcGroup{mcastGroup}
    , msyncWriter{cfg.get<unsigned int>(config::key::msyncVersion)}
    , mangler{std::move(_mangler)}
    , socket{mcastGroup}
    , thread{&FileStreamer::run, this}
{
}

FileStreamer::~FileStreamer()
{
    active.store(false);
    if (thread.joinable()) {
        thread.join();
    }
}

ipp2::StreamType FileStreamer::type() const
{
    return stream;
}

void FileStreamer::push(File file)
{
    ipp2::LockGuard lock{mutex};
    queue.push(std::move(file));
}

void FileStreamer::run()
{
    while (active.load()) {
        File file;
        {
            ipp2::UniqueLock lock{mutex};
            if (!queue.empty()) {
                file = std::move(queue.front());
                queue.pop();
            }
        }
        if (isValid(file)) {
            switch (file.type) {
                case FileType::manifest:
                    if (stream == ipp2::StreamType::video && cfg.get<bool>(config::key::sendManifest)) {
                        manifest = std::move(file);
                        log_debug("updated manifest: " << manifest.name << ", size: " << manifest.data.size());
                    }
                    break;
                case FileType::header:
                    if (cfg.get<bool>(config::key::sendInitSegment)) {
                        header = std::move(file);
                        log_debug("updated header: " << header.name << ", size: " << header.data.size());
                    }
                    break;
                case FileType::segment:
                    onSegment(std::move(file));
                    break;
                case FileType::config:
                    send(file, cfg.get<std::chrono::milliseconds>(config::key::liveCatalogSendTimeMs));
                    break;
                default:
                    log_warning("unexpected file type " << static_cast<int>(file.type));
                    break;
            }
        } else {
            // send empty packets if there is nothing else to send (i.e. when no new segment was added to the manifest between manifest updates)
            sendEmptyPackets(std::chrono::milliseconds(100));
        }
    }
}

void FileStreamer::onSegment(File segment)
{
    try {
        // decrease requested segment streaming time by 10% to make space for empty packets
        // if manifest should be streamed - decrease requested segment streaming time by additional 10%
        auto const requestedSendTime = std::chrono::milliseconds{(int)(cfg.get<int>(config::key::segmentSendTimeMs) * (isValid(manifest) ? 0.8 : 0.9))};

        auto const realSendTime = ipp2::callTimedFunc([&](){
            // decrease requested segment streaming time by 10% to make space for empty packets
            // if manifest should be streamed - decrease requested segment streaming time by additional 10%
            send(segment, requestedSendTime);
        });
        if (isValid(header)) {
            send(header);
        }
        if (isValid(manifest)) {
            send(manifest);
        }
        sendEmptyPackets(requestedSendTime - realSendTime);
    } catch (std::exception const& e) {
        log_error("sending segment " << segment.name << " error: " << e.what());
    }
}

void FileStreamer::send(File const& file, std::chrono::milliseconds sendTime)
{
    ipp2::TimeTracker tt{DEFAULT_CAT, ipp2::to_string("[", mcGroup, "] sending ", stream, " file ", file.name, " of size ", file.data.size())};

    msyncWriter.setFile(file);
    mangler.setFile(file);

    sendInfo();
    // TODO send HTTP headers msync packet

    auto const sendFreq = getSendFreq(file.data.size(), sendTime);

    size_t sentChunksCnt = 0;
    size_t offset = 0;
    while (offset < file.data.size()) {
        if (sentChunksCnt && sentChunksCnt % config::fileInfoRedundancyPacketFrequency == 0) {
            sendInfo();
        }
        offset += sendChunk(file, offset);
        if (sentChunksCnt && sentChunksCnt % sendFreq.seriesCnt == 0) {
            std::this_thread::sleep_for(sendFreq.interBreak);
        }
        ++sentChunksCnt;
    }
    packet = mangler.getDelayedPacket();
    socket.send(packet.data(), packet.size());
}

void FileStreamer::sendInfo()
{
    packet.reset();
    rtpWriter.write(packet);
    msyncWriter.writeInfoHeader(packet);
    mangler.mangle(packet);
    socket.send(packet.data(), packet.size());
}

size_t FileStreamer::sendChunk(File const& file, size_t offset)
{
    packet.reset();
    rtpWriter.write(packet);
    msyncWriter.writeChunkHeader(offset, packet);
    auto const payloadSize = writePayload(file, offset, packet);
    mangler.mangle(packet);
    socket.send(packet.data(), packet.size());
    return payloadSize;
}

void FileStreamer::sendEmptyPackets(std::chrono::milliseconds sendTime)
{
    auto const emptyPacketsNo = std::max(10, (int)(sendTime / config::emptyPacketsFrequency));
    for (auto i = 0; i < emptyPacketsNo; ++i) {
        packet.reset();
        rtpWriter.write(packet);
        socket.send(packet.data(), packet.size());
        std::this_thread::sleep_for(config::emptyPacketsFrequency);
    }
}

size_t FileStreamer::writePayload(File const& file, size_t offset, Packet& packet) const
{
    assert(offset < file.data.size());
    auto const dataLeft = file.data.size() - offset;
    return packet.append(file.data.data() + offset, dataLeft);
}

} // namespace streamer
} // namespace mcast
