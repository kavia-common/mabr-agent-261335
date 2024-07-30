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

#include "McastMapper.h"
#include "ipp2/Lock.h"
#include "ipp2/Logger.h"
#include "ipp2/McastProperties.h"
#include "ipp2/Serializer.h"
#include "ipp2/StringUtils.h"
#include "ipp2/Types.h"
#include <algorithm>
#include <cassert>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.MAPPER");

enum TimeoutId
{
    timeout_join,
    timeout_joined,
    timeout_monitor,
    timeout_reactivate,
};

}

McastMapper::McastMapper(ipp2::Properties const& cfg, MapperListener& _mapperLstnr)
    : mapperLstnr{&_mapperLstnr}
    , config{cfg}
    , ctrlChannels{ipp2::serializer::deserialize<ipp2::McastAddresses>(config.get<std::string>(ipp2::McastProperty::ctrl_channels))}
    , currCtrlChIt{ctrlChannels.end()}
    , ctrlChSrcMgr{ipp::logger::DebugCtx{DEFAULT_CAT, "ctrlchsrc"}, *this}
    , ctrlChMonitor{[this](int timeoutId){ onCtrlChMonitorTimeout(timeoutId); }}
{
    assert(!ctrlChannels.empty());
    ctrlChSrcMgr.updateSources(config, ctrlChannels);

    joinNextCtrlChannel();
}

McastMapper::McastMapper(ipp2::Properties const& cfg, Channels const& _channels)
    : config{cfg}
    , ctrlChSrcMgr{ipp::logger::DebugCtx{DEFAULT_CAT, "ctrlchsrc"}, *this}
    , ctrlChMonitor{{}}
    , channels{_channels}
{
    printChannels();
}

McastMapper::~McastMapper()
{
    log_debug("stopping");

    // make sure that no callbacks from monitor/src mgr are called when mapper destruction is in progress
    ctrlChMonitor.stop();
    ctrlChSrcMgr.clearSources();
}

bool McastMapper::mappingAvailable() const
{
    ipp2::LockGuard lock{channelsMtx};
    return !channels.empty();
}

