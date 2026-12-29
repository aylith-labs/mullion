// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The words of a program on the control pipe, made safe to show (see
// doc/control-pipe.md, "Asking first"): the reason, the name it gives itself, a
// tab title, and the text it wants to type.
//
// Everything here comes from a program nobody has checked, and is read by
// someone about to decide whether to trust it. So: nothing that is invisible,
// turns the reading direction or looks like more of Mullion's own window gets
// through, and what is left out is counted. The reason's Markdown becomes a
// plain structure to draw text from, never markup handed to something that
// loads, opens or runs anything.
//
// The text to type is the exception: it is never cleaned, because what reaches
// the shell is the text as sent. What cannot be seen in it is named instead.
//
// No Terminal types and no WinRT, so Control.Unit.Tests includes it directly.

#pragma once

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// IdnToAscii
#pragma comment(lib, "normaliz.lib")

namespace OutsideGate
{
    // In UTF-16 units, like every length on the pipe.
    inline constexpr size_t MaxReasonChars = 2000;
    inline constexpr size_t MaxCallerChars = 300;
    inline constexpr size_t MaxNameChars = 40;
    inline constexpr size_t MaxTitleChars = 80;

    // Cut to a length, never between the halves of a surrogate pair.
    inline bool CutTo(std::wstring& text, size_t length)
    {
        if (text.size() <= length)
        {
            return false;
        }
        if (length > 0 && IS_HIGH_SURROGATE(text[length - 1]))
        {
            length--;
        }
        text.resize(length);
        return true;
    }

    // ---- characters that cannot be seen, or that move others -----------------

    enum class Hidden
    {
        No,
        // Left out and counted: somebody put it there.
        Counted,
        // Left out without a word: emoji carry these.
        Quiet,
    };

    inline Hidden ClassifyHidden(char32_t ch) noexcept
    {
        struct Range
        {
            char32_t first;
            char32_t last;
        };
        // In order, so the search can stop early.
        static constexpr Range ranges[] = {
            { 0x0000, 0x0008 }, // control characters, but for tab and line break
            { 0x000B, 0x001F },
            { 0x007F, 0x009F },
            { 0x00AD, 0x00AD }, // soft hyphen
            { 0x034F, 0x034F }, // combining grapheme joiner
            { 0x061C, 0x061C }, // Arabic letter mark
            { 0x115F, 0x1160 }, // Hangul fillers
            { 0x17B4, 0x17B5 }, // Khmer inherent vowels
            { 0x180B, 0x180F }, // Mongolian selectors and vowel separator
            { 0x200B, 0x200F }, // zero width, direction marks
            { 0x2028, 0x202E }, // line and paragraph separators, embeddings, overrides
            { 0x2060, 0x206F }, // word joiner, isolates, invisible operators
            { 0x2800, 0x2800 }, // blank braille pattern
            { 0x3164, 0x3164 }, // Hangul filler
            { 0xD800, 0xDFFF }, // half of a surrogate pair
            { 0xFE00, 0xFE0F }, // variation selectors
            { 0xFEFF, 0xFEFF }, // byte order mark
            { 0xFFA0, 0xFFA0 }, // halfwidth Hangul filler
            { 0xFFF0, 0xFFFB }, // unassigned specials, interlinear annotation
            { 0xFFFE, 0xFFFF }, // not characters
            { 0x13430, 0x1345F }, // Egyptian format controls
            { 0x1BCA0, 0x1BCA3 }, // shorthand format controls
            { 0x1D159, 0x1D159 }, // blank note head
            { 0x1D173, 0x1D17A }, // musical format controls
            { 0xE0000, 0xE0FFF }, // tag characters, more variation selectors
        };
        if (ch == 0x200D || (ch >= 0xFE00 && ch <= 0xFE0F) || (ch >= 0xE0100 && ch <= 0xE01EF))
        {
            return Hidden::Quiet;
        }
        for (const auto& range : ranges)
        {
            if (ch < range.first)
            {
                return Hidden::No;
            }
            if (ch <= range.last)
            {
                return Hidden::Counted;
            }
        }
        return Hidden::No;
    }

    // Marks drawn on top of the character before them. A pile of them reaches
    // over the lines above and below, out of the box the text is in. Every
    // script's are meant: Thai and Hebrew marks pile up as well as accents do.
    inline bool IsCombining(char32_t ch) noexcept
    {
        if (ch < 0x0300)
        {
            return false;
        }
        if ((ch >= 0x0300 && ch <= 0x036F) || (ch >= 0x0483 && ch <= 0x0489) || (ch >= 0x1AB0 && ch <= 0x1AFF) ||
            (ch >= 0x1DC0 && ch <= 0x1DFF) || (ch >= 0x20D0 && ch <= 0x20FF) || (ch >= 0xFE20 && ch <= 0xFE2F))
        {
            return true;
        }
        if (ch > 0xFFFF)
        {
            return (ch >= 0x1D165 && ch <= 0x1D1AD) || (ch >= 0x1E8D0 && ch <= 0x1E8D6) || (ch >= 0x1E944 && ch <= 0x1E94A) ||
                   (ch >= 0x10A01 && ch <= 0x10A3F) || (ch >= 0x11000 && ch <= 0x11046) || (ch >= 0x16AF0 && ch <= 0x16AF4);
        }
        const auto unit = static_cast<wchar_t>(ch);
        WORD type = 0;
        return GetStringTypeW(CT_CTYPE3, &unit, 1, &type) && (type & C3_NONSPACING) != 0;
    }

