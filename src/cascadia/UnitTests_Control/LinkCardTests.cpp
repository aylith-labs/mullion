// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <FileIcons.h>
#include <LinkFieldTables.h>
#include <PictureSize.h>
#include <RunnableFiles.h>
#include <WebAddress.h>
#include <WebPageHead.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal;

namespace ControlUnitTests
{
    // The parts of the link card that decide something from text or bytes a
    // stranger chose: which address may be fetched, what a page says, how large a
    // picture is, which files would run.
    class LinkCardTests
    {
        BEGIN_TEST_CLASS(LinkCardTests)
        END_TEST_CLASS()

        TEST_METHOD(TakesAnAddressApart);
        TEST_METHOD(RefusesOddAddresses);
        TEST_METHOD(ResolvesLinksOnAPage);
        TEST_METHOD(FindsKeysInAddresses);
        TEST_METHOD(OrdinaryAddressesHoldNoKey);
        TEST_METHOD(KnowsLocalNames);
        TEST_METHOD(KnowsPublicAddresses);
        TEST_METHOD(ReadsLinkPreviewTags);
        TEST_METHOD(FallsBackToTitleAndDescription);
        TEST_METHOD(DoesNotReadInsideScripts);
        TEST_METHOD(DecodesEntitiesAndCharsets);
        TEST_METHOD(SurvivesBrokenPages);
        TEST_METHOD(ReadsPictureSizes);
        TEST_METHOD(PicturesCannotHideTheirSize);
        TEST_METHOD(ReadsVideoSizes);
        TEST_METHOD(SurvivesBrokenPictures);
        TEST_METHOD(KnowsFilesThatRun);
        TEST_METHOD(OtherFilesDoNotRun);
        TEST_METHOD(PicksFileIcons);
        TEST_METHOD(CleansFieldRows);
    };

    static bool Key(const std::wstring_view text)
    {
        const auto address = WebLinks::Parse(text);
        VERIFY_IS_TRUE(address.has_value(), std::wstring{ text }.c_str());
        return address && WebLinks::HoldsKey(*address);
    }

    void LinkCardTests::TakesAnAddressApart()
    {
        const auto a = WebLinks::Parse(L"HTTPS://Example.COM.:8443/a/b?x=1#top");
        VERIFY_IS_TRUE(a.has_value());
        VERIFY_IS_TRUE(a->secure);
        VERIFY_ARE_EQUAL(std::wstring{ L"example.com" }, a->host);
        VERIFY_ARE_EQUAL(8443, static_cast<int>(a->port));
        VERIFY_ARE_EQUAL(std::wstring{ L"/a/b?x=1" }, a->PathAndQuery());
        VERIFY_ARE_EQUAL(std::wstring{ L"top" }, a->fragment);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com:8443/a/b?x=1" }, a->Text());

        VERIFY_ARE_EQUAL(std::wstring{ L"/" }, WebLinks::Parse(L"http://example.com")->path);
        VERIFY_ARE_EQUAL(std::wstring{ L"/?q=1" }, WebLinks::Parse(L"http://example.com?q=1")->PathAndQuery());
        VERIFY_ARE_EQUAL(std::wstring{ L"::1" }, WebLinks::Parse(L"http://[::1]:8080/")->host);
        VERIFY_ARE_EQUAL(std::wstring{ L"http://[::1]:8080/" }, WebLinks::Parse(L"http://[::1]:8080/")->Text());

        // The host is what follows the last "@", which is what a browser goes to.
        const auto at = WebLinks::Parse(L"https://example.com@evil.example/");
        VERIFY_IS_TRUE(at->userInfo);
        VERIFY_ARE_EQUAL(std::wstring{ L"evil.example" }, at->host);
    }

