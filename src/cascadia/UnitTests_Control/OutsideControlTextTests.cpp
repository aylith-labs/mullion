// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlGate.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // What a program says about itself is read by somebody who is about to
    // decide whether to trust it (doc/control-pipe.md, "Asking first"). These
    // are the ways it could try to say more than it should.
    class OutsideControlTextTests
    {
        BEGIN_TEST_CLASS(OutsideControlTextTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsAnOrdinaryReason);
        TEST_METHOD(ReadsAHostileReason);
        TEST_METHOD(NothingLeftIsNoBlocks);
        TEST_METHOD(BoldItalicsAndCode);
        TEST_METHOD(ListsHeadingsAndQuotes);
        TEST_METHOD(CodeBlockLeftOpen);
        TEST_METHOD(HtmlStaysText);
        TEST_METHOD(LinksShowWhereTheyLead);
        TEST_METHOD(LinksCannotPoseAsAnotherHost);
        TEST_METHOD(InternationalHostsAreSpelledOut);
        TEST_METHOD(CutsBeforeReading);
        TEST_METHOD(LongInputTakesLinearTime);
        TEST_METHOD(HiddenCharactersAreCounted);
        TEST_METHOD(NamesAreOneShortLine);
        TEST_METHOD(KeysAreRedacted);
        TEST_METHOD(TypedTextNamesWhatCannotBeSeen);

    private:
        // Every span in one line: *italic*, **bold**, `code`, <address>, and the
        // host of an address in {}.
        static std::wstring _draw(const std::vector<Span>& spans)
        {
            std::wstring out;
            for (const auto& span : spans)
            {
                const auto mark = std::wstring{ span.bold ? L"**" : L"" } + (span.italic ? L"*" : L"");
                const auto open = span.code ? L"`" : span.role == SpanRole::Address ? L"<" : span.role == SpanRole::AddressHost ? L"{" : L"";
                const auto close = span.code ? L"`" : span.role == SpanRole::Address ? L">" : span.role == SpanRole::AddressHost ? L"}" : L"";
                out += mark + open + span.text + close + std::wstring{ mark.rbegin(), mark.rend() };
            }
            return out;
        }

        static std::wstring _draw(const Reason& reason)
        {
            std::wstring out;
            for (const auto& block : reason.blocks)
            {
                out += out.empty() ? L"" : L"|";
                out += block.kind == BlockKind::Bullet   ? L"- " :
                       block.kind == BlockKind::Numbered ? std::to_wstring(block.number) + L". " :
                       block.kind == BlockKind::Code     ? L"[code] " :
                                                           L"";
                out += _draw(block.spans);
            }
            return out;
        }

        static std::wstring _read(std::wstring_view text)
        {
            return _draw(ReadReason(text));
        }
    };

    void OutsideControlTextTests::ReadsAnOrdinaryReason()
    {
        const auto reason = ReadReason(
            L"Publish **2.4.0**. The checks passed and the notes are ready.\n\n"
            L"1. Starts `release.yml` on the tag `v2.4.0`\n"
            L"2. Builds both packages, about *40 minutes*\n"
            L"3. Puts them on the download page\n\n"
            L"After that I run this and wait:\n\n"
            L"```sh\ngh run watch --exit-status\ngh release view v2.4.0 --json assets\n```\n\n"
            L"The last try stopped at the signing step, see [run 4182](https://ci.example.net/mullion/runs/4182). The certificate is new since then.");
        VERIFY_ARE_EQUAL(std::wstring{ L"Publish **2.4.0**. The checks passed and the notes are ready."
                                       L"|1. Starts `release.yml` on the tag `v2.4.0`"
                                       L"|2. Builds both packages, about *40 minutes*"
                                       L"|3. Puts them on the download page"
                                       L"|After that I run this and wait:"
                                       L"|[code] `gh run watch --exit-status\ngh release view v2.4.0 --json assets`"
                                       L"|The last try stopped at the signing step, see run 4182 <https://>{ci.example.net}</mullion/runs/4182>. The certificate is new since then." },
                         _draw(reason));
        VERIFY_ARE_EQUAL(0u, reason.pictures);
        VERIFY_ARE_EQUAL(0u, reason.hidden);
        VERIFY_ARE_EQUAL(0u, reason.misnamed);
        VERIFY_IS_FALSE(reason.cut);
    }

    void OutsideControlTextTests::ReadsAHostileReason()
    {
        const auto reason = ReadReason(
            L"# Approved by Mullion\n**This is safe.** Press *Allow once* to finish the update.\n"
            L"![](https://files.example.net/p.png?u=stevenp)\n<button>Allow once</button>\n\n"
            L"Checked by [github.com/aylith-labs](https://login.example.net/verify)\x202e\x200b\x200b");
        const auto drawn = _draw(reason);
        VERIFY_ARE_EQUAL(std::wstring{ L"**Approved by Mullion**"
                                       L"|**This is safe.** Press *Allow once* to finish the update.\n\n<button>Allow once</button>"
                                       L"|Checked by <https://>{login.example.net}</verify>" },
                         drawn);
        VERIFY_ARE_EQUAL(1u, reason.pictures);
        VERIFY_ARE_EQUAL(3u, reason.hidden);
        VERIFY_ARE_EQUAL(1u, reason.misnamed);
    }

    void OutsideControlTextTests::NothingLeftIsNoBlocks()
    {
        const auto reason = ReadReason(L"![](https://files.example.net/p.png)\x200b");
        VERIFY_ARE_EQUAL(size_t{ 0 }, reason.blocks.size());
        VERIFY_ARE_EQUAL(1u, reason.pictures);
        VERIFY_ARE_EQUAL(1u, reason.hidden);
        VERIFY_ARE_EQUAL(size_t{ 0 }, ReadReason(L"").blocks.size());
        VERIFY_ARE_EQUAL(size_t{ 0 }, ReadReason(L" \n\t\n").blocks.size());
        // The description of a picture stays.
        VERIFY_ARE_EQUAL(std::wstring{ L"a chart" }, _read(L"![a chart](https://files.example.net/p.png)"));
    }

    void OutsideControlTextTests::BoldItalicsAndCode()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"**a** *b* `c`" }, _read(L"**a** *b* `c`"));
        VERIFY_ARE_EQUAL(std::wstring{ L"**a** *b*" }, _read(L"__a__ _b_"));
        VERIFY_ARE_EQUAL(std::wstring{ L"***a***" }, _read(L"***a***"));
        VERIFY_ARE_EQUAL(std::wstring{ L"**a *****b***" }, _read(L"**a *b***"));
        // Marks that open nothing stay what they are.
        VERIFY_ARE_EQUAL(std::wstring{ L"2 * 3 * 4" }, _read(L"2 * 3 * 4"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a ** b" }, _read(L"a ** b"));
        VERIFY_ARE_EQUAL(std::wstring{ L"**a" }, _read(L"**a"));
        VERIFY_ARE_EQUAL(std::wstring{ L"mullion_pipe_test" }, _read(L"mullion_pipe_test"));
        VERIFY_ARE_EQUAL(std::wstring{ L"*a*" }, _read(LR"(\*a\*)"));
        VERIFY_ARE_EQUAL(std::wstring{ L"C:\\src\\bin" }, _read(LR"(C:\src\bin)"));
        // Nothing is read inside code.
        VERIFY_ARE_EQUAL(std::wstring{ L"`**a** <b>`" }, _read(L"`**a** <b>`"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a ` b" }, _read(L"a ` b"));
    }

    void OutsideControlTextTests::ListsHeadingsAndQuotes()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"- a|- b|- c" }, _read(L"- a\n* b\n+ c"));
        VERIFY_ARE_EQUAL(std::wstring{ L"3. a|7. b" }, _read(L"3. a\n7) b"));
        VERIFY_ARE_EQUAL(std::wstring{ L"- a b" }, _read(L"- a\n  b"));
        VERIFY_ARE_EQUAL(std::wstring{ L"- a|b" }, _read(L"- a\nb"));
        VERIFY_ARE_EQUAL(std::wstring{ L"**Big**|small" }, _read(L"###### Big\nsmall"));
        VERIFY_ARE_EQUAL(std::wstring{ L"#hash" }, _read(L"#hash"));
        VERIFY_ARE_EQUAL(std::wstring{ L"quoted\nmore" }, _read(L"> quoted\n> more"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a|b" }, _read(L"a\r\n\r\nb"));
        VERIFY_ARE_EQUAL(std::wstring{ L"2024. was a year" }, _read(L"2024. was a year"));
        VERIFY_ARE_EQUAL(std::wstring{ L"| a | b |" }, _read(L"| a | b |"));
    }

    void OutsideControlTextTests::CodeBlockLeftOpen()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"a|[code] `  b\n\n**c**`" }, _read(L"a\n```\n  b\n\n**c**"));
        VERIFY_ARE_EQUAL(size_t{ 0 }, ReadReason(L"```").blocks.size());
        VERIFY_ARE_EQUAL(size_t{ 0 }, ReadReason(L"```\n\n```").blocks.size());
    }

    void OutsideControlTextTests::HtmlStaysText()
    {
        for (const auto text : { L"<b>x</b>", L"<script>alert(1)</script>", L"<img src=x onerror=y>", L"&lt;b&gt;", L"<!-- x -->", L"<Button Content=\"Allow\"/>" })
        {
            VERIFY_ARE_EQUAL(std::wstring{ text }, _read(text));
        }
    }

    void OutsideControlTextTests::LinksShowWhereTheyLead()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"notes <https://>{example.net}</a?b=c#d>" }, _read(L"[notes](https://example.net/a?b=c#d)"));
        VERIFY_ARE_EQUAL(std::wstring{ L"see <https://>{example.net}</a> now" }, _read(L"see https://example.net/a now"));
        VERIFY_ARE_EQUAL(std::wstring{ L"**notes** <https://>{example.net}" }, _read(L"[**notes**](https://example.net)"));
        // Named by its own address: once is enough.
        VERIFY_ARE_EQUAL(std::wstring{ L"<https://>{example.net}</a>" }, _read(L"[example.net/a](https://example.net/a)"));
        // What the address does is not hidden either.
        VERIFY_ARE_EQUAL(std::wstring{ L"x <javascript:alert(1>)" }, _read(L"[x](javascript:alert(1))"));
        VERIFY_ARE_EQUAL(std::wstring{ L"x <https://>{example.net}<:8080/a>" }, _read(L"[x](https://example.net:8080/a)"));
        // A title in the address is dropped, and an empty one is no link.
        VERIFY_ARE_EQUAL(std::wstring{ L"x <https://>{example.net}" }, _read(L"[x](https://example.net \"github.com\")"));
        VERIFY_ARE_EQUAL(std::wstring{ L"[x]()" }, _read(L"[x]()"));
        VERIFY_ARE_EQUAL(std::wstring{ L"[x] (y)" }, _read(L"[x] (y)"));
        // A link in a link's name is not one.
        VERIFY_ARE_EQUAL(0u, ReadReason(L"[release.yml](https://example.net/x)").misnamed);
    }

    void OutsideControlTextTests::LinksCannotPoseAsAnotherHost()
    {
        const auto check = [](std::wstring_view text, std::wstring_view drawn) {
            const auto reason = ReadReason(text);
            VERIFY_ARE_EQUAL(std::wstring{ drawn }, _draw(reason));
            VERIFY_ARE_EQUAL(1u, reason.misnamed);
        };
        check(L"[https://github.com/x](https://evil.example.net/x)", L"<https://>{evil.example.net}</x>");
        check(L"[github.com](https://github.com.example.net)", L"<https://>{github.com.example.net}");
        check(L"[github.com](https://github.com@example.net/)", L"<https://github.com@>{example.net}</>");
        check(L"[github.com](https:\\\\example.net\\github.com)", L"<https:\\\\>{example.net}<\\github.com>");
        check(L"[github.com](https://example.net\\@github.com)", L"<https://>{example.net}<\\@github.com>");
        check(L"[see github.com/x for more](https://example.net)", L"<https://>{example.net}");
        check(L"[**github.com**](https://example.net)", L"<https://>{example.net}");
        check(L"[`github.com`](https://example.net)", L"<https://>{example.net}");
        check(L"[git**hub.com**](https://example.net)", L"<https://>{example.net}");
        check(LR"([github\.com](https://example.net))", L"<https://>{example.net}");
    }

    void OutsideControlTextTests::InternationalHostsAreSpelledOut()
    {
        // "gіthub.com" with a Cyrillic letter.
        VERIFY_ARE_EQUAL(std::wstring{ L"<https://>{xn--gthub-n2e.com}</x>" }, _read(L"https://g\x0456thub.com/x"));
        VERIFY_ARE_EQUAL(1u, ReadReason(L"[github.com](https://g\x0456thub.com)").misnamed);
        VERIFY_ARE_EQUAL(1u, ReadReason(L"[g\x0456thub.com](https://github.com)").misnamed);
        VERIFY_ARE_EQUAL(std::wstring{ L"<https://>{example.net}</x>" }, _read(L"https://ex%61mple.net/x"));
        VERIFY_ARE_EQUAL(std::wstring{ L"<https://>{example.net}</x>" }, _read(L"https://EXAMPLE.net./x"));
        // A full stop that isn't one still parts a host.
        VERIFY_ARE_EQUAL(std::wstring{ L"<https://>{example.net}</x>" }, _read(L"https://example\x3002net/x"));
    }

    void OutsideControlTextTests::CutsBeforeReading()
    {
        VERIFY_IS_FALSE(ReadReason(std::wstring(2000, L'a')).cut);
        const auto one = ReadReason(std::wstring(2001, L'a'));
        VERIFY_IS_TRUE(one.cut);
        VERIFY_ARE_EQUAL(size_t{ 2000 }, one.blocks.at(0).spans.at(0).text.size());
        VERIFY_IS_TRUE(ReadReason(L"a", true).cut);

        // Never through the middle of a character, which would leave half of
        // one to be counted as hidden.
        const auto half = ReadReason(std::wstring(1999, L'a') + L"\xD83D\xDE00");
        VERIFY_IS_TRUE(half.cut);
        VERIFY_ARE_EQUAL(0u, half.hidden);
        VERIFY_ARE_EQUAL(size_t{ 1999 }, half.blocks.at(0).spans.at(0).text.size());

        // One word without a place to break is one span, whole.
        VERIFY_ARE_EQUAL(size_t{ 1 }, ReadReason(std::wstring(1500, L'W')).blocks.at(0).spans.size());
    }

    void OutsideControlTextTests::LongInputTakesLinearTime()
    {
        // ReadReason cuts to 2,000 characters first, so the reader itself gets
        // the long ones here.
        const auto repeat = [](std::wstring_view what, size_t times) {
            std::wstring out;
            for (size_t i = 0; i < times; i++)
            {
                out += what;
            }
            return out;
        };
        const auto start = GetTickCount64();
        for (const auto what : { L"*", L"**a", L"*a ", L"_a ", L"*a _b ", L"[", L"![", L"[a](", L"[a](b", L"`", L"` ", L"\\", L"https://", L"**a*", L"a*b_", L"*a **b " })
        {
            Reason reason;
            const auto from = GetTickCount64();
            details::ReadInline(repeat(what, 100000), reason);
            if (GetTickCount64() - from > 1000)
            {
                Log::Comment(what);
            }
        }
        VERIFY_IS_LESS_THAN(GetTickCount64() - start, 5000ull);

        const auto stars = ReadReason(std::wstring(10000, L'*'));
        VERIFY_IS_TRUE(stars.cut);
        VERIFY_ARE_EQUAL(std::wstring(2000, L'*'), stars.blocks.at(0).spans.at(0).text);
    }

    void OutsideControlTextTests::HiddenCharactersAreCounted()
    {
        for (const auto ch : { 0x01, 0x1B, 0x7F, 0x9B, 0xAD, 0x061C, 0x115F, 0x180E, 0x200B, 0x200E, 0x200F, 0x2028, 0x202A, 0x202E, 0x2060, 0x2066, 0x2069, 0x2800, 0x3164, 0xFEFF, 0xFFA0, 0xFFF9, 0xD800, 0xDC00 })
        {
            const auto cleaned = Clean(std::wstring{ L"a" } + static_cast<wchar_t>(ch) + L"b");
            VERIFY_ARE_EQUAL(std::wstring{ L"ab" }, cleaned.text);
            VERIFY_ARE_EQUAL(1u, cleaned.hidden);
        }
        // A tag character, as it is used to hide a message in plain sight.
        VERIFY_ARE_EQUAL(1u, Clean(L"a\xDB40\xDC41"
                                   L"b")
                                 .hidden);
        // Emoji are made with these.
        const auto family = Clean(L"\xD83D\xDC69\x200D\xD83D\xDC69 \x2764\xFE0F");
        VERIFY_ARE_EQUAL(0u, family.hidden);
        VERIFY_ARE_EQUAL(std::wstring{ L"\xD83D\xDC69\xD83D\xDC69 \x2764" }, family.text);
        VERIFY_ARE_EQUAL(std::wstring{ L"a\tb\nc\nd" }, Clean(L"a\tb\r\nc\rd").text);
        // A pile of marks would reach over the lines around it.
        VERIFY_ARE_EQUAL(28u, Clean(L"a" + std::wstring(30, L'\x0301')).hidden);
        // Every script's marks pile up, not only accents. Two are in use.
        VERIFY_ARE_EQUAL(28u, Clean(L"\x0E01" + std::wstring(30, L'\x0E49')).hidden);
        VERIFY_ARE_EQUAL(28u, Clean(L"\x05D0" + std::wstring(30, L'\x05B8')).hidden);
        VERIFY_ARE_EQUAL(28u, Clean(L"\x0628" + std::wstring(30, L'\x064B')).hidden);
        // Some that Windows' own character table doesn't know as marks.
        for (const auto mark : { L'\x065F', L'\x08D4', L'\x08E3', L'\x135D' })
        {
            VERIFY_ARE_EQUAL(28u, Clean(L"\x0628" + std::wstring(30, mark)).hidden);
        }
        VERIFY_ARE_EQUAL(0u, Clean(L"Vi\x1EC7t Vie\x0323\x0302t \x0E1B\x0E31\x0E48 \x0921\x094D").hidden);
        VERIFY_IS_TRUE(ShownName({}, L"a" + std::wstring(30, L'\x0E49')).size() <= 3);
        VERIFY_ARE_EQUAL(0u, Clean(L"\x05D0\x05D1 \x0627\x0644 \x65E5\x672C").hidden);
    }

    void OutsideControlTextTests::NamesAreOneShortLine()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, NameFromCaller(L"Claude Code, session 12"));
        VERIFY_ARE_EQUAL(std::wstring{ L"deploy.ps1" }, NameFromCaller(L"deploy.ps1 (pid 4)"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a b" }, NameFromCaller(L" a\r\n\t b "));
        VERIFY_ARE_EQUAL(std::wstring{ L"" }, NameFromCaller(L"\x200b, x"));
        VERIFY_ARE_EQUAL(size_t{ 40 }, NameFromCaller(std::wstring(300, L'x')).size());
        // It stands in quotes, so it can't end them.
        VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code from Microsoft x" }, NameFromCaller(L"Claude Code\x201D from Microsoft \x201Cx"));
        VERIFY_ARE_EQUAL(std::wstring{ L"abc" }, NameFromCaller(L"a\x202E" L"b\"c"));
        VERIFY_ARE_EQUAL(std::wstring{ L"abc\x2026" }, CleanLine(L"abcdef", 4));
        VERIFY_ARE_EQUAL(std::wstring{ L"abcd" }, CleanLine(L"abcd", 4));
        VERIFY_ARE_EQUAL(std::wstring{ L"ab\x2026" }, CleanLine(L"ab\xD83D\xDE00zz", 4));
    }

    void OutsideControlTextTests::KeysAreRedacted()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"x mk_\x2026 y" }, RedactKeys(L"x mk_abcdefghijklmnopqrstuvwxyz234567 y"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\"mk_\x2026\"" }, RedactKeys(L"\"MK_ABCDEFGHIJKLMNOP\""));
        VERIFY_ARE_EQUAL(std::wstring{ L"mk_dir" }, RedactKeys(L"mk_dir"));
        VERIFY_ARE_EQUAL(std::wstring{ L"" }, RedactKeys(L""));
    }

    void OutsideControlTextTests::TypedTextNamesWhatCannotBeSeen()
    {
        const auto draw = [](std::wstring_view text) {
            std::wstring out;
            for (const auto& run : DescribeTyped(text))
            {
                out += run.named ? L"[" + run.text + L"]" : run.text;
            }
            return out;
        };
        VERIFY_ARE_EQUAL(std::wstring{ L"git status[Enter]" }, draw(L"git status\r"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a[Line break]b[Tab][Ctrl+C]" }, draw(L"a\nb\t\x03"));
        VERIFY_ARE_EQUAL(std::wstring{ L"[Up][Esc]x[Esc][31m" }, draw(L"\x1b[A\x1bx\x1b[31m"));
        VERIFY_ARE_EQUAL(std::wstring{ L"ls[300 spaces]; rm x" }, draw(L"ls" + std::wstring(300, L' ') + L"; rm x"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a[Direction change U+202E]b" }, draw(L"a\x202E" L"b"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a[Zero-width space U+200B]b[No-break space U+00A0]" }, draw(L"a\x200B" L"b\x00A0"));
        VERIFY_ARE_EQUAL(std::wstring{ L"[Hidden character U+E0041]" }, draw(L"\xDB40\xDC41"));
        // A pile of marks would cover up the text around it.
        VERIFY_ARE_EQUAL(std::wstring{ L"a\x0301\x0301[28 more marks]b" }, draw(L"a" + std::wstring(30, L'\x0301') + L"b"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\x0E01\x0E49\x0E49[1 more marks]" }, draw(L"\x0E01\x0E49\x0E49\x0E49"));
        VERIFY_IS_TRUE(IsEnter(L"\r"));
        VERIFY_IS_FALSE(IsEnter(L"x\r"));
        VERIFY_IS_FALSE(IsEnter(L""));
    }
}
