#
# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2023 Liberty Global Service B.V.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

project(msync-streamer)

cmake_minimum_required(VERSION 3.2)

set(CMAKE_CXX_STANDARD 14)
SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wextra -Werror -Wformat=2")
SET(CMAKE_BUILD_TYPE DEBUG)

find_package(ZLIB)

set(STREAMER_SOURCES
    ../../agent/Types.cpp
    ../../agent/SocketSrc.cpp
    main.cpp
    FileDownloader.cpp
    ManifestDownloader.cpp
    McastStreamer.cpp
    MsyncWriter.cpp
    Packet.cpp
    PacketMangler.cpp
    RtpWriter.cpp
    FileStreamer.cpp
    UdpSocket.cpp
)

add_subdirectory(mpd-parser)
include_directories(${CMAKE_SOURCE_DIR})

add_executable(${PROJECT_NAME} ${STREAMER_SOURCES})

set_property(TARGET ${PROJECT_NAME} PROPERTY CXX_STANDARD 14)

target_link_libraries(${PROJECT_NAME} PUBLIC
    mabrmpdparser
    ZLIB::ZLIB
    ipp2api
    Ipp2Utils::ipp2utils
)

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
    PUBLIC_HEADER DESTINATION include
)
