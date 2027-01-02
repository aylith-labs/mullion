// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Live pages and files between the lines of the output: the host's side of the rich
// placement protocol, version 0. That is a draft and may change; see doc/inline-pages.md.
//
//   ESC ] 6473 ; 0 ; p ; i=<id> ; r=10 ; c=40 ESC \
//
// This is what the messages mean: which registrations and placements there are, what is
// answered, and where the traffic of a page may go. It draws nothing and asks nobody.
// Nothing here needs a window or a WebView2, so that it can be tested without them.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json/json.h>
#include <til.h>
#include <til/string.h>
#include <til/u8u16convert.h>

#include "../../buffer/out/PageAnchor.hpp"

namespace Microsoft::Terminal::Orzma
{
    struct Source;
}

namespace Microsoft::Terminal::RichPlacement
{
    // 4096 bytes less the "ESC ] 6473 ;" and "ESC \" around a body.
    inline constexpr size_t MaxBody = 4087;
    inline constexpr size_t MaxMeta = 8192;
    inline constexpr size_t MaxPng = 1024 * 1024;
    // In pixels, and a bit more than a 4K screen. Few bytes can hold far more than that.
    inline constexpr uint64_t MaxPngArea = 4096 * 2304;
    inline constexpr size_t MaxContent = 32 * 1024 * 1024;
    inline constexpr size_t MaxStored = 64 * 1024 * 1024;
    inline constexpr size_t MaxUnfinished = 4;
    inline constexpr size_t MaxRegistrations = 32;
    inline constexpr size_t MaxPlacements = 12;
    inline constexpr int MaxRows = 200;
    inline constexpr int MaxColumns = 400;
    // Milliseconds between two pieces of one registration.
    inline constexpr uint64_t MaxPause = 30'000;

    namespace details
    {
        constexpr bool isDigit(const wchar_t ch) noexcept { return ch >= L'0' && ch <= L'9'; }
        constexpr bool isLower(const wchar_t ch) noexcept { return ch >= L'a' && ch <= L'z'; }
        constexpr bool isAlnum(const wchar_t ch) noexcept { return isDigit(ch) || isLower(ch) || (ch >= L'A' && ch <= L'Z'); }

        // All of it can be shown as it is, and nothing in it looks like the host without being it.
        inline bool isPlainAddress(const std::wstring_view url) noexcept
        {
            const auto start = url.starts_with(L"http://") ? 7u : url.starts_with(L"https://") ? 8u : 0u;
            const auto end = std::min(url.find_first_of(L"/?#", start), url.size());
            const auto authority = url.substr(start, end - start);
            return start && !authority.empty() &&
                   std::ranges::all_of(authority, [](const auto ch) { return isAlnum(ch) || std::wstring_view{ L"._-[]:%" }.find(ch) != std::wstring_view::npos; }) &&
                   std::ranges::all_of(url.substr(end), [](const auto ch) { return ch >= L'!' && ch <= L'~'; });
        }

        inline std::wstring lower(const std::wstring_view text)
        {
            std::wstring out{ text };
            for (auto& ch : out)
            {
                ch = til::tolower_ascii(ch);
            }
            return out;
        }

        inline std::optional<int> number(const std::wstring_view text) noexcept
        {
            if (text.empty() || text.size() > 9 || (text.size() > 1 && text[0] == L'0') || !std::ranges::all_of(text, isDigit))
            {
                return std::nullopt;
            }
            auto value = 0;
            for (const auto ch : text)
            {
                value = value * 10 + (ch - L'0');
            }
            return value;
        }

        inline bool isId(const std::wstring_view text) noexcept
        {
            return text.size() == 32 && std::ranges::all_of(text, [](const auto ch) { return isDigit(ch) || (ch >= L'a' && ch <= L'f'); });
        }

        // Padded base64, which Parse has checked. Each piece of a registration is one of its own.
        inline void decode(const std::wstring_view text, std::string& out)
        {
            const auto value = [](const wchar_t ch) noexcept -> uint32_t {
                return ch >= L'a' ? ch - L'a' + 26u :
                       ch >= L'A' ? ch - L'A' + 0u :
                       ch >= L'0' ? ch - L'0' + 52u :
                       ch == L'+' ? 62u :
                                    63u;
            };
            for (size_t i = 0; i + 4 <= text.size(); i += 4)
            {
                const auto padding = text[i + 2] == L'=' ? 2 : text[i + 3] == L'=' ? 1 : 0;
                const auto bits = value(text[i]) << 18 | value(text[i + 1]) << 12 |
                                  (padding < 2 ? value(text[i + 2]) << 6 : 0) | (padding < 1 ? value(text[i + 3]) : 0);
                out.push_back(static_cast<char>(bits >> 16));
                if (padding < 2)
                {
                    out.push_back(static_cast<char>(bits >> 8));
                }
                if (padding < 1)
                {
                    out.push_back(static_cast<char>(bits));
                }
            }
        }

