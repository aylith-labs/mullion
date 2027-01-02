// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <ViewerInput.h>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal::ViewerInput;

namespace ControlUnitTests
{
    class ViewerInputTests
    {
        BEGIN_TEST_CLASS(ViewerInputTests)
        END_TEST_CLASS()

        TEST_METHOD(KnowsWhatItShows);
        TEST_METHOD(MakesThePageAddress);
        TEST_METHOD(FindsPagesAndTheFile);
        TEST_METHOD(FindsThePartsOfAModel);
        TEST_METHOD(FindsNothingElse);
        TEST_METHOD(ReadsRanges);
        TEST_METHOD(PagesAreThere);

    private:
        static void _finds(const wchar_t* address, const wchar_t* file, const Wanted::From from, const wchar_t* path)
        {
            const auto wanted = Find(address, file);
            VERIFY_IS_TRUE(wanted.from == from, address);
            VERIFY_ARE_EQUAL(std::wstring{ path }, wanted.path, address);
        }

        static void _reads(const wchar_t* header, const uint64_t size, const Range::Kind kind, const uint64_t first, const uint64_t count)
        {
            const auto range = ReadRange(header, size);
            VERIFY_IS_TRUE(range.kind == kind, header);
            VERIFY_ARE_EQUAL(first, range.first, header);
            VERIFY_ARE_EQUAL(count, range.size, header);
        }
    };

    void ViewerInputTests::KnowsWhatItShows()
    {
        VERIFY_IS_TRUE(KindOf(L"C:\\a\\Report.PDF") == Kind::Pdf);
        VERIFY_IS_TRUE(KindOf(L"\\\\wsl.localhost\\Ubuntu\\home\\me\\a b.glb") == Kind::Model);
        VERIFY_IS_TRUE(KindOf(L"C:/a/clip.webm") == Kind::Video);
        VERIFY_IS_TRUE(KindOf(L"C:\\a\\logo.svg") == Kind::Svg);

        VERIFY_IS_TRUE(KindOf(L"C:\\a\\texture.png") == Kind::None);
        VERIFY_IS_TRUE(KindOf(L"C:\\a\\index.html") == Kind::None);
        VERIFY_IS_TRUE(KindOf(L"C:\\a.pdf\\notes") == Kind::None);
        VERIFY_IS_TRUE(KindOf(L"C:\\a\\.pdf") == Kind::None);
        VERIFY_IS_TRUE(KindOf(L"C:\\a\\pdf") == Kind::None);
        VERIFY_IS_TRUE(KindOf(L"C:\\a\\a.pdf.exe") == Kind::None);
        VERIFY_IS_TRUE(KindOf(L"") == Kind::None);
    }

