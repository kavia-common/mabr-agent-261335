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

#include "ipp2/clients/IpAddress.h"
#include <sys/socket.h>

namespace mcast {
namespace streamer {

class UdpSocket final
{
  public:
    UdpSocket(ipp2::IpAddress const& mcastGroup);
    ~UdpSocket();

    void send(char const* data, size_t size);

  private:
    int handle;
    sockaddr_storage sockaddr;
};

} // namespace streamer
} // namespace mcast