        // Calls `each` with every code point, and with the characters it is made of.
        template<typename T>
        void codePoints(const std::wstring_view text, T&& each)
        {
            for (size_t i = 0; i < text.size();)
            {
                const auto pair = i + 1 < text.size() && IS_SURROGATE_PAIR(text[i], text[i + 1]);
                const auto point = pair ? 0x10000u + ((text[i] - 0xD800u) << 10) + (text[i + 1] - 0xDC00u) : uint32_t{ text[i] };
                each(point, text.substr(i, pair ? 2 : 1));
                i += pair ? 2 : 1;
            }
        }

        inline size_t count(const std::wstring_view text)
        {
            size_t n = 0;
            codePoints(text, [&](auto, auto) { n++; });
            return n;
        }

        // Unicode's category Cf, as of 16.0: what has no shape, and can turn a name around.
        inline bool isInvisible(const uint32_t point) noexcept
        {
            static constexpr std::array<std::pair<uint32_t, uint32_t>, 21> ranges{ {
                { 0xAD, 0xAD },
                { 0x600, 0x605 },
                { 0x61C, 0x61C },
                { 0x6DD, 0x6DD },
                { 0x70F, 0x70F },
                { 0x890, 0x891 },
                { 0x8E2, 0x8E2 },
                { 0x180E, 0x180E },
                { 0x200B, 0x200F },
                { 0x202A, 0x202E },
                { 0x2060, 0x2064 },
                { 0x2066, 0x206F },
                { 0xFEFF, 0xFEFF },
                { 0xFFF9, 0xFFFB },
                { 0x110BD, 0x110BD },
                { 0x110CD, 0x110CD },
                { 0x13430, 0x1343F },
                { 0x1BCA0, 0x1BCA3 },
                { 0x1D173, 0x1D17A },
                { 0xE0001, 0xE0001 },
                { 0xE0020, 0xE007F },
            } };
            return std::ranges::any_of(ranges, [=](const auto& range) { return point >= range.first && point <= range.second; });
        }
    }

    // ---- The sequence ------------------------------------------------------------

    struct Message
    {
        int version = 0;
        wchar_t verb = 0;
        // Views into the body that was parsed.
        std::vector<std::pair<std::wstring_view, std::wstring_view>> keys;
        std::wstring_view data;

        std::optional<std::wstring_view> Find(const std::wstring_view key) const noexcept
        {
            const auto it = std::ranges::find(keys, key, [](const auto& pair) { return pair.first; });
            return it == keys.end() ? std::nullopt : std::optional{ it->second };
        }
    };

    // What is between "ESC ] 6473 ;" and "ESC \". Nothing for what has to be ignored.
    inline std::optional<Message> Parse(std::wstring_view body)
    {
        using namespace details;

        if (body.size() > MaxBody)
        {
            return std::nullopt;
        }

        Message message;
        if (const auto colon = body.find(L':'); colon != std::wstring_view::npos)
        {
            message.data = body.substr(colon + 1);
            body = body.substr(0, colon);

            const auto letters = message.data.substr(0, message.data.find(L'='));
            const auto padding = message.data.size() - letters.size();
            if (message.data.size() % 4 || padding > 2 ||
                message.data.substr(letters.size()).find_first_not_of(L'=') != std::wstring_view::npos ||
                !std::ranges::all_of(letters, [](const auto ch) { return isAlnum(ch) || ch == L'+' || ch == L'/'; }))
            {
                return std::nullopt;
            }
        }

        size_t at = 0;
        const auto next = [&]() {
            const auto end = std::min(body.find(L';', at), body.size());
            const auto part = body.substr(at, end - at);
            at = end + 1;
            return part;
        };

        const auto version = number(next());
        if (!version || at > body.size())
        {
            return std::nullopt;
        }
        message.version = *version;

        const auto verb = next();
        if (verb.size() != 1 || !isLower(verb[0]))
        {
            return std::nullopt;
        }
        message.verb = verb[0];

        while (at <= body.size())
        {
            const auto pair = next();
            const auto equals = pair.find(L'=');
            if (equals == std::wstring_view::npos)
            {
                return std::nullopt;
            }
            const auto key = pair.substr(0, equals);
            const auto value = pair.substr(equals + 1);
            if (key.empty() || key.size() > 8 || !std::ranges::all_of(key, isLower) || message.Find(key) ||
                value.empty() || !std::ranges::all_of(value, [](const auto ch) { return isAlnum(ch) || std::wstring_view{ L".,_+/-" }.find(ch) != std::wstring_view::npos; }))
            {
                return std::nullopt;
            }
            message.keys.emplace_back(key, value);
        }

        // Whoever asks doesn't know yet which versions there are.
        if (message.version != 0 && message.verb != L'q')
        {
            return std::nullopt;
        }
        return message;
    }

    // ---- Metadata and addresses ----------------------------------------------------

    // Makes text that came from a program fit to be shown: on one line, without characters
    // that do something or hide something, and no longer than `limit` characters.
    inline std::wstring Clean(const std::wstring_view text, const size_t limit)
    {
        std::wstring out;
        size_t length = 0;
        auto space = false;
        details::codePoints(text, [&](const uint32_t point, const std::wstring_view chars) {
            if (point == L' ' || (point >= 0x9 && point <= 0xD) || point == 0x85 || point == 0x2028 || point == 0x2029)
            {
                space = true;
                return;
            }
            if (point < 0x20 || (point >= 0x7F && point < 0xA0) || details::isInvisible(point) || length >= limit)
            {
                return;
            }
            if (std::exchange(space, false) && !out.empty())
            {
                if (++length == limit)
                {
                    return;
                }
                out.push_back(L' ');
            }
            out.append(chars);
            length++;
        });
        return out;
    }

