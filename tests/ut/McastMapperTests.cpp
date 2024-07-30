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

#include "gtest/gtest.h"
#include "LiveCatalogParser.h"
#include "McastMapper.h"
#include "ipp2/McastProperties.h"

namespace mcast {
namespace ut {


// @brief: Skip channels with duplicated IPs.
TEST(LiveCatalogParser, DuplicatedIps)
{
    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&lsv=2+hvc1_1400000=10000;2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.13&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60\n"
        "man2.mpd;mi=232.150.100.13&mp=5050&mii=1&mpi=0&st=dash&sri=0114-mABR&lsv=2+hvc1_1400000=10000;2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.17&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    auto const channels = liveCatalogParser::parse(liveCat);
    ASSERT_TRUE(channels.empty());
}

// @brief: Skip channel for which different components (like video and audio) have overlapping IPs.
// @remarks: In below example there are 3 video layers specified in channel config, which start from 232.150.100.10.
//           Audio however starts from 232.150.100.12 - meaning there is not enough IPs for specified video layers.
TEST(LiveCatalogParser, OverlappingIps)
{
    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&lsv=2+hvc1_1400000=10000;2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.12&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    auto const channels = liveCatalogParser::parse(liveCat);
    ASSERT_TRUE(channels.empty());
}


TEST(McastMapper, BasicNoLayersMapping)
{
    ipp2::Properties cfg;
    cfg.set(ipp2::McastProperty::mcast_video_streams_limit, 0);

    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&mia=232.150.100.13&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    McastMapper mapper{cfg, liveCatalogParser::parse(liveCat)};

    SessionInfo sessInfo;
    sessInfo.manifestUrl = "http://nea-live/man1.mpd";
    sessInfo.channelId = "0113";
    sessInfo.tracks = {
        {ipp2::StreamType::audio, 1, "mp4a_128000=20001", 128000},
        {ipp2::StreamType::audio, 1, "ac3_128000=20002", 128000},
        {ipp2::StreamType::video, 2, "hvc1_1400000=10000", 1400000},
        {ipp2::StreamType::video, 2, "hvc1_3300000=10001", 3300000},
        {ipp2::StreamType::video, 2, "hvc1_15000000=10002", 15000000}
    };

    auto const tracks = mapper.getMapping(sessInfo);
    ASSERT_EQ(tracks.size(), 5);

    std::vector<std::string> const expIps = {"232.150.100.10", "232.150.100.11", "232.150.100.12", "232.150.100.13", "232.150.100.14"};
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        ASSERT_EQ(tracks[i].mcGroups.at(ipp2::IpFamily::v4), ipp2::IpAddress{expIps[i]});
    }
}

TEST(McastMapper, BasicLayersMapping)
{
    ipp2::Properties cfg;
    cfg.set(ipp2::McastProperty::mcast_video_streams_limit, 0);

    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&lsv=2+hvc1_1400000=10000;2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.13&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    McastMapper mapper{cfg, liveCatalogParser::parse(liveCat)};

    SessionInfo sessInfo;
    sessInfo.manifestUrl = "http://nea-live/man1.mpd";
    sessInfo.channelId = "0113";
    sessInfo.tracks = {
        {ipp2::StreamType::video, 2, "hvc1_1400000=10000", 1400000},
        {ipp2::StreamType::video, 2, "hvc1_3300000=10001", 3300000},
        {ipp2::StreamType::video, 2, "hvc1_15000000=10002", 15000000},
        {ipp2::StreamType::audio, 1, "mp4a_128000=20001", 128000}
    };

    auto const tracks = mapper.getMapping(sessInfo);
    ASSERT_EQ(tracks.size(), 4);

    std::vector<std::string> const expIps = {"232.150.100.10", "232.150.100.11", "232.150.100.12", "232.150.100.13"};
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        ASSERT_EQ(tracks[i].mcGroups.at(ipp2::IpFamily::v4), ipp2::IpAddress{expIps[i]});
    }
}

TEST(McastMapper, ReverseOrderMapping)
{
    ipp2::Properties cfg;
    cfg.set(ipp2::McastProperty::mcast_video_streams_limit, 0);

    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&lsv=2+hvc1_1400000=10000;2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.13&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    McastMapper mapper{cfg, liveCatalogParser::parse(liveCat)};

    SessionInfo sessInfo;
    sessInfo.manifestUrl = "http://nea-live/man1.mpd";
    sessInfo.channelId = "0113";
    sessInfo.tracks = {
        {ipp2::StreamType::video, 2, "hvc1_15000000=10002", 15000000},
        {ipp2::StreamType::video, 2, "hvc1_3300000=10001", 3300000},
        {ipp2::StreamType::video, 2, "hvc1_1400000=10000", 1400000},
        {ipp2::StreamType::audio, 1, "mp4a_128000=20001", 128000}
    };

    auto const tracks = mapper.getMapping(sessInfo);
    ASSERT_EQ(tracks.size(), 4);

    std::vector<std::string> const expIps = {"232.150.100.12", "232.150.100.11", "232.150.100.10", "232.150.100.13"};
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        ASSERT_EQ(tracks[i].mcGroups.at(ipp2::IpFamily::v4), ipp2::IpAddress{expIps[i]});
    }
}

