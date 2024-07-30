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

#include "LiveCatalogParser.h"
#include "ipp2/Logger.h"
#include "ipp2/Properties.h"
#include "ipp2/StringUtils.h"
#include <cassert>

namespace mcast {

namespace {
DEFINE_DEFAULT_CAT("MABR.LVCTLG");

// maximum number of IPs available for single stream (a/v/s)
auto const maxAvailableIps = (std::uint32_t)255;

} // namespace anonymous

bool Channel::operator<(Channel const& rhs) const
{
    assert(!streams.empty());
    assert(!rhs.streams.empty());

    auto ret = false;
    if (id != rhs.id) {
        ret = id < rhs.id;
    } else {
        auto const& thisIp = streams.begin()->second.baseIp;
        auto const& otherIp = rhs.streams.begin()->second.baseIp;
        auto const isSameIpFamily = (thisIp.getIpFamily() == otherIp.getIpFamily());
        assert(!isSameIpFamily);    // multiple IPs from the same family not expected for same channel id
        // order ipv6 before ipv4
        ret = thisIp.getIpFamily() == ipp2::IpFamily::v6;
    }
    return ret;
}

namespace liveCatalogParser {

// see MSYNC spec from Broadpeak for detailed meaning of live catalog params defined below
namespace liveCat {
    std::string const serviceId = "sri";

    std::string const videoIpBase = "mi";
    std::string const videoPortBase = "mp";
    std::string const videoIpInc = "mii";
    std::string const videoPortInc = "mpi";
    std::string const videoLayerSel = "lsv";

    std::string const audioIpBase = "mia";
    std::string const audioPortBase = "mpa";
    std::string const audioIpInc = "miia";
    std::string const audioPortInc = "mpia";
    std::string const audioLayerSel = "lsa";

    std::string const dataIpBase = "mid";
    std::string const dataPortBase = "mpd";
    std::string const dataIpInc = "miid";
    std::string const dataPortInc = "mpid";
    std::string const dataLayerSel = "lsd";

    std::string const channelsSeparator = "\n";
    std::string const groupRepSeparator = "+";

    std::string const unknownHost = "unknown/";

