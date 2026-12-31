// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which web addresses may be asked for details when somebody points at a link.
//
// The address comes from whatever a program printed, so nothing about it can be
// trusted. Everything here is text and bytes only; the requests are in
// TerminalApp/WebPageFetcher.h. Parse() is the only parser: what it takes apart is
// what is checked and also what is sent, so no second reading of an address can
// disagree with the first.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Microsoft::Terminal::WebLinks
{
    struct Address
    {
        bool secure{ false };
        bool userInfo{ false };
        std::wstring host; // lower case, no brackets, no trailing dot
        uint16_t port{ 0 };
        std::wstring path; // starts with "/"
        std::wstring query; // without the "?"
        std::wstring fragment; // without the "#"

        std::wstring PathAndQuery() const
        {
            return query.empty() ? path : path + L"?" + query;
        }

        std::wstring Origin() const
        {
            const auto v6 = host.find(L':') != host.npos;
            std::wstring text{ secure ? L"https://" : L"http://" };
            text += v6 ? L"[" + host + L"]" : host;
            if (port != (secure ? 443 : 80))
            {
                text += L":" + std::to_wstring(port);
            }
            return text;
        }

        // The address as it is asked for: the fragment is never sent.
        std::wstring Text() const
        {
            return Origin() + PathAndQuery();
        }
    };

    // How a machine on the user's own network is written in the list of allowed sites. The
    // plain name stands for a site on the internet, and is no yes to the network when that
    // name leads there one day.
    inline constexpr std::wstring_view NetworkPrefix{ L"network:" };

    inline std::wstring NetworkSite(const std::wstring_view host)
    {
        return std::wstring{ NetworkPrefix }.append(host);
    }

    namespace details
    {
        constexpr wchar_t Lower(const wchar_t c) noexcept
        {
            return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c;
        }
        constexpr bool IsLower(const wchar_t c) noexcept { return c >= L'a' && c <= L'z'; }
        constexpr bool IsUpper(const wchar_t c) noexcept { return c >= L'A' && c <= L'Z'; }
        constexpr bool IsDigit(const wchar_t c) noexcept { return c >= L'0' && c <= L'9'; }
        constexpr bool IsAlnum(const wchar_t c) noexcept { return IsLower(c) || IsUpper(c) || IsDigit(c); }

        inline std::wstring LowerText(const std::wstring_view text)
        {
            std::wstring out{ text };
            std::transform(out.begin(), out.end(), out.begin(), Lower);
            return out;
        }

        constexpr int HexValue(const wchar_t c) noexcept
        {
            const auto l = Lower(c);
            return IsDigit(l) ? l - L'0' : (l >= L'a' && l <= L'f') ? l - L'a' + 10 :
                                                                      -1;
        }

        // "%74oken" is "token". Repeated, because an address inside an address is
        // escaped twice.
        inline std::wstring Unescape(std::wstring text)
        {
            for (auto round = 0; round < 4 && text.find(L'%') != text.npos; ++round)
            {
                std::wstring out;
                out.reserve(text.size());
                for (size_t i = 0; i < text.size(); ++i)
                {
                    if (text[i] == L'%' && i + 2 < text.size() && HexValue(text[i + 1]) >= 0 && HexValue(text[i + 2]) >= 0)
                    {
                        out.push_back(static_cast<wchar_t>(HexValue(text[i + 1]) * 16 + HexValue(text[i + 2])));
                        i += 2;
                    }
                    else
                    {
                        out.push_back(text[i]);
                    }
                }
                if (out == text)
                {
                    break;
                }
                text = std::move(out);
            }
            return text;
        }

        inline std::vector<std::wstring_view> Split(const std::wstring_view text, const std::wstring_view separators)
        {
            std::vector<std::wstring_view> parts;
            size_t start = 0;
            while (start <= text.size())
            {
                const auto end = std::min(text.find_first_of(separators, start), text.size());
                if (end > start)
                {
                    parts.push_back(text.substr(start, end - start));
                }
                start = end + 1;
            }
            return parts;
        }

        // "resetPassword", "reset-password" and "RESET_PASSWORD" are the same two words.
        inline std::vector<std::wstring> Words(const std::wstring_view text)
        {
            std::vector<std::wstring> words;
            std::wstring word;
            const auto flush = [&]() {
                if (!word.empty())
                {
                    words.push_back(std::move(word));
                    word.clear();
                }
            };
            for (size_t i = 0; i < text.size(); ++i)
            {
                const auto c = text[i];
                if (!IsLower(c) && !IsUpper(c))
                {
                    flush();
                    continue;
                }
                if (IsUpper(c) && i > 0 && IsLower(text[i - 1]))
                {
                    flush();
                }
                word.push_back(Lower(c));
            }
            flush();
            return words;
        }

        template<size_t N>
        bool AnyOf(const std::wstring_view word, const std::array<std::wstring_view, N>& list)
        {
            return std::find(list.begin(), list.end(), word) != list.end();
        }

        // A part of a name a person would write: "tabs", "Tabs", "TABS", "2026", "mp3", "v2".
        inline bool WordLike(const std::wstring_view part)
        {
            size_t lower = 0, upper = 0, digit = 0, turns = 0;
            for (size_t i = 0; i < part.size(); ++i)
            {
                lower += IsLower(part[i]);
                upper += IsUpper(part[i]);
                digit += IsDigit(part[i]);
                turns += i > 0 && IsDigit(part[i]) != IsDigit(part[i - 1]);
            }
            if (digit == part.size())
            {
                return part.size() < 16;
            }
            if (digit > 0 && (turns > 1 || digit > 4))
            {
                return false;
            }
            // "windowTabs" has a capital for each word, a key has them everywhere.
            return upper == 0 || lower == 0 || (upper == 1 && IsUpper(part[0])) || (digit == 0 && upper * 4 <= part.size());
        }

        // One unbroken run of letters and digits.
        inline bool RandomRun(const std::wstring_view run)
        {
            size_t lower = 0, upper = 0, digit = 0, vowels = 0, caseTurns = 0;
            auto hex = true;
            for (size_t i = 0; i < run.size(); ++i)
            {
                const auto c = run[i];
                lower += IsLower(c);
                upper += IsUpper(c);
                digit += IsDigit(c);
                hex = hex && HexValue(c) >= 0;
                const auto l = Lower(c);
                vowels += l == L'a' || l == L'e' || l == L'i' || l == L'o' || l == L'u' || l == L'y';
                caseTurns += i > 0 && ((IsLower(c) && IsUpper(run[i - 1])) || (IsUpper(c) && IsLower(run[i - 1])));
            }
            const auto letters = lower + upper;
            if (letters == 0)
            {
                return run.size() >= 20;
            }
            if (run.size() >= 12 && lower && upper && digit)
            {
                return true;
            }
            if (run.size() < 16)
            {
                return false;
            }
            return digit > 0 || hex || run.size() >= 48 || caseTurns * 3 >= run.size() || vowels * 6 < letters;
        }

        // Anything that could be a key somebody was given: 8-4-4-4-12, base64, hex.
        inline bool LooksRandom(const std::wstring_view text)
        {
            size_t runStart = 0;
            for (size_t i = 0; i <= text.size(); ++i)
            {
                if (i == text.size() || !IsAlnum(text[i]))
                {
                    if (RandomRun(text.substr(runStart, i - runStart)))
                    {
                        return true;
                    }
                    runStart = i + 1;
                }
            }

            // Keys have dashes and underscores in them too, so the pieces are added up.
            size_t odd = 0, total = 0;
            for (const auto part : Split(text, L"-_.~+/=:, "))
            {
                total += part.size();
                odd += WordLike(part) ? 0 : part.size();
            }
            return total >= 16 && odd * 2 >= total;
        }

        // Names of parameters that carry a key, or a permission to do something.
        inline bool KeyName(const std::wstring_view name)
        {
            static constexpr std::array<std::wstring_view, 52> words{
                L"token", L"tok", L"key", L"apikey", L"sig", L"sign", L"signature", L"signed", L"hmac", L"code", L"auth", L"authorization", L"oauth", L"secret", L"password", L"passwd", L"pass", L"pwd", L"pin", L"otp", L"totp", L"session", L"sessionid", L"sess", L"sid", L"jwt", L"bearer", L"credential", L"credentials", L"cred", L"ticket", L"nonce", L"invite", L"invitation", L"confirm", L"confirmation", L"verify", L"verification", L"activate", L"activation", L"reset", L"unsubscribe", L"magic", L"assertion", L"samlresponse", L"expires", L"access", L"passcode", L"pw", L"psw", L"hash", L"challenge"
            };
            static constexpr std::array<std::wstring_view, 8> inside{
                L"token", L"secret", L"signature", L"password", L"apikey", L"accesskey", L"credential", L"sessionid"
            };

            std::wstring joined;
            for (const auto& word : Words(name))
            {
                if (AnyOf(word, words))
                {
                    return true;
                }
                joined += word;
            }
            return std::any_of(inside.begin(), inside.end(), [&](const auto part) { return joined.find(part) != joined.npos; }) ||
                   joined.starts_with(L"xamz") || joined.starts_with(L"xgoog");
        }

        // "/login/482913", "/join/aB3xYz9k": too short to tell from an ordinary part of
        // an address, except by what comes before it.
        inline bool ShortKey(const std::wstring_view path)
        {
            static constexpr std::array<std::wstring_view, 6> names{
                L"login", L"signin", L"validate", L"recover", L"recovery", L"join"
            };
            auto after = false;
            for (const auto segment : Split(path, L"/;?&="))
            {
                if (after && std::any_of(segment.begin(), segment.end(), IsDigit))
                {
                    return true;
                }
                std::wstring joined; // "sign-in" and "signIn" are "signin"
                for (const auto& word : Words(segment))
                {
                    joined += word;
                }
                after = after || AnyOf(joined, names);
            }
            return false;
        }

        // Pages whose address is itself the permission. A long title that mentions
        // one of these words is an article about it.
        inline bool KeyPath(const std::wstring_view segment)
        {
            static constexpr std::array<std::wstring_view, 34> names{
                L"token", L"tokens", L"signature", L"secret", L"unsubscribe", L"unsub", L"optout", L"confirm", L"confirmation", L"verify", L"verification", L"activate", L"activation", L"reset", L"magic", L"magiclink", L"invite", L"invites", L"invitation", L"invitations", L"oauth", L"callback", L"sso", L"saml", L"passwordless", L"otp", L"accept", L"approve", L"decline", L"rsvp", L"webhook", L"webhooks", L"hooks", L"resetpassword"
            };
            const auto words = Words(segment);
            if (words.size() > 4)
            {
                return false;
            }
            for (size_t i = 0; i < words.size(); ++i)
            {
                if (AnyOf(words[i], names) || (words[i] == L"opt" && i + 1 < words.size() && words[i + 1] == L"out"))
                {
                    return true;
                }
            }
            return false;
        }
    }

    // Nothing when this is not an http(s) address that can be asked for. Strict:
    // anything a browser would have to repair is refused.
    inline std::optional<Address> Parse(const std::wstring_view text)
    {
        using namespace details;
        if (text.size() > 4096 || std::any_of(text.begin(), text.end(), [](const wchar_t c) { return c <= L' ' || c == L'\\' || c == 0x7f || (c >= 0x80 && c <= 0xa0) || (c >= 0x2000 && c <= 0x206f) || c == 0xfeff; }))
        {
            return std::nullopt;
        }

        const auto colon = text.find(L"://");
        if (colon == text.npos)
        {
            return std::nullopt;
        }
        const auto scheme = LowerText(text.substr(0, colon));
        if (scheme != L"http" && scheme != L"https")
        {
            return std::nullopt;
        }

        Address address;
        address.secure = scheme == L"https";

        auto rest = text.substr(colon + 3);
        const auto authorityEnd = std::min(rest.find_first_of(L"/?#"), rest.size());
        auto authority = rest.substr(0, authorityEnd);
        rest.remove_prefix(authorityEnd);

        if (const auto at = authority.rfind(L'@'); at != authority.npos)
        {
            address.userInfo = true;
            authority.remove_prefix(at + 1);
        }

        std::wstring_view port;
        if (authority.starts_with(L'['))
        {
            const auto close = authority.find(L']');
            if (close == authority.npos)
            {
                return std::nullopt;
            }
            address.host = LowerText(authority.substr(1, close - 1));
            if (address.host.find(L':') == address.host.npos || address.host.find_first_not_of(L"0123456789abcdef:.") != address.host.npos)
            {
                return std::nullopt;
            }
            port = authority.substr(close + 1);
            if (!port.empty() && port[0] != L':')
            {
                return std::nullopt;
            }
        }
        else
        {
            const auto portAt = std::min(authority.find(L':'), authority.size());
            address.host = LowerText(authority.substr(0, portAt));
            port = authority.substr(portAt);
            if (address.host.ends_with(L'.'))
            {
                address.host.pop_back();
            }
            // Letters outside ASCII are turned into their "xn--" form by the fetcher.
            for (const auto c : address.host)
            {
                if (c < 0x80 && !IsAlnum(c) && c != L'-' && c != L'.' && c != L'_')
                {
                    return std::nullopt;
                }
            }
            if (address.host.starts_with(L'.') || address.host.ends_with(L'.') || address.host.find(L"..") != address.host.npos)
            {
                return std::nullopt;
            }
        }
        if (address.host.empty() || address.host.size() > 253)
        {
            return std::nullopt;
        }

        address.port = address.secure ? 443 : 80;
        if (port.size() > 1)
        {
            uint32_t value = 0;
            for (const auto c : port.substr(1))
            {
                if (!IsDigit(c) || (value = value * 10 + (c - L'0')) > 65535)
                {
                    return std::nullopt;
                }
            }
            if (value == 0)
            {
                return std::nullopt;
            }
            address.port = static_cast<uint16_t>(value);
        }

        if (const auto hash = rest.find(L'#'); hash != rest.npos)
        {
            address.fragment = rest.substr(hash + 1);
            rest = rest.substr(0, hash);
        }
        if (const auto question = rest.find(L'?'); question != rest.npos)
        {
            address.query = rest.substr(question + 1);
            rest = rest.substr(0, question);
        }
        address.path = rest.empty() ? L"/" : std::wstring{ rest };
        return address;
    }

    // Whether opening this address might use up, or give away, something that was
    // given to one person. Errs on the side of yes.
    inline bool HoldsKey(const Address& address)
    {
        using namespace details;
        if (address.userInfo)
        {
            return true;
        }

        // Names such as "3f9c….trycloudflare.com" are the key.
        if (LooksRandom(address.host) && address.host.find(L':') == address.host.npos)
        {
            return true;
        }

        const auto path = Unescape(address.path);
        if (ShortKey(path) || ShortKey(Unescape(address.fragment)))
        {
            return true;
        }
        for (const auto segment : Split(path, L"/;"))
        {
            if (KeyPath(segment))
            {
                return true;
            }
        }

        for (const auto& text : { path, Unescape(address.query), Unescape(address.fragment) })
        {
            size_t start = 0;
            while (start < text.size())
            {
                const auto end = std::min(text.find_first_of(L"/?&;=#", start), text.size());
                const std::wstring_view piece{ text.data() + start, end - start };
                if (end < text.size() && text[end] == L'=' && KeyName(piece))
                {
                    return true;
                }
                if (piece.size() > 200 || LooksRandom(piece))
                {
                    return true;
                }
                start = end + 1;
            }
        }

        // "?unsubscribe", "#access_token": a name with no value.
        for (const auto& text : { address.query, address.fragment })
        {
            const auto plain = Unescape(text);
            for (const auto piece : Split(plain, L"/?&;"))
            {
                if (piece.find(L'=') == piece.npos && KeyPath(piece))
                {
                    return true;
                }
            }
        }
        return false;
    }

    // A name that only means something on the user's own network, known without
    // looking it up.
    inline bool IsLocalName(const std::wstring_view host)
    {
        if (host.find(L':') != host.npos)
        {
            return false; // an IPv6 address: IsPublic decides
        }
        const auto dot = host.rfind(L'.');
        if (dot == host.npos)
        {
            return true;
        }
        // "127.1" and "0x7f.1" are old ways to write an address. Nobody publishes
        // a page under one.
        if (details::IsDigit(host[dot + 1]) &&
            (std::count(host.begin(), host.end(), L'.') != 3 || host.find_first_not_of(L"0123456789.") != host.npos))
        {
            return true;
        }
        static constexpr std::array<std::wstring_view, 14> endings{
            L"local", L"internal", L"localhost", L"localdomain", L"lan", L"home", L"corp", L"intranet", L"private", L"arpa", L"test", L"invalid", L"onion", L"domain"
        };
        return details::AnyOf(host.substr(dot + 1), endings);
    }

    // Whether these 4 or 16 bytes are the address of a machine on the internet.
    // IPv6 is a list of what is allowed, because most of it is not in use.
    inline bool IsPublic(const std::span<const uint8_t> bytes)
    {
        if (bytes.size() == 4)
        {
            const auto a = bytes[0], b = bytes[1], c = bytes[2];
            return !(a == 0 || a == 10 || a == 127 || a >= 224 ||
                     (a == 100 && (b & 0xc0) == 64) || // carriers' own networks
                     (a == 169 && b == 254) ||
                     (a == 172 && (b & 0xf0) == 16) ||
                     (a == 192 && b == 168) ||
                     (a == 168 && b == 63 && c == 129 && bytes[3] == 16) || // a virtual machine's own host, on Azure
                     (a == 192 && b == 0 && (c == 0 || c == 2)) ||
                     (a == 192 && b == 88 && c == 99) ||
                     (a == 198 && (b & 0xfe) == 18) ||
                     (a == 198 && b == 51 && c == 100) ||
                     (a == 203 && b == 0 && c == 113));
        }
        if (bytes.size() != 16)
        {
            return false;
        }

        // An IPv4 address written as IPv6, and the one form of it that translators
        // on IPv6-only networks use.
        const auto zeros = [&](const size_t from, const size_t to) {
            return std::all_of(bytes.begin() + from, bytes.begin() + to, [](const auto b) { return b == 0; });
        };
        if ((zeros(0, 10) && bytes[10] == 0xff && bytes[11] == 0xff) ||
            (bytes[0] == 0 && bytes[1] == 0x64 && bytes[2] == 0xff && bytes[3] == 0x9b && zeros(4, 12)))
        {
            return IsPublic(bytes.subspan(12));
        }

        if ((bytes[0] & 0xe0) != 0x20)
        {
            return false;
        }
        return !((bytes[0] == 0x20 && bytes[1] == 0x01 && bytes[2] < 0x02) || // tunnels and other special uses
                 (bytes[0] == 0x20 && bytes[1] == 0x01 && bytes[2] == 0x0d && bytes[3] == 0xb8) ||
                 (bytes[0] == 0x20 && bytes[1] == 0x02) || // 6to4 holds any IPv4 address
                 (bytes[0] == 0x3f && bytes[1] == 0xff && bytes[2] < 0x10));
    }

    // A yes to "example.com" is one to "www.example.com", where it often leads.
    inline bool SameSite(std::wstring_view a, std::wstring_view b)
    {
        constexpr std::wstring_view www{ L"www." };
        a.remove_prefix(a.starts_with(www) ? www.size() : 0);
        b.remove_prefix(b.starts_with(www) ? www.size() : 0);
        return a == b;
    }

    // Web servers do not listen on these, and other things do.
    inline bool PortAllowed(const uint16_t port)
    {
        return port == 80 || port == 443 || port >= 1024;
    }

    // What an address found on a page, or in a redirect, means there.
    inline std::optional<Address> Resolve(const Address& base, const std::wstring_view found)
    {
        const auto trimmedStart = found.find_first_not_of(L" \t\r\n");
        if (trimmedStart == found.npos)
        {
            return std::nullopt;
        }
        const auto link = found.substr(trimmedStart, found.find_last_not_of(L" \t\r\n") - trimmedStart + 1);

        if (link.starts_with(L"//"))
        {
            return Parse((base.secure ? L"https:" : L"http:") + std::wstring{ link });
        }
        const auto special = std::min(link.find_first_of(L"/?#"), link.size());
        if (link.substr(0, special).find(L':') != link.npos)
        {
            return Parse(link);
        }

        std::wstring path;
        if (link[0] == L'/')
        {
            path = link;
        }
        else if (link[0] == L'?')
        {
            path = base.path + std::wstring{ link };
        }
        else if (link[0] == L'#')
        {
            path = base.PathAndQuery() + std::wstring{ link };
        }
        else
        {
            path = base.path.substr(0, base.path.rfind(L'/') + 1) + std::wstring{ link };
        }

        const auto pathEnd = std::min(path.find_first_of(L"?#"), path.size());
        std::vector<std::wstring_view> parts;
        const std::wstring_view plain{ path.data(), pathEnd };
        auto folder = false;
        size_t start = 1;
        while (start <= plain.size())
        {
            const auto end = std::min(plain.find(L'/', start), plain.size());
            const auto part = plain.substr(start, end - start);
            folder = part.empty() || part == L"." || part == L"..";
            if (part == L"..")
            {
                if (!parts.empty())
                {
                    parts.pop_back();
                }
            }
            else if (!part.empty() && part != L".")
            {
                parts.push_back(part);
            }
            start = end + 1;
        }
        std::wstring clean;
        for (const auto part : parts)
        {
            clean += L'/';
            clean += part;
        }
        if (folder || clean.empty())
        {
            clean += L'/';
        }
        return Parse(base.Origin() + clean + path.substr(pathEnd));
    }
}