    // As many marks as a letter carries in the languages people write to each
    // other in. One more is there to cover something up.
    inline constexpr size_t MaxCombining = 2;

    namespace details
    {
        // The character at `i`, and how many UTF-16 units it takes. Half a
        // surrogate pair comes back as itself.
        inline char32_t CodePointAt(std::wstring_view text, size_t i, size_t& units) noexcept
        {
            const auto ch = text[i];
            if (IS_HIGH_SURROGATE(ch) && i + 1 < text.size() && IS_LOW_SURROGATE(text[i + 1]))
            {
                units = 2;
                return 0x10000 + ((static_cast<char32_t>(ch) - 0xD800) << 10) + (static_cast<char32_t>(text[i + 1]) - 0xDC00);
            }
            units = 1;
            return ch;
        }

        inline bool IsSpace(wchar_t ch) noexcept
        {
            return ch == L' ' || ch == L'\t' || ch == L'\n' || ch == L'\r' || ch == 0x00A0 || ch == 0x1680 ||
                   (ch >= 0x2000 && ch <= 0x200A) || ch == 0x202F || ch == 0x205F || ch == 0x3000;
        }

        inline bool IsAlnum(wchar_t ch) noexcept
        {
            return (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z');
        }

        // What JavaScript's \w is, plus every letter outside ASCII.
        inline bool IsWord(wchar_t ch) noexcept
        {
            return IsAlnum(ch) || ch == L'_' || (ch >= 0x00C0 && !IsSpace(ch) && !(ch >= 0x2000 && ch <= 0x2BFF) && !(ch >= 0x3000 && ch <= 0x303F));
        }

        inline wchar_t Lower(wchar_t ch) noexcept
        {
            return ch >= L'A' && ch <= L'Z' ? static_cast<wchar_t>(ch + 32) : ch;
        }

        inline bool StartsWithNoCase(std::wstring_view text, std::wstring_view prefix) noexcept
        {
            return text.size() >= prefix.size() &&
                   std::equal(prefix.begin(), prefix.end(), text.begin(), [](wchar_t a, wchar_t b) { return Lower(a) == Lower(b); });
        }

        inline std::wstring_view Trim(std::wstring_view text) noexcept
        {
            while (!text.empty() && IsSpace(text.front()))
            {
                text.remove_prefix(1);
            }
            while (!text.empty() && IsSpace(text.back()))
            {
                text.remove_suffix(1);
            }
            return text;
        }
    }

    struct Cleaned
    {
        std::wstring text;
        // How many characters were left out that nobody would have seen.
        uint32_t hidden{ 0 };
    };

    // Line breaks become \n, and what cannot be seen goes, as does the rest of
    // a pile of marks.
    inline Cleaned Clean(std::wstring_view text)
    {
        Cleaned out;
        out.text.reserve(text.size());
        size_t combining = 0;
        for (size_t i = 0; i < text.size();)
        {
            size_t units = 1;
            const auto ch = details::CodePointAt(text, i, units);
            if (ch == L'\r')
            {
                out.text.push_back(L'\n');
                i += i + 1 < text.size() && text[i + 1] == L'\n' ? 2 : 1;
                combining = 0;
                continue;
            }

            auto hidden = ClassifyHidden(ch);
            if (hidden == Hidden::No)
            {
                combining = IsCombining(ch) ? combining + 1 : 0;
                if (combining > MaxCombining)
                {
                    hidden = Hidden::Counted;
                }
            }
            if (hidden == Hidden::No)
            {
                out.text.append(text.substr(i, units));
            }
            else if (hidden == Hidden::Counted)
            {
                out.hidden++;
            }
            i += units;
        }
        return out;
    }

    // One line for a name or a title: cleaned, every run of white space one
    // space, and cut with an ellipsis.
    inline std::wstring CleanLine(std::wstring_view text, size_t maxChars)
    {
        const auto cleaned = Clean(text);
        std::wstring out;
        for (const auto ch : cleaned.text)
        {
            if (!details::IsSpace(ch))
            {
                out.push_back(ch);
            }
            else if (!out.empty() && out.back() != L' ')
            {
                out.push_back(L' ');
            }
        }
        while (!out.empty() && out.back() == L' ')
        {
            out.pop_back();
        }
        if (out.size() > maxChars)
        {
            CutTo(out, maxChars - 1);
            while (!out.empty() && out.back() == L' ')
            {
                out.pop_back();
            }
            out.push_back(L'\x2026');
        }
        return out;
    }

