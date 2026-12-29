// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"
#include "WexTestClass.h"
#include "../../inc/consoletaeftemplates.hpp"

#include "../inc/utils.hpp"
#include "../inc/colorTable.hpp"
#include <conattrs.hpp>

#include <filesystem>
#include <fstream>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

using namespace Microsoft::Console::Utils;

class UtilsTests
{
    TEST_CLASS(UtilsTests);

    TEST_METHOD(TestClampToShortMax);
    TEST_METHOD(TestGuidToString);
    TEST_METHOD(TestSplitString);
    TEST_METHOD(TestFilterStringForPaste);
    TEST_METHOD(TestStringToUint);
    TEST_METHOD(TestColorFromXTermColor);

#if !__INSIDE_WINDOWS
    TEST_METHOD(TestMangleWSLPaths);
#endif

    TEST_METHOD(TestTrimTrailingWhitespace);
    TEST_METHOD(TestDontTrimTrailingWhitespace);

    TEST_METHOD(TestEvaluateStartingDirectory);
    TEST_METHOD(TestResolveFileUriTarget);
    TEST_METHOD(TestStripUriFragment);
    TEST_METHOD(TestFileHosts);
    TEST_METHOD(TestRemotePathsInDisguise);
    TEST_METHOD(TestFindLocalPath);
    TEST_METHOD(TestLinksToRemotePaths);
    TEST_METHOD(TestReportedDirectories);
    TEST_METHOD(TestRemoteFileUri);
    TEST_METHOD(TestIsValidDirectory);
    TEST_METHOD(TestWslDistroIgnoresWindowsShells);
    TEST_METHOD(TestFileUriToPath);

    void _VerifyXTermColorResult(const std::wstring_view wstr, DWORD colorValue);
    void _VerifyXTermColorInvalid(const std::wstring_view wstr);
};

void UtilsTests::TestFileUriToPath()
{
    VERIFY_ARE_EQUAL(L"C:\\test\\\u4e2d\u6587.txt", FileUriToPath(L"file:///C:/test/%E4%B8%AD%E6%96%87.txt"));
    VERIFY_ARE_EQUAL(L"C:\\test\\\U0001f600.txt", FileUriToPath(L"file:///C:/test/%F0%9F%98%80.txt"));
    VERIFY_ARE_EQUAL(L"C:\\test\\a#b%20c.txt", FileUriToPath(L"file:///C:/test/a%23b%2520c.txt?query#42"));
    VERIFY_ARE_EQUAL(L"C:\\test\\a.exe", FileUriToPath(L"file://localhost/C:/test/a.%65xe"));
    VERIFY_ARE_EQUAL(L"\\\\wsl.localhost\\Ubuntu\\home\\\u4e2d\u6587.txt", FileUriToPath(L"file://wsl.localhost/Ubuntu/home/%E4%B8%AD%E6%96%87.txt"));
    VERIFY_ARE_EQUAL(L"\\\\server\\share\\a b.txt", FileUriToPath(L"file://server/share/a%20b.txt"));
    VERIFY_ARE_EQUAL(L"C:\\test\\a/b.txt", FileUriToPath(L"file:///C:/test/a%2Fb.txt"));
    VERIFY_THROWS(FileUriToPath(L"file:///C:/test/a%00b.txt"), wil::ResultException);
    VERIFY_THROWS(FileUriToPath(L"https://example.com/file.txt"), wil::ResultException);
    using namespace std::string_view_literals;
    VERIFY_THROWS(FileUriToPath(L"file:///C:/test/a\0b.txt"sv), wil::ResultException);
}

void UtilsTests::TestClampToShortMax()
{
    const short min = 1;

    // Test outside the lower end of the range
    const auto minExpected = min;
    auto minActual = ClampToShortMax(0, min);
    VERIFY_ARE_EQUAL(minExpected, minActual);

    // Test negative numbers
    const auto negativeExpected = min;
    auto negativeActual = ClampToShortMax(-1, min);
    VERIFY_ARE_EQUAL(negativeExpected, negativeActual);

    // Test outside the upper end of the range
    const short maxExpected = SHRT_MAX;
    auto maxActual = ClampToShortMax(50000, min);
    VERIFY_ARE_EQUAL(maxExpected, maxActual);

    // Test within the range
    const short withinRangeExpected = 100;
    auto withinRangeActual = ClampToShortMax(withinRangeExpected, min);
    VERIFY_ARE_EQUAL(withinRangeExpected, withinRangeActual);
}

void UtilsTests::TestGuidToString()
{
    static constexpr GUID constantGuid{
        0x01020304, 0x0506, 0x0708, { 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 }
    };

    {
        const auto str = GuidToString(constantGuid);
        const auto guid = GuidFromString(str.c_str());
        VERIFY_ARE_EQUAL(L"{01020304-0506-0708-090a-0b0c0d0e0f10}", str);
        VERIFY_ARE_EQUAL(constantGuid, guid);
    }

    {
        const auto str = GuidToPlainString(constantGuid);
        const auto guid = GuidFromPlainString(str.c_str());
        VERIFY_ARE_EQUAL(L"01020304-0506-0708-090a-0b0c0d0e0f10", str);
        VERIFY_ARE_EQUAL(constantGuid, guid);
    }
}

void UtilsTests::TestSplitString()
{
    std::vector<std::wstring_view> result;
    result = SplitString(L"", L';');
    VERIFY_ARE_EQUAL(0u, result.size());
    result = SplitString(L"1", L';');
    VERIFY_ARE_EQUAL(1u, result.size());
    result = SplitString(L";", L';');
    VERIFY_ARE_EQUAL(2u, result.size());
    result = SplitString(L"123", L';');
    VERIFY_ARE_EQUAL(1u, result.size());

    result = SplitString(L";123", L';');
    VERIFY_ARE_EQUAL(2u, result.size());
    VERIFY_ARE_EQUAL(L"", result.at(0));
    VERIFY_ARE_EQUAL(L"123", result.at(1));

    result = SplitString(L"123;", L';');
    VERIFY_ARE_EQUAL(2u, result.size());
    VERIFY_ARE_EQUAL(L"123", result.at(0));
    VERIFY_ARE_EQUAL(L"", result.at(1));

    result = SplitString(L"123;456", L';');
    VERIFY_ARE_EQUAL(2u, result.size());
    VERIFY_ARE_EQUAL(L"123", result.at(0));
    VERIFY_ARE_EQUAL(L"456", result.at(1));

    result = SplitString(L"123;456;789", L';');
    VERIFY_ARE_EQUAL(3u, result.size());
    VERIFY_ARE_EQUAL(L"123", result.at(0));
    VERIFY_ARE_EQUAL(L"456", result.at(1));
    VERIFY_ARE_EQUAL(L"789", result.at(2));
}