    void LinkCardTests::RefusesOddAddresses()
    {
        for (const auto text : {
                 L"", L"example.com", L"ftp://example.com/", L"file:///C:/a.txt", L"javascript:alert(1)", L"https:///path", L"https://", L"https://a b.example/", L"https://example.com\\@evil.example/", L"https://example.com/\r\nX: y", L"https://example.com:0/", L"https://example.com:99999/", L"https://example.com:8x/", L"https://exa%6dple.com/", L"https://.example.com/", L"https://a..b/", L"https://[::1/", L"https://[example.com]/", L"https://example.com/\u202egnp.exe" })
        {
            VERIFY_IS_FALSE(WebLinks::Parse(text).has_value(), text);
        }
        VERIFY_IS_FALSE(WebLinks::Parse(L"https://example.com/" + std::wstring(5000, L'a')).has_value());
        VERIFY_IS_TRUE(WebLinks::PortAllowed(443));
        VERIFY_IS_TRUE(WebLinks::PortAllowed(8080));
        VERIFY_IS_FALSE(WebLinks::PortAllowed(22));
        VERIFY_IS_FALSE(WebLinks::PortAllowed(25));
    }

    void LinkCardTests::ResolvesLinksOnAPage()
    {
        const auto base = *WebLinks::Parse(L"https://example.com/news/today/index.html?p=1");
        const auto at = [&](const wchar_t* link) {
            const auto found = WebLinks::Resolve(base, link);
            return found ? found->Text() : std::wstring{};
        };
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/icon.png" }, at(L"/icon.png"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/news/today/a.png" }, at(L" a.png\n"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/news/a.png?w=2" }, at(L"../a.png?w=2"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/a" }, at(L"../../../../a"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://cdn.example/a.png" }, at(L"//cdn.example/a.png"));
        VERIFY_ARE_EQUAL(std::wstring{ L"http://other.example/" }, at(L"http://other.example"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/news/today/index.html?p=2" }, at(L"?p=2"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/a:b" }, at(L"/a:b"));
        VERIFY_ARE_EQUAL(std::wstring{}, at(L""));
        VERIFY_ARE_EQUAL(std::wstring{}, at(L"data:image/png;base64,AAAA"));
        VERIFY_ARE_EQUAL(std::wstring{}, at(L"file:///C:/a.png"));
        VERIFY_ARE_EQUAL(std::wstring{}, at(L"\\\\server\\share\\a.png"));
    }

    void LinkCardTests::FindsKeysInAddresses()
    {
        for (const auto text : {
                 L"https://name:word@example.com/",
                 L"https://name@example.com/",
                 L"https://example.com/?token=abc",
                 L"https://example.com/?access_token=abc",
                 L"https://example.com/?accessToken=abc",
                 L"https://example.com/?a=1&X-Amz-Signature=abc",
                 L"https://example.com/?a=1;sig=abc",
                 L"https://example.com/?code=1234",
                 L"https://example.com/?%74oken=abc",
                 L"https://example.com/?%2574oken=abc",
                 L"https://example.com/?next=https%3A%2F%2Fa.example%2F%3Fkey%3Dabc",
                 L"https://example.com/#access_token=abc",
                 L"https://example.com/app#/reset?key=abc",
                 L"https://example.com/unsubscribe",
                 L"https://example.com/list/unsubscribe/42",
                 L"https://example.com/?unsubscribe",
                 L"https://example.com/users/confirm",
                 L"https://example.com/verify-email/1",
                 L"https://example.com/reset-password",
                 L"https://example.com/resetPassword",
                 L"https://example.com/invite/team",
                 L"https://example.com/magic-link",
                 L"https://example.com/opt-out",
                 L"https://example.com/oauth/callback",
                 L"https://example.com/s/3f2b8c1e-9d47-4a60-b1c2-7e5f90a4d318",
                 L"https://example.com/s/9f2c41ab71d0ee3c9f2c41ab71d0ee3c",
                 L"https://example.com/d/1BxiMVs0XRA5nFMdKvBdBZjgmUUqptlbs74",
                 L"https://example.com/s/aZ3-kQ9_xV7-mB2_pL5-tR8",
                 L"https://example.com/s/qWeRtYuIoPaSdFgHjK",
                 L"https://example.com/s/xkcdwqzrtplmnbvghs",
                 L"https://example.com/12345678901234567890",
                 L"https://9f2c41ab71d0ee3c9f2c41ab.example.com/",
                 L"https://example.com/login/482913",
                 L"https://example.com/log-in/482913",
                 L"https://example.com/signin/anna/ab12cd34",
                 L"https://example.com/signIn/ab12cd34",
                 L"https://example.com/email/validate/ab12cd34",
                 L"https://example.com/recover/8812-ab12",
                 L"https://example.com/account/recovery/8812",
                 L"https://example.com/join/aB3xYz9k",
                 L"https://example.com/app#/join/aB3xYz9k",
                 L"https://example.com/?pw=abc",
                 L"https://example.com/?psw=abc",
                 L"https://example.com/?hash=abc",
                 L"https://example.com/?a=1&challenge=abc",
                 L"https://hooks.example.com/hooks/T0/B0" })
        {
            VERIFY_IS_TRUE(Key(text), text);
        }
    }

