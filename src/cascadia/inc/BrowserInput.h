// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a browser pane makes of text and keys: an address somebody typed, an address
// a page wants to go to, a title a page gives itself, and a key pressed in a page.
// Text only, so that BrowserInputTests can run it without a browser.

#pragma once

#include "WebAddress.h"

#include <algorithm>
#include <array>
#include <cwctype>
#include <string>
#include <string_view>

namespace Microsoft::Terminal::BrowserInput
{
#pragma region What was typed into the address box

    enum class Goes
    {
        Nowhere, // nothing was typed
        Page, // `text` is a complete http or https address
        Search, // `text` is what to search for
        File, // `text` is a path or a file: address, which a page never gets to see
        Refused, // some other kind of address
    };

    struct Typed
    {
        Goes goes{ Goes::Nowhere };
        std::wstring text;
    };

    namespace details
    {
        // Nothing that is invisible, moves the text around it or ends a line.
        constexpr bool Hidden(const wchar_t c) noexcept
        {
            return c < L' ' || (c >= 0x7f && c <= 0x9f) || c == 0xad || c == 0x61c || c == 0x180e ||
                   (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) ||
                   c == 0xfeff || (c >= 0xfff9 && c <= 0xfffb);
        }

        constexpr bool Letter(const wchar_t c) noexcept
        {
            return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
        }

        constexpr bool Digit(const wchar_t c) noexcept
        {
            return c >= L'0' && c <= L'9';
        }

        // "mailto" of "mailto:someone", in lower case. Empty when there is none.
        inline std::wstring SchemeOf(const std::wstring_view text)
        {
            const auto colon = text.find(L':');
            if (colon == text.npos || colon == 0 || !Letter(text[0]))
            {
                return {};
            }
            std::wstring scheme;
            for (const auto c : text.substr(0, colon))
            {
                if (!Letter(c) && !Digit(c) && c != L'+' && c != L'-' && c != L'.')
                {
                    return {};
                }
                scheme += static_cast<wchar_t>(c >= L'A' && c <= L'Z' ? c + 32 : c);
            }
            return scheme;
        }
    }

    // One line without hidden characters, for a tab title and everything else that
    // shows what a page says about itself.
    inline std::wstring Clean(const std::wstring_view text, const size_t most = 200)
    {
        std::wstring out;
        auto space = false;
        for (const auto c : text)
        {
            if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0xa0 || c == 0x2028 || c == 0x2029)
            {
                space = !out.empty();
                continue;
            }
            if (details::Hidden(c))
            {
                continue;
            }
            if (space)
            {
                out += L' ';
                space = false;
            }
            out += c;
            if (out.size() >= most)
            {
                // Not the first half of a character made of two.
                if (out.back() >= 0xd800 && out.back() <= 0xdbff)
                {
                    out.pop_back();
                }
                break;
            }
        }
        return out;
    }

    inline Typed Read(const std::wstring_view typed)
    {
        auto text = Clean(typed, 4096);
        if (text.empty())
        {
            return {};
        }
        if (text[0] == L'?')
        {
            auto what = Clean(std::wstring_view{ text }.substr(1), 4096);
            return what.empty() ? Typed{} : Typed{ Goes::Search, std::move(what) };
        }
        // C:\ and C:/, \\server, /home and ~/
        if ((text.size() > 2 && details::Letter(text[0]) && text[1] == L':' && (text[2] == L'\\' || text[2] == L'/')) ||
            text.starts_with(L"\\\\") || text.starts_with(L"/") || text.starts_with(L"~/"))
        {
            return { Goes::File, std::move(text) };
        }

        const auto spaces = text.find(L' ') != text.npos;
        const auto scheme = details::SchemeOf(text);
        if (scheme == L"http" || scheme == L"https")
        {
            for (size_t at = 0; (at = text.find(L' ', at)) != text.npos; at += 3)
            {
                text.replace(at, 1, L"%20");
            }
            // "https:example.com" and the like: a browser would repair it, and so
            // would the person who typed it.
            return WebLinks::Parse(text) ? Typed{ Goes::Page, std::move(text) } : Typed{ Goes::Refused, std::move(text) };
        }
        if (scheme == L"file")
        {
            return { Goes::File, std::move(text) };
        }
        if (spaces)
        {
            return { Goes::Search, std::move(text) };
        }
        if (!scheme.empty())
        {
            // "localhost:3000" has the shape of a scheme as well.
            const auto after = std::wstring_view{ text }.substr(scheme.size() + 1);
            const auto port = after.substr(0, std::min(after.find_first_of(L"/?#"), after.size()));
            if (port.empty() || !std::all_of(port.begin(), port.end(), details::Digit))
            {
                return { Goes::Refused, std::move(text) };
            }
        }

        if (const auto address = WebLinks::Parse(L"http://" + text); address && !address->userInfo)
        {
            const auto& host = address->host;
            const auto v6 = host.find(L':') != host.npos;
            const auto dot = host.rfind(L'.');
            const auto v4 = !v6 && std::count(host.begin(), host.end(), L'.') == 3 && host.find_first_not_of(L"0123456789.") == host.npos;
            // "1.5" and "3.14" are numbers, not machines.
            const auto number = !v4 && dot != host.npos && details::Digit(host[dot + 1]);
            const auto end = std::min(text.find_first_of(L"/?#"), text.size());
            const auto hasPort = std::wstring_view{ text }.substr(0, end).find(L':', v6 ? text.find(L']') : 0) != text.npos;
            if (!number && (v6 || dot != host.npos || host == L"localhost" || hasPort || end != text.size()))
            {
                // A machine nearby rarely has a certificate. Everything else has one.
                const auto nearby = v4 || v6 || WebLinks::IsLocalName(host);
                return { Goes::Page, (nearby ? L"http://" : L"https://") + text };
            }
        }
        return { Goes::Search, std::move(text) };
    }

    // `searchUrl` is the setting searchWebDefaultQueryUrl, with %s where the words go.
    inline std::wstring SearchAddress(const std::wstring_view words, const std::wstring_view searchUrl, const std::wstring_view escapedWords)
    {
        std::wstring address{ searchUrl };
        const auto at = address.find(L"%s");
        if (words.empty() || at == address.npos)
        {
            return {};
        }
        address.replace(at, 2, escapedWords);
        return WebLinks::Parse(address) ? address : std::wstring{};
    }

    // What a tab is called before its page has said anything: the machine, and the port
    // when that is what tells two of them apart.
    inline std::wstring NameOf(const std::wstring_view address)
    {
        const auto parsed = WebLinks::Parse(address);
        if (!parsed)
        {
            return {};
        }
        auto name = parsed->Origin();
        name.erase(0, name.find(L"://") + 3);
        if (name.starts_with(L"www."))
        {
            name.erase(0, 4);
        }
        return name;
    }

