// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <WinSock2.h>
#include <WS2tcpip.h>
// Again: only after those two it has something for a socket.
#include <wil/resource.h>

#include <atomic>
#include <thread>

#include <NextDoor.h>
#include <PublicProxy.h>

#pragma comment(lib, "ws2_32.lib")

using namespace ::Microsoft::Terminal;

namespace
{
    constexpr size_t MaxHead = 128 * 1024;
    constexpr int HeadTime = 30'000; // milliseconds
    constexpr int ConnectTime = 8'000;
    // For what is still on its way when one end is done.
    constexpr int RestTime = 30'000;
    // A browser has no more than 32 to one proxy, and as many again for web sockets.
    constexpr int MostConnections = 128;
    std::atomic<int> connections{ 0 };

    void sendAll(const SOCKET to, std::string_view bytes)
    {
        while (!bytes.empty())
        {
            const auto sent = send(to, bytes.data(), gsl::narrow_cast<int>(std::min<size_t>(bytes.size(), 1 << 20)), 0);
            THROW_LAST_ERROR_IF(sent <= 0);
            bytes.remove_prefix(sent);
        }
    }

    void refuse(const SOCKET client, const std::string_view status)
    {
        sendAll(client, fmt::format("HTTP/1.1 {}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", status));
        shutdown(client, SD_SEND);
    }

    bool isPublic(const addrinfoexW& address)
    {
        if ((address.ai_family == AF_INET || address.ai_family == AF_INET6) && Network::IsNeighbour(address.ai_addr))
        {
            return false;
        }
        if (address.ai_family == AF_INET)
        {
            return !RichPlacement::IsLocalV4(ntohl(reinterpret_cast<const sockaddr_in*>(address.ai_addr)->sin_addr.s_addr));
        }
        if (address.ai_family == AF_INET6)
        {
            const auto& bytes = reinterpret_cast<const sockaddr_in6*>(address.ai_addr)->sin6_addr.u.Word;
            RichPlacement::AddressV6 parts{};
            std::ranges::transform(bytes, parts.begin(), [](const auto word) { return ntohs(word); });
            return !RichPlacement::IsLocalV6(parts);
        }
        return false;
    }