    void LinkCardTests::OrdinaryAddressesHoldNoKey()
    {
        for (const auto text : {
                 L"https://example.com/",
                 L"https://example.com/journal/window-tabs",
                 L"https://example.com/2026/12/27/how-to-reset-the-size-of-a-window",
                 L"https://example.com/watch?v=dQw4w9WgXcQ",
                 L"https://example.com/watch?v=dQw4w9WgXcQ&t=42s",
                 L"https://en.example.org/wiki/The_Art_of_Computer_Programming",
                 L"https://learn.example.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpsendrequest",
                 L"https://example.com/search?q=terminal+tabs&page=2",
                 L"https://example.com/questions/11227809/why-is-processing-a-sorted-array-faster",
                 L"https://example.com/item?id=8863",
                 L"https://example.com/docs/getting-started#install-on-windows",
                 L"https://example.com/keyboard/authors/monkey",
                 L"https://example.com/product/B08N5WRWNW",
                 L"https://example.com/InternationalizationSettings",
                 L"https://example.com/releases/v1.23.4567.0",
                 L"https://user-guide.example.com/a.html",
                 L"https://example.com/login",
                 L"https://example.com/join/us",
                 L"https://example.com/2026/12/join",
                 L"https://example.com/sql/left-join/part-2" })
        {
            VERIFY_IS_FALSE(Key(text), text);
        }
    }

    void LinkCardTests::KnowsLocalNames()
    {
        for (const auto host : { L"localhost", L"demo-host", L"printer.local", L"wiki.corp", L"a.b.internal", L"box.lan", L"nas.home", L"router.home.arpa", L"app.localhost", L"2130706433", L"127.1", L"0x7f.0.0.1" })
        {
            VERIFY_IS_TRUE(WebLinks::IsLocalName(host), host);
        }
        for (const auto host : { L"example.com", L"93.184.215.14", L"local.example.com", L"internal.example.org", L"xn--bcher-kva.example" })
        {
            VERIFY_IS_FALSE(WebLinks::IsLocalName(host), host);
        }
    }

