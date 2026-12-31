// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Asks a web page what it is, for a link somebody points at in the terminal.
//
// WinHTTP rather than the WinRT HttpClient: it can be told which address to connect
// to for a name (WINHTTP_OPTION_RESOLUTION_HOSTNAME), and HttpClient cannot. That is
// what makes the check of an address mean something: the machine that was checked is
// the machine that gets the request, even when the name is answered differently the
// second time.
//
// What is never sent: cookies, a name and password, a Windows sign-in, a client
// certificate, a referrer, the part after "#". Proxies are not used, because a proxy
// would look the name up again. On a network that needs one, nothing is shown.
//
// Windows would send requests of its own while it checks a certificate: the
// certificate says where its issuer is found, so a site could name any machine on the
// user's network, and Windows signs in there. It is told not to. A site that leaves
// out an intermediate certificate shows nothing.

#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../inc/WebAddress.h"
#include "../inc/WebPageHead.h"

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "normaliz.lib")

#ifndef WINHTTP_OPTION_RESOLUTION_HOSTNAME
#define WINHTTP_OPTION_RESOLUTION_HOSTNAME 165
#endif

namespace Microsoft::Terminal::WebLinks
{
    struct Limits
    {
        std::chrono::milliseconds total{ 5000 };
        std::chrono::milliseconds connect{ 2000 };
        int redirects{ 5 };
        size_t page{ 384 * 1024 };
        size_t picture{ 3 * 1024 * 1024 };
        size_t icon{ 128 * 1024 };
        // An address that is a picture itself, and not one a page has next to its title.
        size_t file{ 8 * 1024 * 1024 };
    };

    enum class Outcome
    {
        Answered, // any status; see Reply::status
        OnNetwork, // the name leads to the user's own network, and nothing was sent
        NotAsked, // a redirect leads to Reply::address, which nobody said yes to
        Refused, // a rule here stopped it on the way
        NoAnswer
    };

    enum class Failure
    {
        None,
        TimedOut,
        NoSuchSite,
        Refused,
        Certificate,
        Other
    };

    enum class Want
    {
        Page,
        Picture
    };

    // What an answer is read as. Anything else is left unread, so nothing is downloaded that
    // cannot be shown.
    enum class Content
    {
        Html,
        Text,
        Picture,
        Other
    };

    // Goes by what the server calls it. A server that does not know a type sends it as
    // "application/octet-stream", or says nothing, and then the end of the name decides.
    inline Content ContentOf(const std::string_view type, const std::wstring_view path)
    {
        if (type == "text/html" || type == "application/xhtml+xml")
        {
            return Content::Html;
        }
        if (type == "image/svg+xml")
        {
            return Content::Text;
        }
        if (type.starts_with("image/"))
        {
            return Content::Picture;
        }
        static constexpr std::array<std::string_view, 15> texts{
            "application/json", "application/ld+json", "application/x-ndjson", "application/xml", "application/javascript", "application/x-javascript", "application/typescript", "application/yaml", "application/x-yaml", "application/toml", "application/sql", "application/x-sh", "application/x-httpd-php", "application/markdown", "application/x-powershell"
        };
        if (type.starts_with("text/") || type.ends_with("+json") || type.ends_with("+xml") || type.ends_with("+yaml") || std::find(texts.begin(), texts.end(), type) != texts.end())
        {
            return Content::Text;
        }
        if (!type.empty() && type != "application/octet-stream" && type != "binary/octet-stream")
        {
            return Content::Other;
        }
        const auto name = path.substr(path.find_last_of(L'/') + 1);
        const auto dot = name.find_last_of(L'.');
        const auto end = dot == name.npos ? std::wstring{} : details::LowerText(name.substr(dot + 1));
        static constexpr std::array<std::wstring_view, 27> ends{
            L"md", L"markdown", L"txt", L"log", L"json", L"jsonl", L"yaml", L"yml", L"toml", L"ini", L"csv", L"tsv", L"xml", L"diff", L"patch", L"ps1", L"sh", L"py", L"js", L"mjs", L"ts", L"tsx", L"css", L"rs", L"go", L"sql", L"cs"
        };
        return std::find(ends.begin(), ends.end(), end) != ends.end() ? Content::Text : Content::Other;
    }