    wil::unique_socket tryConnect(const addrinfoexW& address)
    {
        wil::unique_socket server{ WSASocketW(address.ai_family, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT) };
        if (!server)
        {
            return {};
        }
        u_long waits = 1;
        ioctlsocket(server.get(), FIONBIO, &waits);
        connect(server.get(), address.ai_addr, gsl::narrow_cast<int>(address.ai_addrlen));
        WSAPOLLFD poll{ server.get(), POLLOUT };
        if (WSAPoll(&poll, 1, ConnectTime) != 1 || (poll.revents & (POLLERR | POLLHUP)) || !(poll.revents & POLLOUT))
        {
            return {};
        }
        waits = 0;
        ioctlsocket(server.get(), FIONBIO, &waits);
        // One that takes nothing any more, while the page has long gone.
        const DWORD longest = RestTime;
        setsockopt(server.get(), SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&longest), sizeof(longest));
        return server;
    }

    // Carries bytes both ways. A browser that closes its end wants no more of it. A server
    // that does may have asked for that, and what the browser still sends goes nowhere.
    void relay(const SOCKET client, const SOCKET server)
    {
        std::vector<char> buffer(64 * 1024);
        std::array<WSAPOLLFD, 2> polls{ { { client, POLLIN }, { server, POLLIN } } };
        while (polls[0].fd != INVALID_SOCKET)
        {
            // With both ends open it may be quiet for hours.
            const auto ready = WSAPoll(polls.data(), gsl::narrow_cast<ULONG>(polls.size()), polls[1].fd == INVALID_SOCKET ? RestTime : -1);
            THROW_LAST_ERROR_IF(ready < 0);
            if (ready == 0)
            {
                return;
            }
            for (size_t i = 0; i < polls.size(); i++)
            {
                auto& from = polls.at(i);
                if (from.fd == INVALID_SOCKET || !from.revents)
                {
                    continue;
                }
                const auto to = i == 0 ? server : client;
                const auto got = recv(from.fd, buffer.data(), gsl::narrow_cast<int>(buffer.size()), 0);
                THROW_LAST_ERROR_IF(got < 0);
                if (got == 0)
                {
                    shutdown(to, SD_SEND);
                    from.fd = INVALID_SOCKET;
                    continue;
                }
                sendAll(to, { buffer.data(), gsl::narrow_cast<size_t>(got) });
            }
        }
    }

    void serve(const SOCKET client)
    {
        std::string received;
        size_t end = std::string::npos;
        while (end == std::string::npos)
        {
            std::array<char, 8192> buffer;
            WSAPOLLFD poll{ client, POLLIN };
            if (received.size() > MaxHead || WSAPoll(&poll, 1, HeadTime) != 1)
            {
                return;
            }
            const auto got = recv(client, buffer.data(), gsl::narrow_cast<int>(buffer.size()), 0);
            if (got <= 0)
            {
                return;
            }
            received.append(buffer.data(), got);
            end = received.find("\r\n\r\n");
        }
        end += 4;

        const auto request = PublicProxy::ReadHead(std::string_view{ received }.substr(0, end));
        if (!request)
        {
            refuse(client, "400 Bad Request");
            return;
        }
        if (RichPlacement::IsLocalHost(request->host))
        {
            refuse(client, "403 Forbidden");
            return;
        }

        auto name = request->host;
        if (name.starts_with(L'['))
        {
            name = name.substr(1, name.size() - 2);
        }
        ADDRINFOEXW hints{};
        hints.ai_flags = AI_ADDRCONFIG;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        ADDRINFOEXW* found = nullptr;
        if (GetAddrInfoExW(name.c_str(), std::to_wstring(request->port).c_str(), NS_ALL, nullptr, &hints, &found, nullptr, nullptr, nullptr, nullptr) != NO_ERROR)
        {
            refuse(client, "502 Bad Gateway");
            return;
        }
        const auto freeFound = wil::scope_exit([&]() { FreeAddrInfoExW(found); });

        // The address that was looked at is the one that is connected to. A name that leads
        // somewhere else the next time changes nothing.
        wil::unique_socket server;
        auto any = false;
        for (const auto* address = found; address && !server; address = address->ai_next)
        {
            if (isPublic(*address))
            {
                any = true;
                server = tryConnect(*address);
            }
        }
        if (!server)
        {
            refuse(client, any ? "502 Bad Gateway" : "403 Forbidden");
            return;
        }

        if (request->tunnel)
        {
            sendAll(client, "HTTP/1.1 200 Connection Established\r\n\r\n");
        }
        else
        {
            sendAll(server.get(), request->head);
        }
        sendAll(server.get(), std::string_view{ received }.substr(end));
        relay(client, server.get());
    }

    uint16_t start()
    try
    {
        WSADATA data{};
        THROW_IF_WIN32_ERROR(WSAStartup(MAKEWORD(2, 2), &data));

        wil::unique_socket listener{ WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT) };
        THROW_LAST_ERROR_IF(!listener);
        BOOL yes = TRUE;
        THROW_LAST_ERROR_IF(setsockopt(listener.get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof(yes)) != 0);
        sockaddr_in here{};
        here.sin_family = AF_INET;
        here.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        THROW_LAST_ERROR_IF(bind(listener.get(), reinterpret_cast<const sockaddr*>(&here), sizeof(here)) != 0);
        THROW_LAST_ERROR_IF(listen(listener.get(), SOMAXCONN) != 0);
        int size = sizeof(here);
        THROW_LAST_ERROR_IF(getsockname(listener.get(), reinterpret_cast<sockaddr*>(&here), &size) != 0);

        std::thread{ [listener = std::move(listener)]() {
            while (true)
            {
                wil::unique_socket client{ accept(listener.get(), nullptr, nullptr) };
                if (!client)
                {
                    // One that gave up before it was its turn.
                    Sleep(10);
                    continue;
                }
                if (connections >= MostConnections)
                {
                    continue;
                }
                connections++;
                auto done = wil::scope_exit([]() { connections--; });
                try
                {
                    std::thread{ [client = std::move(client), done = std::move(done)]() {
                        try
                        {
                            serve(client.get());
                        }
                        CATCH_LOG()
                    } }.detach();
                }
                CATCH_LOG()
            }
        } }.detach();
        return ntohs(here.sin_port);
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return 0;
    }
}

uint16_t Microsoft::Terminal::PublicProxy::Port()
{
    static const auto port = start();
    return port;
}
