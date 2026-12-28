// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a web page says about itself in its head: the tags made for link previews,
// then its title and description. The page is read as text. Nothing in it is run,
// and nothing it names is fetched from here.

#pragma once

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Microsoft::Terminal::WebLinks
{
    struct PageHead
    {
        std::wstring title;
        std::wstring description;
        std::wstring siteName;
        std::wstring picture; // as written on the page
        std::wstring icon; // as written on the page
    };

    namespace details
    {
        inline std::string LowerAscii(const std::string_view text)
        {
            std::string out{ text };
            std::transform(out.begin(), out.end(), out.begin(), [](const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
            return out;
        }

        constexpr bool IsSpace(const wchar_t c) noexcept
        {
            return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == L'\f';
        }

        inline UINT CodePage(const std::string_view charset)
        {
            static constexpr std::array<std::pair<std::string_view, UINT>, 30> pages{ {
                { "utf-8", CP_UTF8 }, { "utf8", CP_UTF8 }, { "us-ascii", 1252 }, { "ascii", 1252 }, { "iso-8859-1", 1252 }, { "latin1", 1252 }, { "windows-1252", 1252 }, { "cp1252", 1252 }, { "iso-8859-2", 28592 }, { "windows-1250", 1250 }, { "windows-1251", 1251 }, { "cp1251", 1251 }, { "koi8-r", 20866 }, { "koi8-u", 21866 }, { "iso-8859-5", 28595 }, { "windows-1253", 1253 }, { "iso-8859-7", 28597 }, { "windows-1254", 1254 }, { "iso-8859-9", 1254 }, { "windows-1255", 1255 }, { "windows-1256", 1256 }, { "windows-1257", 1257 }, { "windows-1258", 1258 }, { "iso-8859-15", 28605 }, { "shift_jis", 932 }, { "shift-jis", 932 }, { "gb2312", 936 }, { "gbk", 936 }, { "big5", 950 }, { "euc-kr", 949 },
            } };
            const auto name = LowerAscii(charset);
            for (const auto& [known, page] : pages)
            {
                if (known == name)
                {
                    return page;
                }
            }
            return name == "euc-jp" ? 20932 : name == "gb18030" ? 54936 :
                                                                  0;
        }

        // The value of charset= in a header or in a meta tag.
        inline std::string CharsetIn(const std::string_view text)
        {
            const auto lower = LowerAscii(text);
            auto at = lower.find("charset");
            while (at != lower.npos)
            {
                auto i = at + 7;
                while (i < lower.size() && (lower[i] == ' ' || lower[i] == '\t'))
                {
                    ++i;
                }
                if (i < lower.size() && lower[i] == '=')
                {
                    ++i;
                    while (i < lower.size() && (lower[i] == ' ' || lower[i] == '"' || lower[i] == '\''))
                    {
                        ++i;
                    }
                    const auto end = std::min(lower.find_first_of(" \"'>;/\t\r\n", i), lower.size());
                    return lower.substr(i, end - i);
                }
                at = lower.find("charset", i);
            }
            return {};
        }

        inline std::wstring ToWide(const std::string_view bytes, const UINT page)
        {
            if (bytes.empty())
            {
                return {};
            }
            const auto length = MultiByteToWideChar(page, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>(std::max(length, 0)), L'\0');
            MultiByteToWideChar(page, 0, bytes.data(), static_cast<int>(bytes.size()), out.data(), length);
            return out;
        }

        inline void AppendCodePoint(std::wstring& out, const uint32_t code)
        {
            if (code == 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
            {
                out.push_back(0xfffd);
            }
            else if (code > 0xffff)
            {
                out.push_back(static_cast<wchar_t>(0xd800 + ((code - 0x10000) >> 10)));
                out.push_back(static_cast<wchar_t>(0xdc00 + ((code - 0x10000) & 0x3ff)));
            }
            else
            {
                out.push_back(static_cast<wchar_t>(code));
            }
        }

        inline std::wstring DecodeEntities(const std::wstring_view text)
        {
            static constexpr std::array<std::pair<std::wstring_view, wchar_t>, 34> names{ {
                { L"amp", L'&' }, { L"lt", L'<' }, { L"gt", L'>' }, { L"quot", L'"' }, { L"apos", L'\'' }, { L"nbsp", L' ' }, { L"ndash", L'\x2013' }, { L"mdash", L'\x2014' }, { L"hellip", L'\x2026' }, { L"lsquo", L'\x2018' }, { L"rsquo", L'\x2019' }, { L"ldquo", L'\x201c' }, { L"rdquo", L'\x201d' }, { L"laquo", L'\xab' }, { L"raquo", L'\xbb' }, { L"middot", L'\xb7' }, { L"bull", L'\x2022' }, { L"copy", L'\xa9' }, { L"reg", L'\xae' }, { L"trade", L'\x2122' }, { L"euro", L'\x20ac' }, { L"pound", L'\xa3' }, { L"deg", L'\xb0' }, { L"times", L'\xd7' }, { L"eacute", L'\xe9' }, { L"egrave", L'\xe8' }, { L"agrave", L'\xe0' }, { L"ccedil", L'\xe7' }, { L"auml", L'\xe4' }, { L"ouml", L'\xf6' }, { L"uuml", L'\xfc' }, { L"szlig", L'\xdf' }, { L"rarr", L'\x2192' }, { L"larr", L'\x2190' },
            } };
            std::wstring out;
            out.reserve(text.size());
            for (size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] != L'&')
                {
                    out.push_back(text[i]);
                    continue;
                }
                const auto end = text.find(L';', i);
                if (end == text.npos || end - i > 12 || end == i + 1)
                {
                    out.push_back(L'&');
                    continue;
                }
                const auto name = text.substr(i + 1, end - i - 1);
                if (name[0] == L'#')
                {
                    const auto hex = name.size() > 1 && (name[1] == L'x' || name[1] == L'X');
                    uint32_t code = 0;
                    auto valid = name.size() > (hex ? 2u : 1u);
                    for (const auto c : name.substr(hex ? 2 : 1))
                    {
                        const auto lower = c >= L'A' && c <= L'F' ? static_cast<wchar_t>(c + 32) : c;
                        const auto digit = lower >= L'0' && lower <= L'9' ? lower - L'0' : hex && lower >= L'a' && lower <= L'f' ? lower - L'a' + 10 :
                                                                                                                                   -1;
                        if (digit < 0)
                        {
                            valid = false;
                            break;
                        }
                        code = std::min<uint32_t>(code * (hex ? 16 : 10) + digit, 0x110000);
                    }
                    if (valid)
                    {
                        AppendCodePoint(out, code);
                        i = end;
                        continue;
                    }
                }
                else if (const auto known = std::find_if(names.begin(), names.end(), [&](const auto& n) { return n.first == name; }); known != names.end())
                {
                    out.push_back(known->second);
                    i = end;
                    continue;
                }
                out.push_back(L'&');
            }
            return out;
        }

        // One line of plain text of a sensible length. Characters that turn the
        // direction of text, or are not seen, could make a page look like another.
        inline std::wstring Tidy(const std::wstring_view text, const size_t limit)
        {
            std::wstring out;
            auto space = false;
            for (const auto c : text)
            {
                if (IsSpace(c) || c == 0xa0 || c == 0x2028 || c == 0x2029 || c == 0x85)
                {
                    space = !out.empty();
                    continue;
                }
                if (c < 0x20 || (c >= 0x7f && c < 0xa0) || (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff || c == 0xad || c == 0x61c)
                {
                    continue;
                }
                if (out.size() + 2 > limit)
                {
                    if (!out.empty() && out.back() >= 0xd800 && out.back() <= 0xdbff)
                    {
                        out.pop_back();
                    }
                    out.push_back(0x2026);
                    return out;
                }
                if (space)
                {
                    out.push_back(L' ');
                    space = false;
                }
                out.push_back(c);
            }
            return out;
        }

        inline bool StartsWithNoCase(const std::wstring_view text, const size_t at, const std::wstring_view lower)
        {
            if (at + lower.size() > text.size())
            {
                return false;
            }
            for (size_t i = 0; i < lower.size(); ++i)
            {
                const auto c = text[at + i];
                if ((c >= L'A' && c <= L'Z' ? c + 32 : c) != lower[i])
                {
                    return false;
                }
            }
            return true;
        }

        inline size_t FindNoCase(const std::wstring_view text, size_t at, const std::wstring_view lower)
        {
            for (; at + lower.size() <= text.size(); ++at)
            {
                if (StartsWithNoCase(text, at, lower))
                {
                    return at;
                }
            }
            return text.npos;
        }

        using Attributes = std::vector<std::pair<std::wstring, std::wstring>>;

        inline std::wstring Attribute(const Attributes& attributes, const std::wstring_view name)
        {
            for (const auto& [key, value] : attributes)
            {
                if (key == name)
                {
                    return value;
                }
            }
            return {};
        }

        // Reads from just after the tag's name to just after its ">".
        inline Attributes ReadAttributes(const std::wstring_view html, size_t& at)
        {
            Attributes found;
            while (at < html.size() && html[at] != L'>')
            {
                if (IsSpace(html[at]) || html[at] == L'/')
                {
                    ++at;
                    continue;
                }
                const auto nameStart = at;
                while (at < html.size() && !IsSpace(html[at]) && html[at] != L'=' && html[at] != L'>' && html[at] != L'/')
                {
                    ++at;
                }
                if (at == nameStart)
                {
                    ++at; // a stray "="
                    continue;
                }
                std::wstring name{ html.substr(nameStart, at - nameStart) };
                std::transform(name.begin(), name.end(), name.begin(), [](const wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
                while (at < html.size() && IsSpace(html[at]))
                {
                    ++at;
                }
                std::wstring value;
                if (at < html.size() && html[at] == L'=')
                {
                    ++at;
                    while (at < html.size() && IsSpace(html[at]))
                    {
                        ++at;
                    }
                    if (at < html.size() && (html[at] == L'"' || html[at] == L'\''))
                    {
                        const auto end = html.find(html[at], at + 1);
                        if (end == html.npos)
                        {
                            at = html.size(); // cut off in the middle
                            return found;
                        }
                        value = html.substr(at + 1, end - at - 1);
                        at = end + 1;
                    }
                    else
                    {
                        const auto start = at;
                        while (at < html.size() && !IsSpace(html[at]) && html[at] != L'>')
                        {
                            ++at;
                        }
                        value = html.substr(start, at - start);
                    }
                }
                if (found.size() < 64)
                {
                    found.emplace_back(std::move(name), DecodeEntities(value));
                }
            }
            if (at < html.size())
            {
                ++at;
            }
            return found;
        }
    }

    // The page as text. The server's word goes first, then the page's own.
    inline std::wstring DecodePage(std::string_view bytes, const std::string_view contentType)
    {
        using namespace details;
        if (bytes.starts_with("\xef\xbb\xbf"))
        {
            return ToWide(bytes.substr(3), CP_UTF8);
        }
        if (bytes.starts_with("\xff\xfe") || bytes.starts_with("\xfe\xff"))
        {
            const auto big = bytes[0] == '\xfe';
            std::wstring out;
            for (size_t i = 2; i + 1 < bytes.size(); i += 2)
            {
                const auto a = static_cast<uint8_t>(bytes[i]), b = static_cast<uint8_t>(bytes[i + 1]);
                out.push_back(static_cast<wchar_t>(big ? (a << 8 | b) : (b << 8 | a)));
            }
            return out;
        }
        auto page = CodePage(CharsetIn(contentType));
        if (!page)
        {
            page = CodePage(CharsetIn(bytes.substr(0, 4096)));
        }
        if (!page)
        {
            // The last characters may be cut in half, which says nothing about the page.
            const auto whole = bytes.substr(0, bytes.size() > 4 ? bytes.find_last_of("<> \n", bytes.size() - 1) == bytes.npos ? bytes.size() : bytes.find_last_of("<> \n", bytes.size() - 1) : bytes.size());
            page = whole.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, whole.data(), static_cast<int>(whole.size()), nullptr, 0) > 0 ? CP_UTF8 : 1252;
        }
        return ToWide(bytes, page);
    }

    // Whether everything ParseHead reads has arrived, so the rest can stay unread.
    inline bool HeadComplete(const std::string_view bytes, const size_t from = 0)
    {
        const auto start = from > 8 ? from - 8 : 0;
        const auto lower = details::LowerAscii(bytes.substr(start));
        return lower.find("</head") != lower.npos || lower.find("<body") != lower.npos;
    }

    inline PageHead ParseHead(const std::wstring_view html)
    {
        using namespace details;
        PageHead head;
        std::wstring plainTitle, plainDescription, twitterTitle, twitterDescription, twitterPicture, appName;
        auto iconRank = 0;

        size_t at = 0;
        while ((at = html.find(L'<', at)) != html.npos)
        {
            ++at;
            if (html.substr(at, 3) == L"!--")
            {
                const auto end = html.find(L"-->", at + 3);
                if (end == html.npos)
                {
                    break;
                }
                at = end + 3;
                continue;
            }
            const auto nameStart = at;
            while (at < html.size() && !IsSpace(html[at]) && html[at] != L'>' && html[at] != L'/')
            {
                ++at;
            }
            const auto is = [&](const std::wstring_view name) {
                return at - nameStart == name.size() && StartsWithNoCase(html, nameStart, name);
            };
            if (is(L"body") || (at == nameStart && StartsWithNoCase(html, at, L"/head")))
            {
                break;
            }
            const auto title = is(L"title"), meta = is(L"meta"), link = is(L"link");
            std::wstring_view closing;
            for (const auto& [name, close] : { std::pair<std::wstring_view, std::wstring_view>{ L"script", L"</script" }, { L"style", L"</style" }, { L"noscript", L"</noscript" }, { L"template", L"</template" }, { L"svg", L"</svg" }, { L"title", L"</title" } })
            {
                if (is(name))
                {
                    closing = close;
                }
            }

            const auto attributes = ReadAttributes(html, at);
            if (!closing.empty())
            {
                // What is inside these is text, whatever it looks like.
                const auto end = FindNoCase(html, at, closing);
                if (title && plainTitle.empty() && end != html.npos)
                {
                    plainTitle = DecodeEntities(html.substr(at, end - at));
                }
                if (end == html.npos)
                {
                    break;
                }
                at = end + closing.size();
                continue;
            }

            if (meta)
            {
                auto name = Attribute(attributes, L"property");
                if (name.empty())
                {
                    name = Attribute(attributes, L"name");
                }
                std::transform(name.begin(), name.end(), name.begin(), [](const wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
                const auto take = [&](std::wstring& into) {
                    if (into.empty())
                    {
                        into = Attribute(attributes, L"content");
                    }
                };
                if (name == L"og:title") take(head.title);
                else if (name == L"og:description") take(head.description);
                else if (name == L"og:site_name") take(head.siteName);
                else if (name == L"og:image" || name == L"og:image:url" || name == L"og:image:secure_url") take(head.picture);
                else if (name == L"twitter:title") take(twitterTitle);
                else if (name == L"twitter:description") take(twitterDescription);
                else if (name == L"twitter:image" || name == L"twitter:image:src") take(twitterPicture);
                else if (name == L"description") take(plainDescription);
                else if (name == L"application-name") take(appName);
            }
            else if (link)
            {
                auto rel = L" " + Attribute(attributes, L"rel") + L" ";
                std::transform(rel.begin(), rel.end(), rel.begin(), [](const wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
                const auto href = Attribute(attributes, L"href");
                const auto path = href.substr(0, href.find_first_of(L"?#"));
                const auto vector = path.ends_with(L".svg") || Attribute(attributes, L"type").find(L"svg") != std::wstring::npos;
                // Drawings are left out: they are programs of a kind, and the parser
                // for them would run on whatever a stranger's page sends.
                if (!href.empty() && !vector && !href.starts_with(L"data:"))
                {
                    const auto sizes = Attribute(attributes, L"sizes");
                    const auto rank = rel.find(L" icon ") != rel.npos ? (sizes == L"32x32" || sizes == L"48x48" ? 4 : 3) :
                                      rel.find(L" apple-touch-icon ") != rel.npos ? 2 :
                                                                                    0;
                    if (rank > iconRank)
                    {
                        iconRank = rank;
                        head.icon = href;
                    }
                }
            }
        }

        const auto first = [](const std::wstring& a, const std::wstring& b, const std::wstring& c, const size_t limit) {
            for (const auto* text : { &a, &b, &c })
            {
                if (auto tidy = Tidy(*text, limit); !tidy.empty())
                {
                    return tidy;
                }
            }
            return std::wstring{};
        };
        head.title = first(head.title, twitterTitle, plainTitle, 300);
        head.description = first(head.description, twitterDescription, plainDescription, 600);
        head.siteName = first(head.siteName, appName, {}, 80);
        if (head.picture.empty())
        {
            head.picture = twitterPicture;
        }
        return head;
    }
}