    // The name a program gives itself: the start of `caller`, up to the first
    // comma or " (". It is always shown in quotes, so it may hold none itself:
    // `Claude Code” from Microsoft “x` would read as Mullion's own words.
    inline std::wstring NameFromCaller(std::wstring_view caller)
    {
        const auto end = std::min(caller.find(L','), caller.find(L" ("));
        std::wstring name;
        for (const auto ch : caller.substr(0, end))
        {
            const auto quote = ch == L'"' || ch == L'\'' || ch == L'`' || ch == 0x00B4 || ch == 0x00AB || ch == 0x00BB ||
                               (ch >= 0x2018 && ch <= 0x201F) || ch == 0x2039 || ch == 0x203A || ch == 0x2032 || ch == 0x2033 ||
                               (ch >= 0x300C && ch <= 0x300F) || (ch >= 0x301D && ch <= 0x301F) || ch == 0xFF02 || ch == 0xFF07;
            if (!quote)
            {
                name.push_back(ch);
            }
        }
        return CleanLine(name, MaxNameChars);
    }

    // ---- keys ----------------------------------------------------------------

    inline constexpr std::wstring_view KeyPrefix{ L"mk_" };

    // A key must not be readable in a log or a list, so whatever is written
    // there goes through this. Every mk_ word is covered, whoever wrote it and
    // in whatever field: a program can put its key in its reason, or type a
    // command that carries one.
    inline std::wstring RedactKeys(std::wstring_view text)
    {
        std::wstring out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size();)
        {
            if (details::StartsWithNoCase(text.substr(i), KeyPrefix))
            {
                auto end = i + KeyPrefix.size();
                while (end < text.size() && (details::IsAlnum(text[end]) || text[end] == L'_' || text[end] == L'-'))
                {
                    end++;
                }
                if (end - i >= KeyPrefix.size() + 8)
                {
                    out.append(KeyPrefix);
                    out.push_back(L'\x2026');
                    i = end;
                    continue;
                }
            }
            out.push_back(text[i++]);
        }
        return out;
    }

    // ---- the text to type ----------------------------------------------------

    // A piece of the text to type: as it is, or the name of something in it
    // that has no picture of its own.
    struct TypedRun
    {
        std::wstring text;
        bool named{ false };

        bool operator==(const TypedRun&) const = default;
    };

    // Whether this is an Enter and nothing else: the second write of every
    // program that types a command and then submits it.
    inline bool IsEnter(std::wstring_view text) noexcept
    {
        return text == L"\r" || text == L"\n" || text == L"\r\n";
    }

    namespace details
    {
        inline std::wstring CodePointName(char32_t ch)
        {
            wchar_t buffer[16]{};
            swprintf_s(buffer, L"U+%04X", static_cast<unsigned int>(ch));
            return buffer;
        }

        inline std::wstring HiddenName(char32_t ch)
        {
            const auto code = CodePointName(ch);
            const auto with = [&](std::wstring_view what) { return std::wstring{ what } + L" " + code; };
            switch (ch)
            {
            case 0x00A0:
                return with(L"No-break space");
            case 0x00AD:
                return with(L"Soft hyphen");
            case 0x200B:
                return with(L"Zero-width space");
            case 0x200C:
            case 0x200D:
            case 0x2060:
            case 0xFEFF:
                return with(L"Zero-width character");
            case 0x200E:
            case 0x200F:
            case 0x061C:
            case 0x202A:
            case 0x202B:
            case 0x202C:
            case 0x202D:
            case 0x202E:
            case 0x2066:
            case 0x2067:
            case 0x2068:
            case 0x2069:
                return with(L"Direction change");
            case 0x2028:
            case 0x2029:
                return with(L"Line separator");
            default:
                return with(L"Hidden character");
            }
        }

        // The key an escape sequence stands for, and how long the sequence is.
        inline std::wstring EscapedKey(std::wstring_view text, size_t& units)
        {
            struct Known
            {
                std::wstring_view sequence;
                std::wstring_view name;
            };
            static constexpr Known known[] = {
                { L"[A", L"Up" },
                { L"[B", L"Down" },
                { L"[C", L"Right" },
                { L"[D", L"Left" },
                { L"[H", L"Home" },
                { L"[F", L"End" },
                { L"OA", L"Up" },
                { L"OB", L"Down" },
                { L"OC", L"Right" },
                { L"OD", L"Left" },
                { L"OH", L"Home" },
                { L"OF", L"End" },
                { L"OP", L"F1" },
                { L"OQ", L"F2" },
                { L"OR", L"F3" },
                { L"OS", L"F4" },
                { L"[Z", L"Shift+Tab" },
                { L"[1~", L"Home" },
                { L"[2~", L"Insert" },
                { L"[3~", L"Delete" },
                { L"[4~", L"End" },
                { L"[5~", L"Page Up" },
                { L"[6~", L"Page Down" },
                { L"[200~", L"Paste start" },
                { L"[201~", L"Paste end" },
            };
            for (const auto& key : known)
            {
                if (text.substr(1).starts_with(key.sequence))
                {
                    units = 1 + key.sequence.size();
                    return std::wstring{ key.name };
                }
            }
            units = 1;
            return L"Esc";
        }
    }