    struct Reply
    {
        Outcome outcome{ Outcome::NoAnswer };
        Failure failure{ Failure::None }; // for NoAnswer
        Address address; // after redirects
        DWORD status{ 0 };
        std::string contentType; // lower case, without parameters
        std::string contentTypeFull;
        uint64_t length{ 0 }; // what the server says, 0 when it does not
        std::string body;
        bool cut{ false }; // there was more than the limit
    };

    namespace details
    {
        using Clock = std::chrono::steady_clock;

        inline DWORD Left(const Clock::time_point deadline)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            return left > 0 ? static_cast<DWORD>(left) : 0;
        }

        // Whether a route goes straight to the machine and not by way of a router. A VPN
        // may say that of large parts of the internet, and those are not next door.
        inline bool NextDoor(const MIB_IPFORWARD_ROW2& route)
        {
            const auto v6 = route.NextHop.si_family == AF_INET6;
            const auto direct = v6 ? IN6_IS_ADDR_UNSPECIFIED(&route.NextHop.Ipv6.sin6_addr) != 0 : route.NextHop.Ipv4.sin_addr.s_addr == 0;
            return direct && route.DestinationPrefix.PrefixLength >= (v6 ? 48 : 16);
        }

        // This machine, or one on the same network. With IPv6 those have addresses that
        // look like any other on the internet.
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

        struct Endpoint
        {
            std::wstring text; // "93.184.215.14"
            bool isPublic{ false };
            bool v6{ false };
        };

        // Why WinHTTP gave up.
        inline Failure FailureOf(const DWORD error)
        {
            switch (error)
            {
            case ERROR_WINHTTP_TIMEOUT:
                return Failure::TimedOut;
            case ERROR_WINHTTP_NAME_NOT_RESOLVED:
                return Failure::NoSuchSite;
            case ERROR_WINHTTP_CANNOT_CONNECT:
                return Failure::Refused;
            case ERROR_WINHTTP_SECURE_FAILURE:
            case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
            case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
            case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
            case ERROR_WINHTTP_SECURE_CERT_REVOKED:
            case ERROR_WINHTTP_SECURE_CERT_REV_FAILED:
            case ERROR_WINHTTP_SECURE_CERT_WRONG_USAGE:
            case ERROR_WINHTTP_SECURE_INVALID_CA:
            case ERROR_WINHTTP_SECURE_INVALID_CERT:
            case ERROR_WINHTTP_CLIENT_AUTH_CERT_NEEDED:
                return Failure::Certificate;
            default:
                return Failure::Other;
            }
        }

        // Every address the name has now. Empty when it has none, or in no time, and
        // `why` says which.
        inline std::vector<Endpoint> LookUp(const std::wstring& host, const Clock::time_point deadline, Failure* why = nullptr)
        {
            Failure ignored;
            auto& failure = why ? *why : ignored;
            failure = Failure::Other;
            static const auto started = [] {
                WSADATA data{};
                return WSAStartup(MAKEWORD(2, 2), &data) == 0;
            }();
            std::vector<Endpoint> found;
            if (!started)
            {
                return found;
            }

            ADDRINFOEXW hints{};
            hints.ai_family = AF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            OVERLAPPED overlapped{};
            overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!overlapped.hEvent)
            {
                return found;
            }
            ADDRINFOEXW* list = nullptr;
            HANDLE cancel = nullptr;
            auto result = GetAddrInfoExW(host.c_str(), nullptr, NS_ALL, nullptr, &hints, &list, nullptr, &overlapped, nullptr, &cancel);
            if (result == WSA_IO_PENDING)
            {
                if (WaitForSingleObject(overlapped.hEvent, Left(deadline)) != WAIT_OBJECT_0)
                {
                    failure = Failure::TimedOut;
                    GetAddrInfoExCancel(&cancel);
                    WaitForSingleObject(overlapped.hEvent, INFINITE); // it still owns `overlapped`
                }
                result = GetAddrInfoExOverlappedResult(&overlapped);
            }
            CloseHandle(overlapped.hEvent);
            if (result == WSAHOST_NOT_FOUND || result == WSANO_DATA || result == WSANO_RECOVERY)
            {
                failure = Failure::NoSuchSite;
            }