void UtilsTests::TestFilterStringForPaste()
{
    // Test carriage return
    const std::wstring noNewLine = L"Hello World";
    VERIFY_ARE_EQUAL(L"Hello World", FilterStringForPaste(noNewLine, FilterOption::CarriageReturnNewline));

    const std::wstring singleCR = L"Hello World\r";
    VERIFY_ARE_EQUAL(L"Hello World\r", FilterStringForPaste(singleCR, FilterOption::CarriageReturnNewline));

    const std::wstring singleLF = L"Hello World\n";
    VERIFY_ARE_EQUAL(L"Hello World\r", FilterStringForPaste(singleLF, FilterOption::CarriageReturnNewline));

    const std::wstring singleCRLF = L"Hello World\r\n";
    VERIFY_ARE_EQUAL(L"Hello World\r", FilterStringForPaste(singleCRLF, FilterOption::CarriageReturnNewline));

    const std::wstring multiCR = L"Hello\rWorld\r";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r", FilterStringForPaste(multiCR, FilterOption::CarriageReturnNewline));

    const std::wstring multiLF = L"Hello\nWorld\n";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r", FilterStringForPaste(multiLF, FilterOption::CarriageReturnNewline));

    const std::wstring multiCRLF = L"Hello\r\nWorld\r\n";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r", FilterStringForPaste(multiCRLF, FilterOption::CarriageReturnNewline));

    const std::wstring multiCR_NoNewLine = L"Hello\rWorld\r123";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r123", FilterStringForPaste(multiCR_NoNewLine, FilterOption::CarriageReturnNewline));

    const std::wstring multiLF_NoNewLine = L"Hello\nWorld\n123";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r123", FilterStringForPaste(multiLF_NoNewLine, FilterOption::CarriageReturnNewline));

    const std::wstring multiCRLF_NoNewLine = L"Hello\r\nWorld\r\n123";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r123", FilterStringForPaste(multiCRLF_NoNewLine, FilterOption::CarriageReturnNewline));

    // Test control code filtering
    const std::wstring noNewLineWithControlCodes = L"Hello\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello 123", FilterStringForPaste(noNewLineWithControlCodes, FilterOption::ControlCodes));

    const std::wstring singleCRWithControlCodes = L"Hello World\r\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello World\r 123", FilterStringForPaste(singleCRWithControlCodes, FilterOption::ControlCodes));

    const std::wstring singleLFWithControlCodes = L"Hello World\n\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello World\n 123", FilterStringForPaste(singleLFWithControlCodes, FilterOption::ControlCodes));

    const std::wstring singleCRLFWithControlCodes = L"Hello World\r\n\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello World\r\n 123", FilterStringForPaste(singleCRLFWithControlCodes, FilterOption::ControlCodes));

    VERIFY_ARE_EQUAL(L"Hello World\r 123", FilterStringForPaste(singleCRWithControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));
    VERIFY_ARE_EQUAL(L"Hello World\r 123", FilterStringForPaste(singleLFWithControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));
    VERIFY_ARE_EQUAL(L"Hello World\r 123", FilterStringForPaste(singleCRLFWithControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));

    const std::wstring multiCRWithControlCodes = L"Hello\r\x01\x02\x03World\r\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r 123", FilterStringForPaste(multiCRWithControlCodes, FilterOption::ControlCodes));

    const std::wstring multiLFWithControlCodes = L"Hello\n\x01\x02\x03World\n\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello\nWorld\n 123", FilterStringForPaste(multiLFWithControlCodes, FilterOption::ControlCodes));

    const std::wstring multiCRLFWithControlCodes = L"Hello\r\nWorld\r\n\x01\x02\x03 123";
    VERIFY_ARE_EQUAL(L"Hello\r\nWorld\r\n 123", FilterStringForPaste(multiCRLFWithControlCodes, FilterOption::ControlCodes));

    VERIFY_ARE_EQUAL(L"Hello\rWorld\r 123", FilterStringForPaste(multiCRWithControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r 123", FilterStringForPaste(multiLFWithControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));
    VERIFY_ARE_EQUAL(L"Hello\rWorld\r 123", FilterStringForPaste(multiCRLFWithControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));

    const std::wstring multiLineWithLotsOfControlCodes = L"e\bc\bh\bo\b \b'.\b!\b:\b\b \bke\bS\b \bi3\bl \bld\bK\bo\b -1\b+\b9 +\b2\b-1'\b >\b \b/\bt\bm\bp\b/\bl\bo\bl\b\r\nsleep 1\r\nmd5sum /tmp/lol";

    VERIFY_ARE_EQUAL(L"echo '.!: keS i3l ldKo -1+9 +2-1' > /tmp/lol\rsleep 1\rmd5sum /tmp/lol",
                     FilterStringForPaste(multiLineWithLotsOfControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));

    // Malicious string that tries to prematurely terminate bracketed
    const std::wstring malicious = L"echo\x1b[201~";
    VERIFY_ARE_EQUAL(L"echo[201~", FilterStringForPaste(malicious, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));

    // C1 control codes
    const std::wstring c1ControlCodes = L"echo\x9c";
    VERIFY_ARE_EQUAL(L"echo", FilterStringForPaste(c1ControlCodes, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));

    // Test Unicode content
    const std::wstring unicodeString = L"你好\r\n\x01世界\x02\r\n123";
    VERIFY_ARE_EQUAL(L"你好\r世界\r123",
                     FilterStringForPaste(unicodeString, FilterOption::CarriageReturnNewline | FilterOption::ControlCodes));
}

void UtilsTests::TestStringToUint()
{
    auto success = false;
    unsigned int value = 0;
    success = StringToUint(L"", value);
    VERIFY_IS_FALSE(success);
    success = StringToUint(L"xyz", value);
    VERIFY_IS_FALSE(success);
    success = StringToUint(L";", value);
    VERIFY_IS_FALSE(success);

    success = StringToUint(L"1", value);
    VERIFY_IS_TRUE(success);
    VERIFY_ARE_EQUAL(1u, value);

    success = StringToUint(L"123", value);
    VERIFY_IS_TRUE(success);
    VERIFY_ARE_EQUAL(123u, value);

    success = StringToUint(L"123456789", value);
    VERIFY_IS_TRUE(success);
    VERIFY_ARE_EQUAL(123456789u, value);
}

void UtilsTests::TestColorFromXTermColor()
{
    _VerifyXTermColorResult(L"rgb:1/1/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rGb:1/1/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"RGB:1/1/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:111/1/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1111/1/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/11/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/111/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/1111/1", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/1/11", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/1/111", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/1/1111", RGB(0x11, 0x11, 0x11));
    _VerifyXTermColorResult(L"rgb:1/23/4", RGB(0x11, 0x23, 0x44));
    _VerifyXTermColorResult(L"rgb:1/23/45", RGB(0x11, 0x23, 0x45));
    _VerifyXTermColorResult(L"rgb:1/23/456", RGB(0x11, 0x23, 0x45));
    _VerifyXTermColorResult(L"rgb:12/34/5", RGB(0x12, 0x34, 0x55));
    _VerifyXTermColorResult(L"rgb:12/34/56", RGB(0x12, 0x34, 0x56));
    _VerifyXTermColorResult(L"rgb:12/345/67", RGB(0x12, 0x34, 0x67));
    _VerifyXTermColorResult(L"rgb:12/345/678", RGB(0x12, 0x34, 0x67));
    _VerifyXTermColorResult(L"rgb:123/456/789", RGB(0x12, 0x45, 0x78));
    _VerifyXTermColorResult(L"rgb:123/4564/789", RGB(0x12, 0x45, 0x78));
    _VerifyXTermColorResult(L"rgb:123/4564/7897", RGB(0x12, 0x45, 0x78));
    _VerifyXTermColorResult(L"rgb:1231/4564/7897", RGB(0x12, 0x45, 0x78));

    _VerifyXTermColorResult(L"#111", RGB(0x10, 0x10, 0x10));
    _VerifyXTermColorResult(L"#123456", RGB(0x12, 0x34, 0x56));
    _VerifyXTermColorResult(L"#123456789", RGB(0x12, 0x45, 0x78));
    _VerifyXTermColorResult(L"#123145647897", RGB(0x12, 0x45, 0x78));

    _VerifyXTermColorResult(L"orange", RGB(255, 165, 0));
    _VerifyXTermColorResult(L"dark green", RGB(0, 100, 0));
    _VerifyXTermColorResult(L"medium sea green", RGB(60, 179, 113));
    _VerifyXTermColorResult(L"LightYellow", RGB(255, 255, 224));
    _VerifyXTermColorResult(L"yellow", RGB(255, 255, 0));
    _VerifyXTermColorResult(L"yellow3", RGB(205, 205, 0));
    _VerifyXTermColorResult(L"wheat", RGB(245, 222, 179));
    _VerifyXTermColorResult(L"wheat4", RGB(139, 126, 102));
    _VerifyXTermColorResult(L"royalblue", RGB(65, 105, 225));
    _VerifyXTermColorResult(L"royalblue3", RGB(58, 95, 205));
    _VerifyXTermColorResult(L"gray", RGB(190, 190, 190));
    _VerifyXTermColorResult(L"grey", RGB(190, 190, 190));
    _VerifyXTermColorResult(L"gray0", RGB(0, 0, 0));
    _VerifyXTermColorResult(L"grey0", RGB(0, 0, 0));
    _VerifyXTermColorResult(L"gray58", RGB(148, 148, 148));
    _VerifyXTermColorResult(L"grey58", RGB(148, 148, 148));
    _VerifyXTermColorResult(L"gray99", RGB(252, 252, 252));
    _VerifyXTermColorResult(L"grey99", RGB(252, 252, 252));

    // Invalid sequences.
    _VerifyXTermColorInvalid(L"");
    _VerifyXTermColorInvalid(L"r:");
    _VerifyXTermColorInvalid(L"rg:");
    _VerifyXTermColorInvalid(L"rgb:");
    _VerifyXTermColorInvalid(L"rgb:/");
    _VerifyXTermColorInvalid(L"rgb://");
    _VerifyXTermColorInvalid(L"rgb:///");
    _VerifyXTermColorInvalid(L"rgb:1");
    _VerifyXTermColorInvalid(L"rgb:1/");
    _VerifyXTermColorInvalid(L"rgb:/1");
    _VerifyXTermColorInvalid(L"rgb:1/1");
    _VerifyXTermColorInvalid(L"rgb:1/1/");
    _VerifyXTermColorInvalid(L"rgb:1/11/");
    _VerifyXTermColorInvalid(L"rgb:/1/1");
    _VerifyXTermColorInvalid(L"rgb:1/1/1/");
    _VerifyXTermColorInvalid(L"rgb:1/1/1/1");
    _VerifyXTermColorInvalid(L"rgb:111111111");
    _VerifyXTermColorInvalid(L"rgb:this/is/invalid");
    _VerifyXTermColorInvalid(L"rgba:1/1/1");
    _VerifyXTermColorInvalid(L"rgbi:1/1/1");
    _VerifyXTermColorInvalid(L"cmyk:1/1/1/1");
    _VerifyXTermColorInvalid(L"rgb#111");
    _VerifyXTermColorInvalid(L"rgb:#111");
    _VerifyXTermColorInvalid(L"rgb:rgb:1/1/1");
    _VerifyXTermColorInvalid(L"rgb:rgb:#111");
    _VerifyXTermColorInvalid(L"#");
    _VerifyXTermColorInvalid(L"#1");
    _VerifyXTermColorInvalid(L"#1111");
    _VerifyXTermColorInvalid(L"#11111");
    _VerifyXTermColorInvalid(L"#1/1/1");
    _VerifyXTermColorInvalid(L"#11/1/");
    _VerifyXTermColorInvalid(L"#1111111");
    _VerifyXTermColorInvalid(L"#/1/1/1");
    _VerifyXTermColorInvalid(L"#rgb:1/1/1");
    _VerifyXTermColorInvalid(L"#111invalid");
    _VerifyXTermColorInvalid(L"#invalid111");
    _VerifyXTermColorInvalid(L"#1111111111111111");
    _VerifyXTermColorInvalid(L"12/34/56");
    _VerifyXTermColorInvalid(L"123456");
    _VerifyXTermColorInvalid(L"rgb：1/1/1");
    _VerifyXTermColorInvalid(L"中文rgb:1/1/1");
    _VerifyXTermColorInvalid(L"rgb中文:1/1/1");
    _VerifyXTermColorInvalid(L"这是一句中文");
    _VerifyXTermColorInvalid(L"RGBİ1/1/1");
    _VerifyXTermColorInvalid(L"rgbİ1/1/1");
    _VerifyXTermColorInvalid(L"rgbİ:1/1/1");
    _VerifyXTermColorInvalid(L"rgß:1/1/1");
    _VerifyXTermColorInvalid(L"rgẞ:1/1/1");
    _VerifyXTermColorInvalid(L"yellow8");
    _VerifyXTermColorInvalid(L"yellow10");
    _VerifyXTermColorInvalid(L"yellow3a");
    _VerifyXTermColorInvalid(L"3yellow");
    _VerifyXTermColorInvalid(L"royal3blue");
    _VerifyXTermColorInvalid(L"5gray");
    _VerifyXTermColorInvalid(L"5gray8");
    _VerifyXTermColorInvalid(L"58grey");
    _VerifyXTermColorInvalid(L"gray-1");
    _VerifyXTermColorInvalid(L"gray101");
    _VerifyXTermColorInvalid(L"gray-");
    _VerifyXTermColorInvalid(L"gray;");
}

void UtilsTests::_VerifyXTermColorResult(const std::wstring_view wstr, DWORD colorValue)
{
    const auto color = ColorFromXTermColor(wstr);
    VERIFY_IS_TRUE(color.has_value());
    VERIFY_ARE_EQUAL(colorValue, static_cast<COLORREF>(color.value()));
}

void UtilsTests::_VerifyXTermColorInvalid(const std::wstring_view wstr)
{
    auto color = ColorFromXTermColor(wstr);
    VERIFY_IS_FALSE(color.has_value());
}

#if !__INSIDE_WINDOWS
// Windows' compiler dislikes these raw strings...
void UtilsTests::TestMangleWSLPaths()
{
    // Continue on failures
    const WEX::TestExecution::DisableVerifyExceptions disableExceptionsScope;

    const auto startingDirectory{ L"SENTINEL" };
    // MUST MANGLE
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "SENTINEL" )", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "SENTINEL" -d X)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d X ~/bin/sh)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "SENTINEL" -d X ~/bin/sh)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl.exe)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl.exe" --cd "SENTINEL" )", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl.exe -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl.exe" --cd "SENTINEL" -d X)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl.exe -d X ~/bin/sh)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl.exe" --cd "SENTINEL" -d X ~/bin/sh)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("wsl")", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "SENTINEL" )", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("wsl.exe")", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl.exe" --cd "SENTINEL" )", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("wsl" -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "SENTINEL"  -d X)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("wsl.exe" -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl.exe" --cd "SENTINEL"  -d X)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("C:\Windows\system32\wsl.exe" -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("C:\Windows\system32\wsl.exe" --cd "SENTINEL"  -d X)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("C:\windows\system32\wsl" -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("C:\windows\system32\wsl" --cd "SENTINEL"  -d X)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl ~/bin)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "SENTINEL" ~/bin)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    // MUST NOT MANGLE
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"("C:\wsl.exe" -d X)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"("C:\wsl.exe" -d X)", commandline);
        VERIFY_ARE_EQUAL(startingDirectory, path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(C:\wsl.exe)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"(C:\wsl.exe)", commandline);
        VERIFY_ARE_EQUAL(startingDirectory, path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl --cd C:\)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"(wsl --cd C:\)", commandline);
        VERIFY_ARE_EQUAL(startingDirectory, path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl ~)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"(wsl ~)", commandline);
        VERIFY_ARE_EQUAL(startingDirectory, path);
    }

    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl ~ -d Ubuntu)", startingDirectory);
        VERIFY_ARE_EQUAL(LR"(wsl ~ -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(startingDirectory, path);
    }

    {
        // Test for GH#11994 - make sure `//wsl$/` paths get mangled back to
        // `\\wsl$\`, to workaround a potential bug in `wsl --cd`
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d Ubuntu)", LR"(//wsl$/Ubuntu/home/user)");
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "\\wsl$\Ubuntu\home\user" -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d Ubuntu)", LR"(\\wsl$\Ubuntu\home\user)");
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "\\wsl$\Ubuntu\home\user" -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    {
        // Same, but with `wsl.localhost`
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d Ubuntu)", LR"(//wsl.localhost/Ubuntu/home/user)");
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "\\wsl.localhost\Ubuntu\home\user" -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d Ubuntu)", LR"(\\wsl.localhost\Ubuntu\home\user)");
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "\\wsl.localhost\Ubuntu\home\user" -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }

    /// Tests for GH #12353

    const auto expectedUserProfilePath = wil::ExpandEnvironmentStringsW<std::wstring>(L"%USERPROFILE%");
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl -d Ubuntu)", L"~");
        VERIFY_ARE_EQUAL(LR"("wsl" --cd "~" -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(L"", path);
    }
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(wsl ~ -d Ubuntu)", L"~");
        VERIFY_ARE_EQUAL(LR"(wsl ~ -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(expectedUserProfilePath, path);
    }
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(ubuntu ~ -d Ubuntu)", L"~");
        VERIFY_ARE_EQUAL(LR"(ubuntu ~ -d Ubuntu)", commandline);
        VERIFY_ARE_EQUAL(expectedUserProfilePath, path);
    }
    {
        auto [commandline, path] = MangleStartingDirectoryForWSL(LR"(powershell.exe)", L"~");
        VERIFY_ARE_EQUAL(LR"(powershell.exe)", commandline);
        VERIFY_ARE_EQUAL(expectedUserProfilePath, path);
    }
}
#endif