    struct Metadata
    {
        std::wstring type;
        std::wstring text;
        std::wstring host;
        std::wstring title;
        std::wstring url;
        size_t size = 0;
        size_t png = 0;

        bool IsUrl() const noexcept { return type == L"url"; }
    };

    // Checks what schema.json of the protocol says, and nothing else: the text isn't cleaned yet.
    inline std::optional<Metadata> ReadMetadata(const Json::Value& json)
    {
        using namespace details;

        if (!json.isObject())
        {
            return std::nullopt;
        }

        Metadata meta;
        const auto text = [&](const char* name, std::wstring& out, const size_t limit) {
            const auto& value = json[name];
            return value.isString() && SUCCEEDED(til::u8u16(value.asString(), out)) && count(out) <= limit;
        };
        const auto size = [&](const char* name, size_t& out) {
            const auto& value = json[name];
            if (!json.isMember(name))
            {
                return true;
            }
            if (!value.isNumeric() || !value.isIntegral() || value.asDouble() < 1)
            {
                return false;
            }
            out = static_cast<size_t>(std::min(value.asDouble(), 1e15));
            return true;
        };
        const auto word = [](const std::wstring_view part) {
            return !part.empty() && (isDigit(part[0]) || isLower(part[0])) &&
                   std::ranges::all_of(part, [](const auto ch) { return isDigit(ch) || isLower(ch) || ch == L'.' || ch == L'+' || ch == L'-'; });
        };

        if (!text("type", meta.type, 64) || !text("text", meta.text, 1024) || meta.text.empty() || !text("host", meta.host, 253) ||
            (json.isMember("title") && !text("title", meta.title, 128)) || !size("size", meta.size) || !size("png", meta.png))
        {
            return std::nullopt;
        }

        const auto slash = meta.type.find(L'/');
        if (!meta.IsUrl() && (slash == std::wstring::npos || !word(std::wstring_view{ meta.type }.substr(0, slash)) || !word(std::wstring_view{ meta.type }.substr(slash + 1))))
        {
            return std::nullopt;
        }

        const auto edge = [](const auto ch) { return isDigit(ch) || isLower(ch); };
        if (meta.host.empty() || !edge(meta.host.front()) || !edge(meta.host.back()) ||
            !std::ranges::all_of(meta.host, [&](const auto ch) { return edge(ch) || ch == L'.' || ch == L'_' || ch == L'-'; }))
        {
            return std::nullopt;
        }

        if (!meta.IsUrl())
        {
            return meta.size && !json.isMember("url") ? std::optional{ std::move(meta) } : std::nullopt;
        }

        if (meta.size || !text("url", meta.url, 2048))
        {
            return std::nullopt;
        }
        return isPlainAddress(meta.url) ? std::optional{ std::move(meta) } : std::nullopt;
    }

    // Addresses that mean something only on, or near, the machine that uses them, and those
    // that no server on the internet has.
    constexpr bool IsLocalV4(const uint32_t address) noexcept
    {
        const auto in = [=](const uint32_t network, const int bits) { return (address ^ network) >> (32 - bits) == 0; };
        return in(0x00000000, 8) || in(0x0A000000, 8) || in(0x7F000000, 8) || address >= 0xE0000000 ||
               in(0x64400000, 10) || in(0xA9FE0000, 16) || in(0xAC100000, 12) || in(0xC0A80000, 16) ||
               in(0xC0000000, 24) || in(0xC6120000, 15);
    }

    using AddressV6 = std::array<uint16_t, 8>;

    constexpr bool IsLocalV6(const AddressV6& a) noexcept
    {
        const auto v4 = [&](const size_t at) { return uint32_t{ a[at] } << 16 | a[at + 1]; };
        const auto zero = [&](const size_t to) { return std::all_of(a.begin(), a.begin() + to, [](const auto part) { return part == 0; }); };
        // An IPv4 address in the clothes of another: ::1.2.3.4, ::ffff:1.2.3.4, 64:ff9b::1.2.3.4 and
        // 2002:0102:0304::. The first covers :: and ::1, because 0.0.0.0/8 is local.
        if (zero(6) || (zero(5) && a[5] == 0xFFFF) || (a[0] == 0x64 && a[1] == 0xFF9B))
        {
            return IsLocalV4(v4(6));
        }
        if (a[0] == 0x2002)
        {
            return IsLocalV4(v4(1));
        }
        return (a[0] & 0xFE00) == 0xFC00 || (a[0] & 0xFF80) == 0xFE80 || (a[0] & 0xFF00) == 0xFF00;
    }