#pragma endregion

#pragma region Where a page wants to go

    enum class Leads
    {
        OnTheWeb, // http and https
        InThePage, // something the page made itself
        ToAProgram, // mailto: and everything else Windows may know a program for
        Nowhere, // a file, or a page of the browser's own
    };

    inline Leads LeadsTo(const std::wstring_view address)
    {
        const auto scheme = details::SchemeOf(address);
        if (scheme == L"http" || scheme == L"https")
        {
            return Leads::OnTheWeb;
        }
        if (scheme == L"about" || scheme == L"blob" || scheme == L"data")
        {
            return Leads::InThePage;
        }
        static constexpr std::array<std::wstring_view, 13> never{
            L"", L"file", L"filesystem", L"edge", L"chrome", L"chrome-untrusted", L"chrome-extension", L"extension", L"devtools", L"view-source", L"javascript", L"vbscript", L"res"
        };
        return std::find(never.begin(), never.end(), scheme) == never.end() ? Leads::ToAProgram : Leads::Nowhere;
    }

#pragma endregion

#pragma region Keys pressed in a page

    // The keys a browser pane has of its own. They work in the page and around it.
    enum class Key
    {
        None,
        LeavePage,
        Address,
        Find,
        FindNext,
        FindPrevious,
        Back,
        Forward,
    };

    constexpr Key KeyOf(const int vkey, const bool ctrl, const bool alt, const bool shift, const bool win) noexcept
    {
        constexpr auto Left = 0x25, Right = 0x27, F3 = 0x72, F6 = 0x75;
        if (win)
        {
            return Key::None;
        }
        if (vkey == F6 && !ctrl && !alt && !shift)
        {
            return Key::LeavePage;
        }
        if ((vkey == L'L' && ctrl && !alt && !shift) || (vkey == L'D' && alt && !ctrl && !shift))
        {
            return Key::Address;
        }
        if (vkey == L'F' && ctrl && !alt && !shift)
        {
            return Key::Find;
        }
        if ((vkey == F3 && !ctrl && !alt) || (vkey == L'G' && ctrl && !alt))
        {
            return shift ? Key::FindPrevious : Key::FindNext;
        }
        if ((vkey == Left || vkey == Right) && alt && !ctrl && !shift)
        {
            return vkey == Left ? Key::Back : Key::Forward;
        }
        return Key::None;
    }

    // Whether an action, by its name in AllShortcutActions.h, is about the text of a
    // terminal. In a page its key is the page's: Ctrl+C copies what is selected there.
    // Every other shortcut works as it does anywhere else in the window.
    constexpr bool IsAboutTerminalText(const std::string_view action) noexcept
    {
        constexpr std::array<std::string_view, 36> names{
            "CopyText", "PasteText", "SendInput", "SelectAll", "MarkMode", "ToggleBlockSelection", "SwitchSelectionEndpoint", "ExpandSelectionToWord", "SelectCommand", "SelectOutput", "ColorSelection", "ShowContextMenu", "ScrollUp", "ScrollDown", "ScrollUpPage", "ScrollDownPage", "ScrollToTop", "ScrollToBottom", "ScrollToMark", "AddMark", "ClearMark", "ClearAllMarks", "ClearBuffer", "ExportBuffer", "FindMatch", "SearchForText", "WatchText", "StopWatchingText", "AdjustFontSize", "ResetFontSize", "LabelLinks", "FocusLinkCard", "Suggestions", "QuickFix", "OpenCWD", "ReadAloud"
        };
        return std::find(names.begin(), names.end(), action) != names.end();
    }

#pragma endregion
}