void UtilsTests::TestTrimTrailingWhitespace()
{
    // Continue on failures
    const WEX::TestExecution::DisableVerifyExceptions disableExceptionsScope;

    // Tests for GH #11473
    VERIFY_ARE_EQUAL(L"Foo", TrimPaste(L"Foo   "));
    VERIFY_ARE_EQUAL(L"Foo", TrimPaste(L"Foo\n"));
    VERIFY_ARE_EQUAL(L"Foo", TrimPaste(L"Foo\n\n"));
    VERIFY_ARE_EQUAL(L"Foo", TrimPaste(L"Foo\r\n"));
    VERIFY_ARE_EQUAL(L"Foo Bar", TrimPaste(L"Foo Bar\n"));
    VERIFY_ARE_EQUAL(L"Foo\tBar", TrimPaste(L"Foo\tBar\n"));

    VERIFY_ARE_EQUAL(L"Foo Bar", TrimPaste(L"Foo Bar\t"), L"Trim when there is a tab at the end.");
    VERIFY_ARE_EQUAL(L"Foo Bar", TrimPaste(L"Foo Bar\t\t"), L"Trim when there are tabs at the end.");
    VERIFY_ARE_EQUAL(L"Foo Bar", TrimPaste(L"Foo Bar\t\n"), L"Trim when there are tabs at the start of the whitespace at the end.");
    VERIFY_ARE_EQUAL(L"Foo\tBar", TrimPaste(L"Foo\tBar\t\n"), L"Trim when there are tabs in the middle of the string, and in the whitespace at the end.");
    VERIFY_ARE_EQUAL(L"Foo\tBar", TrimPaste(L"Foo\tBar\n\t"), L"Trim when there are tabs in the middle of the string, and in the whitespace at the end.");
    VERIFY_ARE_EQUAL(L"Foo\tBar", TrimPaste(L"Foo\tBar\t\n\t"), L"Trim when there are tabs in the middle of the string, and in the whitespace at the end.");
}
void UtilsTests::TestDontTrimTrailingWhitespace()
{
    // Continue on failures
    const WEX::TestExecution::DisableVerifyExceptions disableExceptionsScope;

    VERIFY_ARE_EQUAL(L"Foo\tBar", TrimPaste(L"Foo\tBar"));

    // Tests for GH #12387
    VERIFY_ARE_EQUAL(L"Foo\nBar\n", TrimPaste(L"Foo\nBar\n"));
    VERIFY_ARE_EQUAL(L"Foo  Baz\nBar\n", TrimPaste(L"Foo  Baz\nBar\n"));
    VERIFY_ARE_EQUAL(L"Foo\tBaz\nBar\n", TrimPaste(L"Foo\tBaz\nBar\n"), L"Don't trim when there's a trailing newline, and tabs in the middle");
    VERIFY_ARE_EQUAL(L"Foo\tBaz\nBar\t\n", TrimPaste(L"Foo\tBaz\nBar\t\n"), L"Don't trim when there's a trailing newline, and tabs in the middle");

    // We need to both
    // * trim when there's a tab followed by only whitespace
    // * not trim then there's a tab in the middle, and the string ends in whitespace
}

