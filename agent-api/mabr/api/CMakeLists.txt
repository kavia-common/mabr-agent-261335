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

set(MABR_API_SOURCES
    MabrProperties.cpp
)

set(MABR_API_HEADERS
    MabrProperties.h
)

set(MABR_API_LIBNAME mabrapi)
add_library(${MABR_API_LIBNAME} STATIC ${MABR_API_SOURCES})
target_compile_options(${MABR_API_LIBNAME} PUBLIC "-fPIC")

install(TARGETS ${MABR_API_LIBNAME}
    EXPORT "${TARGETS_EXPORT_NAME}"
    LIBRARY DESTINATION "lib"
    ARCHIVE DESTINATION "lib"
    INCLUDES DESTINATION "include"
    )

install(FILES ${MABR_API_HEADERS} DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/mabr/api")