    namespace details
    {
        // The way a browser reads one: 127.1, 0x7f.1 and 2130706433 are all 127.0.0.1.
        inline std::optional<uint32_t> readV4(std::wstring_view text) noexcept
        {
            std::array<uint64_t, 4> parts{};
            size_t n = 0;
            while (true)
            {
                const auto dot = text.find(L'.');
                auto part = text.substr(0, dot);
                if (n == parts.size() || part.empty())
                {
                    return std::nullopt;
                }
                auto base = 10;
                if (part.size() > 1 && part[0] == L'0')
                {
                    base = part[1] == L'x' ? 16 : 8;
                    part.remove_prefix(base == 16 ? 2 : 1);
                }
                uint64_t value = 0;
                for (const auto ch : part)
                {
                    const auto digit = isDigit(ch) ? ch - L'0' : ch >= L'a' && ch <= L'f' ? ch - L'a' + 10 : 99;
                    if (digit >= base)
                    {
                        return std::nullopt;
                    }
                    value = std::min<uint64_t>(value * base + digit, 1ull << 32);
                }
                parts[n++] = value;
                if (dot == std::wstring_view::npos)
                {
                    break;
                }
                text.remove_prefix(dot + 1);
            }

            uint64_t address = 0;
            for (size_t i = 0; i + 1 < n; i++)
            {
                if (parts[i] > 255)
                {
                    return std::nullopt;
                }
                address |= parts[i] << (24 - 8 * i);
            }
            if (parts[n - 1] >= 1ull << (8 * (5 - n)))
            {
                return std::nullopt;
            }
            return static_cast<uint32_t>(address | parts[n - 1]);
        }

        inline std::optional<AddressV6> readV6(std::wstring_view text)
        {
            std::vector<uint16_t> head, tail;
            auto gap = false;
            if (text.starts_with(L"::"))
            {
                gap = true;
                text.remove_prefix(2);
            }
            while (!text.empty())
            {
                auto& parts = gap ? tail : head;
                const auto end = std::min(text.find(L':'), text.size());
                const auto part = text.substr(0, end);
                if (part.find(L'.') != std::wstring_view::npos)
                {
                    const auto v4 = readV4(part);
                    if (!v4 || end != text.size())
                    {
                        return std::nullopt;
                    }
                    parts.push_back(static_cast<uint16_t>(*v4 >> 16));
                    parts.push_back(static_cast<uint16_t>(*v4));
                    break;
                }
                if (part.empty() || part.size() > 4)
                {
                    return std::nullopt;
                }
                auto value = 0;
                for (const auto ch : part)
                {
                    const auto digit = isDigit(ch) ? ch - L'0' : ch >= L'a' && ch <= L'f' ? ch - L'a' + 10 : 99;
                    if (digit > 15)
                    {
                        return std::nullopt;
                    }
                    value = value * 16 + digit;
                }
                parts.push_back(static_cast<uint16_t>(value));
                text.remove_prefix(end);
                if (text.empty())
                {
                    break;
                }
                text.remove_prefix(1);
                if (text.starts_with(L":"))
                {
                    if (std::exchange(gap, true))
                    {
                        return std::nullopt;
                    }
                    text.remove_prefix(1);
                }
                else if (text.empty())
                {
                    return std::nullopt;
                }
            }
            if (gap ? head.size() + tail.size() > 7 : head.size() != 8)
            {
                return std::nullopt;
            }
            AddressV6 address{};
            std::ranges::copy(head, address.begin());
            std::ranges::copy(tail, address.end() - tail.size());
            return address;
        }
    }

    // Takes the host of an address, as in "[::1]" or "example.com". What can't be read counts
    // as local, because local is what is refused.
    inline bool IsLocalHost(const std::wstring_view name)
    {
        auto host = details::lower(name);
        if (host.starts_with(L'['))
        {
            const auto address = host.ends_with(L']') ? details::readV6(std::wstring_view{ host }.substr(1, host.size() - 2)) : std::nullopt;
            return !address || IsLocalV6(*address);
        }
        if (host.ends_with(L'.'))
        {
            host.pop_back();
        }
        if (host.empty() || host.find_first_of(L"%[]:") != std::wstring::npos)
        {
            return true;
        }

        const auto dot = host.rfind(L'.');
        const auto last = std::wstring_view{ host }.substr(dot == std::wstring::npos ? 0 : dot + 1);
        // A browser takes a name for an address when it ends in a number.
        if (std::ranges::all_of(last, details::isDigit) || last.starts_with(L"0x"))
        {
            const auto address = details::readV4(host);
            return !address || IsLocalV4(*address);
        }
        return dot == std::wstring::npos || last == L"localhost" || last == L"local" || last == L"internal" ||
               last == L"lan" || last == L"invalid" || host.ends_with(L".home.arpa");
    }

    // What can be shown in a question word for word. The same test as for what a program sends.
    inline bool IsPlainAddress(const std::wstring_view url) noexcept
    {
        return url.size() <= 2048 && details::isPlainAddress(url);
    }

    // The host in such an address, without the port.
    inline std::wstring_view HostOf(std::wstring_view url) noexcept
    {
        const auto scheme = url.find(L"://");
        url.remove_prefix(scheme == std::wstring_view::npos ? 0 : scheme + 3);
        url = url.substr(0, url.find_first_of(L"/?#"));
        const auto bracket = url.find(L']');
        const auto port = url.find(L':', bracket == std::wstring_view::npos ? 0 : bracket);
        return url.substr(0, port);
    }