void UtilsTests::TestEvaluateStartingDirectory()
{
    // Continue on failures
    const WEX::TestExecution::DisableVerifyExceptions disableExceptionsScope;

    auto test = [](auto& expected, auto& cwd, auto& startingDir) {
        VERIFY_ARE_EQUAL(expected, EvaluateStartingDirectory(cwd, startingDir));
    };

    // A NOTE: EvaluateStartingDirectory makes no attempt to cannonicalize the
    // path. So if you do any sort of relative paths, it'll literally just
    // append.

    {
        std::wstring cwd = L"C:\\Windows\\System32";

        // Literally blank
        test(L"C:\\Windows\\System32\\", cwd, L"");

        // Absolute Windows path
        test(L"C:\\Windows", cwd, L"C:\\Windows");
        test(L"C:/Users/migrie", cwd, L"C:/Users/migrie");

        // Relative Windows path
        test(L"C:\\Windows\\System32\\.", cwd, L"."); // ?
        test(L"C:\\Windows\\System32\\.\\System32", cwd, L".\\System32"); // ?
        test(L"C:\\Windows\\System32\\./dev", cwd, L"./dev");

        // WSL '~' path
        test(L"~", cwd, L"~");
        test(L"~/dev", cwd, L"~/dev");

        // WSL or Windows / path - this will ultimately be evaluated by the connection
        test(L"/", cwd, L"/");
        test(L"/dev", cwd, L"/dev");
    }

    {
        std::wstring cwd = L"C:/Users/migrie";

        // Literally blank
        test(L"C:/Users/migrie\\", cwd, L"");

        // Absolute Windows path
        test(L"C:\\Windows", cwd, L"C:\\Windows");
        test(L"C:/Users/migrie", cwd, L"C:/Users/migrie");

        // Relative Windows path
        test(L"C:/Users/migrie\\.", cwd, L"."); // ?
        test(L"C:/Users/migrie\\.\\System32", cwd, L".\\System32"); // ?
        test(L"C:/Users/migrie\\./dev", cwd, L"./dev");

        // WSL '~' path
        test(L"~", cwd, L"~");
        test(L"~/dev", cwd, L"~/dev");

        // WSL or Windows / path - this will ultimately be evaluated by the connection
        test(L"/", cwd, L"/");
        test(L"/dev", cwd, L"/dev");
    }
}