McastTracks McastMapper::getMapping(SessionInfo const& sessInfo) const
{
    ipp2::LockGuard lock{channelsMtx};

    McastTracks mcastTracks;

    auto mcastChIt = std::find_if(channels.begin(), channels.end(), [&sessInfo](auto const& ch){
        // comparison rules:
        //  url from live catalog is just final part of full manifest url
        //  id from live catalog is either exact channel id or channel id with some suffix
        return ipp2::endsWith(sessInfo.manifestUrl, ch.url) && ipp2::startsWith(ch.id, sessInfo.channelId);
    });
    for (; mcastChIt != channels.end() && ipp2::startsWith(mcastChIt->id, sessInfo.channelId); ++mcastChIt) {
        // group session tracks by stream
        std::map<ipp2::StreamType, std::vector<std::size_t>> sessTracks;
        for(std::size_t index = 0; index < sessInfo.tracks.size(); ++index) {
            sessTracks[sessInfo.tracks[index].stream].push_back(index);
        }

        for (auto const& streamTracks : sessTracks) {
            auto const& stream = streamTracks.first;
            auto const& streamTracksMap = streamTracks.second;
            assert(!streamTracksMap.empty());

            auto const streamIt = mcastChIt->streams.find(stream);
            if (streamIt != mcastChIt->streams.end()) {
                auto const& layersInfo = streamIt->second;
                auto availableIps = layersInfo.availableIps;

                std::size_t mcTracksCnt = 0;
                auto const& selLayers = layersInfo.selLayers;
                auto const selLayersDefined = !selLayers.empty();
                for (std::size_t i = 0; i < streamTracksMap.size(); ++i) {
                    auto const& track = sessInfo.tracks[streamTracksMap[i]];

                    auto const selLayerIt = std::find_if(selLayers.begin(), selLayers.end(), [&track](auto const& l){ return track.id == l.id; });
                    auto const layerSelected = !selLayersDefined || selLayerIt != selLayers.end();
                    if (layerSelected) {

                        auto ipIncStep = i;
                        if (selLayersDefined) {
                            // assume that selected layers from live catalog can be ordered differently from manifest layers
                            //  example:
                            //      live catalog:  L3, L2, L1
                            //      manifest: L1, L2, L3
                            //      in such a configuration, IP address assigned to L1 should be (baseIp + 2)
                            ipIncStep = std::distance(selLayers.begin(), selLayerIt);
                        }

                        auto layerIp = layersInfo.baseIp;
                        if (layersInfo.ipAddrIncrement) {
                            if (availableIps) {
                                layerIp.incrementIp(ipIncStep);
                                --availableIps;
                            } else {
                                // if this is not the last manifest track, mcast channel config could be potentially incorrect
                                //  (still the following config is possible on transcaster side: max number of layers to stream over mcast is intentionally lower
                                //   than number of tracks in the manifest and selected layers are not specified explicitly)
                                log_warning("[" << mcastChIt->id << "] could not increment base ip " << layersInfo.baseIp << " by " << ipIncStep << ", mc/manifest tracks cnt: " << mcTracksCnt << "/" << streamTracksMap.size());
                                break;
                            }
                        }
                        if (layersInfo.ipPortIncrement) {
                            layerIp.incrementPort(ipIncStep);
                        }

                        // if current track was already added to the list, just register additional group IP
                        auto mcastTrackIt = std::find_if(mcastTracks.begin(), mcastTracks.end(), [&track](auto const& mcastTrack){ return mcastTrack.track.id == track.id; });
                        if (mcastTrackIt != mcastTracks.end()) {
                            mcastTrackIt->mcGroups[layerIp.getIpFamily()] = layerIp;
                        } else {
                            McastTrack mcTrack;
                            mcTrack.track = track;
                            mcTrack.mcGroups[layerIp.getIpFamily()] = layerIp;
                            mcastTracks.emplace_back(std::move(mcTrack));
                        }
                        ++mcTracksCnt;
                    }
                }

                if (selLayersDefined && selLayers.size() != mcTracksCnt) {
                    // if selected layers are specified, it is expected that they precisely match tracks from the manifest,
                    //  so number of generated mcast tracks should be equal to number of selected layers
                    std::string tracksStr;
                    for (auto trackIndex : streamTracksMap) {
                        tracksStr.append(sessInfo.tracks[trackIndex].id).append(" ");
                    }
                    log_warning("[" << mcastChIt->id << "] inconsistent mapping for manifest tracks: " << tracksStr);
                }
            }
        }
    }

    limitMcastTracks(mcastTracks);

    for (auto const& mcastTrack : mcastTracks) {
        static auto const groupsPrinter = [](std::map<ipp2::IpFamily, ipp2::IpAddress> const& groups){
            std::string groupsStr;
            for (auto const& group : groups) {
                if (group.second.valid()) {
                    groupsStr.append(ipp2::to_string((groupsStr.empty() ? "" : ", "), group.second));
                }
            }
            return groupsStr;
        };

        log_debug("[" << sessInfo.channelId << "] mapping track " << mcastTrack.track.id << " to: " << groupsPrinter(mcastTrack.mcGroups));
    }
    if (mcastTracks.empty()) {
        log_warning("[" << sessInfo.channelId << "] no tracks mapping found");
    }

    return mcastTracks;
}

ipp2::IpAddress McastMapper::getAnyGroup(ipp2::IpFamily ipFamily) const
{
    ipp2::IpAddress group;
    auto const groupIt = std::find_if(channels.begin(), channels.end(), [ipFamily](auto const& ch){
        assert(!ch.streams.empty());
        auto const& baseIp = ch.streams.begin()->second.baseIp;
        return ipFamily == baseIp.getIpFamily();
    });
    if (groupIt != channels.end()) {
        group = groupIt->streams.begin()->second.baseIp;
    }
    return group;
}

void McastMapper::limitMcastTracks(McastTracks& mcastTracks) const
{
    auto const mcastVideoTracksLimit = config.get<unsigned int>(ipp2::McastProperty::mcast_video_streams_limit);
    if (mcastVideoTracksLimit) {

        std::map<unsigned int, std::string> mcastVideoTracks;
        for (auto const& mcastTrack : mcastTracks) {
            if (mcastTrack.track.stream == ipp2::StreamType::video) {
                mcastVideoTracks.emplace(mcastTrack.track.repBandwidth, mcastTrack.track.id);
            }
        }

        auto noOfTracksToRemove = (mcastVideoTracks.size() > mcastVideoTracksLimit ? mcastVideoTracks.size() - mcastVideoTracksLimit : 0);
        auto trackToRemoveInfoIt = mcastVideoTracks.begin();
        while (noOfTracksToRemove--) {
            auto trackToRemoveIt = std::find_if(mcastTracks.begin(), mcastTracks.end(), [&trackToRemoveInfoIt](auto const& mcastTrack){
                return mcastTrack.track.id == trackToRemoveInfoIt->second;
            });
            assert(trackToRemoveIt != mcastTracks.end());
            mcastTracks.erase(trackToRemoveIt);
            ++trackToRemoveInfoIt;
        }
    }
}