    // Scheme, host and port: what a yes to an address is a yes to.
    inline std::wstring OriginOf(const std::wstring_view url)
    {
        const auto scheme = url.find(L"://");
        const auto start = scheme == std::wstring_view::npos ? 0 : scheme + 3;
        return details::lower(url.substr(0, url.find_first_of(L"/?#", start)));
    }

    enum class Way
    {
        Own, // from this machine, which is the one that the program runs on
        Route, // through a connection that the terminal has to the program's machine
        Direct, // from this machine, and only to addresses that are the same everywhere
        Refused,
    };

    inline Way WayTo(const Metadata& meta, const std::wstring_view self, const std::vector<std::wstring>& routes)
    {
        if (meta.host == self)
        {
            return Way::Own;
        }
        if (std::ranges::find(routes, meta.host) != routes.end())
        {
            return Way::Route;
        }
        return IsLocalHost(HostOf(meta.url)) ? Way::Refused : Way::Direct;
    }

    // ---- Registrations and placements ------------------------------------------------

    // A registration. It never changes: a program that sends new content makes another one.
    struct Content
    {
        std::wstring id;
        Metadata meta;
        std::string body;
        std::string png;
        // Only for a page that came another way: inc/OrzmaPages.h.
        std::shared_ptr<const Orzma::Source> program;
    };