void UtilsTests::TestResolveFileUriTarget()
{
    // Non-file URIs are unchanged
    VERIFY_ARE_EQUAL(LR"(https://github.com/microsoft/terminal)", ResolveFileUriTarget(LR"(https://github.com/microsoft/terminal)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(http://localhost:8080/)", ResolveFileUriTarget(LR"(http://localhost:8080/)", L"Ubuntu"));

    // Standard Windows drive file URIs
    VERIFY_ARE_EQUAL(LR"(C:\Users\user\file.txt)", ResolveFileUriTarget(LR"(file:///C:/Users/user/file.txt)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(C:\Program Files\App\doc.md)", ResolveFileUriTarget(LR"(file:///C:/Program%20Files/App/doc.md)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(D:\data\test.cpp)", ResolveFileUriTarget(LR"(file://localhost/D:/data/test.cpp)", L"Ubuntu"));

    // Explicit WSL UNC URIs
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\test.md)", ResolveFileUriTarget(LR"(file://wsl.localhost/Ubuntu/home/user/test.md)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(\\wsl$\Debian\etc\hosts)", ResolveFileUriTarget(LR"(file://wsl$/Debian/etc/hosts)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\my plan.md)", ResolveFileUriTarget(LR"(file://wsl.localhost/Ubuntu/home/user/my%20plan.md)", L"Ubuntu"));

    // /mnt/<letter>/ Windows mounted drives in WSL
    VERIFY_ARE_EQUAL(LR"(C:\Users\user\file.txt)", ResolveFileUriTarget(LR"(file:///mnt/c/Users/user/file.txt)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(D:\projects\code.rs)", ResolveFileUriTarget(LR"(file:///mnt/d/projects/code.rs)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(C:\)", ResolveFileUriTarget(LR"(file:///mnt/c)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(C:\)", ResolveFileUriTarget(LR"(file:///mnt/c/)", L"Ubuntu"));

    // POSIX / WSL paths with profile distro
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\test.md)", ResolveFileUriTarget(LR"(file:///home/user/test.md)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Debian\etc\fstab)", ResolveFileUriTarget(LR"(file:///etc/fstab)", L"Debian"));
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\my plan.md)", ResolveFileUriTarget(LR"(file:///home/user/my%20plan.md)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\test.md)", ResolveFileUriTarget(LR"(file://localhost/home/user/test.md)", L"Ubuntu"));

    // Unknown WSL context stays POSIX for asynchronous distribution resolution.
    VERIFY_ARE_EQUAL(LR"(/home/user/test.md)", ResolveFileUriTarget(LR"(file:///home/user/test.md)", L""));

    // Fragments are dropped. The shell cannot act on one, and PathCreateFromUrl leaves it
    // sitting in the path, which turns a good target into a file that does not exist.
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\.config\pintle\routes.yaml)", ResolveFileUriTarget(LR"(file:///home/user/.config/pintle/routes.yaml#L6-L7)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(C:\Users\user\file.txt)", ResolveFileUriTarget(LR"(file:///C:/Users/user/file.txt#L12)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\etc\hosts)", ResolveFileUriTarget(LR"(file://wsl.localhost/Ubuntu/etc/hosts#L1)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(LR"(C:\Users\user\file.txt)", ResolveFileUriTarget(LR"(file:///mnt/c/Users/user/file.txt#L3)", L"Ubuntu"));

    // Queries are dropped by PathCreateFromUrl itself. Pinned here so it stays that way.
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\test.md)", ResolveFileUriTarget(LR"(file:///home/user/test.md?plain=1)", L"Ubuntu"));

    // An escaped '#' is part of the file's name, not a fragment delimiter.
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\a#b.txt)", ResolveFileUriTarget(LR"(file:///home/user/a%23b.txt)", L"Ubuntu"));

    // Percent escapes are UTF-8, not one code unit per byte. Left to PathCreateFromUrl,
    // %C3%A9 would come back as the two characters "\u00C3\u00A9" instead of "\u00E9".
    VERIFY_ARE_EQUAL(L"\\\\wsl.localhost\\Ubuntu\\home\\user\\\u00E9.txt", ResolveFileUriTarget(L"file:///home/user/%C3%A9.txt", L"Ubuntu"));
    VERIFY_ARE_EQUAL(L"\\\\wsl.localhost\\Ubuntu\\home\\user\\\u4E2D\u6587.txt", ResolveFileUriTarget(L"file:///home/user/%E4%B8%AD%E6%96%87.txt", L"Ubuntu"));
    VERIFY_ARE_EQUAL(L"C:\\Users\\user\\caf\u00E9 menu.txt", ResolveFileUriTarget(L"file:///C:/Users/user/caf%C3%A9%20menu.txt", L"Ubuntu"));

    // A literal non-ASCII character is already what we want and passes through untouched.
    VERIFY_ARE_EQUAL(L"\\\\wsl.localhost\\Ubuntu\\home\\user\\\u00E9.txt", ResolveFileUriTarget(L"file:///home/user/\u00E9.txt", L"Ubuntu"));

    // Escapes below 0x80 keep their structural meaning and are still PathCreateFromUrl's
    // to decode -- decoding %20 or %2F ourselves would hand it a different path.
    VERIFY_ARE_EQUAL(LR"(\\wsl.localhost\Ubuntu\home\user\my plan.md)", ResolveFileUriTarget(LR"(file:///home/user/my%20plan.md)", L"Ubuntu"));

    // A run that is not valid UTF-8 is left exactly as it was, so the old behaviour stands.
    VERIFY_ARE_EQUAL(L"\\\\wsl.localhost\\Ubuntu\\home\\user\\\u00FF.txt", ResolveFileUriTarget(L"file:///home/user/%FF.txt", L"Ubuntu"));

    // Another machine's host has no local target: never \\server\share\..., which a hover would open over SMB.
    VERIFY_ARE_EQUAL(L"", ResolveFileUriTarget(LR"(file://server/share/x.md)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(L"", ResolveFileUriTarget(LR"(file://nitromarchy/home/user/x.md)", L"Ubuntu"));
    VERIFY_ARE_EQUAL(L"", ResolveFileUriTarget(LR"(file://server/share/x.md#L3)", L""));
    VERIFY_ARE_EQUAL(L"", ResolveFileUriTarget(LR"(file:////server/share/x.md)", L"Ubuntu"));
}

void UtilsTests::TestFileHosts()
{
    wchar_t buffer[256];
    auto size = static_cast<DWORD>(std::size(buffer));
    VERIFY_IS_TRUE(GetComputerNameExW(ComputerNameDnsHostname, buffer, &size));
    const std::wstring self{ buffer, size };
    std::wstring upper{ self };
    std::transform(upper.begin(), upper.end(), upper.begin(), ::towupper);

    VERIFY_IS_TRUE(IsLocalHostname(L"localhost"));
    VERIFY_IS_TRUE(IsLocalHostname(L"LocalHost"));
    VERIFY_IS_TRUE(IsLocalHostname(L"127.0.0.1"));
    VERIFY_IS_TRUE(IsLocalHostname(L"::1"));
    VERIFY_IS_TRUE(IsLocalHostname(self));
    VERIFY_IS_TRUE(IsLocalHostname(upper));
    VERIFY_IS_FALSE(IsLocalHostname(L"server"));
    VERIFY_IS_FALSE(IsLocalHostname(L""));

    VERIFY_IS_TRUE(ClassifyFileHost(L"") == FileHostKind::Local);
    VERIFY_IS_TRUE(ClassifyFileHost(L"localhost") == FileHostKind::Local);
    VERIFY_IS_TRUE(ClassifyFileHost(self) == FileHostKind::Local);
    VERIFY_IS_TRUE(ClassifyFileHost(L"wsl.localhost") == FileHostKind::Wsl);
    VERIFY_IS_TRUE(ClassifyFileHost(L"WSL$") == FileHostKind::Wsl);
    VERIFY_IS_TRUE(ClassifyFileHost(L"server") == FileHostKind::Remote);
    VERIFY_IS_TRUE(ClassifyFileHost(L"nitromarchy") == FileHostKind::Remote);
    VERIFY_IS_TRUE(ClassifyFileHost(L"wsl.localhost.example.com") == FileHostKind::Remote);

    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\server\share\x.md)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(//server/share/x.md)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\server)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\?\UNC\server\share\x.md)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\.\pipe\x)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\?\Volume{0}\x)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\localhost\pipe\x)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\?\UNC\localhost\mailslot\x)"));
    // After exactly \\?\ a "/" is a letter, so this is one name.
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\?\UNC\localhost/server.example\share\x.md)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(//?/UNC/localhost/c$/x.md)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(\\localhost\pipes\x.md)"));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(\\\x)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(\\wsl.localhost\Ubuntu\etc\hosts)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(\\wsl$\Debian\etc\hosts)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(\\localhost\c$\x.md)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(\\?\C:\Users\x.md)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(\\?\UNC\wsl.localhost\Ubuntu\x)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(C:\Users\x.md)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(/home/user/x.md)"));
    VERIFY_IS_FALSE(IsRemoteUncPath(L""));
    VERIFY_IS_FALSE(IsRemoteUncPath(std::wstring{ LR"(\\)" } + self + LR"(\share\x)"));

    VERIFY_ARE_EQUAL(std::wstring{ L"nitromarchy" }, std::wstring{ FileUriHost(L"file://nitromarchy/home/user") });
    VERIFY_ARE_EQUAL(std::wstring{ L"nitromarchy" }, std::wstring{ FileUriHost(L"FILE://nitromarchy") });
    VERIFY_ARE_EQUAL(std::wstring{ L"server" }, std::wstring{ FileUriHost(LR"(file://server\share)") });
    VERIFY_ARE_EQUAL(std::wstring{ L"" }, std::wstring{ FileUriHost(L"file:///home/user") });
    VERIFY_ARE_EQUAL(std::wstring{ L"" }, std::wstring{ FileUriHost(L"https://nitromarchy/x") });
    VERIFY_ARE_EQUAL(std::wstring{ L"" }, std::wstring{ FileUriHost(L"/home/user") });
}

// Hovering a printed path must not open a connection to the machine it names, however
// the path is spelled. Nothing here is opened.
void UtilsTests::TestRemotePathsInDisguise()
{
    for (const auto path : {
             // A drive or a local name first, and then out of it.
             LR"(//?/C:/../UNC/server.example/share/x.md)",
             LR"(\\?/C:/../UNC/server.example/share/x.md)",
             LR"(\\?\C:\..\UNC\server.example\share\x.md)",
             LR"(//?\C:/..\UNC/server.example\share/x.md)",
             LR"(//?/C:/a/../../UNC/server.example/share/x.md)",
             LR"(//?/C:/../unc/server.example/share/x.md)",
             LR"(//?/UNC/localhost/../server.example/share/x.md)",
             LR"(//?/UNC/wsl.localhost/../server.example/share/x.md)",
             LR"(//?/UNC/wsl.localhost/Ubuntu/../../server.example/share/x.md)",
             LR"(\\localhost\..\server.example\share\x.md)",
             LR"(//wsl.localhost/../server.example/share/x.md)",
             // The parent folder with the dots and spaces Windows may drop.
             LR"(//?/C:/.. /UNC/server.example/share/x.md)",
             LR"(//?/C:/.../UNC/server.example/share/x.md)",
             LR"(//?/C:/.. ./UNC/server.example/share/x.md)",
             LR"(//?/C:/..)",
             // By way of the device that serves network paths.
             LR"(//?/C:/../GLOBALROOT/Device/Mup/server.example/share/x.md)",
             LR"(\\?\GLOBALROOT\Device\Mup\server.example\share\x.md)",
             LR"(\\?\globalroot\Device\Mup\server.example\share\x.md)",
             LR"(\\.\GLOBALROOT\Device\Mup\server.example\share\x.md)",
             // The other two device prefixes.
             LR"(\\.\UNC\server.example\share\x.md)",
             LR"(//./UNC/server.example/share/x.md)",
             LR"(//./C:/../UNC/server.example/share/x.md)",
             LR"(\??\UNC\server.example\share\x.md)",
             LR"(\??\C:\..\UNC\server.example\share\x.md)",
             LR"(/??/UNC/server.example/share/x.md)",
             // Plain, with mixed slashes, and names that only look local.
             LR"(\/server.example/share/x.md)",
             LR"(/\server.example\share\x.md)",
             LR"(\\localhost.\share\x.md)",
             LR"(\\localhost \share\x.md)",
             LR"(\\wsl.localhost.\share\x.md)",
             LR"(\\localhost@80\share\x.md)",
             LR"(\\localhost.example\share\x.md)",
             // Devices are not files.
             LR"(NUL)",
             LR"(COM1)",
             LR"(//?)",
         })
    {
        VERIFY_IS_TRUE(IsRemoteUncPath(path), path);
    }
    VERIFY_IS_TRUE(IsRemoteUncPath(std::wstring_view{ L"C:\\x.md\0.txt", 12 }));
    VERIFY_IS_TRUE(IsRemoteUncPath(LR"(//?/C:/)" + std::wstring(400, L'a') + LR"(/../../UNC/server.example/share/x.md)"));

    for (const auto path : {
             LR"(C:\Users\..\x.md)",
             LR"(C:/../../UNC/server.example/share/x.md)",
             LR"(//?/C:/Users/x.md)",
             LR"(\\?\UNC\wsl.localhost\Ubuntu\etc\hosts)",
             LR"(\\wsl.localhost\Ubuntu\home\..\etc\hosts)",
             LR"(//wsl.localhost/Ubuntu/etc/hosts)",
             LR"(\\localhost\c$\a..b\x.md)",
             LR"(C:\x\..md)",
         })
    {
        VERIFY_IS_FALSE(IsRemoteUncPath(path), path);
    }
    VERIFY_IS_FALSE(IsRemoteUncPath(LR"(C:\)" + std::wstring(400, L'a') + LR"(\x.md)"));

    // A relative path is where the working directory is. This one is this machine's own
    // share, by a spelling of ::1 that does not count as a local name.
    wchar_t before[MAX_PATH];
    VERIFY_IS_TRUE(GetCurrentDirectoryW(ARRAYSIZE(before), before) > 0);
    VERIFY_IS_FALSE(IsRemoteUncPath(L"x.md"));
    const auto restore = wil::scope_exit([&] { SetCurrentDirectoryW(before); });
    if (SetCurrentDirectoryW(LR"(\\0--1.ipv6-literal.net\c$\Windows)"))
    {
        VERIFY_IS_TRUE(IsRemoteUncPath(L"x.md"));
        VERIFY_IS_TRUE(IsRemoteUncPath(LR"(..\x.md)"));
        VERIFY_IS_FALSE(IsRemoteUncPath(LR"(C:\Windows\x.md)"));
    }
    else
    {
        Log::Comment(L"This machine does not share its drive, so the working directory was not tested.");
    }

    VERIFY_ARE_EQUAL(std::wstring{}, ResolveFileUriTarget(LR"(file://%3F/C:/../UNC/server.example/share/x.md)", L""));
}

// A click must not connect to a machine that it then refuses to open anything on.
void UtilsTests::TestFindLocalPath()
{
    wchar_t windows[MAX_PATH];
    VERIFY_IS_TRUE(GetWindowsDirectoryW(windows, ARRAYSIZE(windows)) > 0);
    const std::wstring directory{ windows };
    VERIFY_IS_TRUE(FindLocalPath(directory) == LocalPathState::Present);
    VERIFY_IS_TRUE(FindLocalPath(directory + LR"(\System32\kernel32.dll)") == LocalPathState::Present);
    VERIFY_IS_TRUE(FindLocalPath(directory + LR"(\no such file.txt)") == LocalPathState::Missing);
    VERIFY_IS_TRUE(FindLocalPath(L"") == LocalPathState::Missing);

    VERIFY_IS_TRUE(FindLocalPath(LR"(\\server.example\share\x.md)") == LocalPathState::Remote);
    VERIFY_IS_TRUE(FindLocalPath(LR"(//?/C:/../UNC/server.example/share/x.md)") == LocalPathState::Remote);
    // This machine's own share, by a spelling of ::1 that does not count as a local name.
    // The answer would be Present if it had been opened.
    VERIFY_IS_TRUE(FindLocalPath(LR"(\\0--1.ipv6-literal.net\c$\Windows)") == LocalPathState::Remote);
}

// A cloned repository can hold a link to a share. Looking at a file through it would
// connect to that share, so the links are read and not followed.
void UtilsTests::TestLinksToRemotePaths()
{
    VERIFY_IS_TRUE(LeadsToRemotePath(LR"(\\server.example\share\x.md)"));
    VERIFY_IS_TRUE(LeadsToRemotePath(LR"(//?/C:/../UNC/server.example/share/x.md)"));
    VERIFY_IS_FALSE(LeadsToRemotePath(L""));
    VERIFY_IS_FALSE(LeadsToRemotePath(LR"(\\wsl.localhost\No such distribution\x.md)"));

    const auto root = std::filesystem::temp_directory_path() / (L"mullion links " + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(root / L"folder" / L"below");
    const auto cleanup = wil::scope_exit([&] {
        std::error_code error;
        // Literally, or the names with a dot at the end stay.
        std::filesystem::remove_all(LR"(\\?\)" + root.wstring(), error);
    });
    { std::ofstream{ root / L"folder" / L"x.md" } << "x"; }

    const auto at = [&](const std::wstring_view name) { return (root / name).wstring(); };
    const auto link = [&](const std::wstring_view name, const std::wstring_view target, const bool folder) {
        return CreateSymbolicLinkW(at(name).c_str(), std::wstring{ target }.c_str(), SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE | (folder ? SYMBOLIC_LINK_FLAG_DIRECTORY : 0)) != 0;
    };

    VERIFY_IS_FALSE(LeadsToRemotePath(at(LR"(folder\x.md)")));
    VERIFY_IS_FALSE(LeadsToRemotePath(at(LR"(folder\not there.md)")));
    VERIFY_IS_FALSE(LeadsToRemotePath(at(LR"(folder)") + LR"(\)"));

    if (!link(L"remote.md", LR"(\\server.example\share\x.md)", false))
    {
        Log::Comment(L"This account may not make symbolic links, so they were not tested.");
        return;
    }
    VERIFY_IS_TRUE(link(L"slashes.md", L"//server.example/share/x.md", false));
    VERIFY_IS_TRUE(link(L"device.md", LR"(\\?\UNC\server.example\share\x.md)", false));
    VERIFY_IS_TRUE(link(L"shared", LR"(\\server.example\share)", true));
    VERIFY_IS_TRUE(link(L"near.md", LR"(folder\x.md)", false));
    VERIFY_IS_TRUE(link(L"near", at(L"folder"), true));
    VERIFY_IS_TRUE(link(L"gone.md", LR"(folder\not there.md)", false));
    VERIFY_IS_TRUE(link(LR"(folder\below\up.md)", LR"(..\..\remote.md)", false));
    VERIFY_IS_TRUE(link(LR"(folder\up)", L"..", true));
    VERIFY_IS_TRUE(link(L"top", at(L"folder").substr(2), true));
    VERIFY_IS_TRUE(link(L"round", L"trip", true));
    VERIFY_IS_TRUE(link(L"trip", L"round", true));
    // Names that only a literal path can give.
    const auto literally = [&](const std::wstring_view name, const std::wstring_view target) {
        return CreateSymbolicLinkW((LR"(\\?\)" + at(name)).c_str(), std::wstring{ target }.c_str(), SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE | SYMBOLIC_LINK_FLAG_DIRECTORY) != 0;
    };
    VERIFY_IS_TRUE(literally(L"dot.", LR"(\\server.example\share)"));
    VERIFY_IS_TRUE(literally(L"space ", LR"(\\server.example\share)"));
    VERIFY_IS_TRUE(literally(L"to dot", L"dot."));
    VERIFY_IS_TRUE(literally(L"to dot too", LR"(folder\..\dot.)"));
    VERIFY_IS_TRUE(literally(L"to a dot", LR"(\\?\)" + at(L"dot.")));
    VERIFY_IS_TRUE(literally(L"to slash", LR"(\\?\UNC\wsl.localhost/x.server.example\share)"));
    VERIFY_IS_TRUE(link(L"to stream", L"shared:$I30", true));
    VERIFY_IS_TRUE(link(L"near stream", L"folder:$I30", true));
    VERIFY_IS_TRUE(link(L"near slash", at(L"folder") + LR"(\)", true));
    VERIFY_IS_TRUE(link(L"a long name for a shared folder", LR"(\\server.example\share)", true));
    VERIFY_IS_TRUE(link(L".wt.json", LR"(\\server.example\share\.wt.json)", false));

    for (const auto name : {
             LR"(remote.md)",
             LR"(slashes.md)",
             LR"(device.md)",
             LR"(shared)",
             LR"(shared\x.md)",
             LR"(shared\..\remote.md)",
             LR"(folder\up\shared\a\b.md)",
             LR"(folder\below\up.md)",
             LR"(near\below\up.md)",
             LR"(near\up\remote.md)",
             LR"(top\up\remote.md)",
             LR"(round\x.md)",
         })
    {
        VERIFY_IS_TRUE(LeadsToRemotePath(at(name)), name);
        VERIFY_IS_TRUE(LeadsToRemotePath(LR"(\\?\)" + root.wstring() + LR"(\)" + name), name);
    }

    // Other names for the same link: its streams, and what Windows drops from the end.
    for (const auto name : {
             LR"(shared:$I30)",
             LR"(shared:$I30\x.md)",
             LR"(shared:$i30\a\x.md)",
             LR"(shared::$INDEX_ALLOCATION\x.md)",
             LR"(shared:$I30:$INDEX_ALLOCATION\x.md)",
             LR"(shared:$I30:$BITMAP\x.md)",
             LR"(shared:\x.md)",
             LR"(shared\a:$I30\x.md)",
             LR"(SHARED:$I30\x.md)",
             LR"(folder\up:$I30\shared:$I30\x.md)",
             LR"(near:$I30\up\shared::$INDEX_ALLOCATION\x.md)",
             LR"(remote.md:s)",
             LR"(remote.md::$DATA)",
             LR"(remote.md:s:$DATA)",
             LR"(remote.md:12:5)",
             LR"(folder\below\up.md::$DATA)",
             LR"(remote.md.)",
             LR"(remote.md )",
             LR"(remote.md. .)",
             LR"(shared.\x.md)",
             LR"(shared.\a:$I30\x.md::$DATA )",
             LR"(space \x.md)",
             LR"(space :$I30\x.md)",
             LR"(to dot\x.md)",
             LR"(to dot too\x.md)",
             LR"(to a dot\x.md)",
             LR"(to dot:$I30\x.md)",
             LR"(to slash)",
             LR"(to slash\x.md)",
             LR"(to stream\x.md)",
             LR"(near slash\up\shared\x.md)",
         })
    {
        VERIFY_IS_TRUE(LeadsToRemotePath(at(name)), name);
        auto slashes = at(name);
        std::replace(slashes.begin(), slashes.end(), L'\\', L'/');
        VERIFY_IS_TRUE(LeadsToRemotePath(slashes), name);
        VERIFY_IS_FALSE(MayOpenReportedDirectory(at(name), root.wstring()), name);
    }
    // A literal path keeps such an end, so it is not the file that others may open.
    for (const auto name : { LR"(dot.\x.md)", LR"(dot.)", LR"(space \x.md)", LR"(space )", LR"(folder\x.md.)", LR"(shared.\x.md)" })
    {
        VERIFY_IS_TRUE(LeadsToRemotePath(LR"(\\?\)" + at(name)), name);
    }
    // The short name, on a disk that has them.
    WIN32_FIND_DATAW found{};
    if (const wil::unique_hfind search{ FindFirstFileW(at(L"a long name for a shared folder").c_str(), &found) }; search && found.cAlternateFileName[0])
    {
        const auto shortName = found.cAlternateFileName;
        VERIFY_IS_TRUE(LeadsToRemotePath(at(shortName)), shortName);
        VERIFY_IS_TRUE(LeadsToRemotePath(at(shortName) + LR"(\x.md)"), shortName);
        VERIFY_IS_TRUE(LeadsToRemotePath(at(shortName) + LR"(:$I30\x.md)"), shortName);
        VERIFY_IS_TRUE(LeadsToRemotePath(at(shortName) + LR"(.\x.md)"), shortName);
    }

    // How ActionMap asks about the snippets of the pane's directory.
    VERIFY_IS_FALSE(MayOpenReportedDirectory(at(L".wt.json"), root.wstring()));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(at(LR"(folder\.wt.json)"), at(L"folder")));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(at(LR"(shared\.wt.json)"), at(L"shared")));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(LR"(\\server.example\share\.wt.json)", LR"(\\server.example\share\)"));

    // A printed directory. Only the user can choose to start behind such a link.
    VERIFY_IS_TRUE(MayOpenReportedDirectory(at(L"folder"), {}));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(at(LR"(near\below)"), at(L"folder")));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(L"/home/me", {}));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(LR"(\\server.example\share\a)", LR"(\\server.example\share)"));
    VERIFY_IS_FALSE(MayOpenReportedDirectory(LR"(\\server.example\other)", LR"(\\server.example\share)"));
    VERIFY_IS_FALSE(MayOpenReportedDirectory(at(L"shared"), {}));
    VERIFY_IS_FALSE(MayOpenReportedDirectory(at(L"shared"), root.wstring()));
    VERIFY_IS_FALSE(MayOpenReportedDirectory(at(LR"(shared\a)"), LR"(\\server.example\share)"));
    VERIFY_IS_TRUE(MayOpenReportedDirectory(at(LR"(shared\a)"), at(L"SHARED") + LR"(\)"));
    VERIFY_IS_FALSE(MayOpenReportedDirectory(at(LR"(shared\..\folder\up\shared)"), at(L"shared")));

    for (const auto name : {
             LR"(near.md)",
             LR"(near)",
             LR"(near\x.md)",
             LR"(near\up\near.md)",
             LR"(top\x.md)",
             LR"(gone.md)",
             LR"(folder\up)",
             LR"(folder:$I30\x.md)",
             LR"(folder\x.md::$DATA)",
             LR"(folder\x.md:12:5)",
             LR"(folder\x?.md)",
             LR"(folder.\x.md.)",
             LR"(near:$I30\x.md)",
             LR"(near stream\x.md)",
             LR"(near slash\x.md)",
             LR"(near slash)",
         })
    {
        VERIFY_IS_FALSE(LeadsToRemotePath(at(name)), name);
    }
}

// A directory a program printed is opened later by a timer, a split or a new tab.
void UtilsTests::TestReportedDirectories()
{
    for (const auto directory : {
             LR"(C:\Users)",
             LR"(D:/)",
             LR"(\\?\C:\Users)",
             LR"(\\wsl.localhost\Ubuntu\home\user)",
             LR"(//wsl.localhost/Ubuntu/home/user)",
             LR"(\\wsl$\Debian\home)",
             LR"(\\?\UNC\wsl.localhost\Ubuntu\home)",
             LR"(/home/user)",
             LR"(\\localhost\c$\Users)",
         })
    {
        VERIFY_IS_TRUE(MayReportDirectory(directory, LR"(C:\)"), directory);
        VERIFY_IS_TRUE(MayReportDirectory(directory, L""), directory);
    }

    for (const auto directory : {
             LR"(\\server.example\share)",
             LR"(//server.example/share/src)",
             LR"(\\server.example)",
             LR"(\\?\UNC\server.example\share)",
             LR"(\\.\UNC\server.example\share)",
             LR"(\??\UNC\server.example\share)",
             LR"(//?/C:/../UNC/server.example/share)",
             LR"(\\wsl.localhost\..\server.example\share)",
         })
    {
        VERIFY_IS_FALSE(MayReportDirectory(directory, LR"(C:\)"), directory);
        VERIFY_IS_FALSE(MayReportDirectory(directory, LR"(\\wsl.localhost\Ubuntu)"), directory);
        VERIFY_IS_FALSE(MayReportDirectory(directory, LR"(\\nas.example\share)"), directory);
        VERIFY_IS_FALSE(MayReportDirectory(directory, L""), directory);
    }

    // A pane that the user started on a share may move around in that share, and only there.
    const auto start = LR"(\\nas.example\work\src)";
    VERIFY_IS_TRUE(MayReportDirectory(LR"(\\nas.example\work)", start));
    VERIFY_IS_TRUE(MayReportDirectory(LR"(\\NAS.example\Work\src\lib)", start));
    VERIFY_IS_TRUE(MayReportDirectory(LR"(//nas.example/work/docs)", start));
    VERIFY_IS_TRUE(MayReportDirectory(LR"(C:\Users)", start));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\nas.example\work2)", start));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\nas.example\other)", start));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\nas.example)", start));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\nas.example.org\work)", start));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\nas.example\work\..\..\server.example\share)", start));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\?\UNC\server.example\share)", LR"(\\?\UNC\nas.example\work)"));
    VERIFY_IS_FALSE(MayReportDirectory(LR"(\\server.example\share)", LR"(\\)"));
}