            if (result == NO_ERROR)
            {
                for (auto item = list; item; item = item->ai_next)
                {
                    wchar_t text[INET6_ADDRSTRLEN]{};
                    if (item->ai_family == AF_INET)
                    {
                        const auto& address = reinterpret_cast<const sockaddr_in*>(item->ai_addr)->sin_addr;
                        if (InetNtopW(AF_INET, &address, text, ARRAYSIZE(text)))
                        {
                            found.push_back({ text, IsPublic({ reinterpret_cast<const uint8_t*>(&address), 4 }) && !IsNeighbour(item->ai_addr), false });
                        }
                    }
                    else if (item->ai_family == AF_INET6)
                    {
                        const auto& address = reinterpret_cast<const sockaddr_in6*>(item->ai_addr)->sin6_addr;
                        if (InetNtopW(AF_INET6, &address, text, ARRAYSIZE(text)))
                        {
                            found.push_back({ text, IsPublic({ reinterpret_cast<const uint8_t*>(&address), 16 }) && !IsNeighbour(item->ai_addr), true });
                        }
                    }
                }
            }
            if (list)
            {
                FreeAddrInfoExW(list);
            }
            return found;
        }

        // One request. WinHTTP keeps calling back until the handle is really gone,
        // so what it writes to lives as long as that, not as long as the caller.
        struct Exchange
        {
            HANDLE done{ CreateEventW(nullptr, FALSE, FALSE, nullptr) };
            std::atomic<DWORD> error{ 0 };
            std::atomic<DWORD> read{ 0 };
            char buffer[16 * 1024]{};

            ~Exchange()
            {
                CloseHandle(done);
            }

            bool Wait(const Clock::time_point deadline) const
            {
                return WaitForSingleObject(done, Left(deadline)) == WAIT_OBJECT_0 && error == 0;
            }

            static void CALLBACK Callback(HINTERNET, const DWORD_PTR context, const DWORD status, void* info, const DWORD length)
            {
                const auto self = reinterpret_cast<std::shared_ptr<Exchange>*>(context);
                if (!self)
                {
                    return;
                }
                switch (status)
                {
                case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
                    delete self;
                    break;
                case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
                    (*self)->error = std::max<DWORD>(static_cast<WINHTTP_ASYNC_RESULT*>(info)->dwError, 1);
                    SetEvent((*self)->done);
                    break;
                case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
                    (*self)->read = length;
                    SetEvent((*self)->done);
                    break;
                case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
                case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
                    SetEvent((*self)->done);
                    break;
                default:
                    break;
                }
            }
        };

        struct Handle
        {
            HINTERNET value{ nullptr };
            explicit Handle(const HINTERNET h) :
                value{ h } {}
            ~Handle()
            {
                if (value)
                {
                    WinHttpCloseHandle(value);
                }
            }
            Handle(const Handle&) = delete;
            Handle& operator=(const Handle&) = delete;
        };

        inline std::wstring Header(const HINTERNET request, const DWORD which)
        {
            DWORD size = 0;
            WinHttpQueryHeaders(request, which, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_OUTPUT_BUFFER, &size, WINHTTP_NO_HEADER_INDEX);
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size > 64 * 1024)
            {
                return {};
            }
            std::wstring text(size / sizeof(wchar_t), L'\0');
            if (!WinHttpQueryHeaders(request, which, WINHTTP_HEADER_NAME_BY_INDEX, text.data(), &size, WINHTTP_NO_HEADER_INDEX))
            {
                return {};
            }
            text.resize(size / sizeof(wchar_t));
            return text;
        }

        inline std::string Narrow(const std::wstring_view text)
        {
            std::string out;
            for (const auto c : text)
            {
                out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
            }
            return out;
        }

        struct Hop
        {
            bool answered{ false };
            bool connected{ false };
            Failure failure{ Failure::Other }; // unless answered
            Reply reply;
            std::wstring location;
        };

        // Every one of these must hold, or nothing is sent. The first needs
        // Windows 10 21H1; before that there are no details of web pages.
        inline bool Restrict(const HINTERNET request, const bool secure, std::wstring endpoint)
        {
            DWORD off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_KEEP_ALIVE;
            DWORD signIn = WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
            DWORD headerBytes = 64 * 1024;
            DWORD chain = WINHTTP_SERVER_CERT_CHAIN_DISABLE_AIA | WINHTTP_SERVER_CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL;
            return WinHttpSetOption(request, WINHTTP_OPTION_RESOLUTION_HOSTNAME, endpoint.data(), static_cast<DWORD>(endpoint.size())) &&
                   WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off)) &&
                   WinHttpSetOption(request, WINHTTP_OPTION_AUTOLOGON_POLICY, &signIn, sizeof(signIn)) &&
                   WinHttpSetOption(request, WINHTTP_OPTION_MAX_RESPONSE_HEADER_SIZE, &headerBytes, sizeof(headerBytes)) &&
                   (!secure || (WinHttpSetOption(request, WINHTTP_OPTION_CLIENT_CERT_CONTEXT, WINHTTP_NO_CLIENT_CERT_CONTEXT, 0) &&
                                WinHttpSetOption(request, WINHTTP_OPTION_SERVER_CERT_CHAIN_BUILD_FLAGS, &chain, sizeof(chain))));
        }

        // Sends one request for `address` to `endpoint`, and to nothing else.
        inline Hop Ask(const Address& address, const std::wstring& endpoint, const Want want, size_t limit, const Limits& limits, const Clock::time_point deadline)
        {
            Hop hop;
            hop.reply.address = address;

            // A session of its own: no connection, and nothing else, is left over
            // from another request.
            const Handle session{ WinHttpOpen(L"Mozilla/5.0 (compatible; WindowsTerminal; link preview)", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC) };
            if (!session.value)
            {
                return hop;
            }
            DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
            if (!WinHttpSetOption(session.value, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols)))
            {
                protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
                WinHttpSetOption(session.value, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
            }
            const auto left = static_cast<int>(std::max<DWORD>(Left(deadline), 1));
            WinHttpSetTimeouts(session.value, left, std::min(left, static_cast<int>(limits.connect.count())), left, left);

            const Handle connection{ WinHttpConnect(session.value, address.host.c_str(), address.port, 0) };
            if (!connection.value)
            {
                return hop;
            }
            const wchar_t* pageTypes[]{ L"text/html", L"application/xhtml+xml", L"*/*;q=0.5", nullptr };
            const wchar_t* pictureTypes[]{ L"image/png", L"image/jpeg", L"image/webp", L"image/*;q=0.8", nullptr };
            const Handle request{ WinHttpOpenRequest(connection.value, L"GET", address.PathAndQuery().c_str(), nullptr, WINHTTP_NO_REFERER, want == Want::Page ? pageTypes : pictureTypes, address.secure ? WINHTTP_FLAG_SECURE : 0) };
            if (!request.value)
            {
                return hop;
            }

            if (!Restrict(request.value, address.secure, endpoint))
            {
                return hop;
            }
            DWORD unpack = WINHTTP_DECOMPRESSION_FLAG_ALL;
            WinHttpSetOption(request.value, WINHTTP_OPTION_DECOMPRESSION, &unpack, sizeof(unpack));

            const auto exchange = std::make_shared<Exchange>();
            auto holder = std::make_unique<std::shared_ptr<Exchange>>(exchange);
            auto context = reinterpret_cast<DWORD_PTR>(holder.get());
            if (!WinHttpSetOption(request.value, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context)) ||
                WinHttpSetStatusCallback(request.value, Exchange::Callback, WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES, 0) == WINHTTP_INVALID_STATUS_CALLBACK)
            {
                context = 0;
                WinHttpSetOption(request.value, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context));
                return hop;
            }
            std::ignore = holder.release(); // the callback deletes it when the handle has closed

            // False, with the reason, when a step could not be started or did not end well.
            const auto done = [&](const BOOL started) {
                const auto error = started ? ERROR_SUCCESS : GetLastError();
                if (started && exchange->Wait(deadline))
                {
                    return true;
                }
                const auto reported = started ? exchange->error.load() : error;
                hop.failure = reported ? FailureOf(reported) : Failure::TimedOut;
                return false;
            };
            if (!done(WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, context)))
            {
                return hop;
            }
            hop.connected = true;
            if (!done(WinHttpReceiveResponse(request.value, nullptr)))
            {
                return hop;
            }

            DWORD size = sizeof(hop.reply.status);
            if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &hop.reply.status, &size, WINHTTP_NO_HEADER_INDEX))
            {
                return hop;
            }
            hop.answered = true;
            hop.location = Header(request.value, WINHTTP_QUERY_LOCATION);
            hop.reply.contentTypeFull = LowerAscii(Narrow(Header(request.value, WINHTTP_QUERY_CONTENT_TYPE)));
            hop.reply.contentType = hop.reply.contentTypeFull.substr(0, hop.reply.contentTypeFull.find_first_of("; \t,"));
            for (const auto c : Header(request.value, WINHTTP_QUERY_CONTENT_LENGTH))
            {
                if (!IsDigit(c) || hop.reply.length > (1ull << 50))
                {
                    hop.reply.length = 0;
                    break;
                }
                hop.reply.length = hop.reply.length * 10 + (c - L'0');
            }

            // Only what will be read is taken in.
            const auto content = ContentOf(hop.reply.contentType, address.path);
            const auto picture = hop.reply.contentType.starts_with("image/") && (want == Want::Picture || content == Content::Picture);
            if (hop.reply.status != 200 || (want == Want::Page ? content == Content::Other : !picture))
            {
                return hop;
            }
            if (want == Want::Page && picture)
            {
                limit = limits.file;
            }
            // Half a picture is none.
            if (picture && hop.reply.length > limit)
            {
                hop.reply.cut = true;
                return hop;
            }
            auto& body = hop.reply.body;
            while (true)
            {
                if (!done(WinHttpReadData(request.value, exchange->buffer, sizeof(exchange->buffer), nullptr)))
                {
                    // A page that stalls after its head is still a page.
                    hop.answered = want == Want::Page && !body.empty();
                    hop.reply.cut = true;
                    return hop;
                }
                const auto count = std::min<size_t>(exchange->read, sizeof(exchange->buffer));
                if (count == 0)
                {
                    return hop;
                }
                const auto before = body.size();
                body.append(exchange->buffer, std::min(count, limit - before));
                if (want == Want::Page && content == Content::Html && HeadComplete(body, before))
                {
                    return hop;
                }
                if (body.size() >= limit)
                {
                    hop.reply.cut = true;
                    return hop;
                }
            }
        }

        // A name with letters outside ASCII is asked for in its "xn--" form.
        inline bool AsciiHost(Address& address)
        {
            if (std::all_of(address.host.begin(), address.host.end(), [](const wchar_t c) { return c < 0x80; }))
            {
                return true;
            }
            wchar_t ascii[256]{};
            const auto length = IdnToAscii(0, address.host.c_str(), static_cast<int>(address.host.size()), ascii, ARRAYSIZE(ascii));
            if (length <= 0)
            {
                return false;
            }
            const auto again = Parse(L"http://" + std::wstring{ ascii, static_cast<size_t>(length) } + L"/");
            if (!again || again->userInfo || again->port != 80)
            {
                return false;
            }
            address.host = again->host;
            return true;
        }
    }

    // Whether a picture may come from the user's own network. Only when the user said
    // yes to a page there, the answer came from that very place and not from where it
    // redirected to, and the picture is in the same place.
    inline bool PictureMayUseNetwork(const bool allowedPage, const Address& asked, const Address& answered, const Address& picture)
    {
        const auto same = [](const Address& a, const Address& b) { return a.host == b.host && a.port == b.port; };
        return allowedPage && same(asked, answered) && same(answered, picture);
    }

    // A page's address must not hold a key. That of a picture may: the page supplied
    // it, so whoever wrote the page has the key already, and nothing that says who the
    // user is goes with it.
    //
    // `allowNetwork` is for the host of `address` alone. A redirect to another place
    // on the user's network is never followed, whoever asked. `mayAsk` decides about
    // every other place a redirect leads to, and without it they are all followed.
    inline Reply Get(Address address, const Want want, const bool allowNetwork, const std::chrono::steady_clock::time_point deadline, const size_t limit, const Limits& limits = {}, const std::function<bool(const Address&)>& mayAsk = {})
    {
        using namespace details;
        Reply reply;
        reply.address = address;
        if (!AsciiHost(address))
        {
            reply.outcome = Outcome::Refused;
            return reply;
        }

        const auto firstHost = address.host;
        const auto firstPort = address.port;
        for (auto hops = 0;; ++hops)
        {
            reply.address = address;
            const auto first = hops == 0;
            const auto allowed = allowNetwork && address.host == firstHost && address.port == firstPort;
            if (address.userInfo || (want == Want::Page && HoldsKey(address)) || !PortAllowed(address.port))
            {
                reply.outcome = Outcome::Refused;
                return reply;
            }
            if (!allowed && IsLocalName(address.host))
            {
                reply.outcome = first ? Outcome::OnNetwork : Outcome::Refused;
                return reply;
            }
            // Before the name is looked up, which tells somebody too.
            if (!first && mayAsk && !mayAsk(address))
            {
                reply.outcome = Outcome::NotAsked;
                return reply;
            }

            const auto endpoints = LookUp(address.host, deadline, &reply.failure);
            if (endpoints.empty())
            {
                reply.outcome = Outcome::NoAnswer;
                return reply;
            }
            reply.failure = Failure::None;
            // One private address among several is enough.
            if (!allowed && !std::all_of(endpoints.begin(), endpoints.end(), [](const auto& e) { return e.isPublic; }))
            {
                reply.outcome = first ? Outcome::OnNetwork : Outcome::Refused;
                return reply;
            }

            auto hop = Ask(address, endpoints.front().text, want, limit, limits, deadline);
            if (!hop.connected && Left(deadline))
            {
                // Many networks promise IPv6 and do not have it.
                const auto other = std::find_if(endpoints.begin(), endpoints.end(), [&](const auto& e) { return e.v6 != endpoints.front().v6; });
                if (other != endpoints.end())
                {
                    hop = Ask(address, other->text, want, limit, limits, deadline);
                }
            }
            if (!hop.answered)
            {
                reply.outcome = Outcome::NoAnswer;
                reply.failure = hop.failure;
                return reply;
            }

            const auto status = hop.reply.status;
            if (status != 301 && status != 302 && status != 303 && status != 307 && status != 308)
            {
                hop.reply.outcome = Outcome::Answered;
                return std::move(hop.reply);
            }
            auto next = Resolve(address, hop.location);
            if (!next || hops >= limits.redirects || (address.secure && !next->secure) || !AsciiHost(*next))
            {
                reply.outcome = Outcome::Refused;
                return reply;
            }
            address = std::move(*next);
        }
    }
}