    void ViewerInputTests::MakesThePageAddress()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"https://mullion-viewer.invalid/viewers/pdf/index.html?src=..%2F..%2Ffile%2Fa.pdf&name=a.pdf&theme=dark" }, PageAddress(L"C:\\x\\a.pdf", true));
        // The name is escaped once for the address in `src`, and that once more.
        VERIFY_ARE_EQUAL(std::wstring{ L"https://mullion-viewer.invalid/viewers/3d/index.html?src=..%2F..%2Ffile%2Fa%2526b%2520%25231.glb&name=a%26b%20%231.glb&theme=light" }, PageAddress(L"C:\\x\\a&b #1.glb", false));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://mullion-viewer.invalid/viewers/video/index.html?src=..%2F..%2Ffile%2F%25C3%25A9.mp4&name=%C3%A9.mp4&theme=dark" }, PageAddress(L"\u00e9.mp4", true));
        VERIFY_ARE_EQUAL(std::wstring{}, PageAddress(L"C:\\x\\a.txt", true));
    }

    void ViewerInputTests::FindsPagesAndTheFile()
    {
        using enum Wanted::From;
        constexpr auto file = L"C:\\x\\a&b #1.pdf";
        _finds(L"https://mullion-viewer.invalid/viewers/pdf/index.html?src=x&theme=dark", file, Viewers, L"pdf\\index.html");
        _finds(L"https://mullion-viewer.invalid/viewers/host.js", file, Viewers, L"host.js");
        _finds(L"https://mullion-viewer.invalid/file/a%26b%20%231.pdf", file, File, file);
        _finds(L"https://mullion-viewer.invalid/file/a&b%20%231.pdf#page=2", file, File, file);
        _finds(L"https://mullion-viewer.invalid/file/%C3%A9.mp4", L"C:\\x\\\u00e9.mp4", File, L"C:\\x\\\u00e9.mp4");
    }

    void ViewerInputTests::FindsThePartsOfAModel()
    {
        using enum Wanted::From;
        constexpr auto model = L"C:\\x\\car.gltf";
        _finds(L"https://mullion-viewer.invalid/file/car.gltf", model, File, model);
        _finds(L"https://mullion-viewer.invalid/file/car.bin", model, File, L"C:\\x\\car.bin");
        _finds(L"https://mullion-viewer.invalid/file/textures/red%20paint.PNG", model, File, L"C:\\x\\textures\\red paint.PNG");
        _finds(L"https://mullion-viewer.invalid/file/car.mtl", L"C:\\x\\car.OBJ", File, L"C:\\x\\car.mtl");

        // Everything is in the one file, so there are no others.
        _finds(L"https://mullion-viewer.invalid/file/car.bin", L"C:\\x\\car.glb", Nowhere, L"");
        _finds(L"https://mullion-viewer.invalid/file/car.png", L"C:\\x\\car.pdf", Nowhere, L"");
        // Not a part that a model has.
        _finds(L"https://mullion-viewer.invalid/file/passwords.txt", model, Nowhere, L"");
        _finds(L"https://mullion-viewer.invalid/file/other.gltf", model, Nowhere, L"");
        _finds(L"https://mullion-viewer.invalid/file/id_rsa", model, Nowhere, L"");
    }

    void ViewerInputTests::FindsNothingElse()
    {
        using enum Wanted::From;
        constexpr auto model = L"C:\\x\\car.gltf";
        for (const auto address : {
                 L"https://example.com/viewers/host.js",
                 L"https://mullion-viewer.invalid.example.com/viewers/host.js",
                 L"http://mullion-viewer.invalid/viewers/host.js",
                 L"https://mullion-viewer.invalid/",
                 L"https://mullion-viewer.invalid/favicon.ico",
                 L"https://mullion-viewer.invalid/viewers/",
                 L"https://mullion-viewer.invalid/viewers/../file/car.bin",
                 L"https://mullion-viewer.invalid/viewers/%2e%2e/secret.js",
                 L"https://mullion-viewer.invalid/viewers/..%5C..%5Csecret.js",
                 L"https://mullion-viewer.invalid/file/..%2Fcar.bin",
                 L"https://mullion-viewer.invalid/file/%2E%2E/car.bin",
                 L"https://mullion-viewer.invalid/file//server/share/a.png",
                 L"https://mullion-viewer.invalid/file/C%3A%5Ca.png",
                 L"https://mullion-viewer.invalid/file/car.bin%3Astream.png",
                 L"https://mullion-viewer.invalid/file/a%00.png",
                 L"https://mullion-viewer.invalid/file/folder./a.png",
                 L"https://mullion-viewer.invalid/file/a%2.png",
                 L"https://mullion-viewer.invalid/file/a%C3.png",
             })
        {
            _finds(address, model, Nowhere, L"");
        }
    }

    void ViewerInputTests::ReadsRanges()
    {
        using enum Range::Kind;
        _reads(L"", 100, Whole, 0, 100);
        _reads(L"bytes=0-", 100, Part, 0, 100);
        _reads(L"bytes=10-19", 100, Part, 10, 10);
        _reads(L"bytes=90-500", 100, Part, 90, 10);
        _reads(L"bytes=-30", 100, Part, 70, 30);
        _reads(L"bytes=-300", 100, Part, 0, 100);
        _reads(L"bytes=99-99", 100, Part, 99, 1);
        _reads(L"bytes=5000000000-", 6'000'000'000, Part, 5'000'000'000, 1'000'000'000);

        _reads(L"bytes=100-", 100, Outside, 0, 0);
        _reads(L"bytes=-0", 100, Outside, 0, 0);

        // Nonsense, and more than one.
        _reads(L"bytes=", 100, Whole, 0, 100);
        _reads(L"bytes=-", 100, Whole, 0, 100);
        _reads(L"bytes=9-3", 100, Whole, 0, 100);
        _reads(L"bytes=0-1,5-6", 100, Whole, 0, 100);
        _reads(L"bytes=99999999999999999999-", 100, Whole, 0, 100);
        _reads(L"lines=1-2", 100, Whole, 0, 100);
        _reads(L"bytes=0-", 0, Whole, 0, 0);
    }

    // The pages are files in the repository, and are read from there. Every file they
    // name has to be one that the app hands out.
    void ViewerInputTests::PagesAreThere()
    {
        auto folder = std::filesystem::path{ __FILE__ }.parent_path();
        while (!std::filesystem::exists(folder / L"viewers" / L"host.js"))
        {
            if (folder == folder.parent_path())
            {
                Log::Result(TestResults::Skipped, L"viewers isn't where this was built");
                return;
            }
            folder = folder.parent_path();
        }
        for (const auto file : { L"a.pdf", L"a.glb", L"a.mp4", L"a.svg" })
        {
            const auto address = PageAddress(file, true);
            const auto wanted = Find(address, file);
            VERIFY_IS_TRUE(wanted.from == Wanted::From::Viewers);
            const auto page = folder / L"viewers" / wanted.path;
            VERIFY_IS_TRUE(std::filesystem::exists(page), page.c_str());

            std::stringstream text;
            text << std::ifstream{ page }.rdbuf();
            VERIFY_IS_TRUE(text.str().find("default-src 'none'") != std::string::npos, L"the page may ask for nothing it doesn't name");
            VERIFY_IS_TRUE(text.str().find("unsafe-inline") == std::string::npos);
        }
    }
}