    void LinkCardTests::KnowsPublicAddresses()
    {
        const auto v4 = [](const uint8_t a, const uint8_t b, const uint8_t c, const uint8_t d) {
            const uint8_t bytes[]{ a, b, c, d };
            return WebLinks::IsPublic(bytes);
        };
        VERIFY_IS_TRUE(v4(93, 184, 215, 14));
        VERIFY_IS_TRUE(v4(1, 1, 1, 1));
        VERIFY_IS_TRUE(v4(172, 15, 0, 1));
        VERIFY_IS_TRUE(v4(172, 32, 0, 1));
        VERIFY_IS_TRUE(v4(100, 63, 0, 1));
        VERIFY_IS_TRUE(v4(100, 128, 0, 1));
        VERIFY_IS_TRUE(v4(192, 167, 0, 1));
        VERIFY_IS_FALSE(v4(0, 0, 0, 0));
        VERIFY_IS_FALSE(v4(10, 1, 2, 3));
        VERIFY_IS_FALSE(v4(127, 0, 0, 1));
        VERIFY_IS_FALSE(v4(127, 255, 0, 1));
        VERIFY_IS_FALSE(v4(169, 254, 169, 254));
        VERIFY_IS_FALSE(v4(168, 63, 129, 16));
        VERIFY_IS_TRUE(v4(168, 63, 129, 17));
        VERIFY_IS_FALSE(v4(172, 16, 0, 1));
        VERIFY_IS_FALSE(v4(172, 31, 255, 255));
        VERIFY_IS_FALSE(v4(192, 168, 1, 1));
        VERIFY_IS_FALSE(v4(100, 64, 0, 1));
        VERIFY_IS_FALSE(v4(100, 127, 0, 1));
        VERIFY_IS_FALSE(v4(192, 0, 2, 1));
        VERIFY_IS_FALSE(v4(198, 19, 0, 1));
        VERIFY_IS_FALSE(v4(224, 0, 0, 1));
        VERIFY_IS_FALSE(v4(255, 255, 255, 255));

        using V6 = std::array<uint8_t, 16>;
        VERIFY_IS_TRUE(WebLinks::IsPublic(V6{ 0x26, 0x06, 0x47, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x11, 0x11 }));
        VERIFY_IS_TRUE(WebLinks::IsPublic(V6{ 0x20, 0x01, 0x48, 0x60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x88, 0x88 }));
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{})); // ::
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 })); // ::1
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0xfe, 0x80 })); // link-local
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0xfc, 0x00 })); // private
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0xfd, 0x12 }));
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0xff, 0x02 })); // multicast
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0x20, 0x01, 0x0d, 0xb8 })); // documentation
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0x20, 0x01, 0, 0 })); // Teredo
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0x20, 0x02, 127, 0, 0, 1 })); // 6to4
        // IPv4 written as IPv6, plain and through a translator.
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 127, 0, 0, 1 }));
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 192, 168, 1, 1 }));
        VERIFY_IS_TRUE(WebLinks::IsPublic(V6{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 1, 1, 1, 1 }));
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 127, 0, 0, 1 }));
        VERIFY_IS_FALSE(WebLinks::IsPublic(V6{ 0, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0, 10, 0, 0, 1 }));
        VERIFY_IS_TRUE(WebLinks::IsPublic(V6{ 0, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1 }));

        const uint8_t three[]{ 1, 1, 1 };
        VERIFY_IS_FALSE(WebLinks::IsPublic(three));
    }

    void LinkCardTests::ReadsLinkPreviewTags()
    {
        const auto head = WebLinks::ParseHead(LR"(<!DOCTYPE html><html><head>
            <title>Window tabs | Example Journal</title>
            <meta name="description" content="Plain">
            <META PROPERTY='og:title' CONTENT='Why tabs won'/>
            <meta content="A short history." property="og:description">
            <meta property=og:site_name content=Journal>
            <meta property="og:image" content="/img/tabs.jpg?w=1200&amp;h=630">
            <meta property="og:image" content="/img/second.jpg">
            <link rel="apple-touch-icon" href="/touch.png">
            <link rel="icon" type="image/svg+xml" href="/icon.svg">
            <link rel="shortcut icon" href="/favicon.ico">
            <link rel="icon" sizes="32x32" href="/icon-32.png">
            </head><body><meta property="og:title" content="no"></body>)");
        VERIFY_ARE_EQUAL(std::wstring{ L"Why tabs won" }, head.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"A short history." }, head.description);
        VERIFY_ARE_EQUAL(std::wstring{ L"Journal" }, head.siteName);
        VERIFY_ARE_EQUAL(std::wstring{ L"/img/tabs.jpg?w=1200&h=630" }, head.picture);
        VERIFY_ARE_EQUAL(std::wstring{ L"/icon-32.png" }, head.icon);
    }

    void LinkCardTests::FallsBackToTitleAndDescription()
    {
        const auto plain = WebLinks::ParseHead(L"<title>\n  Window\t tabs \n</title><meta name=Description content=\"Two  words\"><link rel=apple-touch-icon href=t.png>");
        VERIFY_ARE_EQUAL(std::wstring{ L"Window tabs" }, plain.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"Two words" }, plain.description);
        VERIFY_ARE_EQUAL(std::wstring{ L"t.png" }, plain.icon);

        const auto card = WebLinks::ParseHead(L"<meta property=og:title content='  '><meta name=twitter:title content=Card><meta name=twitter:image content=/c.png>");
        VERIFY_ARE_EQUAL(std::wstring{ L"Card" }, card.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"/c.png" }, card.picture);

        VERIFY_ARE_EQUAL(size_t{ 300 }, WebLinks::ParseHead(L"<title>" + std::wstring(900, L'a') + L"</title>").title.size());
    }

    void LinkCardTests::DoesNotReadInsideScripts()
    {
        const auto head = WebLinks::ParseHead(LR"(<script>var a = "<title>script</title>";</script><style><title>style</title></style>
            <!-- <title>comment</title> --><noscript><meta property="og:title" content="noscript"></noscript>
            <svg><title>drawing</title></svg><title>Right</title>)");
        VERIFY_ARE_EQUAL(std::wstring{ L"Right" }, head.title);

        // Names of tags are whole words.
        VERIFY_ARE_EQUAL(std::wstring{}, WebLinks::ParseHead(L"<titles>x</titles><metadata property=og:title content=y>").title);
    }

    void LinkCardTests::DecodesEntitiesAndCharsets()
    {
        using WebLinks::DecodePage;
        const auto title = [](const std::wstring& html) { return WebLinks::ParseHead(html).title; };
        VERIFY_ARE_EQUAL(std::wstring{ L"a & b <c> \u201cd\u201d \u2014 \u00e9 A B" }, title(L"<title>a &amp; b &lt;c&gt; &ldquo;d&rdquo; &mdash; &#233; &#x41; &#66;</title>"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\xd83d\xde00" }, title(L"<title>&#128512;</title>"));
        VERIFY_ARE_EQUAL(std::wstring{ L"AT&T &unknown; &#; &#xzz; &" }, title(L"<title>AT&T &unknown; &#; &#xzz; &</title>"));
        // Taken apart once: this is text about a tag, not a tag.
        VERIFY_ARE_EQUAL(std::wstring{ L"&lt;b&gt;" }, title(L"<title>&amp;lt;b&amp;gt;</title>"));
        // Characters that would show the text in another order are dropped.
        VERIFY_ARE_EQUAL(std::wstring{ L"exe.png" }, title(L"<title>\u202eexe\u200b.png&#8238;</title>"));

        VERIFY_ARE_EQUAL(std::wstring{ L"\u00e9" }, DecodePage("\xc3\xa9", "text/html; charset=utf-8"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\u00e9" }, DecodePage("\xe9", "text/html; charset=\"ISO-8859-1\""));
        VERIFY_ARE_EQUAL(std::wstring{ L"\u0416" }, DecodePage("\xc6", "text/html;charset=windows-1251"));
        VERIFY_ARE_EQUAL(std::wstring{ L"<meta charset=windows-1251>\u0416" }, DecodePage("<meta charset=windows-1251>\xc6", "text/html"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\u00e9" }, DecodePage("\xef\xbb\xbf\xc3\xa9", "text/html; charset=iso-8859-1"));
        VERIFY_ARE_EQUAL(std::wstring{ L"A" }, DecodePage(std::string_view{ "\xff\xfe\x41\0", 4 }, ""));
        VERIFY_ARE_EQUAL(std::wstring{ L"<p>caf\u00e9 <p>" }, DecodePage("<p>caf\xe9 <p>", "text/html"));
        VERIFY_ARE_EQUAL(std::wstring{ L"<p>caf\u00e9 <p>" }, DecodePage("<p>caf\xc3\xa9 <p>", "text/html"));
        VERIFY_ARE_EQUAL(std::wstring{}, DecodePage("", ""));
    }

    void LinkCardTests::SurvivesBrokenPages()
    {
        const std::wstring page = LR"(<html><head><meta property="og:title" content="Tabs &amp; panes"><!-- x --><script>1</script><title>T</title><link rel=icon href="/a.png"></head>)";
        for (size_t i = 0; i <= page.size(); ++i)
        {
            std::ignore = WebLinks::ParseHead(page.substr(0, i));
            std::ignore = WebLinks::ParseHead(page.substr(i));
        }
        for (const auto text : { L"<", L"<>", L"</", L"<!--", L"<title", L"<title>", L"<title>x", L"<meta =", L"<meta content='", L"<meta content=", L"&", L"<meta a=b/c>" })
        {
            VERIFY_ARE_EQUAL(std::wstring{}, WebLinks::ParseHead(text).title);
        }
        VERIFY_IS_TRUE(WebLinks::HeadComplete("<head></HEAD>"));
        VERIFY_IS_FALSE(WebLinks::HeadComplete("<head></hea"));
        VERIFY_IS_TRUE(WebLinks::HeadComplete("<head></head>", 11)); // split between two reads
    }

    static std::vector<uint8_t> Bytes(const std::string_view text)
    {
        return { text.begin(), text.end() };
    }

    static void VerifySize(const std::string_view bytes, const PictureSize::Format format, const uint32_t width, const uint32_t height)
    {
        const auto result = PictureSize::Read(Bytes(bytes));
        VERIFY_ARE_EQUAL(static_cast<int>(format), static_cast<int>(result.format));
        VERIFY_ARE_EQUAL(width, result.width);
        VERIFY_ARE_EQUAL(height, result.height);
    }

    using namespace std::string_view_literals;

    static constexpr auto Png = "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR\0\0\x05\0\0\0\x03\x20\x08\x06\0\0\0"sv;
    static constexpr auto Jpeg = "\xff\xd8\xff\xe0\0\x04\x01\x01\xff\xff\xc4\0\x03\0\xff\xc0\0\x11\x08\x03\x20\x05\0\x03"sv;
    // The same with a note that it was taken with the camera on its side.
    static constexpr auto SidewaysJpeg = "\xff\xd8\xff\xe1\0\x22"
                                         "Exif\0\0II\x2a\0\x08\0\0\0\x01\0\x12\x01\x03\0\x01\0\0\0\x06\0\0\0\0\0\0\0"
                                         "\xff\xc2\0\x11\x08\x03\x20\x05\0\x03"sv;

    void LinkCardTests::ReadsPictureSizes()
    {
        using PictureSize::Format;
        VerifySize(Png, Format::Png, 1280, 800);
        VerifySize(Jpeg, Format::Jpeg, 1280, 800);
        VerifySize(SidewaysJpeg, Format::Jpeg, 800, 1280);
        VerifySize("GIF89a\x40\x01\xf0\0\0\0\0"sv, Format::Gif, 320, 240);
        VerifySize("BM\0\0\0\0\0\0\0\0\0\0\0\0\x28\0\0\0\x40\x01\0\0\x10\xff\xff\xff\x01\0\x18\0"sv, Format::Bmp, 320, 240); // top-down
        VerifySize("RIFF\0\0\0\0WEBPVP8X\x0a\0\0\0\0\0\0\0\x3f\x01\0\xef\0\0\0\0"sv, Format::Webp, 320, 240);
        VerifySize("RIFF\0\0\0\0WEBPVP8L\x0a\0\0\0\x2f\x3f\xc1\x3b\0\0\0\0\0\0\0"sv, Format::Webp, 320, 240);
        VerifySize("RIFF\0\0\0\0WEBPVP8 \x0a\0\0\0\0\0\0\x9d\x01\x2a\x40\x01\xf0\0\0\0"sv, Format::Webp, 320, 240);
        VerifySize("\0\0\x01\0\x02\0\x10\x10\0\0\0\0\0\0\0\0\0\0\x7f\0\0\0\x30\x30\0\0\0\0\0\0\0\0\0\0\x7f\0\0\0"sv, Format::Icon, 48, 48); // its images are missing
        VerifySize("plain text, long enough to be looked at twice"sv, Format::Unknown, 0, 0);
    }

    // A list entry of 16 by 16, for an image at the given place.
    static std::string IconOf(const std::string_view image)
    {
        std::string file{ "\0\0\x01\0\x01\0\x10\x10\0\0\x01\0\x20\0\0\0\0\0\x16\0\0\0"sv };
        file[14] = static_cast<char>(image.size());
        return file.append(image);
    }

    static constexpr auto BitmapInIcon = "\x28\0\0\0\x30\0\0\0\x60\0\0\0\x01\0\x20\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"sv;
    // A screen of 16 by 16 with two colours, a comment, and a frame of 16000 by 12000.
    static constexpr auto Gif = "GIF89a\x10\0\x10\0\x80\0\0\0\0\0\xff\xff\xff"
                                "\x21\xfe\x02hi\0"
                                "\x2c\0\0\0\0\x80\x3e\xe0\x2e\0\x02\x01\x44\0\x3b"sv;

    void LinkCardTests::PicturesCannotHideTheirSize()
    {
        using PictureSize::Format;
        VerifySize(IconOf(Png), Format::Icon, 1280, 800);
        VerifySize(IconOf(BitmapInIcon), Format::Icon, 48, 48);
        // Another part first, with numbers where the size would be.
        VerifySize(IconOf(std::string{ Png.substr(0, 8) } + std::string{ "\0\0\0\x08tEXt\0\0\0\x10\0\0\0\x10\0\0\0\0"sv } + std::string{ Png.substr(8) }), Format::Icon, 0, 0);
        VerifySize(Gif, Format::Gif, 16000, 12000);

        const std::string start{ Gif.substr(0, 19) };
        const auto frame = "\x2c\0\0\0\0\x10\0\x10\0\x80\0\0\0\0\0\0\x02\x01\x44\0"sv; // with colours of its own
        auto film = start;
        for (auto i = 0; i < 1000; ++i)
        {
            film += frame;
        }
        VerifySize(film + ";", Format::Gif, 16, 16);
        VerifySize(film + std::string{ frame } + ";", Format::Gif, 0, 0); // too many
        VerifySize(start + "what is this", Format::Gif, 0, 0);
        VerifySize(start, Format::Gif, 16, 16); // cut off
    }

    static std::string Box(const std::string_view type, const std::string_view content)
    {
        const auto size = static_cast<uint32_t>(content.size() + 8);
        std::string out{ static_cast<char>(size >> 24), static_cast<char>(size >> 16), static_cast<char>(size >> 8), static_cast<char>(size) };
        return out.append(type).append(content);
    }

    static std::string Track(const uint8_t widthHigh, const uint8_t widthLow, const uint8_t heightHigh, const uint8_t heightLow, const bool turned)
    {
        std::string content(84, '\0');
        content[turned ? 45 : 41] = 1; // the first or second number of the matrix
        content[76] = static_cast<char>(widthHigh);
        content[77] = static_cast<char>(widthLow);
        content[80] = static_cast<char>(heightHigh);
        content[81] = static_cast<char>(heightLow);
        return Box("trak", Box("tkhd", content));
    }

    void LinkCardTests::ReadsVideoSizes()
    {
        const auto file = Box("ftyp", "isom\0\0\0\0"sv) + Box("mdat", std::string(500, 'x'));
        VerifySize(file + Box("moov", Track(0, 0, 0, 0, false) + Track(7, 128, 4, 56, false)), PictureSize::Format::Mp4, 1920, 1080);
        VerifySize(file + Box("moov", Track(7, 128, 4, 56, true)), PictureSize::Format::Mp4, 1080, 1920);
        VerifySize(file, PictureSize::Format::Mp4, 0, 0);
    }

    void LinkCardTests::SurvivesBrokenPictures()
    {
        const auto movie = Box("ftyp", "isom\0\0\0\0"sv) + Box("moov", Track(7, 128, 4, 56, false));
        const auto icon = IconOf(BitmapInIcon);
        for (const auto whole : { Png, Jpeg, SidewaysJpeg, Gif, std::string_view{ icon }, std::string_view{ movie } })
        {
            for (size_t i = 0; i < whole.size(); ++i)
            {
                std::ignore = PictureSize::Read(Bytes(whole.substr(0, i)));
                auto bent = Bytes(whole);
                for (const auto value : std::array<uint8_t, 4>{ 0x00, 0x01, 0x7f, 0xff })
                {
                    bent[i] = value;
                    std::ignore = PictureSize::Read(bent);
                }
            }
        }
    }

    void LinkCardTests::KnowsFilesThatRun()
    {
        for (const auto path : { L"a.exe", L"C:\\x\\Deploy.PS1", L"a.lnk", L"a.url", L"a.bat", L"a.cmd", L"a.vbs", L"a.js", L"a.hta", L"a.msi", L"a.reg", L"a.scr", L"a.jar", L"a.py",
                                 L"a.exe.", L"a.exe ", L"a.exe. .", L"a.txt:b.exe", L"a.exe::$DATA", L"\\\\server\\share\\a.exe", L"C:/x/a.exe" })
        {
            VERIFY_IS_TRUE(RunnableFiles::Runs(path), path);
        }
        VERIFY_IS_TRUE(RunnableFiles::Runs(L"a.foo", L".COM;.FOO;"));
    }

    void LinkCardTests::OtherFilesDoNotRun()
    {
        for (const auto path : { L"", L"exe", L"a.md", L"a.png", L"a.txt", L"a.pdf", L"C:\\a.exe\\notes.txt", L"C:\\dir.exe\\", L"a.", L"a.|", L"a.exe.txt", L"C:\\x\\exe" })
        {
            VERIFY_IS_FALSE(RunnableFiles::Runs(path, L".COM;;"), path);
        }
    }

    void LinkCardTests::PicksFileIcons()
    {
        const auto icon = [](const wchar_t* path) { return FileIcons::UriForPath(path, true); };
        const std::wstring folder{ L"ms-appx:///IntegrationIcons/filesColour/" };
        VERIFY_ARE_EQUAL(folder + L"csharp-dark.svg", icon(L"C:\\src\\Program.cs"));
        VERIFY_ARE_EQUAL(folder + L"image-dark.svg", icon(L"hills.PNG"));
        VERIFY_ARE_EQUAL(folder + L"file-dark.svg", icon(L"noextension"));
        VERIFY_ARE_EQUAL(folder + L"file-dark.svg", icon(L"a.unheardof"));
        VERIFY_ARE_EQUAL(folder + L"image-light.svg", FileIcons::UriForPath(L"hills.png", false));
    }

    void LinkCardTests::CleansFieldRows()
    {
        const auto rows = LinkFields::CleanRows({ { L"size", L"", L"type", L"size" }, { L"type" }, {}, { L"created" } });
        VERIFY_ARE_EQUAL(size_t{ 2 }, rows.size());
        VERIFY_ARE_EQUAL(size_t{ 2 }, rows[0].size());
        VERIFY_ARE_EQUAL(std::wstring{ L"created" }, std::wstring{ rows[1][0] });
        VERIFY_IS_NOT_NULL(LinkFields::FindKind(L"media"));
        VERIFY_IS_NOT_NULL(LinkFields::FindKind(L"file"));
        VERIFY_IS_NOT_NULL(LinkFields::FindKind(L"webPage"));
        VERIFY_IS_NULL(LinkFields::FindKind(L"pullRequest"));
    }
}
