#
# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2018 Liberty Global B.V.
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

cmake_minimum_required(VERSION 3.4)

project(mabr)

option(BUILD_PC "Option to build sources on a desktop machine" ON)
option(ENABLE_TESTS "Enable tests" ON)

if(BUILD_PC)
  add_definitions("-DBUILD_PC=1")

  # Wno-unused-function - to prevent false positive warnings for functions used by templated code
  # Wno-unused-parameter - to turn off numerous warnings that have mostly aesthetic meaning
  # Wno-parentheses - the parentheses warning is more like a matter of preference
  # Wno-mismatched-tags - produces a minor warning applicable only for Microsoft C++ ABI
  add_compile_options(
    -Wall
    -Wno-unused-function
    -Wno-unused-parameter
    -Wno-parentheses
    -Wno-mismatched-tags
    -Werror
  )
endif()

if(ENABLE_TESTS)
  add_definitions("-DENABLE_TESTS=1")
endif()

#
# Search Path
#
set(CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH};${CMAKE_CURRENT_SOURCE_DIR}/../websocket-ipplayer2-utils/cmake/modules" )

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../websocket-ipplayer2-utils/src)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../websocket-ipplayer2-utils ${CMAKE_CURRENT_BINARY_DIR}/websocket-ipplayer2-utils)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../websocket-ipplayer2-api ${CMAKE_CURRENT_BINARY_DIR}/websocket-ipplayer2-api)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/../websocket-ipplayer2-api/src)

add_subdirectory(agent-api)
include_directories(agent-api)

add_library(MabrApi::mabrapi ALIAS mabrapi)
add_library(Ipp2Api::ipp2api ALIAS ipp2api)
add_library(Ipp2Utils::ipp2utils ALIAS ipp2utils)

add_subdirectory(agent)
if(ENABLE_TESTS)
  add_subdirectory(tests)
endif()
