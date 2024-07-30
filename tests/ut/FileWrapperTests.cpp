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
#include "FileWrapper.h"
#include "ipp2/Logger.h"

namespace mcast {

bool operator==(FileChunk const& f1, FileChunk const& f2)
{
    return f1.offset == f2.offset && f1.size == f2.size;
}

namespace ut {

namespace {
DEFINE_DEFAULT_CAT("MABR.TEST.FILEWR");
} // namespace


TEST(FileWrapper, AppendReorderedPackets)
{
    using MissingChunks = std::list<FileChunk>;
    std::string testData{"aabbccddee"};

    FileWrapper file{ipp::logger::DebugCtx{defaultCat, ""}, 1, "mcastGroupIp", {}, {}};
    file.init(1, "path", 100, 10, FileType::segment, {});
    file.append(testData.data(), testData.size(), 0);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{}));
    file.append(testData.data(), testData.size(), 40);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{10, 30}}));
    file.append(testData.data(), testData.size(), 20);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{10, 10}, {30, 10}}));
    file.append(testData.data(), testData.size(), 10);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{30, 10}}));
    file.append(testData.data(), testData.size(), 80);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{30, 10}, {50, 30}}));
    file.append(testData.data(), testData.size(), 50);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{30, 10}, {60, 20}}));
    file.append(testData.data(), testData.size(), 70);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{30, 10}, {60, 10}}));
    file.append(testData.data(), testData.size(), 30);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{60, 10}}));
    file.append(testData.data(), testData.size(), 60);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{}));
    file.complete();
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{90, 10}}));
}

// @remarks Related ticket: ARRISEOS-43699
TEST(FileWrapper, AppendDelayedAndDuplicatedPackets)
{
    using MissingChunks = std::list<FileChunk>;
    std::string testData{"aabbccddee"};

    FileWrapper file{ipp::logger::DebugCtx{defaultCat, ""}, 1, "mcastGroupIp", {}, {}};
    file.init(1, "path", 100, 10, FileType::segment, {});
    file.append(testData.data(), testData.size(), 0);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{}));
    file.append(testData.data(), testData.size(), 30);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{10, 20}}));

    // delayed packet
    file.append(testData.data(), testData.size(), 20);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{10, 10}}));
    // delayed and duplicated packet
    file.append(testData.data(), testData.size(), 0);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{10, 10}}));
    // another delayed and duplicated packet
    file.append(testData.data(), testData.size(), 20);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{{10, 10}}));
    // delayed packet
    file.append(testData.data(), testData.size(), 10);
    ASSERT_EQ(file.getMissingChunks(), (MissingChunks{}));

    // delayed and duplicated packet again - root cause of failing assert in ARRISEOS-43699
    file.append(testData.data(), testData.size(), 20);
}

} // namespace ut
} // namespace mcast