    // Whether a PNG can be drawn, going by the size that it says it has.
    inline bool PngFits(const std::string_view png) noexcept
    {
        static constexpr std::string_view start{ "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16 };
        if (png.size() < 24 || !png.starts_with(start))
        {
            return false;
        }
        const auto number = [&](const size_t at) {
            uint64_t value = 0;
            for (size_t i = 0; i < 4; i++)
            {
                value = value << 8 | static_cast<uint8_t>(png[at + i]);
            }
            return value;
        };
        const auto area = number(16) * number(20);
        return area > 0 && area <= MaxPngArea;
    }

    // What is on screen for a placement, which is all that a program learns.
    enum class Showing
    {
        Wait,
        Live,
        Png,
        Text,
    };

    struct Window
    {
        int top = 0;
        int left = 0;
        int rows = 0;
        int columns = 0;

        bool operator==(const Window&) const = default;
    };

    struct Placement
    {
        // Never used twice, so that a page knows whether it is still the same placement.
        uint64_t serial = 0;
        // The one with the highest is on top.
        uint64_t order = 0;
        std::wstring id;
        int number = 1;
        int rows = 0;
        int columns = 0;
        Window window;
        bool hidden = false;
        bool alternate = false;
        Showing showing = Showing::Wait;
        std::weak_ptr<PageAnchor> anchor;
    };

    // A placement as it lies over the screen now.
    struct Shown
    {
        uint64_t serial = 0;
        uint64_t order = 0;
        int number = 1;
        int rows = 0;
        int columns = 0;
        // Where its window starts, counted from 0. Negative once that has scrolled away.
        int top = 0;
        int left = 0;
        bool hidden = false;
        // It belongs to the other screen, as the page below a full-screen program does.
        bool away = false;
        // There is no page yet, and nothing was printed where it goes. So its text belongs there.
        bool blank = false;
        // Its program drew something over it, and that is what shows.
        bool covered = false;
        // The part of the whole rectangle that is on screen. Empty when nothing of it is.
        std::optional<Window> part;
        std::shared_ptr<const Content> content;

        bool operator==(const Shown&) const = default;
    };

    // The screen that the placements lie over. Rows and columns count from 0 and from the
    // top of the screen, not of what the person scrolled to.
    struct Grid
    {
        virtual ~Grid() = default;
        virtual int Rows() const = 0;
        virtual int Columns() const = 0;
        virtual std::pair<int, int> Cursor() const = 0;
        virtual bool IsAlternate() const = 0;
        virtual bool IsBlank(int row, int column, int rows, int columns) const = 0;
        // Whether any of it has a background of its own.
        virtual bool IsColored(int /*row*/, int /*column*/, int /*rows*/, int /*columns*/) const { return false; }
        virtual std::shared_ptr<PageAnchor> Attach(int row, int column) = 0;
        // Calls back with every anchor in the rows `first` to `last`, of which the first may
        // be negative. Some may be in neither.
        virtual void EachAnchor(int first, int last, const std::function<void(const PageAnchor*, int)>& each) const = 0;
    };

    class Host
    {
    public:
        struct Settings
        {
            // None: the terminal shows nothing, and says so.
            std::vector<std::wstring> types;
            size_t maxContent = MaxContent;
            // The machine this runs on, in lower case.
            std::wstring self;
            std::vector<std::wstring> routes;
            Showing first = Showing::Wait;
        };

        Settings settings;

        // Takes what a program sent, and returns what it is told. `now` is in milliseconds.
        std::wstring Receive(const std::wstring_view body, Grid& grid, const uint64_t now)
        {
            const auto message = Parse(body);
            if (!message)
            {
                return {};
            }
            _sweep();

            std::wstring answer;
            switch (message->verb)
            {
            case L'q':
                answer = L";v=0";
                for (const auto& type : settings.types)
                {
                    answer.append(&type == settings.types.data() ? L";t=" : L",").append(type);
                }
                answer.append(L";b=").append(std::to_wstring(settings.maxContent));
                return L"\x1bP6473z0;q" + answer + L"\x1b\\";
            case L'r':
                answer = _register(*message, now);
                break;
            case L'p':
                answer = _place(*message, grid);
                break;
            case L'd':
                answer = _remove(*message);
                break;
            default:
                answer = L";e=ENOTSUP";
                break;
            }

            if (answer.empty() || message->Find(L"a") != L"1")
            {
                return {};
            }
            std::wstring own;
            if (const auto id = message->Find(L"i"); id && details::isId(*id))
            {
                own.append(L";i=").append(*id);
            }
            if (const auto number = details::number(message->Find(L"p").value_or(L"1")); message->verb == L'p' && number.value_or(0))
            {
                own.append(L";p=").append(std::to_wstring(*number));
            }
            return std::wstring{ L"\x1bP6473z0;" } + message->verb + own + answer + L"\x1b\\";
        }

        bool Empty() const noexcept
        {
            return _placements.empty();
        }

        // The screen is about to be erased: 0 from the cursor on, 1 up to it, 2 all of it. Here
        // the text may live on in the scrollback. What lay over it doesn't.
        void Erasing(const int how, const Grid& grid)
        {
            if (_placements.empty())
            {
                return;
            }
            const auto columns = grid.Columns();
            const auto [y, x] = grid.Cursor();
            const auto cursor = y * columns + std::min(x, columns - 1);
            const auto first = how == 0 ? cursor : 0;
            const auto last = how == 1 ? cursor : grid.Rows() * columns;
            for (const auto& shown : Visible(grid))
            {
                const auto cell = std::max(shown.top, 0) * columns + shown.left;
                if (shown.part && cell >= first && cell <= last)
                {
                    Close(shown.serial);
                }
            }
        }

        // Whoever enters or leaves the alternate screen finds nothing of the last program there.
        void ClearAlternate()
        {
            _erase([](const auto& placement) { return placement.alternate; });
        }

        void Reset()
        {
            _erase([](const auto&) { return true; });
            _contents.clear();
            _transfers.clear();
        }

        // The person closed it, or its line is gone.
        void Close(const uint64_t serial)
        {
            _erase([=](const auto& placement) { return placement.serial == serial; });
        }

        void SetShowing(const uint64_t serial, const Showing showing)
        {
            for (auto& placement : _placements)
            {
                if (placement.serial == serial)
                {
                    placement.showing = showing;
                }
            }
        }

        // Every placement, in no order. `scrolled` is how many rows the person has scrolled up.
        // What is out of reach, or on the other screen, is in there too, but without a place.
        std::vector<Shown> Visible(const Grid& grid, const int scrolled = 0)
        {
            _sweep();
            std::vector<Shown> all;
            if (_placements.empty())
            {
                return all;
            }

            std::map<const PageAnchor*, int> rows;
            grid.EachAnchor(-scrolled - MaxRows, grid.Rows() - 1 - scrolled, [&](const PageAnchor* anchor, const int row) { rows.emplace(anchor, row + scrolled); });

            for (const auto& placement : _placements)
            {
                const auto away = placement.alternate != grid.IsAlternate();
                auto& shown = all.emplace_back(Shown{
                    .serial = placement.serial,
                    .order = placement.order,
                    .number = placement.number,
                    .rows = placement.rows,
                    .columns = placement.columns,
                    .hidden = placement.hidden,
                    .away = away,
                    .content = _contents.at(placement.id).content,
                });
                if (away)
                {
                    continue;
                }
                const auto anchor = placement.anchor.lock();
                const auto row = rows.find(anchor.get());
                if (placement.hidden || row == rows.end())
                {
                    continue;
                }
                const auto& window = placement.window;
                shown.top = row->second;
                shown.left = anchor->column;
                const auto first = std::max(shown.top, 0);
                const auto last = std::min(shown.top + window.rows, grid.Rows());
                const auto right = std::min(shown.left + window.columns, grid.Columns());
                if (last > first && right > shown.left)
                {
                    shown.part = Window{ window.top + first - shown.top, window.left, last - first, right - shown.left };
                    shown.blank = (placement.showing == Showing::Wait || placement.showing == Showing::Text) &&
                                  grid.IsBlank(first - scrolled, shown.left, last - first, right - shown.left);
                }
            }
            return all;
        }

        // For the tests: what is registered, by id.
        std::map<std::wstring, std::shared_ptr<const Content>> Registered() const
        {
            std::map<std::wstring, std::shared_ptr<const Content>> all;
            for (const auto& [id, entry] : _contents)
            {
                all.emplace(id, entry.content);
            }
            return all;
        }

    private:
        struct Entry
        {
            std::shared_ptr<const Content> content;
            uint64_t order = 0;
        };

        struct Transfer
        {
            std::wstring id;
            uint64_t last = 0;
            int next = 0;
            // The piece that was asked for, because it got lost.
            int asked = -1;
            size_t section = 0;
            // The metadata, the content and the picture.
            std::array<std::string, 3> parts;
            std::optional<Metadata> meta;
            // It went wrong. Kept, so that the pieces that are on their way get no answer.
            bool failed = false;
        };

        std::vector<Placement> _placements;
        std::map<std::wstring, Entry> _contents;
        std::vector<Transfer> _transfers;
        uint64_t _counter = 0;

        template<typename T>
        size_t _erase(T&& predicate)
        {
            return std::erase_if(_placements, [&](const auto& placement) {
                const auto gone = predicate(placement);
                if (gone)
                {
                    _letGo(placement);
                }
                return gone;
            });
        }

        static void _letGo(const Placement& placement)
        {
            if (const auto anchor = placement.anchor.lock())
            {
                anchor->used = false;
            }
        }

        // A placement goes with the line that it starts on.
        void _sweep()
        {
            std::erase_if(_placements, [](const auto& placement) { return !placement.hidden && placement.anchor.expired(); });
        }

        static std::wstring _error(const wchar_t* name)
        {
            return std::wstring{ L";e=" } + name;
        }

        std::wstring _register(const Message& message, const uint64_t now)
        {
            static constexpr std::array<std::wstring_view, 3> sections{ L"meta", L"body", L"png" };

            const auto id = message.Find(L"i").value_or(L"");
            const auto n = details::number(message.Find(L"n").value_or(L""));
            const auto section = gsl::narrow_cast<size_t>(std::ranges::find(sections, message.Find(L"s").value_or(L"")) - sections.begin());
            if (!details::isId(id) || !n || section == sections.size())
            {
                return _error(L"EINVAL");
            }

            std::erase_if(_transfers, [&](const auto& t) { return now - t.last > MaxPause || (*n == 0 && t.id == id); });
            auto it = std::ranges::find(_transfers, id, &Transfer::id);
            if (it == _transfers.end())
            {
                if (_transfers.size() >= MaxUnfinished)
                {
                    const auto dead = std::ranges::find(_transfers, true, &Transfer::failed);
                    if (dead == _transfers.end())
                    {
                        return _error(L"ELIMIT");
                    }
                    _transfers.erase(dead);
                }
                _transfers.push_back({ .id = std::wstring{ id } });
                it = _transfers.end() - 1;
            }

            auto& t = *it;
            t.last = now;
            if (t.failed || *n < t.next)
            {
                return {};
            }
            if (*n > t.next)
            {
                return std::exchange(t.asked, t.next) == t.next ? std::wstring{} : L";e=ELOST;n=" + std::to_wstring(t.next);
            }

            const auto fail = [&](const wchar_t* name) {
                t.failed = true;
                t.parts = {};
                return _error(name);
            };

            if (section < t.section)
            {
                return fail(L"EINVAL");
            }
            t.section = section;
            const auto last = message.Find(L"m") != L"1";
            details::decode(message.data, t.parts[section]);
            if (t.parts[0].size() > MaxMeta)
            {
                return fail(L"ETOOBIG");
            }
            if ((section > 0 || last) && !t.meta)
            {
                if (const auto error = _readMetadata(t))
                {
                    return fail(error);
                }
            }
            const std::array<size_t, 3> promised{ 0, t.meta ? t.meta->size : 0, t.meta ? t.meta->png : 0 };
            if (section > 0 && t.parts[section].size() > promised[section])
            {
                return fail(L"EINVAL");
            }
            t.next++;
            if (!last)
            {
                return {};
            }
            if (t.parts[1].size() != promised[1] || t.parts[2].size() != promised[2])
            {
                return fail(L"EINVAL");
            }
            if (!_makeRoom(t))
            {
                return fail(L"ELIMIT");
            }

            auto content = std::make_shared<Content>(Content{ t.id, std::move(*t.meta), std::move(t.parts[1]), std::move(t.parts[2]) });
            _contents.insert_or_assign(t.id, Entry{ std::move(content), ++_counter });
            _transfers.erase(it);
            return L";e=ok";
        }

        const wchar_t* _readMetadata(Transfer& t) const
        {
            // JSON that isn't UTF-8 isn't JSON. jsoncpp wouldn't mind.
            const auto& text = t.parts[0];
            if (text.empty() || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), gsl::narrow_cast<int>(text.size()), nullptr, 0))
            {
                return L"EINVAL";
            }
            Json::Value json;
            try
            {
                Json::CharReaderBuilder builder;
                builder["allowComments"] = false;
                builder["allowTrailingCommas"] = false;
                builder["failIfExtra"] = true;
                builder["stackLimit"] = 32;
                const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
                if (!reader->parse(text.data(), text.data() + text.size(), &json, nullptr))
                {
                    return L"EINVAL";
                }
            }
            catch (...)
            {
                return L"EINVAL";
            }

            auto meta = ReadMetadata(json);
            if (!meta)
            {
                return L"EINVAL";
            }
            meta->text = Clean(meta->text, 1024);
            meta->title = Clean(meta->title, 128);
            if (meta->text.empty())
            {
                return L"EINVAL";
            }
            if (std::ranges::find(settings.types, meta->type) == settings.types.end())
            {
                return L"ENOTSUP";
            }
            if (meta->size > settings.maxContent || meta->png > MaxPng)
            {
                return L"ETOOBIG";
            }
            t.meta = std::move(meta);
            return nullptr;
        }

