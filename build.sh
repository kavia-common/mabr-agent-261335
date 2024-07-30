#!/bin/bash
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

THIS_DIR="$(realpath $(dirname $0))"
BUILD_DIR=${THIS_DIR}/build-pc

if test -d ${BUILD_DIR} ; then
    echo "${BUILD_DIR} already exist" >&2
    rm -rf ${BUILD_DIR}
fi
mkdir -p ${BUILD_DIR}
cd ${BUILD_DIR}


REPO=${HOME}/.local/repo
mkdir -p ${REPO}
pushd ${REPO}
    if ! test -d googletest ; then
        git clone https://github.com/google/googletest.git
    else
        pushd googletest
        # git fetch origin
        popd
    fi
popd

OPTIONS=""
OPTIONS="${OPTIONS} -DENABLE_AS=ON"
OPTIONS="${OPTIONS} -DLOCAL_GIT_REPO=${REPO}"

if ! cmake ${OPTIONS} ${THIS_DIR} ; then
    exit 1
fi
make -j8