void UtilsTests::TestRemoteFileUri()
{
    VERIFY_ARE_EQUAL(std::wstring{ L"file://nitromarchy/home/user/x.md" }, RemoteFileUri(L"nitromarchy", L"/home/user/x.md"));
    VERIFY_ARE_EQUAL(std::wstring{ L"file://nitromarchy/~/notes/a%20b%23c%3F%25.md" }, RemoteFileUri(L"nitromarchy", L"~/notes/a b#c?%.md"));

    const auto split = [](std::wstring_view uri) { return SplitRemoteFileUri(uri); };
    for (const auto path : { L"/home/user/x.md", L"~/notes/a b#c?%.md", L"/tmp/\u00E9 \u4E2D.txt" })
    {
        const auto parts = split(RemoteFileUri(L"nitromarchy", path));
        VERIFY_IS_TRUE(parts.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"nitromarchy" }, parts->first);
        VERIFY_ARE_EQUAL(std::wstring{ path }, parts->second);
    }
    VERIFY_ARE_EQUAL(std::wstring{ L"/tmp/\u00E9.txt" }, split(L"file://nitromarchy/tmp/%C3%A9.txt")->second);
    VERIFY_ARE_EQUAL(std::wstring{ L"/etc/hosts" }, split(L"file://nitromarchy/etc/hosts#L3")->second);

    // Only another machine's file: this one's and WSL's resolve locally, and a URI without a path is nothing.
    VERIFY_IS_FALSE(split(L"file:///home/user/x.md").has_value());
    VERIFY_IS_FALSE(split(L"file://localhost/home/user/x.md").has_value());
    VERIFY_IS_FALSE(split(L"file://wsl.localhost/Ubuntu/etc/hosts").has_value());
    VERIFY_IS_FALSE(split(L"file://nitromarchy").has_value());
    VERIFY_IS_FALSE(split(L"https://nitromarchy/x").has_value());

    VERIFY_ARE_EQUAL(std::wstring{ L"plain" }, QuoteCommandLineArgument(L"plain"));
    VERIFY_ARE_EQUAL(std::wstring{ L"\"\"" }, QuoteCommandLineArgument(L""));
    VERIFY_ARE_EQUAL(std::wstring{ L"\"a b\"" }, QuoteCommandLineArgument(L"a b"));
    VERIFY_ARE_EQUAL(std::wstring{ LR"("say \"hi\"")" }, QuoteCommandLineArgument(LR"(say "hi")"));
    VERIFY_ARE_EQUAL(std::wstring{ LR"("a\\\"b")" }, QuoteCommandLineArgument(LR"(a\"b)"));
    VERIFY_ARE_EQUAL(std::wstring{ LR"("trail\ \\")" }, QuoteCommandLineArgument(LR"(trail\ \)"));
    VERIFY_ARE_EQUAL(std::wstring{ LR"(C:\x\y)" }, QuoteCommandLineArgument(LR"(C:\x\y)"));
}