        // Forgets what was registered longest ago and isn't placed, until there is room for one more.
        bool _makeRoom(const Transfer& t)
        {
            const auto fits = [&]() {
                auto others = _contents.size();
                auto stored = t.parts[1].size() + t.parts[2].size();
                for (const auto& [id, entry] : _contents)
                {
                    if (id == t.id)
                    {
                        others--;
                        continue;
                    }
                    stored += entry.content->body.size() + entry.content->png.size();
                }
                return others < MaxRegistrations && stored <= MaxStored;
            };
            while (!fits())
            {
                auto oldest = _contents.end();
                for (auto it = _contents.begin(); it != _contents.end(); ++it)
                {
                    if (it->first != t.id && std::ranges::find(_placements, it->first, &Placement::id) == _placements.end() &&
                        (oldest == _contents.end() || it->second.order < oldest->second.order))
                    {
                        oldest = it;
                    }
                }
                if (oldest == _contents.end())
                {
                    return false;
                }
                _contents.erase(oldest);
            }
            return true;
        }

        std::wstring _place(const Message& message, Grid& grid)
        {
            using details::number;

            const auto id = message.Find(L"i").value_or(L"");
            const auto p = number(message.Find(L"p").value_or(L"1")).value_or(0);
            const auto r = number(message.Find(L"r").value_or(L"")).value_or(0);
            const auto c = number(message.Find(L"c").value_or(L"")).value_or(0);
            const auto y = message.Find(L"y");
            const auto x = message.Find(L"x");
            auto window = std::optional{ Window{ 0, 0, r, c } };
            if (const auto w = message.Find(L"w"))
            {
                window = _readWindow(*w);
            }
            if (!details::isId(id) || p < 1 || p > 65535 || r < 1 || r > MaxRows || c < 1 || c > MaxColumns ||
                !window || window->top + window->rows > r || window->left + window->columns > c || y.has_value() != x.has_value())
            {
                return _error(L"EINVAL");
            }

            const auto entry = _contents.find(std::wstring{ id });
            if (entry == _contents.end())
            {
                return _error(L"ENOENT");
            }

            const auto hidden = !window->rows || !window->columns;
            const auto cursor = grid.Cursor();
            const auto row = y ? number(*y).value_or(0) - 1 : cursor.first;
            const auto column = x ? number(*x).value_or(0) - 1 : std::min(cursor.second, grid.Columns() - 1);
            if (!hidden && (row < 0 || row >= grid.Rows() || column < 0 || column >= grid.Columns()))
            {
                return _error(L"EINVAL");
            }

            auto it = std::ranges::find_if(_placements, [&](const auto& placement) { return placement.id == id && placement.number == p; });
            if (it == _placements.end() && _placements.size() >= MaxPlacements)
            {
                return _error(L"ELIMIT");
            }
            const auto& meta = entry->second.content->meta;
            if (meta.IsUrl() && WayTo(meta, settings.self, settings.routes) == Way::Refused)
            {
                return _error(L"EROUTE");
            }

            if (it == _placements.end())
            {
                _placements.push_back({ .serial = ++_counter, .id = std::wstring{ id }, .number = p, .showing = settings.first });
                it = _placements.end() - 1;
            }
            it->order = ++_counter;
            it->rows = r;
            it->columns = c;
            it->window = *window;
            it->hidden = hidden;
            it->alternate = grid.IsAlternate();
            _letGo(*it);
            it->anchor = hidden ? nullptr : grid.Attach(row, column);

            static constexpr std::array<const wchar_t*, 4> names{ L"wait", L"live", L"png", L"text" };
            return std::wstring{ L";e=ok;s=" } + names.at(static_cast<size_t>(it->showing));
        }

