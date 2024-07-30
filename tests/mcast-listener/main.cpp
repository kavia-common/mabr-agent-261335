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
#include <arpa/inet.h>
#include <cstring>
#include <map>
#include <string>
#include <sys/socket.h>
#include <tuple>
#include <vector>


namespace {

auto const npo1HdVid = std::string{"239.150.100.5"};
auto const npo1HdAud = std::string{"239.150.100.6"};
auto const eurosport1HdVid = std::string{"239.150.100.9"};
auto const eurosport1HdAud = std::string{"239.150.100.10"};
auto const mcastPort = 5050;
auto const bke200Src = std::string{"10.15.254.135"};

using GroupData = std::tuple<std::string /*source*/, std::string /*group*/, int /*port*/>;
std::map<std::string, GroupData> channels = {
    {"npo1HDvid", GroupData{bke200Src, npo1HdVid, mcastPort}},
    {"npo1HDaud", GroupData{bke200Src, npo1HdAud, mcastPort}},
    {"euro1HDvid", GroupData{bke200Src, eurosport1HdVid, mcastPort}},
    {"euro1HDaud", GroupData{bke200Src, eurosport1HdAud, mcastPort}},
};

}


void displayHelp()
{
    printf("Usage:\n");
    printf("    mcast-listener [options]\n\n");
    printf("Options:\n");
    printf("    -g <source@group:port>     join specified multicast group\n");
    printf("    -c <channel>               join one of predefined channels from Broadpeak streamer\n");
    printf("                               (available channels: npo1HDvid, npo1HDaud)\n\n");
}

int main(int argc, char* argv[])
{
    if (argc < 2 || argc % 2 != 1 || (argc >= 2 && std::string{argv[1]}.find("help") != std::string::npos)) {
        displayHelp();
        return 1;
    }

    auto const useGroup = std::string{argv[1]}.find("-g") != std::string::npos;
    auto const useChannel = std::string{argv[1]}.find("-c") != std::string::npos;

    std::string source, group;
    int port{};

    if (useGroup) {
        auto const mcastData = std::string{argv[2]};
        auto const it1 = mcastData.find('@');
        auto const it2 = mcastData.rfind(':');
        if (it1 == std::string::npos || it2 == std::string::npos) {
            printf("ERROR: invalid option\n");
            return 1;
        }

        source = mcastData.substr(0, it1);
        group = mcastData.substr(it1 + 1, it2 - it1 - 1);
        port = atoi(mcastData.substr(it2 + 1).data());
    } else if (useChannel) {
        auto const channel = std::string{argv[2]};
        auto it = channels.find(channel);
        if (it != channels.end()) {
            std::tie(source, group, port) = it->second;
        } else {
            printf("ERROR: unknown channel: %s\n", channel.c_str());
            return 1;
        }
    } else {
        printf("ERROR: unknown option\n");
        return 1;
    }

    printf("Starting multicast listener for %s@%s:%d\n", source.data(), group.data(), port);


    auto const sockFd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockFd < 0) {
        printf("ERROR: socket failed: %s\n", std::strerror(errno));
        return 1;
    }

    int enable = 1;
    if (setsockopt(sockFd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int)) < 0){
       printf("ERROR: setsockopt (SO_REUSEADDR) failed: %s\n", std::strerror(errno));
       return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(sockFd, (struct sockaddr*) &addr, sizeof(addr)) < 0) {
        printf("ERROR: bind failed: %s\n", std::strerror(errno));
        return 1;
    }

    // join SSM group
    struct ip_mreq_source ssmInfo;
    ssmInfo.imr_multiaddr.s_addr = inet_addr(group.data());
    ssmInfo.imr_sourceaddr.s_addr = inet_addr(source.data());
    ssmInfo.imr_interface.s_addr = htonl(INADDR_ANY);

    if (setsockopt(sockFd, IPPROTO_IP, IP_ADD_SOURCE_MEMBERSHIP, (char*) &ssmInfo, sizeof(ssmInfo)) < 0) {
        printf("ERROR: setsockopt (IP_ADD_SOURCE_MEMBERSHIP) failed: %s\n", std::strerror(errno));
        return 1;
    }

    printf("waiting for multicast data...\n");
    while (1) {
        static const int bufferSize = 1500;
        auto rcvData = std::vector<char>(bufferSize);
        int bytesRead = ::recv(sockFd, rcvData.data(), rcvData.capacity(), 0);
        if (bytesRead < 0) {
            printf("ERROR: receiver failed: %s\n", std::strerror(errno));
            return 1;
        }
        printf("received data of size: %d\n", bytesRead);
     }

    return 0;
}