    using StreamDesc = std::array<std::string const*, 5>;
    auto const videoStreamDesc = StreamDesc{&videoIpBase, &videoPortBase, &videoIpInc, &videoPortInc, &videoLayerSel};
    auto const audioStreamDesc = StreamDesc{&audioIpBase, &audioPortBase, &audioIpInc, &audioPortInc, &audioLayerSel};
    auto const dataStreamDesc = StreamDesc{&dataIpBase, &dataPortBase, &dataIpInc, &dataPortInc, &dataLayerSel};
} // namespace liveCat

void parseSelectedLayers(ipp2::StreamType stream, std::string const& selLayersStr, LayersInfo::Layers& selLayers)
{
    //
    // example:
    //  0+video2;0+video3
    //

    ipp2::Tokens layersStr;
    ipp2::tokenize(selLayersStr, ipp2::defaultSeparator, layersStr, true);

    for (auto const& layerStr : layersStr) {
        std::string aSetGroupStr, repId;
        ipp2::getPart(layerStr, 0, liveCat::groupRepSeparator, aSetGroupStr, repId);
        selLayers.emplace_back(Track{stream, ipp2::from_string<std::uint32_t>(aSetGroupStr), repId});
    }
};

void addStream(ipp2::Properties const& params, std::array<std::string const*, 5> const& streamDesc,
    ipp2::StreamType stream, std::map<ipp2::StreamType, LayersInfo>& streams)
{
    LayersInfo lInfo;
    lInfo.baseIp = ipp2::IpAddress{params.get<std::string>(*streamDesc[0], ""), params.get<std::uint16_t>(*streamDesc[1], 0)};
    if (lInfo.baseIp.valid()) {
        lInfo.ipAddrIncrement = params.get<bool>(*streamDesc[2], true);
        lInfo.ipPortIncrement = params.get<bool>(*streamDesc[3], false);
        parseSelectedLayers(stream, params.get<std::string>(*streamDesc[4], ""), lInfo.selLayers);
        streams.emplace(stream, std::move(lInfo));
    }
}

using SortedIps = std::map<ipp2::IpAddress, LayersInfo*>;
void calcAvailableIpsCount(SortedIps& ips)
{
    for (auto it = ips.begin(); it != ips.end();) {
        auto currIt = it++;
        if (it != ips.end()) {
            currIt->second->availableIps = std::min(currIt->second->baseIp.distanceTo(it->second->baseIp), maxAvailableIps);
        } else {
            currIt->second->availableIps = maxAvailableIps;
        }
        assert(currIt->second->availableIps > 0);
    }
};

void checkForOverlappingIps(Channel const& ch)
{
    for (auto const& stream : ch.streams) {
        auto const& layersInfo = stream.second;
        if (layersInfo.availableIps < layersInfo.selLayers.size()) {
            throw std::invalid_argument("overlapping IPs");
        }
    }
};

Channels parse(std::string const& liveCatalog)
{
    //
    // live catalog entry describing single mcast-enabled channel:
    //  syntax:
    //   live_url;query_redirect
    //  example:
    //  "unknown/live/disk1/CI-E2E-360-LOOP-TravelXP/stb-dash-uhd-hevc-clear/CI-E2E-360-LOOP-TravelXP.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&
    //   sri=0113-mABR&lsv=2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.12&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60\n"
    //

    // for debugging: live catalog shall be printed when parsing errors are detected
    auto printLiveCatalog = false;

    ipp2::Tokens channelsStr;
    ipp2::tokenize(liveCatalog, liveCat::channelsSeparator, channelsStr, true);

    std::vector<Channel> tmpChannels;
    for (auto const& channelStr : channelsStr) {
        try {
            std::string liveUrl, query;
            auto queryStart = ipp2::getPart(channelStr, 0, ipp2::defaultSeparator, liveUrl);
            ipp2::getPart(channelStr, queryStart, liveCat::channelsSeparator, query);

            // sanitize liveUrl
            if (ipp2::startsWith(liveUrl, liveCat::unknownHost)) {
                liveUrl.erase(0, liveCat::unknownHost.size());
            }

            ipp2::Properties queryParams;
            ipp2::toProperties(query, {ipp2::paramsSeparator, ipp2::keyValSeparator}, queryParams);

            Channel channel;
            channel.url = std::move(liveUrl);
            channel.id = queryParams.get<std::string>(liveCat::serviceId, "");
            addStream(queryParams, liveCat::videoStreamDesc, ipp2::StreamType::video, channel.streams);
            addStream(queryParams, liveCat::audioStreamDesc, ipp2::StreamType::audio, channel.streams);
            addStream(queryParams, liveCat::dataStreamDesc, ipp2::StreamType::subtitle, channel.streams);

            auto channelValid = !channel.streams.empty();
            if (channelValid && channel.streams.size() > 1) {
                // verify that all IPs belong to the same family
                auto it1 = channel.streams.begin();
                for (auto it2 = ++channel.streams.begin(); channelValid && it2 != channel.streams.end(); ++it1, ++it2) {
                    channelValid = (it1->second.baseIp.getIpFamily() == it2->second.baseIp.getIpFamily());
                }
            }
            if (channelValid) {
                // check for duplicated IPs
                auto const& thisStreams = channel.streams;
                for (auto otherIt = tmpChannels.begin(); otherIt != tmpChannels.end(); ++otherIt) {
                    auto const& otherStreams = otherIt->streams;
                    for (auto const& otherS : otherStreams) {
                        for (auto const& thisS : thisStreams) {
                            if (thisS.second.baseIp == otherS.second.baseIp) {
                                log_error("removing channel " << otherIt->id << " with duplicated IP: " << otherS.second.baseIp);
                                tmpChannels.erase(otherIt);
                                throw std::invalid_argument(ipp2::to_string("duplicated IP ", thisS.second.baseIp));
                            }
                        }
                    }
                }
            }
            if (channelValid) {
                tmpChannels.emplace_back(std::move(channel));
            } else {
                throw std::invalid_argument(std::string{"invalid channel"});
            }

        } catch (std::exception const& e) {
            log_error("skipping invalid channel: " << e.what());
            printLiveCatalog = true;
        }
    }

    SortedIps ipsv4, ipsv6;
    for (auto& channel : tmpChannels) {
        assert(!channel.streams.empty());
        auto& ips = (channel.streams.begin()->second.baseIp.getIpFamily() == ipp2::IpFamily::v4 ? ipsv4 : ipsv6);
        for (auto& s : channel.streams) {
            ips.emplace(s.second.baseIp, &(s.second));
        }
    }

    calcAvailableIpsCount(ipsv4);
    calcAvailableIpsCount(ipsv6);

    Channels channels;
    for (auto& ch : tmpChannels) {
        try {
            checkForOverlappingIps(ch);
            channels.emplace(std::move(ch));
        } catch (std::exception const& e) {
            log_error("skipping invalid channel " << ch.id << ": " << e.what());
            printLiveCatalog = true;
        }
    }

    if (printLiveCatalog) {
        log_error("live catalog:\n" << liveCatalog);
    }

    return channels;
}

} // namespace liveCatalogParser
} // namespace mcast
