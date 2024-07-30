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

#include "SocketSrc.h"
#include "ipp2/StringUtils.h"
#include <cstring>
#include <netinet/in.h>
#include <unistd.h>

namespace mcast {

namespace {
int const invalidHandle = -1;

// default size of a buffer used for reading socket data, based on standard MTU value
constexpr std::size_t packetSize = 1500;

int getProtocolLevel(int ipFamily)
{
    return ipFamily == AF_INET ? SOL_IP : SOL_IPV6;
}

}

class ISocketSrc
{
  public:
    virtual ~ISocketSrc() = default;

    virtual bool join(int hdl) = 0;
    virtual bool leave(int hdl) = 0;
    virtual int getIpFamily() const = 0;
};

class SocketSrcSsm final : public ISocketSrc
{
  public:
    SocketSrcSsm(ipp2::McastAddress const& mcGroup)
    {
        //no need to set interface in group_source_req struct because 0 will choose default one
        // see https://litux.nl/mirror/unixnetworkprogramming/0131411551_ch21lev1sec6.html
        memset(&mcgroup, 0, sizeof(mcgroup));

        mcGroup.source.toSockAddr(mcgroup.gsr_source);
        mcGroup.group.toSockAddr(mcgroup.gsr_group);
    }

    bool join(int hdl) override
    {
        // join SSM (source specific multicast) group
        return setsockopt(hdl, getProtocolLevel(getIpFamily()), MCAST_JOIN_SOURCE_GROUP, &mcgroup, sizeof(mcgroup)) == 0;
    }

    bool leave(int hdl) override
    {
        return setsockopt(hdl, getProtocolLevel(getIpFamily()), MCAST_LEAVE_SOURCE_GROUP, &mcgroup, sizeof(mcgroup)) == 0;
    }

    int getIpFamily() const override
    {
        return mcgroup.gsr_group.ss_family;
    }

  private:
    group_source_req mcgroup;
};

class SocketSrcNoSsm final : public ISocketSrc
{
  public:
    SocketSrcNoSsm(ipp2::IpAddress const& mcGroup)
    {
        memset(&mcgroup, 0, sizeof(mcgroup));

        mcGroup.toSockAddr(mcgroup.gr_group);
    }

    bool join(int hdl) override
    {
        return setsockopt(hdl, getProtocolLevel(getIpFamily()), MCAST_JOIN_GROUP, &mcgroup, sizeof(mcgroup)) == 0;
    }

    bool leave(int hdl) override
    {
        return setsockopt(hdl, getProtocolLevel(getIpFamily()), MCAST_LEAVE_GROUP, &mcgroup, sizeof(mcgroup)) == 0;
    }

    int getIpFamily() const override
    {
        return mcgroup.gr_group.ss_family;
    }

  private:
    group_req mcgroup;
};

SocketSrc::SocketSrc(ipp::logger::DebugCtx const& _dbgCtx, ipp2::McastAddress const& _mcGroup)
    : dbgCtx{_dbgCtx}
    , mcGroup{_mcGroup}
{
    if (mcGroup.source.valid()) {
        sockSrc = std::make_unique<SocketSrcSsm>(mcGroup);
    } else {
        sockSrc = std::make_unique<SocketSrcNoSsm>(mcGroup.group);
    }

    log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "joining group: " << mcGroup);

    if((hdl = socket(sockSrc->getIpFamily(), SOCK_DGRAM, IPPROTO_UDP)) < 0) {
        throw std::runtime_error{ipp2::to_string("socket creating failed: ", std::strerror(errno))};
    }

    // allow multiple sockets to use the same PORT number
    int enable = 1;
    if (setsockopt(hdl, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) < 0) {
        throw std::runtime_error{ipp2::to_string("setsockopt (SO_REUSEADDR) failed: ", std::strerror(errno))};
    }

    // bind to a group address so that 'lsof -i -P -n' shows "UDP 239.150.100.9:5050" instead of UDP "*:5050"
    sockaddr_storage addr;
    mcGroup.group.toSockAddr(addr);
    if (bind(hdl, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        throw std::runtime_error{ipp2::to_string("bind failed: ", std::strerror(errno))};
    }

    if (!sockSrc->join(hdl)) {
        throw std::runtime_error{ipp2::to_string("multicast join failed: ", std::strerror(errno))};
    }
}

SocketSrc::~SocketSrc()
{
    if (hdl != invalidHandle) {
        ::close(hdl);
    }
}

DataBuffer SocketSrc::recv()
{
    DataBuffer rcvData;
    rcvData.resize(packetSize);
    auto const bytesRead = ::recv(hdl, &rcvData[0], rcvData.capacity(), 0);
    if (bytesRead > 0) {
        rcvData.resize(bytesRead);
    } else {
        rcvData.clear();
    }
    return rcvData;
}

void SocketSrc::shutdown()
{
    log_cat_debug(dbgCtx.cat, dbgCtx.ctx << "leaving group: " << mcGroup);

    // leave multicast group
    if (!sockSrc->leave(hdl)) {
        log_cat_error(dbgCtx.cat, dbgCtx.ctx << "multicast leave failed: " << std::strerror(errno));
    }

    // stop waiting for data
    // TODO : shutdown on UDP socket returns ENOTCONN,
    //          it does the job - blocking recv is interrupted,
    //          although solution based on pselect could be more proper here (to investigate)
    auto const ret = ::shutdown(hdl, SHUT_RDWR);
    if (ret < 0 && errno != ENOTCONN) {
        log_cat_error(dbgCtx.cat, dbgCtx.ctx << "socket shutdown failed: " << std::strerror(errno));
    }
}

} // namespace mcast
