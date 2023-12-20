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

project(mabr-agent)

option(BUILD_PC "Option to build sources on a desktop machine" ON)

if(BUILD_PC)
  add_definitions("-DBUILD_PC=1")
endif()

#
# Extra compiler / linker options
#
IF(CMAKE_COMPILER_IS_GNUCC)
    SET(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wextra -Wreorder -Wformat=2")
ENDIF(CMAKE_COMPILER_IS_GNUCC)
IF(CMAKE_COMPILER_IS_GNUCXX)
    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wextra -Wreorder -Wformat=2")
ENDIF(CMAKE_COMPILER_IS_GNUCXX)

set(CMAKE_CXX_STANDARD 14)
SET(CMAKE_BUILD_TYPE DEBUG)
set(CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH};${CMAKE_CURRENT_SOURCE_DIR}/../../websocket-ipplayer2-utils/cmake/modules" )

#
# Packages to use
#
find_package(PkgConfig REQUIRED)
find_package(MabrApi REQUIRED CONFIG)
find_package(Ipp2Api REQUIRED CONFIG)
find_package(Ipp2Utils REQUIRED CONFIG)

if(NOT BUILD_PC)
    find_package(RdkLogger REQUIRED)
    set (AGENT_LINK_LIBRARIES ${LIBRDKLOGGER_LIBRARIES})
endif(NOT BUILD_PC)

set(AGENT_SOURCES
    FileReceiver.cpp
    FileRepairer.cpp
    FileWrapper.cpp
    LiveCatalogParser.cpp
    MabrAgent.cpp
    MabrMgr.cpp
    MabrReporter.cpp
    McastCache.cpp
    McastMapper.cpp
    McastSession.cpp
    MsyncParser.cpp
    PlaybackSession.cpp
    RtpParser.cpp
    SocketSrc.cpp
    SourceMonitor.cpp
    SourcesMgr.cpp
    Types.cpp
)

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

add_executable(${PROJECT_NAME} main.cpp)

set_property(TARGET ${PROJECT_NAME} PROPERTY CXX_STANDARD 14)

set(AGENT_LINK_LIBRARIES
    ${AGENT_LINK_LIBRARIES}
    MabrApi::mabrapi
    Ipp2Api::ipp2api
    Ipp2Utils::ipp2utils
    ${LIBRDKLOGGER_LIBRARIES}
)

if(ENABLE_TESTS)
    add_library(mabr STATIC ${AGENT_SOURCES})
    target_link_libraries(mabr PUBLIC ${AGENT_LINK_LIBRARIES})
    target_link_libraries(${PROJECT_NAME} mabr)
else(ENABLE_TESTS)
    target_sources(${PROJECT_NAME} PRIVATE ${AGENT_SOURCES})
    target_link_libraries(${PROJECT_NAME} ${AGENT_LINK_LIBRARIES})
endif(ENABLE_TESTS)

# Install rules
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
    PUBLIC_HEADER DESTINATION include
)