TEST(McastMapper, NotAllTracksMapping)
{
    ipp2::Properties cfg;
    cfg.set(ipp2::McastProperty::mcast_video_streams_limit, 0);

    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&mia=232.150.100.12&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    McastMapper mapper{cfg, liveCatalogParser::parse(liveCat)};

    SessionInfo sessInfo;
    sessInfo.manifestUrl = "http://nea-live/man1.mpd";
    sessInfo.channelId = "0113";
    sessInfo.tracks = {
        {ipp2::StreamType::video, 2, "hvc1_1400000=10000", 1400000},
        {ipp2::StreamType::video, 2, "hvc1_3300000=10001", 3300000},
        {ipp2::StreamType::video, 2, "hvc1_15000000=10002", 15000000},
        {ipp2::StreamType::audio, 1, "mp4a_128000=20001", 128000}
    };

    auto const tracks = mapper.getMapping(sessInfo);
    ASSERT_EQ(tracks.size(), 3);

    std::vector<std::string> const expIps = {"232.150.100.10", "232.150.100.11", "232.150.100.12"};
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        ASSERT_EQ(tracks[i].mcGroups.at(ipp2::IpFamily::v4), ipp2::IpAddress{expIps[i]});
    }
    ASSERT_EQ(tracks[2].track.stream, ipp2::StreamType::audio);
}

// @remarks Related ticket: ARRISAPOL-3205
TEST(McastMapper, InvalidTrackIdMapping)
{
    ipp2::Properties cfg;
    cfg.set(ipp2::McastProperty::mcast_video_streams_limit, 0);

    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&lsv=2+hvc1_1400000=xxx;2+hvc1_3300000=10001;2+hvc1_15000000=10002&mia=232.150.100.13&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    McastMapper mapper{cfg, liveCatalogParser::parse(liveCat)};

    SessionInfo sessInfo;
    sessInfo.manifestUrl = "http://nea-live/man1.mpd";
    sessInfo.channelId = "0113";
    sessInfo.tracks = {
        {ipp2::StreamType::video, 2, "hvc1_1400000=10000", 1400000},
        {ipp2::StreamType::video, 2, "hvc1_3300000=10001", 3300000},
        {ipp2::StreamType::video, 2, "hvc1_15000000=10002", 15000000},
        {ipp2::StreamType::audio, 1, "mp4a_128000=20001", 128000}
    };

    auto const tracks = mapper.getMapping(sessInfo);
    ASSERT_EQ(tracks.size(), 3);

    std::vector<std::string> const expIps = {"232.150.100.11", "232.150.100.12", "232.150.100.13"};
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        ASSERT_EQ(tracks[i].mcGroups.at(ipp2::IpFamily::v4), ipp2::IpAddress{expIps[i]});
    }
}

TEST(McastMapper, MappingWithLimitedVideoStreams)
{
    ipp2::Properties cfg;
    cfg.set(ipp2::McastProperty::mcast_video_streams_limit, 1);

    std::string const liveCat =
        "man1.mpd;mi=232.150.100.10&mp=5050&mii=1&mpi=0&st=dash&sri=0113-mABR&mia=232.150.100.13&mpa=5060&miia=1&mpia=0&ssu=us&ska=20&rto=60";

    McastMapper mapper{cfg, liveCatalogParser::parse(liveCat)};

    SessionInfo sessInfo;
    sessInfo.manifestUrl = "http://nea-live/man1.mpd";
    sessInfo.channelId = "0113";
    sessInfo.tracks = {
        {ipp2::StreamType::video, 2, "hvc1_1400000=10000", 1400000},
        {ipp2::StreamType::video, 2, "hvc1_3300000=10001", 3300000},
        {ipp2::StreamType::video, 2, "hvc1_15000000=10002", 15000000},
        {ipp2::StreamType::audio, 1, "mp4a_128000=20001", 128000}
    };

    auto const tracks = mapper.getMapping(sessInfo);
    ASSERT_EQ(tracks.size(), 2);

    std::vector<std::string> const expIps = {"232.150.100.12", "232.150.100.13"};
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        ASSERT_EQ(tracks[i].mcGroups.at(ipp2::IpFamily::v4), ipp2::IpAddress{expIps[i]});
    }
}

} // namespace ut
} // namespace mcast