void UtilsTests::TestStripUriFragment()
{
    const auto strip = [](std::wstring_view uri) { return std::wstring{ StripUriFragment(uri) }; };

    VERIFY_ARE_EQUAL(LR"(file:///home/user/routes.yaml)", strip(LR"(file:///home/user/routes.yaml#L6-L7)"));
    VERIFY_ARE_EQUAL(LR"(file:///home/user/routes.yaml)", strip(LR"(file:///home/user/routes.yaml)"));
    VERIFY_ARE_EQUAL(LR"(file:///home/user/routes.yaml)", strip(LR"(file:///home/user/routes.yaml#)"));

    // Everything from the first '#' is the fragment, a second one included.
    VERIFY_ARE_EQUAL(LR"(file:///a)", strip(LR"(file:///a#b#c)"));

    // A '#' belonging to the file's name has to arrive escaped, and must survive.
    VERIFY_ARE_EQUAL(LR"(file:///home/x/a%23b.txt)", strip(LR"(file:///home/x/a%23b.txt)"));

    // Nothing here is file:// specific; other schemes keep their fragments because the
    // caller only reaches for this when the scheme is file.
    VERIFY_ARE_EQUAL(LR"(https://example.com/page)", strip(LR"(https://example.com/page#section)"));

    VERIFY_ARE_EQUAL(L"", strip(L""));
    VERIFY_ARE_EQUAL(L"", strip(L"#L1"));
}