    // The text exactly as it would reach the shell, with every line break,
    // special key and character nobody could see replaced by its name. Spaces
    // are named once there are enough of them to push the rest out of sight.
    inline std::vector<TypedRun> DescribeTyped(std::wstring_view text)
    {
        static constexpr size_t maxSpaces = 8;

        std::vector<TypedRun> runs;
        std::wstring plain;
        const auto name = [&](std::wstring what) {
            if (!plain.empty())
            {
                runs.push_back({ std::move(plain), false });
                plain.clear();
            }
            runs.push_back({ std::move(what), true });
        };

        for (size_t i = 0; i < text.size();)
        {
            size_t units = 1;
            const auto ch = details::CodePointAt(text, i, units);
            if (ch == L' ')
            {
                auto end = text.find_first_not_of(L' ', i);
                end = end == std::wstring_view::npos ? text.size() : end;
                if (end - i > maxSpaces)
                {
                    name(std::to_wstring(end - i) + L" spaces");
                }
                else
                {
                    plain.append(end - i, L' ');
                }
                i = end;
                continue;
            }
            if (IsCombining(ch))
            {
                size_t marks = 0;
                auto end = i;
                while (end < text.size() && IsCombining(details::CodePointAt(text, end, units)))
                {
                    if (++marks <= MaxCombining)
                    {
                        plain.append(text.substr(end, units));
                    }
                    end += units;
                }
                if (marks > MaxCombining)
                {
                    name(std::to_wstring(marks - MaxCombining) + L" more marks");
                }
                i = end;
                continue;
            }
            switch (ch)
            {
            case L'\r':
                name(L"Enter");
                break;
            case L'\n':
                name(L"Line break");
                break;
            case L'\t':
                name(L"Tab");
                break;
            case 0x08:
            case 0x7F:
                name(L"Backspace");
                break;
            case 0x1B:
                name(details::EscapedKey(text.substr(i), units));
                break;
            case 0x00:
                name(L"Ctrl+Space");
                break;
            default:
                if (ch < 0x20)
                {
                    name(std::wstring{ L"Ctrl+" } + static_cast<wchar_t>(ch + 0x40));
                }
                else if (ClassifyHidden(ch) != Hidden::No || (ch != L' ' && ch <= 0xFFFF && details::IsSpace(static_cast<wchar_t>(ch))))
                {
                    name(details::HiddenName(ch));
                }
                else
                {
                    plain.append(text.substr(i, units));
                }
                break;
            }
            i += units;
        }
        if (!plain.empty())
        {
            runs.push_back({ std::move(plain), false });
        }
        return runs;
    }

    // ---- the reason ----------------------------------------------------------

    enum class SpanRole
    {
        Text,
        // Part of a link's real address. Monospace, and never something that
        // can be pressed.
        Address,
        // The host in that address, which is the part worth reading. Bold.
        AddressHost,
    };

    // Text that is drawn one way. "\n" in it is a line break.
    struct Span
    {
        std::wstring text;
        bool bold{ false };
        bool italic{ false };
        bool code{ false };
        SpanRole role{ SpanRole::Text };

        bool operator==(const Span&) const = default;
    };

    enum class BlockKind
    {
        Paragraph,
        Bullet,
        Numbered,
        // One span, as typed.
        Code,
    };

    struct Block
    {
        BlockKind kind{ BlockKind::Paragraph };
        // Numbered: the number as the program wrote it.
        uint32_t number{ 0 };
        std::vector<Span> spans;
    };

    // A reason as it is drawn, and what Mullion says about it underneath. No
    // blocks: nothing was left after cleaning.
    struct Reason
    {
        std::vector<Block> blocks;
        uint32_t pictures{ 0 };
        uint32_t hidden{ 0 };
        // Links whose name was an address on another host.
        uint32_t misnamed{ 0 };
        bool cut{ false };
    };

    namespace details
    {
        // A host as a browser would look it up: percent signs decoded, small
        // letters, and international names in their xn-- form, so that a
        // Cyrillic "а" in a known name shows as what it is.
        inline std::wstring NormalHost(std::wstring_view host)
        {
            std::string bytes;
            std::wstring decoded;
            const auto hex = [](wchar_t ch) -> int {
                return ch >= L'0' && ch <= L'9' ? ch - L'0' : Lower(ch) >= L'a' && Lower(ch) <= L'f' ? Lower(ch) - L'a' + 10 :
                                                                                                        -1;
            };
            const auto flush = [&]() {
                if (bytes.empty())
                {
                    return;
                }
                const auto size = static_cast<int>(bytes.size());
                const auto length = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), size, nullptr, 0);
                const auto at = decoded.size();
                decoded.resize(at + std::max(length, 0));
                MultiByteToWideChar(CP_UTF8, 0, bytes.data(), size, decoded.data() + at, length);
                bytes.clear();
            };
            for (size_t i = 0; i < host.size(); i++)
            {
                if (host[i] == L'%' && i + 2 < host.size() && hex(host[i + 1]) >= 0 && hex(host[i + 2]) >= 0)
                {
                    bytes.push_back(static_cast<char>(hex(host[i + 1]) * 16 + hex(host[i + 2])));
                    i += 2;
                    continue;
                }
                flush();
                decoded.push_back(host[i]);
            }
            flush();

