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

#include "FileStreamer.h"
#include "Config.h"
#include "ipp2/Logger.h"
#include <cassert>

namespace mcast {
namespace streamer {

namespace {
DEFINE_DEFAULT_CAT("MABR.STRMR.FLSTRM");

constexpr size_t NUMBER_OF_EMPTY_PACKETS{config::emptyPacketsDuration / config::emptyPacketDelay};

bool isValid(File const& file)
{
    return !file.name.empty();
}

} // namespace

FileStreamer::FileStreamer(ipp2::StreamType stream, ipp2::IpAddress const& mcastGroup, PacketMangler _mangler)
    : streamType{stream}
    , mcGroup{mcastGroup}
    , skipManifest{streamType != ipp2::StreamType::video}
    , mangler{std::move(_mangler)}
    , socket{mcastGroup}
    , thread{&FileStreamer::run, this}
{
}

FileStreamer::~FileStreamer()
{
    active.store(false);
    cv.notify_one();
    if (thread.joinable()) {
        thread.join();
    }
}

ipp2::StreamType FileStreamer::type() const
{
    return streamType;
}

void FileStreamer::push(File file)
{
    {
        std::lock_guard<std::mutex> lk(mutex);
        queue.push(std::move(file));
    }
    cv.notify_one();
}

void FileStreamer::run()
{
    while (active.load()) {
        File file;
        {
            std::unique_lock<std::mutex> lk(mutex);
            cv.wait(lk, [this] { return !active.load() || !queue.empty(); });
            if (!queue.empty()) {
                file = std::move(queue.front());
                queue.pop();
            }
        }
        if (isValid(file)) {
            switch (file.type) {
                case FileType::manifest:
                    if (!skipManifest) {
                        manifest = std::move(file);
                        log_trace("Updated manifest: " << manifest.name << "; size " << manifest.data.size());
                    }
                    break;
                case FileType::header:
                    header = std::move(file);
                    log_debug("Updated header: " << header.name << "; size " << header.data.size());
                    break;
                case FileType::segment:
                    onSegment(std::move(file));
                    break;
                case FileType::config:
                    // control channel is low bandwidth channel - send chunks slowly
                    send(file, std::chrono::milliseconds(700));
                    break;
                default:
                    log_warning("Unexpected file type " << static_cast<int>(file.type));
                    break;
            }
        }
    }
}

void FileStreamer::onSegment(File segment)
{
    if (!isValid(header)) {
        log_warning("Dropping segment " << segment.name << " - invalid header");
    } else if (!skipManifest && !isValid(manifest)) {
        log_warning("Dropping segment " << segment.name << " - invalid manifest");
    } else {
        try {
            send(segment);
            send(header);
            if (!skipManifest) {
                send(manifest);
            }
            sendEmptyPackets();
        }
        catch (std::exception const& e) {
            log_error("Sending segment " << segment.name << " failed with: " << e.what());
        }
    }
}

void FileStreamer::send(File const& file, std::chrono::milliseconds delayBetweenChunks)
{
    log_debug("[" << mcGroup << "] Sending file " << file.name);

    msyncWriter.setFile(file);
    mangler.setFile(file);

    sendInfo();
    // TODO send HTTP headers msync packet

    size_t sentChunksCounter = 0;
    size_t offset = 0;
    while (offset < file.data.size()) {
        if (sentChunksCounter && (sentChunksCounter % config::fileInfoRedundancyPacketFrequency) == 0) {
            sendInfo();
        }
        offset += sendChunk(file, offset);
        std::this_thread::sleep_for(delayBetweenChunks);
        ++sentChunksCounter;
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

void FileStreamer::sendEmptyPackets()
{
    for (size_t i = 0; i < NUMBER_OF_EMPTY_PACKETS; ++i) {
        packet.reset();
        rtpWriter.write(packet);
        socket.send(packet.data(), packet.size());
        std::this_thread::sleep_for(config::emptyPacketDelay);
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
