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

#pragma once

#include "FileWrapper.h"
#include "ipp2/clients/CurlClient.h"
#include "ipp2/clients/Url.h"
#include <atomic>
#include <mutex>

namespace mcast {

class FileRepairer final : public ipp2::CurlListener
{
  public:
    FileRepairer(ipp2::Properties const& cfg);

    void updateRedirection(ipp2::Redirection const& redirect);

    // @return: true if file needed repairing and repair was successful
    bool repair(FileWrapper& file);

    void stop();

  private:
    bool onHeader(char const* data, size_t size) override;
    bool onData(char const* data, size_t size) override;
    void clearData() override;
    bool continueDownload() override;

  private:
    std::unique_ptr<ipp2::CurlClient> curl;
    std::atomic<bool> stopDownload{false};

    bool multipartRangeRequestInProgress{};
    std::string multipartBoundary;
    DataBuffer headerBuffer;
    DataBuffer dataBuffer;

    std::string const ucSource;        // see SessionInfo for details
    ipp2::Redirection redirection;
    std::mutex mtx;
};

} // namespace mcast
