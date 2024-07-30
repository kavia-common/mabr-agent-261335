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

#include "FileReceiver.h"
#include "LiveCatalogParser.h"
#include "SourcesMgr.h"
#include "Types.h"
#include "ipp2/Properties.h"
#include "ipp2/Timer.h"
#include "ipp2/clients/IpAddress.h"
#include <mutex>

namespace mcast {

class MapperListener
{
  public:
    virtual ~MapperListener() = default;

    virtual void onMappingUpdated() = 0;
};

class McastMapper final : public FileListener, public SourceStateListener
{
  public:
    McastMapper(ipp2::Properties const& cfg, MapperListener& _mapperLstnr);
    McastMapper(ipp2::Properties const& cfg, Channels const& _channels);
    ~McastMapper();

    bool mappingAvailable() const;
    McastTracks getMapping(SessionInfo const& sessInfo) const;
    ipp2::IpAddress getAnyGroup(ipp2::IpFamily ipFamily) const;

  private:
    void limitMcastTracks(McastTracks& mcastTracks) const;

    void joinNextCtrlChannel();
    void onCtrlChMonitorTimeout(int timeoutId);

    void onFileStarted(FileWrapper const& file) override;
    void onFileReceived(FileWrapperPtr file) override;
    void onFileInvalid() override;

    void onSourceReactivated(ipp2::IpAddress const& source) override;

    void printChannels() const;

  private:
    MapperListener* mapperLstnr{};

    ipp2::Properties const config;

    ipp2::McastAddresses const ctrlChannels;
    ipp2::McastAddresses::const_iterator currCtrlChIt;
    SourcesMgr ctrlChSrcMgr;
    FileRcvUptr ctrlChRcv;

    ipp2::Timer ctrlChMonitor;

    Channels channels;      // channels sorted by channel id and then by IP family (ipv6 goes first)
    std::uint32_t channelsVersion{};
    std::mutex mutable channelsMtx;
};

} // namespace mcast
