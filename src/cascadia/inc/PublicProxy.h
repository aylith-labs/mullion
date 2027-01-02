// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a browser asks a proxy for, and whether it gets it. A page that a program on another
// machine placed between the lines of the output may load addresses that are the same
// everywhere, and none on this computer or its network. The name is looked up by whoever
// connects, so the browser can't be the one to check: see doc/inline-pages.md.

#pragma once

#include "RichPlacement.h"

namespace Microsoft::Terminal::PublicProxy
{
    struct Request
    {
        // Only a connection, for https and web sockets. Otherwise `head` is what to send on.
        bool tunnel = false;
        // An IPv6 address keeps its brackets.
        std::wstring host;
        uint16_t port = 0;
        std::string head;

        bool operator==(const Request&) const = default;
    };

    // `head` ends with the empty line. What comes after it is not looked at, and has to be
    // sent on as it is.
    inline std::optional<Request> ReadHead(const std::string_view head)
    {
        static constexpr std::string_view newline{ "\r\n" };
        if (!head.ends_with("\r\n\r\n") || head.find('\0') != head.npos)
        {
            return std::nullopt;
        }
        const auto first = head.substr(0, head.find(newline));
        const auto space = first.find(' ');
        const auto last = first.rfind(' ');
        if (space == first.npos || space == 0 || last == space || !first.substr(last + 1).starts_with("HTTP/1."))
        {
            return std::nullopt;
        }
        const auto method = first.substr(0, space);
        auto target = first.substr(space + 1, last - space - 1);
        if (std::ranges::any_of(target, [](const char c) { return c <= ' ' || c >= 0x7f || c == '\\'; }))
        {
            return std::nullopt;
        }

        Request request;
        request.tunnel = method == "CONNECT";
        std::string_view path{ "/" };
        auto authority = target;
        if (!request.tunnel)
        {
            static constexpr std::string_view scheme{ "http://" };
            if (!til::starts_with_insensitive_ascii(target, scheme))
            {
                return std::nullopt;
            }
            target.remove_prefix(scheme.size());
            const auto end = std::min(target.find_first_of("/?#"), target.size());
            authority = target.substr(0, end);
            path = target.substr(end);
        }

        const auto bracket = authority.find(']');
        const auto colon = authority.find(':', bracket == authority.npos ? 0 : bracket);
        const auto host = authority.substr(0, colon);
        const auto port = colon == authority.npos ? std::string_view{} : authority.substr(colon + 1);
        if (host.empty() || host.find('@') != host.npos || port.find_first_not_of("0123456789") != port.npos || port.size() > 5 || (request.tunnel && port.empty()))
        {
            return std::nullopt;
        }
        auto number = 0;
        for (const auto c : port)
        {
            number = number * 10 + (c - '0');
        }
        number = port.empty() ? 80 : number;
        if (number < 1 || number > 65535)
        {
            return std::nullopt;
        }
        request.port = gsl::narrow_cast<uint16_t>(number);
        request.host = til::u8u16(host);

        if (!request.tunnel)
        {
            request.head.append(method).append(" ").append(path.starts_with('/') ? "" : "/").append(path).append(" HTTP/1.1\r\n");
            // One request for each connection: the next one may be for another machine.
            auto rest = head.substr(first.size() + newline.size());
            while (!rest.empty())
            {
                const auto line = rest.substr(0, rest.find(newline));
                rest.remove_prefix(line.size() + newline.size());
                static constexpr std::array<std::string_view, 4> ours{ "connection:", "proxy-connection:", "proxy-authorization:", "keep-alive:" };
                if (!line.empty() && std::ranges::none_of(ours, [&](const auto name) { return til::starts_with_insensitive_ascii(line, name); }))
                {
                    request.head.append(line).append(newline);
                }
            }
            request.head.append("Connection: close\r\n\r\n");
        }
        return request;
    }

    // Starts it when it isn't there yet, and says on which port of this computer it listens.
    // 0 when it can't. In PublicProxy.cpp.
    uint16_t Port();
}
