// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Whether an address is that of this machine, or of one on the same network. With IPv6
// those have addresses that look like any other on the internet, so only the routes of
// this machine can tell. Include WinSock2.h before windows.h.

#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include <cstring>

#pragma comment(lib, "iphlpapi.lib")

namespace Microsoft::Terminal::Network
{
    // Whether a route goes straight to the machine and not by way of a router. A VPN
    // may say that of large parts of the internet, and those are not next door.
    inline bool NextDoor(const MIB_IPFORWARD_ROW2& route)
    {
        const auto v6 = route.NextHop.si_family == AF_INET6;
        const auto direct = v6 ? IN6_IS_ADDR_UNSPECIFIED(&route.NextHop.Ipv6.sin6_addr) != 0 : route.NextHop.Ipv4.sin_addr.s_addr == 0;
        return direct && route.DestinationPrefix.PrefixLength >= (v6 ? 48 : 16);
    }

    inline bool IsNeighbour(const sockaddr* address)
    {
        SOCKADDR_INET to{};
        if (address->sa_family == AF_INET6)
        {
            std::memcpy(&to.Ipv6, address, sizeof(to.Ipv6));
        }
        else
        {
            std::memcpy(&to.Ipv4, address, sizeof(to.Ipv4));
        }
        MIB_IPFORWARD_ROW2 route{};
        SOCKADDR_INET from{};
        // Without a route there is nobody to reach.
        return GetBestRoute2(nullptr, 0, nullptr, &to, 0, &route, &from) == NO_ERROR && NextDoor(route);
    }
}