void UtilsTests::TestWslDistroIgnoresWindowsShells()
{
    // pathTranslationStyle "wsl" set in profiles.defaults reaches every profile. A
    // Windows shell must not become a WSL pane because of it: that cost PowerShell
    // tabs their session resume, and sent "~/" in them to the WSL home.
    VERIFY_ARE_EQUAL(std::wstring{}, WslDistroForCommandline(LR"("C:\Program Files\PowerShell\7\pwsh.exe")", true));
    VERIFY_ARE_EQUAL(std::wstring{}, WslDistroForCommandline(LR"(%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe -NoLogo)", true));
    VERIFY_ARE_EQUAL(std::wstring{}, WslDistroForCommandline(L"cmd.exe /k", true));
    // An explicit WSL launch is still WSL, whatever the flag says.
    VERIFY_ARE_EQUAL(std::wstring{ L"Debian" }, WslDistroForCommandline(L"wsl.exe -d Debian", false));
}

void UtilsTests::TestIsValidDirectory()
{
    VERIFY_IS_FALSE(IsValidDirectory(nullptr));
    VERIFY_IS_FALSE(IsValidDirectory(L""));

    // OSC 7 / 9;9 can store these. They are not directories.
    VERIFY_IS_FALSE(IsValidDirectory(L"https://example.com"));
    VERIFY_IS_FALSE(IsValidDirectory(L"/select,C:\\Windows"));
    VERIFY_IS_FALSE(IsValidDirectory(L"shell:AppsFolder\\Foo"));

    wchar_t tempPath[MAX_PATH]{};
    VERIFY_IS_GREATER_THAN(GetTempPathW(ARRAYSIZE(tempPath), tempPath), 0u);
    VERIFY_IS_TRUE(IsValidDirectory(tempPath));

    wchar_t tempFile[MAX_PATH]{};
    VERIFY_ARE_NOT_EQUAL(0u, GetTempFileNameW(tempPath, L"ut", 0, tempFile));
    VERIFY_IS_FALSE(IsValidDirectory(tempFile));
    DeleteFileW(tempFile);
}
