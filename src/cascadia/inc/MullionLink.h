// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reading mullion:// links.
//
// Any web page can have such a link, so everything in one is untrusted. This
// takes the few forms it knows and nothing that merely looks like them:
//
//   mullion://open?folder=C:\src&profile=PowerShell
//   mullion://run?command=git%20status&folder=C:\src
//   mullion://workspace?name=work
//   mullion://session?id=0a1b2c3d-…
//
// Nothing here opens anything. `run` is shown to the user first, character by
// character, which is why text that would display as something else is refused.

#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace MullionLink
{
    inline constexpr std::wstring_view Scheme{ L"mullion:" };
    // The Test build's own, so that it never takes links from the one in use.
    inline constexpr std::wstring_view TestScheme{ L"mullion-test:" };

    enum class Kind
    {
        Open,
        Run,
        Workspace,
        Session,
    };

    struct Link
    {
        MullionLink::Kind Kind{};
        std::wstring Folder;
        std::wstring Profile;
        std::wstring Command;
        // Of a workspace, or the id of a session: lower case, no braces.
        std::wstring Name;
    };

    inline wchar_t Lower(const wchar_t ch) noexcept
    {
        return ch >= L'A' && ch <= L'Z' ? static_cast<wchar_t>(ch | 0x20) : ch;
    }

    inline bool StartsWith(const std::wstring_view text, const std::wstring_view prefix) noexcept
    {
        return text.size() >= prefix.size() &&
               std::equal(prefix.begin(), prefix.end(), text.begin(), [](const auto a, const auto b) { return Lower(a) == Lower(b); });
    }

    inline bool IsLink(const std::wstring_view text) noexcept
    {
        return StartsWith(text, Scheme) || StartsWith(text, TestScheme);
    }

    // Method Description:
    // - Whether a character shows as itself. Control characters don't, and there
    //   are some that turn the text around them or take no space.
    inline bool IsPlain(const wchar_t ch) noexcept
    {
        return ch >= 0x20 && !(ch >= 0x7F && ch <= 0x9F) && // control characters
               ch != 0xAD && ch != 0x61C && ch != 0x180E && ch != 0xFEFF && ch != 0xFFFD &&
               !(ch >= 0x200B && ch <= 0x200F) && // zero width, direction marks
               !(ch >= 0x2028 && ch <= 0x202E) && // line ends, direction overrides
               !(ch >= 0x2060 && ch <= 0x206F) && // word joiner, direction isolates
               !(ch >= 0xFFF9 && ch <= 0xFFFB) &&
               !(ch >= 0xDB40 && ch <= 0xDB7F); // tags, as surrogates
    }

    // Method Description:
    // - Decodes %XX as UTF-8. Nothing if it isn't, or if any of it isn't plain.
    inline std::optional<std::wstring> Decode(const std::wstring_view text)
    {
        const auto hex = [](const wchar_t ch) -> int {
            const auto lower = Lower(ch);
            return lower >= L'0' && lower <= L'9' ? lower - L'0' :
                   lower >= L'a' && lower <= L'f' ? lower - L'a' + 10 :
                                                    -1;
        };

        std::wstring out;
        std::string bytes;
        const auto flush = [&]() {
            if (bytes.empty())
            {
                return true;
            }
            const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
            if (length <= 0)
            {
                return false;
            }
            const auto at = out.size();
            out.resize(at + length);
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), out.data() + at, length);
            bytes.clear();
            return true;
        };

        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] != L'%')
            {
                if (!flush())
                {
                    return std::nullopt;
                }
                out.push_back(text[i]);
                continue;
            }
            const auto high = i + 2 < text.size() ? hex(text[i + 1]) : -1;
            const auto low = i + 2 < text.size() ? hex(text[i + 2]) : -1;
            if (high < 0 || low < 0)
            {
                return std::nullopt;
            }
            bytes.push_back(static_cast<char>(high * 16 + low));
            i += 2;
        }
        if (!flush() || !std::all_of(out.begin(), out.end(), IsPlain))
        {
            return std::nullopt;
        }
        return out;
    }

    // Method Description:
    // - The folder as Windows spells it, if it is one a link may open: on a
    //   drive, in a WSL distribution, or a path of Linux itself. Not on another
    //   computer: going there would hand it the user's credentials.
    inline std::optional<std::wstring> Folder(std::wstring path)
    {
        if (path.empty() || path.size() > 1024 || path.find_first_of(L"\"<>|*?") != std::wstring::npos)
        {
            return std::nullopt;
        }

        const auto isSlash = [](const wchar_t ch) { return ch == L'/' || ch == L'\\'; };
        const auto onDrive = path.size() >= 3 && Lower(path[0]) >= L'a' && Lower(path[0]) <= L'z' && path[1] == L':' && isSlash(path[2]);
        if (path[0] == L'~' || (path[0] == L'/' && (path.size() == 1 || !isSlash(path[1]))))
        {
            return path;
        }

        std::replace(path.begin(), path.end(), L'/', L'\\');
        if (onDrive)
        {
            // A second colon would name a stream of a file.
            return path.find(L':', 2) == std::wstring::npos ? std::optional{ std::move(path) } : std::nullopt;
        }
        if ((StartsWith(path, L"\\\\wsl.localhost\\") || StartsWith(path, L"\\\\wsl$\\")) && path.find(L':') == std::wstring::npos && path.find(L"..") == std::wstring::npos)
        {
            return path;
        }
        return std::nullopt;
    }

    // Method Description:
    // - Reads a link. Nothing if any part of it is unknown, missing, given twice
    //   or not allowed.
    inline std::optional<Link> Parse(std::wstring_view text)
    {
        if (!IsLink(text) || text.size() > 8192)
        {
            return std::nullopt;
        }
        text.remove_prefix(text.find(L':') + 1);
        if (!text.starts_with(L"//"))
        {
            return std::nullopt;
        }
        text.remove_prefix(2);

        const auto query = text.find(L'?');
        auto what = text.substr(0, query);
        // Some browsers put one there.
        if (what.ends_with(L'/'))
        {
            what.remove_suffix(1);
        }
        auto rest = query == std::wstring_view::npos ? std::wstring_view{} : text.substr(query + 1);

        Link link;
        const auto is = [&](const std::wstring_view name) { return what.size() == name.size() && StartsWith(what, name); };
        if (is(L"open"))
        {
            link.Kind = Kind::Open;
        }
        else if (is(L"run"))
        {
            link.Kind = Kind::Run;
        }
        else if (is(L"workspace"))
        {
            link.Kind = Kind::Workspace;
        }
        else if (is(L"session"))
        {
            link.Kind = Kind::Session;
        }
        else
        {
            return std::nullopt;
        }

        while (!rest.empty())
        {
            const auto end = rest.find(L'&');
            const auto part = rest.substr(0, end);
            rest = end == std::wstring_view::npos ? std::wstring_view{} : rest.substr(end + 1);

            const auto equals = part.find(L'=');
            if (equals == std::wstring_view::npos)
            {
                return std::nullopt;
            }
            const auto key = part.substr(0, equals);
            const auto value = Decode(part.substr(equals + 1));
            if (!value || value->empty())
            {
                return std::nullopt;
            }

            const auto opens = link.Kind == Kind::Open || link.Kind == Kind::Run;
            std::wstring* target = nullptr;
            if (opens && key == L"folder")
            {
                target = &link.Folder;
            }
            else if (opens && key == L"profile")
            {
                target = &link.Profile;
            }
            else if (link.Kind == Kind::Run && key == L"command")
            {
                target = &link.Command;
            }
            else if ((link.Kind == Kind::Workspace && key == L"name") || (link.Kind == Kind::Session && key == L"id"))
            {
                target = &link.Name;
            }
            if (!target || !target->empty())
            {
                return std::nullopt;
            }
            *target = *value;
        }

        if (!link.Folder.empty())
        {
            auto folder = Folder(std::move(link.Folder));
            if (!folder)
            {
                return std::nullopt;
            }
            link.Folder = std::move(*folder);
        }

        switch (link.Kind)
        {
        case Kind::Run:
            // It has to be in view whole when the user agrees to it.
            if (link.Command.size() > 500 || link.Command.find_first_not_of(L' ') == std::wstring::npos)
            {
                return std::nullopt;
            }
            break;
        case Kind::Workspace:
            if (link.Name.empty() || link.Name.size() > 256)
            {
                return std::nullopt;
            }
            break;
        case Kind::Session:
        {
            std::transform(link.Name.begin(), link.Name.end(), link.Name.begin(), Lower);
            const auto isId = link.Name.size() == 36 && std::all_of(link.Name.begin(), link.Name.end(), [&](const auto& ch) {
                                  const auto at = &ch - link.Name.data();
                                  return at == 8 || at == 13 || at == 18 || at == 23 ? ch == L'-' :
                                                                                       (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f');
                              });
            if (!isId)
            {
                return std::nullopt;
            }
            break;
        }
        default:
            break;
        }
        return link;
    }
}