        static std::optional<Window> _readWindow(std::wstring_view text)
        {
            std::array<int, 4> parts{};
            for (size_t i = 0; i < parts.size(); i++)
            {
                const auto comma = text.find(L',');
                const auto value = details::number(text.substr(0, comma));
                if (!value || (comma == std::wstring_view::npos) != (i == 3))
                {
                    return std::nullopt;
                }
                parts.at(i) = *value;
                text.remove_prefix(i == 3 ? 0 : comma + 1);
            }
            return Window{ parts[0], parts[1], parts[2], parts[3] };
        }

        std::wstring _remove(const Message& message)
        {
            const auto id = message.Find(L"i");
            const auto p = message.Find(L"p");
            const auto number = details::number(p.value_or(L"1")).value_or(0);
            if ((id && !details::isId(*id)) || (p && (!number || !id)))
            {
                return _error(L"EINVAL");
            }
            const auto removed = _erase([&](const auto& placement) {
                return (!id || placement.id == *id) && (!p || placement.number == number);
            });
            if (p)
            {
                return removed ? L";e=ok" : _error(L"ENOENT");
            }
            if (!id)
            {
                Reset();
                return L";e=ok";
            }
            std::erase_if(_transfers, [&](const auto& t) { return t.id == *id; });
            return _contents.erase(std::wstring{ *id }) ? L";e=ok" : _error(L"ENOENT");
        }
    };
}