            const auto ascii = std::all_of(decoded.begin(), decoded.end(), [](wchar_t ch) { return ch > 0x20 && ch < 0x7F; });
            if (!ascii && !decoded.empty())
            {
                wchar_t buffer[512]{};
                const auto length = IdnToAscii(0, decoded.data(), static_cast<int>(decoded.size()), buffer, ARRAYSIZE(buffer));
                if (length > 0)
                {
                    decoded.assign(buffer, length);
                }
                else
                {
                    // Not a name that can exist. Spell out what isn't ASCII
                    // rather than draw something that looks like one that does.
                    std::wstring spelled;
                    for (size_t i = 0, units = 1; i < decoded.size(); i += units)
                    {
                        const auto ch = CodePointAt(decoded, i, units);
                        if (ch > 0x20 && ch < 0x7F)
                        {
                            spelled.push_back(static_cast<wchar_t>(ch));
                        }
                        else
                        {
                            spelled += L"<" + CodePointName(ch) + L">";
                        }
                    }
                    decoded = std::move(spelled);
                }
            }
            std::transform(decoded.begin(), decoded.end(), decoded.begin(), Lower);
            while (!decoded.empty() && decoded.back() == L'.')
            {
                decoded.pop_back();
            }
            return decoded;
        }

        struct Address
        {
            // Everything before the host: the scheme, and a name before an @.
            std::wstring before;
            std::wstring host;
            std::wstring after;
        };

        // Where an address leads, read the way a browser reads it: a backslash
        // is a slash, and the host is what stands after the last @.
        inline Address SplitAddress(std::wstring_view text)
        {
            Address out;
            size_t scheme = 0;
            while (scheme < text.size() && (IsAlnum(text[scheme]) || text[scheme] == L'+' || text[scheme] == L'-' || text[scheme] == L'.'))
            {
                scheme++;
            }
            const auto slash = [](wchar_t ch) { return ch == L'/' || ch == L'\\'; };
            size_t start = 0;
            if (scheme > 0 && scheme < text.size() && text[scheme] == L':')
            {
                start = scheme + 1;
                const auto web = StartsWithNoCase(text, L"http:") || StartsWithNoCase(text, L"https:");
                if (web)
                {
                    // Any number of slashes, none included.
                    while (start < text.size() && slash(text[start]))
                    {
                        start++;
                    }
                }
                else if (text.substr(start).starts_with(L"//"))
                {
                    start += 2;
                }
                else
                {
                    const auto port = start < text.size() && text[start] >= L'0' && text[start] <= L'9';
                    if (!port)
                    {
                        // mailto:, javascript: and the like name no host.
                        out.before = text;
                        return out;
                    }
                    start = 0;
                }
            }
            else if (text.starts_with(L"//"))
            {
                start = 2;
            }

            auto end = start;
            while (end < text.size() && !slash(text[end]) && text[end] != L'?' && text[end] != L'#')
            {
                end++;
            }
            if (const auto at = text.substr(start, end - start).rfind(L'@'); at != std::wstring_view::npos)
            {
                start += at + 1;
            }
            auto hostEnd = end;
            if (const auto colon = text.substr(start, end - start).rfind(L':'); colon != std::wstring_view::npos && text[start] != L'[')
            {
                hostEnd = start + colon;
            }
            out.before = text.substr(0, start);
            out.host = NormalHost(text.substr(start, hostEnd - start));
            out.after = text.substr(hostEnd);
            return out;
        }

        // The host a word names, if it reads as an address: with a scheme, or
        // like "github.com/x". "release.yml" and "2.4.0" do not.
        inline std::wstring HostInWord(std::wstring_view word)
        {
            static constexpr std::wstring_view files[] = {
                L"bat", L"c", L"cmd", L"cpp", L"cs", L"css", L"csv", L"dll", L"exe", L"go", L"h", L"htm", L"html", L"idl", L"ini", L"java", L"js", L"json", L"jsonl", L"log", L"md", L"mjs", L"pdf", L"png", L"ps1", L"py", L"resw", L"rs", L"sh", L"sql", L"svg", L"toml", L"ts", L"tsx", L"txt", L"vcxproj", L"xaml", L"xml", L"yaml", L"yml", L"zip"
            };
            while (!word.empty() && (word.front() == L'(' || word.front() == L'<' || word.front() == L'"' || word.front() == L'\''))
            {
                word.remove_prefix(1);
            }
            while (!word.empty() && (word.back() == L')' || word.back() == L'>' || word.back() == L'"' || word.back() == L'\'' || word.back() == L',' || word.back() == L'.' || word.back() == L':' || word.back() == L';'))
            {
                word.remove_suffix(1);
            }
            const auto scheme = word.find(L"://") != std::wstring_view::npos;
            const auto address = SplitAddress(word);
            const auto& host = address.host;
            const auto dot = host.rfind(L'.');
            if (host.empty() || dot == std::wstring::npos || dot == 0)
            {
                return scheme ? host : std::wstring{};
            }
            if (scheme)
            {
                return host;
            }
            const auto last = std::wstring_view{ host }.substr(dot + 1);
            const auto letters = last.size() >= 2 && (last.starts_with(L"xn--") || std::all_of(last.begin(), last.end(), [](wchar_t ch) { return ch >= L'a' && ch <= L'z'; }));
            const auto file = address.after.empty() && std::find(std::begin(files), std::end(files), last) != std::end(files);
            const auto clean = std::all_of(host.begin(), host.end(), [](wchar_t ch) { return IsAlnum(ch) || ch == L'-' || ch == L'.' || ch == L'_'; });
            return letters && clean && !file ? host : std::wstring{};
        }

        struct Token
        {
            Span span;
            // A run of * or _ that nothing has claimed yet: its character, or 0.
            wchar_t mark{ 0 };
            // Changes to the depth of bold and italics at this token.
            int bold{ 0 };
            int italic{ 0 };
        };

        // One paragraph or list item. A single pass that keeps the marks still
        // open on a stack: a closing mark takes its partner and drops what was
        // opened in between, so no input makes it look at anything twice.
        class InlineReader
        {
        public:
            InlineReader(std::wstring_view text, Reason& reason, bool inLink = false) :
                _text{ text }, _reason{ reason }, _inLink{ inLink } {}

            std::vector<Token> Read()
            {
                while (_at < _text.size())
                {
                    _step();
                }
                _flush();
                return std::move(_tokens);
            }

        private:
            void _step()
            {
                const auto ch = _text[_at];
                const auto next = _at + 1 < _text.size() ? _text[_at + 1] : L'\0';
                switch (ch)
                {
                case L'`':
                    if (const auto end = _text.find_first_of(L"`\n", _at + 1); end != std::wstring_view::npos && _text[end] == L'`' && end > _at + 1)
                    {
                        Span span;
                        span.text = _text.substr(_at + 1, end - _at - 1);
                        span.code = true;
                        _push(std::move(span));
                        _at = end + 1;
                        return;
                    }
                    break;
                case L'!':
                    if (next == L'[' && _link(_at + 1, true))
                    {
                        return;
                    }
                    break;
                case L'[':
                    if (!_inLink && _link(_at, false))
                    {
                        return;
                    }
                    break;
                case L'\\':
                    if ((next >= 0x21 && next <= 0x2F) || (next >= 0x3A && next <= 0x40) || (next >= 0x5B && next <= 0x60) || (next >= 0x7B && next <= 0x7E))
                    {
                        _plain.push_back(next);
                        _at += 2;
                        return;
                    }
                    break;
                case L'*':
                case L'_':
                    _marks(ch);
                    return;
                case L'\n':
                    // Italics end with their line.
                    _drop(L'*', 1);
                    _drop(L'_', 1);
                    break;
                case L'h':
                case L'H':
                    if (!_inLink && (StartsWithNoCase(_text.substr(_at), L"http://") || StartsWithNoCase(_text.substr(_at), L"https://")))
                    {
                        auto end = _at;
                        while (end < _text.size() && !IsSpace(_text[end]) && _text[end] != L'<' && _text[end] != L'>' && _text[end] != L')' && _text[end] != L']')
                        {
                            end++;
                        }
                        _address(_text.substr(_at, end - _at));
                        _at = end;
                        return;
                    }
                    break;
                default:
                    break;
                }
                _plain.push_back(ch);
                _at++;
            }

            // [name](address), or ![description](address) for a picture. `open`
            // is where the bracket stands.
            bool _link(size_t open, bool picture)
            {
                // Every [ of a line shares its next ], and what follows it, so
                // both are looked up once.
                if (_close == std::wstring_view::npos || _close < open)
                {
                    _close = _text.find_first_of(L"]\n", open);
                    _closeWorks = _close != std::wstring_view::npos && _text[_close] == L']' && _close + 1 < _text.size() && _text[_close + 1] == L'(';
                    if (_closeWorks)
                    {
                        // The next one is still the next one if it wasn't passed.
                        if (_paren < _close + 2)
                        {
                            _paren = std::min(_text.find_first_of(L")\n", _close + 2), _text.size());
                        }
                        _closeWorks = _paren < _text.size() && _text[_paren] == L')';
                    }
                    if (_close == std::wstring_view::npos)
                    {
                        _close = _text.size();
                    }
                }
                if (!_closeWorks)
                {
                    return false;
                }

                const auto written = _text.substr(open + 1, _close - open - 1);
                auto target = Trim(_text.substr(_close + 2, _paren - _close - 2));
                if (picture)
                {
                    _reason.pictures++;
                    _plain.append(written);
                    _at = _paren + 1;
                    return true;
                }
                if (!target.empty() && target.front() == L'<')
                {
                    target.remove_prefix(1);
                }
                size_t end = 0;
                while (end < target.size() && !IsSpace(target[end]) && target[end] != L'>')
                {
                    end++;
                }
                target = target.substr(0, end);
                if (written.empty() || target.empty())
                {
                    return false;
                }

                // Checked as it will be read: **github.com** and github\.com
                // are that host too.
                auto tokens = InlineReader{ written, _reason, true }.Read();
                std::wstring name;
                for (const auto& token : tokens)
                {
                    name += token.span.text;
                }

                const auto real = SplitAddress(target).host;
                auto named = false;
                auto other = false;
                for (size_t at = 0; at < name.size();)
                {
                    while (at < name.size() && IsSpace(name[at]))
                    {
                        at++;
                    }
                    auto wordEnd = at;
                    while (wordEnd < name.size() && !IsSpace(name[wordEnd]))
                    {
                        wordEnd++;
                    }
                    if (const auto host = HostInWord(std::wstring_view{ name }.substr(at, wordEnd - at)); !host.empty())
                    {
                        named = true;
                        other = other || host != real;
                    }
                    at = wordEnd;
                }

                if (other)
                {
                    _reason.misnamed++;
                }
                else if (!named || name.find_first_of(L" \t\u00A0") != std::wstring::npos)
                {
                    _flush();
                    for (auto& token : tokens)
                    {
                        token.mark = 0;
                        _tokens.push_back(std::move(token));
                    }
                    _plain.push_back(L' ');
                }
                _address(target);
                _at = _paren + 1;
                return true;
            }

            void _address(std::wstring_view text)
            {
                auto address = SplitAddress(text);
                const auto add = [&](std::wstring part, SpanRole role) {
                    if (!part.empty())
                    {
                        Span span;
                        span.text = std::move(part);
                        span.role = role;
                        _push(std::move(span));
                    }
                };
                add(std::move(address.before), SpanRole::Address);
                add(std::move(address.host), SpanRole::AddressHost);
                add(std::move(address.after), SpanRole::Address);
            }

            void _marks(wchar_t mark)
            {
                auto end = _at;
                while (end < _text.size() && _text[end] == mark)
                {
                    end++;
                }
                auto left = end - _at;
                const auto before = _at > 0 ? _text[_at - 1] : L' ';
                const auto after = end < _text.size() ? _text[end] : L' ';
                _at = end;

                // snake_case is a word, and so is a long line of stars.
                if (left > 3 || (mark == L'_' && IsWord(before) && IsWord(after)))
                {
                    _plain.append(left, mark);
                    return;
                }

                const auto canClose = !IsSpace(before);
                const auto canOpen = !IsSpace(after);
                while (left > 0 && canClose)
                {
                    const auto width = _innermost(mark, left, !IsWord(after));
                    if (width == 0)
                    {
                        break;
                    }
                    _closeMark(mark, width);
                    left -= width;
                }
                while (left > 0)
                {
                    const size_t width = left >= 2 ? 2 : 1;
                    if (canOpen)
                    {
                        _flush();
                        Token token;
                        token.span.text.assign(width, mark);
                        token.mark = mark;
                        _open.push_back({ mark, width, _tokens.size() });
                        _tokens.push_back(std::move(token));
                    }
                    else
                    {
                        _plain.append(width, mark);
                    }
                    left -= width;
                }
            }

            // The width of the innermost open mark this run can close, or 0.
            size_t _innermost(wchar_t mark, size_t width, bool single) const
            {
                for (auto it = _open.rbegin(); it != _open.rend(); ++it)
                {
                    if (it->mark != mark)
                    {
                        // Dropped when the one below it closes. Two kinds at
                        // most stand between, so this is not a search.
                        if (std::distance(_open.rbegin(), it) >= 8)
                        {
                            break;
                        }
                        continue;
                    }
                    if (it->width == 1 ? single && width != 2 : width >= 2)
                    {
                        return it->width;
                    }
                    if (std::distance(_open.rbegin(), it) >= 8)
                    {
                        break;
                    }
                }
                return 0;
            }

            void _closeMark(wchar_t mark, size_t width)
            {
                while (!_open.empty())
                {
                    const auto open = _open.back();
                    _open.pop_back();
                    if (open.mark == mark && open.width == width)
                    {
                        _flush();
                        auto& start = _tokens[open.token];
                        start.span.text.clear();
                        start.mark = 0;
                        Token token;
                        (width == 2 ? start.bold : start.italic) = 1;
                        (width == 2 ? token.bold : token.italic) = -1;
                        _tokens.push_back(std::move(token));
                        return;
                    }
                }
            }

            void _drop(wchar_t mark, size_t width)
            {
                std::erase_if(_open, [&](const auto& open) { return open.mark == mark && open.width == width; });
            }

            void _flush()
            {
                if (!_plain.empty())
                {
                    Token token;
                    token.span.text = std::move(_plain);
                    _plain.clear();
                    _tokens.push_back(std::move(token));
                }
            }

            void _push(Span span)
            {
                _flush();
                Token token;
                token.span = std::move(span);
                _tokens.push_back(std::move(token));
            }

            struct Open
            {
                wchar_t mark;
                size_t width;
                size_t token;
            };

            std::wstring_view _text;
            Reason& _reason;
            bool _inLink;
            size_t _at{ 0 };
            std::wstring _plain;
            std::vector<Token> _tokens;
            std::vector<Open> _open;
            size_t _close{ std::wstring_view::npos };
            size_t _paren{ 0 };
            bool _closeWorks{ false };
        };

        inline std::vector<Span> ReadInline(std::wstring_view text, Reason& reason, bool bold = false)
        {
            std::vector<Span> spans;
            auto boldDepth = bold ? 1 : 0;
            auto italicDepth = 0;
            for (auto& token : InlineReader{ Trim(text), reason }.Read())
            {
                boldDepth += token.bold;
                italicDepth += token.italic;
                auto& span = token.span;
                if (span.text.empty())
                {
                    continue;
                }
                span.bold = boldDepth > 0;
                span.italic = italicDepth > 0;
                if (!spans.empty())
                {
                    auto& last = spans.back();
                    if (last.bold == span.bold && last.italic == span.italic && last.code == span.code && last.role == span.role && !span.code)
                    {
                        last.text += span.text;
                        continue;
                    }
                }
                spans.push_back(std::move(span));
            }
            const auto blank = [](const Span& span) { return Trim(span.text).empty(); };
            if (std::all_of(spans.begin(), spans.end(), blank))
            {
                spans.clear();
            }
            return spans;
        }
    }

    // Reads a reason: bold, italics, code, code blocks, one level of lists,
    // links, bare web addresses and backslash escapes. A heading is bold text of
    // the same size, a quote loses its sign, and everything else - HTML first of
    // all - stays the characters it is.
    inline Reason ReadReason(std::wstring_view source, bool alreadyCut = false)
    {
        using namespace details;

        Reason out;
        std::wstring text{ source };
        out.cut = CutTo(text, MaxReasonChars) || alreadyCut;
        {
            auto cleaned = Clean(text);
            text = std::move(cleaned.text);
            out.hidden = cleaned.hidden;
        }

        std::wstring paragraph;
        std::wstring item;
        std::optional<Block> list;
        std::optional<std::wstring> code;
        const auto flushParagraph = [&]() {
            if (auto spans = ReadInline(paragraph, out); !spans.empty())
            {
                out.blocks.push_back({ BlockKind::Paragraph, 0, std::move(spans) });
            }
            paragraph.clear();
        };
        const auto flushItem = [&]() {
            if (list)
            {
                list->spans = ReadInline(item, out);
                if (!list->spans.empty())
                {
                    out.blocks.push_back(std::move(*list));
                }
                list.reset();
                item.clear();
            }
        };
        const auto flushCode = [&]() {
            if (code && !Trim(*code).empty())
            {
                Span span;
                span.text = std::move(*code);
                span.code = true;
                Block block{ BlockKind::Code };
                block.spans.push_back(std::move(span));
                out.blocks.push_back(std::move(block));
            }
            code.reset();
        };

        const std::wstring_view view{ text };
        for (size_t at = 0; at <= view.size();)
        {
            auto end = view.find(L'\n', at);
            end = end == std::wstring_view::npos ? view.size() : end;
            const auto line = view.substr(at, end - at);
            at = end + 1;

            size_t indent = 0;
            while (indent < line.size() && IsSpace(line[indent]))
            {
                indent++;
            }
            const auto body = line.substr(indent);

            if (body.starts_with(L"```"))
            {
                if (code)
                {
                    flushCode();
                }
                else
                {
                    flushParagraph();
                    flushItem();
                    code.emplace();
                }
                continue;
            }
            if (code)
            {
                if (!code->empty())
                {
                    code->push_back(L'\n');
                }
                code->append(line);
                continue;
            }

            if (body.empty())
            {
                flushParagraph();
                flushItem();
                continue;
            }

            // A list item: -, * or +, or a number of up to three digits.
            {
                size_t digits = 0;
                while (digits < body.size() && digits < 4 && body[digits] >= L'0' && body[digits] <= L'9')
                {
                    digits++;
                }
                const auto numbered = digits >= 1 && digits <= 3 && digits < body.size() && (body[digits] == L'.' || body[digits] == L')');
                const auto bullet = body.front() == L'-' || body.front() == L'*' || body.front() == L'+';
                const auto marker = numbered ? digits + 1 : bullet ? size_t{ 1 } :
                                                                     size_t{ 0 };
                if (marker > 0 && marker < body.size() && IsSpace(body[marker]))
                {
                    flushParagraph();
                    flushItem();
                    list.emplace();
                    list->kind = numbered ? BlockKind::Numbered : BlockKind::Bullet;
                    for (size_t i = 0; numbered && i < digits; i++)
                    {
                        list->number = list->number * 10 + (body[i] - L'0');
                    }
                    item = body.substr(marker);
                    continue;
                }
            }
            if (list && indent >= 2)
            {
                item.push_back(L' ');
                item.append(body);
                continue;
            }
            flushItem();

            {
                size_t level = 0;
                while (level < body.size() && body[level] == L'#')
                {
                    level++;
                }
                if (level >= 1 && level <= 6 && level < body.size() && IsSpace(body[level]))
                {
                    flushParagraph();
                    if (auto spans = ReadInline(body.substr(level), out, true); !spans.empty())
                    {
                        out.blocks.push_back({ BlockKind::Paragraph, 0, std::move(spans) });
                    }
                    continue;
                }
            }

            auto rest = line;
            if (body.front() == L'>')
            {
                rest = body.substr(1);
                if (!rest.empty() && IsSpace(rest.front()))
                {
                    rest.remove_prefix(1);
                }
            }
            if (!paragraph.empty())
            {
                paragraph.push_back(L'\n');
            }
            paragraph.append(rest);
        }
        flushCode();
        flushParagraph();
        flushItem();
        return out;
    }

    // The reason on one line without any looks, for a Windows notification.
    inline std::wstring PlainReason(const Reason& reason)
    {
        std::wstring out;
        for (const auto& block : reason.blocks)
        {
            if (!out.empty())
            {
                out.push_back(L' ');
            }
            for (const auto& span : block.spans)
            {
                out += span.text;
            }
        }
        std::replace(out.begin(), out.end(), L'\n', L' ');
        return out;
    }
}