void McastMapper::joinNextCtrlChannel()
{
    auto const src = ctrlChSrcMgr.getNextSource();
    if (src.valid()) {
        currCtrlChIt = std::find_if(ctrlChannels.begin(), ctrlChannels.end(), [&src](auto const& ctrlCh){ return ctrlCh.source == src; });
        assert(currCtrlChIt != ctrlChannels.end());
        log_debug("switching to control channel: " << *currCtrlChIt);
        ctrlChRcv = createFileReceiver(ipp::logger::DebugCtx{DEFAULT_CAT, "ctrlch"}, *this, config.get<bool>(ipp2::McastProperty::ssm_enabled), *currCtrlChIt);

        ctrlChMonitor.setTimeout(config.get<std::chrono::milliseconds>(ipp2::McastProperty::join_timeout), timeout_join);
    } else {
        log_warning("no active control channel available");
        currCtrlChIt = ctrlChannels.end();
    }
}

void McastMapper::onCtrlChMonitorTimeout(int timeoutId)
{
    auto ctrlChActive = false;

    if (timeoutId == timeout_join || timeoutId == timeout_joined) {
        assert(ctrlChRcv);
        ctrlChActive = (timeoutId == timeout_joined || ctrlChRcv->testAndClearMcastActive());
        if (ctrlChActive) {
            ctrlChMonitor.setInterval(config.get<std::chrono::milliseconds>(ipp2::McastProperty::source_monitor_timeout), timeout_monitor);
        }
    } else if (timeoutId == timeout_monitor) {
        assert(ctrlChRcv);
        ctrlChActive = ctrlChRcv->testAndClearMcastActive();
    } else if (timeoutId == timeout_reactivate) {
        // reactivate all sources and rejoin primary one;
        //  even though activity has been detected just for primary source, don't leave secondary sources in permanent inactive state
        ctrlChSrcMgr.reactivateSources();
    }

    auto const rejoinPrimarySrc = (timeoutId == timeout_reactivate);
    if (!ctrlChActive || rejoinPrimarySrc) {
        ctrlChMonitor.reset();
        ctrlChRcv.reset();
        if (!rejoinPrimarySrc && currCtrlChIt != ctrlChannels.end()) {
            ctrlChSrcMgr.deactivateSource(config, currCtrlChIt->source);
        }
        joinNextCtrlChannel();
    }
}

void McastMapper::onFileStarted(FileWrapper const& file)
{
    if (ctrlChMonitor.getUserParam() == timeout_join) {
        ctrlChMonitor.setTimeout(ipp2::noDelay, timeout_joined);
    }
}

void McastMapper::onFileReceived(FileWrapperPtr file)
{
    auto const isChannelsCfgFile = (config.get<std::string>(ipp2::McastProperty::mcast_cfg_file) == file->getPath());
    auto const channelsVersionUpdated = isChannelsCfgFile && file->completed() && (channelsVersion != file->getVersion());
    if (channelsVersionUpdated) {
        {
            ipp2::LockGuard lock{channelsMtx};

            auto const f = file->getFile();
            channelsVersion = file->getVersion();
            log_debug("live catalog updated to version: " << channelsVersion);
            log_debug(f->data);

            channels = liveCatalogParser::parse(f->data);
            printChannels();
        }
        assert(mapperLstnr);
        mapperLstnr->onMappingUpdated();
    }
}

void McastMapper::onFileInvalid()
{
    log_error("invalid control channel data");
}

void McastMapper::onSourceReactivated(ipp2::IpAddress const& source)
{
    // trigger joining reactivated source
    ctrlChMonitor.setTimeout(ipp2::noDelay, timeout_reactivate);
}

void McastMapper::printChannels() const
{
    auto const printLayersInfo = [](LayersInfo const& lInfo){
        std::string out;
        out.append(ipp2::to_string("[", lInfo.baseIp, ", ", lInfo.ipAddrIncrement, "/", lInfo.ipPortIncrement, ", ", lInfo.availableIps, "] "));
        for (auto const& l : lInfo.selLayers) {
            out.append(l.id).append(" ");
        }
        return out;
    };

    log_debug("============================= MCAST CHANNELS (count: " << channels.size() << ") ======================= ");
    for (auto const& channel : channels) {
        log_debug("---> [" << channel.id << "] " << channel.url);
        for (auto const& s : channel.streams) {
            log_debug(std::setw(10) << s.first << ": " << printLayersInfo(s.second));
        }
    }
    log_debug("================================================================================= ");
}

} // namespace mcast
