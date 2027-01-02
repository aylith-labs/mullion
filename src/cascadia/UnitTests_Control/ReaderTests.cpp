// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The program that opens strangers' files (Reader/ReaderProtocol.h). These tests start the
// real one, and make it crash and hang on purpose while it has an item.

#include "pch.h"

#include <wincodec.h>
#include <msopc.h>
#include <psapi.h>
#include <shlwapi.h>
#include <wincrypt.h>

#include <random>
#include <thread>

#include <wil/result_macros.h>

#include "../Reader/ReaderClient.h"

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "shlwapi.lib")

using namespace Mullion::Reader;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace std::chrono_literals;

namespace
{
    std::span<const std::byte> bytesOf(const std::string_view text)
    {
        return std::as_bytes(std::span{ text.data(), text.size() });
    }

    std::filesystem::path readerExe()
    {
        const auto folder = std::filesystem::path{ wil::GetModuleFileNameW<std::wstring>(wil::GetModuleInstanceHandle()) }.parent_path();
        for (const auto& path : { folder / L"mullion-reader.exe", folder.parent_path() / L"mullion-reader.exe" })
        {
            if (std::filesystem::exists(path))
            {
                return path;
            }
        }
        return {};
    }

    std::string read(IStream* const stream)
    {
        STATSTG stat{};
        winrt::check_hresult(stream->Stat(&stat, STATFLAG_NONAME));
        std::string data(static_cast<size_t>(stat.cbSize.QuadPart), '\0');
        winrt::check_hresult(stream->Seek({}, STREAM_SEEK_SET, nullptr));
        ULONG done = 0;
        winrt::check_hresult(stream->Read(data.data(), static_cast<ULONG>(data.size()), &done));
        data.resize(done);
        return data;
    }

    // A picture that is red, and blue in its last row. What is put after the end is in the
    // file, and no decoder minds it.
    std::string picture(const uint32_t width, const uint32_t height, const std::string_view after = {}, const GUID& format = GUID_ContainerFormatPng, const uint32_t frames = 1)
    {
        const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
        winrt::com_ptr<IStream> stream;
        stream.attach(SHCreateMemStream(nullptr, 0));
        winrt::com_ptr<IWICBitmapEncoder> encoder;
        winrt::check_hresult(factory->CreateEncoder(format, nullptr, encoder.put()));
        winrt::check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
        std::vector<uint32_t> pixels(size_t{ width } * height, 0xffff0000);
        std::fill(pixels.end() - width, pixels.end(), 0xff0000ff);
        winrt::com_ptr<IWICBitmap> bitmap;
        winrt::check_hresult(factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppBGRA, width * 4, width * height * 4, reinterpret_cast<BYTE*>(pixels.data()), bitmap.put()));
        winrt::com_ptr<IWICBitmapSource> source;
        winrt::com_ptr<IWICPalette> palette;
        if (format == GUID_ContainerFormatGif)
        {
            winrt::check_hresult(factory->CreatePalette(palette.put()));
            winrt::check_hresult(palette->InitializeFromBitmap(bitmap.get(), 16, FALSE));
            winrt::com_ptr<IWICFormatConverter> converter;
            winrt::check_hresult(factory->CreateFormatConverter(converter.put()));
            winrt::check_hresult(converter->Initialize(bitmap.get(), GUID_WICPixelFormat8bppIndexed, WICBitmapDitherTypeNone, palette.get(), 0, WICBitmapPaletteTypeCustom));
            source = converter;
        }
        else
        {
            winrt::check_hresult(WICConvertBitmapSource(format == GUID_ContainerFormatPng ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR, bitmap.get(), source.put()));
        }
        for (uint32_t i = 0; i < frames; ++i)
        {
            winrt::com_ptr<IWICBitmapFrameEncode> frame;
            winrt::check_hresult(encoder->CreateNewFrame(frame.put(), nullptr));
            winrt::check_hresult(frame->Initialize(nullptr));
            winrt::check_hresult(frame->SetSize(width, height));
            if (palette)
            {
                winrt::check_hresult(frame->SetPalette(palette.get()));
            }
            winrt::check_hresult(frame->WriteSource(source.get(), nullptr));
            winrt::check_hresult(frame->Commit());
        }
        winrt::check_hresult(encoder->Commit());
        return read(stream.get()).append(after);
    }

    // Two pages, one wide and one high.
    std::string pdf(const std::string_view comment = {})
    {
        std::string text{ "%PDF-1.4\n" };
        if (!comment.empty())
        {
            text.append("% ").append(comment).append("\n");
        }
        std::vector<size_t> offsets;
        for (const auto object : {
                 "<</Type/Catalog/Pages 2 0 R>>",
                 "<</Type/Pages/Kids[3 0 R 4 0 R]/Count 2>>",
                 "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 100]/Contents 5 0 R/Resources<<>>>>",
                 "<</Type/Page/Parent 2 0 R/MediaBox[0 0 100 200]/Contents 5 0 R/Resources<<>>>>",
                 "<</Length 28>>stream\n1 0 0 rg 0 0 50 50 re f     \nendstream" })
        {
            offsets.push_back(text.size());
            text.append(std::to_string(offsets.size())).append(" 0 obj").append(object).append("endobj\n");
        }
        const auto table = text.size();
        text.append("xref\n0 6\n0000000000 65535 f \n");
        for (const auto offset : offsets)
        {
            auto digits = std::to_string(offset);
            text.append(std::string(10 - digits.size(), '0')).append(digits).append(" 00000 n \n");
        }
        return text.append("trailer<</Size 6/Root 1 0 R>>\nstartxref\n").append(std::to_string(table)).append("\n%%EOF\n");
    }

    std::string document(const std::string_view words)
    {
        const auto factory = winrt::create_instance<IOpcFactory>(__uuidof(OpcFactory));
        winrt::com_ptr<IOpcPackage> package;
        winrt::check_hresult(factory->CreatePackage(package.put()));
        winrt::com_ptr<IOpcPartSet> parts;
        winrt::check_hresult(package->GetPartSet(parts.put()));
        winrt::com_ptr<IOpcPartUri> uri;
        winrt::check_hresult(factory->CreatePartUri(L"/word/document.xml", uri.put()));
        winrt::com_ptr<IOpcPart> part;
        // Not packed, so that the reader finds what it looks for.
        winrt::check_hresult(parts->CreatePart(uri.get(), L"application/xml", OPC_COMPRESSION_NONE, part.put()));
        winrt::com_ptr<IStream> content;
        winrt::check_hresult(part->GetContentStream(content.put()));
        const auto xml = "<w:document xmlns:w='urn:w'><w:p><w:t>" + std::string{ words } + "</w:t></w:p></w:document>";
        winrt::check_hresult(content->Write(xml.data(), static_cast<ULONG>(xml.size()), nullptr));
        winrt::com_ptr<IStream> stream;
        stream.attach(SHCreateMemStream(nullptr, 0));
        winrt::check_hresult(factory->WritePackageToStream(package.get(), OPC_WRITE_DEFAULT, stream.get()));
        return read(stream.get());
    }

    Job pictureJob(const std::string_view data)
    {
        return { .op = Op::Picture, .bytes = bytesOf(data), .maxPixels = 16000000 };
    }

    double milliseconds(const std::chrono::steady_clock::time_point since)
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
    }

    // The build makes the program for every test but one of a single project.
    bool thereIsAReader()
    {
        if (!readerExe().empty())
        {
            SetEnvironmentVariableW(L"MULLION_READER_TEST", L"1");
            return true;
        }
#ifdef FAST_TESTS
        VERIFY_FAIL(L"mullion-reader.exe is not there");
#else
        Log::Result(TestResults::Skipped, L"mullion-reader.exe is not there");
#endif
        return false;
    }
}

namespace ControlUnitTests
{
    class ReaderTests
    {
        BEGIN_TEST_CLASS(ReaderTests)
            TEST_CLASS_PROPERTY(L"ThreadingModel", L"MTA")
        END_TEST_CLASS()

        TEST_METHOD(OnlySensibleRepliesAreBelieved);
        TEST_METHOD(FitKeepsTheShape);
        TEST_METHOD(StringsAreReadToTheLastByte);

        TEST_METHOD(Pictures);
        TEST_METHOD(PicturesOfManyKinds);
        TEST_METHOD(Drawings);
        TEST_METHOD(PdfPages);
        TEST_METHOD(OfficeFiles);
        TEST_METHOD(WebPages);
        TEST_METHOD(Shaders);
        TEST_METHOD(FilesAreReadFromDisk);
        TEST_METHOD(DamagedFiles);
        TEST_METHOD(CodecsFromTheStore);
        TEST_METHOD(AnimationsThatTakeTooLong);

        TEST_METHOD(ACrashEndsOnlyTheReader);
        TEST_METHOD(AHangEndsInTime);
        TEST_METHOD(NobodyWaitsForWhatIsNotWanted);
        TEST_METHOD(NoMoreMemoryThanAllowed);
        TEST_METHOD(ManyAtOnceWithCrashesAmongThem);
        TEST_METHOD(AReaderMayDoLittle);
        TEST_METHOD(ARestingReaderEnds);
        TEST_METHOD(WithoutTheProgram);
        TEST_METHOD(ReadersThatNeverAnswer);
        TEST_METHOD(OneIsKeptForTerminals);
        TEST_METHOD(HowFastItIs);

        // Every kind of item goes wrong in the way the words say, and after it the next
        // good one is read.
        static void ItemsThat(const std::string& words, const Outcome expected, const std::chrono::milliseconds limit)
        {
            Client client{ readerExe() };
            const auto mark = "mullion-reader:" + words;
            const auto png = picture(4, 4, mark);
            const auto page = "<html><head><title>x</title><!-- " + mark + " --></head>";
            const auto paper = pdf(mark);
            const auto office = document(mark);
            const auto glsl = "// " + mark + "\nvoid mainImage(out vec4 c, in vec2 p) { c = vec4(1.0); }";
            const auto hlsl = "// " + mark + "\nfloat4 main() : SV_Target { return 1; }";
            const auto good = picture(3, 2);

            const Job jobs[]{
                { .op = Op::Picture, .bytes = bytesOf(png), .limit = limit },
                { .op = Op::PdfPage, .bytes = bytesOf(paper), .maxPixels = 16000000, .limit = limit },
                { .op = Op::Office, .text = L".docx", .bytes = bytesOf(office), .limit = limit },
                { .op = Op::PageHead, .text = L"text/html", .bytes = bytesOf(page), .limit = limit },
                { .op = Op::Glsl, .bytes = bytesOf(glsl), .limit = limit },
                { .op = Op::Hlsl, .text = L"ps_5_0", .bytes = bytesOf(hlsl), .limit = limit },
            };
            for (const auto& job : jobs)
            {
                std::vector<std::byte> bytes;
                const auto start = std::chrono::steady_clock::now();
                const auto answer = ReadBytes(client, job, bytes);
                const auto bad = milliseconds(start);
                VERIFY_IS_TRUE(answer.outcome == expected, fmt::format(FMT_COMPILE(L"item {} {}: {}, {:#x}"), static_cast<uint32_t>(job.op), ToString(expected), ToString(answer.outcome), answer.exitCode).c_str());
                VERIFY_IS_TRUE(bytes.empty());

                Pixels pixels;
                const auto next = std::chrono::steady_clock::now();
                VERIFY_IS_TRUE(ReadPixels(client, pictureJob(good), pixels).outcome == Outcome::Ok);
                VERIFY_ARE_EQUAL(24u, pixels.bytes.size());
                Log::Comment(fmt::format(FMT_COMPILE(L"item {}: {} after {:.0f} ms, the next good one took {:.0f} ms"), static_cast<uint32_t>(job.op), ToString(answer.outcome), bad, milliseconds(next)).c_str());
            }
        }
    };

    void ReaderTests::OnlySensibleRepliesAreBelieved()
    {
        const Request request{ .op = Op::Picture, .maxPixels = 1000, .maxWidth = 100 };
        const Reply good{ .width = 10, .height = 20, .fullWidth = 100, .fullHeight = 200, .count = 1, .bytes = 800 };
        VERIFY_IS_TRUE(IsSensible(request, good));
        const auto with = [&](const auto& change) {
            auto reply = good;
            change(reply);
            return IsSensible(request, reply);
        };
        VERIFY_IS_FALSE(with([](Reply& r) { r.magic = 0; }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.status = static_cast<Status>(7); }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.bytes = 799; }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.bytes = 0; }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.width = 0; r.bytes = 0; }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.fullHeight = 0; }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.messageLength = 257; }));
        // More than was asked for, in one way or the other.
        VERIFY_IS_FALSE(with([](Reply& r) { r.width = 101; r.height = 1; r.bytes = 404; }));
        VERIFY_IS_FALSE(with([](Reply& r) { r.width = 100; r.height = 11; r.bytes = 4400; }));
        // A size that is 800 bytes again when it is calculated with 32 bits.
        VERIFY_IS_FALSE(with([](Reply& r) { r.width = 0x80000032; r.height = 4; }));
        // What failed has no bytes.
        VERIFY_IS_FALSE(with([](Reply& r) { r.status = Status::Unreadable; }));
        VERIFY_IS_TRUE(with([](Reply& r) { r.status = Status::Unreadable; r.bytes = 0; }));

        VERIFY_IS_TRUE(IsSensible({ .op = Op::Office }, { .bytes = 5 }));
        // Much less than for pixels: nothing that is read here has a text or a shader that large.
        for (const auto op : { Op::Ping, Op::Office, Op::PageHead, Op::Glsl, Op::Hlsl })
        {
            VERIFY_IS_TRUE(IsSensible({ .op = op }, { .bytes = MostBytes(op) }));
            VERIFY_IS_FALSE(IsSensible({ .op = op }, { .bytes = MostBytes(op) + 1 }));
            VERIFY_IS_LESS_THAN_OR_EQUAL(MostBytes(op), 64u * 1024 * 1024);
        }
        VERIFY_IS_TRUE(IsSensible({ .op = Op::PdfPage, .flags = Flags::CountOnly }, { .count = 5 }));
        VERIFY_IS_FALSE(IsSensible({ .op = Op::PdfPage, .flags = Flags::CountOnly }, { .count = 5, .bytes = 4 }));
    }

    void ReaderTests::FitKeepsTheShape()
    {
        const auto fits = [](const Size size, const uint32_t width, const uint32_t height) { return size.width == width && size.height == height; };
        VERIFY_IS_TRUE(fits(Fit(100, 50, 0, 0), 100, 50));
        VERIFY_IS_TRUE(fits(Fit(100, 50, 200, 200), 100, 50));
        VERIFY_IS_TRUE(fits(Fit(100, 50, 10, 0), 10, 5));
        VERIFY_IS_TRUE(fits(Fit(100, 50, 0, 10), 20, 10));
        VERIFY_IS_TRUE(fits(Fit(1000, 1, 10, 10), 10, 1));
        VERIFY_IS_TRUE(fits(Fit(INT32_MAX, INT32_MAX, 0, 0), MaxDimension, MaxDimension));
    }

    void ReaderTests::StringsAreReadToTheLastByte()
    {
        const std::vector<std::wstring> strings{ L"one", L"", std::wstring(70000, L'x'), std::wstring{ L"a\0b", 3 } };
        const auto packed = Pack(strings);
        const auto unpacked = Unpack(packed);
        VERIFY_IS_TRUE(unpacked.has_value());
        VERIFY_IS_TRUE(*unpacked == strings);
        VERIFY_IS_TRUE(Unpack(Pack({}))->empty());

        // Cut short anywhere, or with something after it.
        for (size_t length = 0; length < 64; ++length)
        {
            VERIFY_IS_FALSE(Unpack(std::span{ packed }.first(length)).has_value());
        }
        auto longer = packed;
        longer.push_back({});
        VERIFY_IS_FALSE(Unpack(longer).has_value());

        // Whatever the bytes are, it only says no.
        std::mt19937 random{ 1 };
        for (auto i = 0; i < 2000; ++i)
        {
            std::vector<std::byte> bytes(random() % 64);
            for (auto& byte : bytes)
            {
                byte = static_cast<std::byte>(random() % 4 ? 0 : random());
            }
            const auto result = Unpack(bytes);
            VERIFY_IS_TRUE(!result || result->size() <= bytes.size());
        }
    }

    void ReaderTests::Pictures()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        Pixels pixels;
        const auto png = picture(300, 200);
        auto job = pictureJob(png);
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(300u, pixels.width);
        VERIFY_ARE_EQUAL(200u, pixels.height);
        VERIFY_ARE_EQUAL(1u, pixels.count);
        const auto at = [&](const size_t x, const size_t y) {
            uint32_t pixel = 0;
            memcpy(&pixel, pixels.bytes.data() + (y * pixels.width + x) * 4, 4);
            return pixel;
        };
        VERIFY_ARE_EQUAL(0xffff0000, at(0, 0));
        VERIFY_ARE_EQUAL(0xffff0000, at(299, 198));
        VERIFY_ARE_EQUAL(0xff0000ff, at(299, 199));

        job.maxWidth = 30;
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(30u, pixels.width);
        VERIFY_ARE_EQUAL(20u, pixels.height);
        VERIFY_ARE_EQUAL(300u, pixels.fullWidth);
        VERIFY_ARE_EQUAL(size_t{ 30 * 20 * 4 }, pixels.bytes.size());

        job.maxPixels = 300 * 200 - 1;
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::TooLarge);
        VERIFY_IS_TRUE(pixels.bytes.empty());
        // All with the same one.
        VERIFY_ARE_EQUAL(1u, client.Resting().size());
    }

    void ReaderTests::PicturesOfManyKinds()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        Pixels pixels;
        for (const auto& format : { GUID_ContainerFormatJpeg, GUID_ContainerFormatBmp, GUID_ContainerFormatGif, GUID_ContainerFormatTiff })
        {
            const auto data = picture(40, 30, {}, format);
            auto job = pictureJob(data);
            job.flags = Flags::EveryFrame;
            VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
            VERIFY_ARE_EQUAL(40u, pixels.width);
            // What a program sends to a terminal has to be one of four.
            job.flags = Flags::OnlyCommon;
            VERIFY_ARE_EQUAL(format != GUID_ContainerFormatTiff, ReadPixels(client, job, pixels).outcome == Outcome::Ok);
            job.flags = Flags::OnlyPng;
            VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Unreadable);
        }
    }

    void ReaderTests::Drawings()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto read = [&](const std::string_view svg, const uint32_t height) {
            Pixels pixels;
            const auto answer = ReadPixels(client, { .op = Op::Picture, .flags = Flags::Straight, .bytes = bytesOf(svg), .maxHeight = height }, pixels);
            VERIFY_IS_TRUE(answer.outcome == Outcome::Ok, std::wstring{ answer.Message() }.c_str());
            return pixels;
        };
        // Half of it is red, and the other half is nothing.
        const auto half = read(R"(<?xml version="1.0"?><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 20 10"><rect width="10" height="10" fill="#ff0000"/></svg>)", 96);
        VERIFY_ARE_EQUAL(192u, half.width);
        VERIFY_ARE_EQUAL(96u, half.height);
        const auto at = [&](const uint32_t x, const uint32_t y) { return reinterpret_cast<const uint32_t*>(half.bytes.data())[y * half.width + x]; };
        VERIFY_ARE_EQUAL(0xffff0000u, at(40, 50));
        VERIFY_ARE_EQUAL(0u, at(150, 50) >> 24);
        // Without a box, and without any size.
        VERIFY_ARE_EQUAL(48u, read(R"(<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64"><circle cx="32" cy="32" r="32"/></svg>)", 48).width);
        VERIFY_ARE_EQUAL(96u, read(R"(<svg xmlns="http://www.w3.org/2000/svg"><circle cx="32" cy="32" r="32"/></svg>)", 0).width);

        Pixels pixels;
        VERIFY_IS_TRUE(ReadPixels(client, { .op = Op::Picture, .bytes = bytesOf("<svg xmlns=\"http://www.w3.org/2000/svg\"><rect"), .maxHeight = 96 }, pixels).outcome == Outcome::Unreadable);
    }

    void ReaderTests::PdfPages()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto data = pdf();
        Job job{ .op = Op::PdfPage, .flags = Flags::CountOnly, .bytes = bytesOf(data), .maxPixels = 16000000, .maxWidth = 400, .limit = 60s };
        const auto count = client.Run(job);
        VERIFY_IS_TRUE(count.outcome == Outcome::Ok, std::wstring{ count.Message() }.c_str());
        VERIFY_ARE_EQUAL(2u, count.reply.count);

        job.flags = 0;
        Pixels pixels;
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(400u, pixels.width);
        VERIFY_ARE_EQUAL(200u, pixels.height);
        // White at the top, red at the bottom left.
        uint32_t pixel = 0;
        memcpy(&pixel, pixels.bytes.data(), 4);
        VERIFY_ARE_EQUAL(0xffffffff, pixel);
        memcpy(&pixel, pixels.bytes.data() + (190 * 400 + 10) * 4, 4);
        VERIFY_ARE_EQUAL(0xffff0000, pixel);

        job.page = 1;
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(800u, pixels.height);
        job.page = 2;
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Unreadable);
    }

    void ReaderTests::OfficeFiles()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto data = document("Hello");
        std::vector<std::wstring> strings;
        const auto answer = ReadStrings(client, { .op = Op::Office, .text = L".docx", .bytes = bytesOf(data) }, strings);
        VERIFY_IS_TRUE(answer.outcome == Outcome::Ok, std::wstring{ answer.Message() }.c_str());
        VERIFY_ARE_EQUAL(2u, strings.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"Document" }, strings[0]);
        VERIFY_ARE_EQUAL(std::wstring{ L"Hello\n" }, strings[1]);
    }

    void ReaderTests::WebPages()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const std::string page{ "<html><head><title>Caf\xc3\xa9</title><meta name=description content='About it'><link rel=icon href=/i.png></head>" };
        std::vector<std::wstring> strings;
        VERIFY_IS_TRUE(ReadStrings(client, { .op = Op::PageHead, .text = L"text/html; charset=utf-8", .bytes = bytesOf(page) }, strings).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(5u, strings.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"Caf\xe9" }, strings[0]);
        VERIFY_ARE_EQUAL(std::wstring{ L"About it" }, strings[1]);
        VERIFY_ARE_EQUAL(std::wstring{ L"/i.png" }, strings[4]);
    }

    void ReaderTests::Shaders()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        std::vector<std::wstring> strings;
        const std::string glsl{ "void mainImage(out vec4 c, in vec2 p) { c = texture(iChannel0, p / iResolution.xy); }" };
        VERIFY_IS_TRUE(ReadStrings(client, { .op = Op::Glsl, .bytes = bytesOf(glsl) }, strings).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(2u, strings.size());
        VERIFY_ARE_EQUAL(std::wstring{}, strings[1]);
        const auto hlsl = winrt::to_string(strings[0]);
        VERIFY_IS_TRUE(hlsl.find("SV_Target0") != std::string::npos);

        const auto compile = [&](const std::string& source, std::vector<std::byte>& bytes) {
            VERIFY_IS_TRUE(ReadBytes(client, { .op = Op::Hlsl, .text = L"ps_5_0", .bytes = bytesOf(source), .limit = 60s }, bytes).outcome == Outcome::Ok);
            VERIFY_IS_TRUE(bytes.size() > sizeof(HRESULT));
            HRESULT hr = S_OK;
            memcpy(&hr, bytes.data(), sizeof(hr));
            return hr;
        };
        std::vector<std::byte> bytes;
        VERIFY_ARE_EQUAL(S_OK, compile(hlsl, bytes));
        VERIFY_ARE_EQUAL(0, memcmp(bytes.data() + sizeof(HRESULT), "DXBC", 4));
        VERIFY_IS_TRUE(FAILED(compile("float4 main() : SV_Target { return nothing; }", bytes)));
        VERIFY_IS_TRUE(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()).find("nothing") != std::string_view::npos);

        const std::string wrong{ "void mainImage(out vec4 c, in vec2 p)\n{\n    c = nothing;\n}" };
        VERIFY_IS_TRUE(ReadStrings(client, { .op = Op::Glsl, .bytes = bytesOf(wrong) }, strings).outcome == Outcome::Ok);
        VERIFY_ARE_EQUAL(std::wstring{}, strings[0]);
        VERIFY_IS_TRUE(strings[1].starts_with(L"line 3: "));
    }

    void ReaderTests::FilesAreReadFromDisk()
    {
        if (!thereIsAReader())
        {
            return;
        }
        wchar_t folder[MAX_PATH]{};
        wchar_t path[MAX_PATH]{};
        VERIFY_IS_TRUE(GetTempPathW(MAX_PATH, folder) && GetTempFileNameW(folder, L"mrd", 0, path));
        const auto cleanup = wil::scope_exit([&]() noexcept { DeleteFileW(path); });
        const auto png = picture(7, 5);
        {
            const wil::unique_hfile file{ CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr) };
            DWORD done = 0;
            VERIFY_IS_TRUE(WriteFile(file.get(), png.data(), static_cast<DWORD>(png.size()), &done, nullptr));
        }
        Client client{ readerExe() };
        const auto file = OpenForReading(path);
        VERIFY_IS_TRUE(file.is_valid());
        Pixels pixels;
        for (auto i = 0; i < 2; ++i)
        {
            VERIFY_IS_TRUE(ReadPixels(client, { .op = Op::Picture, .file = file.get() }, pixels).outcome == Outcome::Ok);
            VERIFY_ARE_EQUAL(7u, pixels.width);
        }
    }

    void ReaderTests::DamagedFiles()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        std::mt19937 random{ 7 };
        const std::pair<Op, std::string> files[]{ { Op::Picture, picture(64, 64) }, { Op::Picture, picture(64, 64, {}, GUID_ContainerFormatJpeg) }, { Op::PdfPage, pdf() }, { Op::Office, document("Hello") }, { Op::Picture, {} } };
        for (const auto& [op, good] : files)
        {
            for (auto i = 0; i < 20; ++i)
            {
                auto data = good;
                for (auto n = random() % 20; n && !data.empty(); --n)
                {
                    data[random() % data.size()] = static_cast<char>(random());
                }
                data.resize(random() % 2 ? data.size() : random() % (data.size() + 1));
                std::vector<std::byte> bytes;
                const auto answer = ReadBytes(client, { .op = op, .text = op == Op::Office ? std::wstring_view{ L".docx" } : std::wstring_view{}, .bytes = bytesOf(data), .maxPixels = 16000000, .limit = 20s }, bytes);
                // If one of them does crash it, the test is no less right.
                if (answer.outcome > Outcome::TooLarge)
                {
                    Log::Comment(fmt::format(FMT_COMPILE(L"item {} {}: {} {:#x}"), static_cast<uint32_t>(op), i, ToString(answer.outcome), answer.exitCode).c_str());
                }
            }
        }
        const auto png = picture(3, 2);
        Pixels pixels;
        VERIFY_IS_TRUE(ReadPixels(client, pictureJob(png), pixels).outcome == Outcome::Ok);
    }

    // WebP, AVIF and HEIC are read by DLLs in packages from the Store, which is the kind of thing
    // that a restricted process may not get at. Windows Server has none of them.
    void ReaderTests::CodecsFromTheStore()
    {
        if (!thereIsAReader())
        {
            return;
        }
        // Each is red all over.
        static constexpr std::pair<const wchar_t*, const wchar_t*> files[]{
            { L"WebP",
            L"UklGRiAAAABXRUJQVlA4TBQAAAAvB0ABAAcQ7Y/+BwCC8L9tIqL/IQ==" },
            { L"AVIF",
            L"AAAAIGZ0eXBhdmlmAAAAAGF2aWZtaWYxbWlhZk1BMUIAAAD5bWV0YQAAAAAAAAAvaGRscgAAAAAAAAAAcGljdAAAAAAAAAAAAAAAAFBpY3R1cmVIYW5kbGVy"
            L"AAAAAA5waXRtAAAAAAABAAAAHmlsb2MAAAAARAAAAQABAAAAAQAAASEAAAAdAAAAKGlpbmYAAAAAAAEAAAAaaW5mZQIAAAAAAQAAYXYwMUNvbG9yAAAAAGpp"
            L"cHJwAAAAS2lwY28AAAAUaXNwZQAAAAAAAABAAAAAQAAAABBwaXhpAAAAAAMICAgAAAAMYXYxQ4EADAAAAAATY29scm5jbHgAAgACAAIAAAAAF2lwbWEAAAAA"
            L"AAAAAQABBAECgwQAAAAlbWRhdAoGGBV//bAIMhMYAAAAUAAAAAoFeVJuQ9k6RgIo" },
            { L"HEIC",
            L"AAAAIGZ0eXBoZWljAAAAAG1pZjFoZWljbWlhZk1pSEIAAAF6bWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAcGljdAAAAAAAAAAAAAAAAAAAAAAOcGl0bQAAAAAA"
            L"AQAAADhpaW5mAAAAAAACAAAAFWluZmUCAAAAAAEAAGh2YzEAAAAAFWluZmUCAAABAAIAAEV4aWYAAAAALGlsb2MAAAAARAAAAgABAAAAAQAAAeIAAAAiAAIA"
            L"AAABAAACBAAAAEYAAADBaXBycAAAAKNpcGNvAAAAFGlzcGUAAAAAAAAAQAAAAEAAAAB3aHZjQwEBQAAAALAAAAAAAAPwAPz9+PgBAAsDoAABABhAAQwB//8B"
            L"QAAAAwCwAAADAAADAAMqAkChAAEAKkIBAQFAAAADALAAAAMAAAMAA6AggQXKk7cuTcBDQIEAAAMAZAAAAwBkCKIAAQAHRAHAcYCbIAAAABBwaXhpAAAAAAMI"
            L"CAgAAAAWaXBtYQAAAAAAAAABAAEDAYIDAAAAGmlyZWYAAAAAAAAADmNkc2MAAgABAAEAAABAZnJlZQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
            L"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAcG1kYXQAAAAeKAGvC8Aapj/zif/+ofZe2v3Ow6weLXb0Re7BYAHNAAAAAElJKgAIAAAAAwAaAQUAAQAAADIA"
            L"AAAbAQUAAQAAADoAAAAoAQMAAQAAAAIAAAAAAAAAYAAAAAEAAABgAAAAAQAAAA==" },
        };
        const auto isRed = [](const uint32_t pixel) { return (pixel & 0xff0000) >= 0xf80000 && (pixel & 0xffff) < 0x0808; };

        Client client{ readerExe() };
        for (const auto& [name, text] : files)
        {
            std::string file(1024, '\0');
            auto size = static_cast<DWORD>(file.size());
            VERIFY_IS_TRUE(CryptStringToBinaryW(text, 0, CRYPT_STRING_BASE64, reinterpret_cast<BYTE*>(file.data()), &size, nullptr, nullptr));
            file.resize(size);

            uint32_t here = 0;
            const auto hr = [&]() -> HRESULT {
                const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
                winrt::com_ptr<IStream> stream;
                stream.attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(file.data()), size));
                winrt::com_ptr<IWICBitmapDecoder> decoder;
                RETURN_IF_FAILED_EXPECTED(factory->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
                winrt::com_ptr<IWICBitmapFrameDecode> frame;
                RETURN_IF_FAILED_EXPECTED(decoder->GetFrame(0, frame.put()));
                winrt::com_ptr<IWICBitmapSource> source;
                RETURN_IF_FAILED_EXPECTED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, frame.get(), source.put()));
                const WICRect one{ 0, 0, 1, 1 };
                return source->CopyPixels(&one, 4, 4, reinterpret_cast<BYTE*>(&here));
            }();
            if (FAILED(hr))
            {
                Log::Comment(fmt::format(FMT_COMPILE(L"{}: Windows can't read it here, {:#x}"), name, static_cast<uint32_t>(hr)).c_str());
                continue;
            }
            VERIFY_IS_TRUE(isRed(here));

            Pixels pixels;
            auto job = pictureJob(file);
            job.limit = 60s;
            const auto outcome = ReadPixels(client, job, pixels).outcome;
            VERIFY_IS_TRUE(outcome == Outcome::Ok, fmt::format(FMT_COMPILE(L"{}: {}"), name, ToString(outcome)).c_str());
            uint32_t there = 0;
            memcpy(&there, pixels.bytes.data(), 4);
            VERIFY_IS_TRUE(isRed(there));
        }
    }

    // XAML plays an animation in Mullion. One that the reader didn't get through is not played.
    void ReaderTests::AnimationsThatTakeTooLong()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        Pixels pixels;
        const auto read = [&](const std::string_view after, const uint32_t flags) {
            const auto file = picture(8, 6, after, GUID_ContainerFormatGif, 3);
            auto job = pictureJob(file);
            job.flags = flags;
            const auto answer = ReadPixels(client, job, pixels);
            VERIFY_IS_TRUE(answer.outcome == Outcome::Ok);
            VERIFY_ARE_EQUAL(size_t{ 8 * 6 * 4 }, pixels.bytes.size());
            return answer.reply;
        };
        auto reply = read({}, Flags::EveryFrame);
        VERIFY_ARE_EQUAL(3u, reply.count);
        VERIFY_ARE_EQUAL(0u, reply.onlyFirst);
        reply = read("mullion-reader:slow", Flags::EveryFrame);
        VERIFY_ARE_EQUAL(1u, reply.count);
        VERIFY_ARE_EQUAL(1u, reply.onlyFirst);
        // Nobody asked for the others.
        reply = read("mullion-reader:slow", 0);
        VERIFY_ARE_EQUAL(0u, reply.onlyFirst);
    }

    void ReaderTests::ACrashEndsOnlyTheReader()
    {
        if (thereIsAReader())
        {
            ItemsThat("crash", Outcome::Crashed, 20s);
            // The kind that no handler in the program gets to see.
            ItemsThat("failfast", Outcome::Crashed, 20s);
            // After it said how large the result is.
            ItemsThat("late", Outcome::Crashed, 20s);
            ItemsThat("nonsense", Outcome::Nonsense, 20s);
        }
    }

    void ReaderTests::AHangEndsInTime()
    {
        if (!thereIsAReader())
        {
            return;
        }
        const auto start = std::chrono::steady_clock::now();
        ItemsThat("hang", Outcome::TimedOut, 500ms);
        VERIFY_IS_TRUE(milliseconds(start) < 20000);
    }

    void ReaderTests::NobodyWaitsForWhatIsNotWanted()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto stuck = picture(4, 4, "mullion-reader:hang");
        const auto good = picture(3, 2);
        const wil::unique_event closed{ CreateEventW(nullptr, TRUE, FALSE, nullptr) };
        std::thread closing{ [&]() { Sleep(300); SetEvent(closed.get()); } };
        const auto join = wil::scope_exit([&]() noexcept { closing.join(); });

        Pixels pixels;
        auto job = pictureJob(stuck);
        job.limit = 60s;
        job.cancel = closed.get();
        const auto start = std::chrono::steady_clock::now();
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Cancelled);
        VERIFY_IS_TRUE(milliseconds(start) < 10000);
        job = pictureJob(good);
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
        // Nothing is started for what was given up before.
        job.cancel = closed.get();
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Cancelled);
    }

    void ReaderTests::NoMoreMemoryThanAllowed()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto greedy = picture(4, 4, "mullion-reader:memory");
        Pixels pixels;
        auto job = pictureJob(greedy);
        job.limit = 60s;
        VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::TooLarge);
        const auto good = picture(3, 2);
        VERIFY_IS_TRUE(ReadPixels(client, pictureJob(good), pixels).outcome == Outcome::Ok);
    }

    void ReaderTests::ManyAtOnceWithCrashesAmongThem()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto good = picture(64, 48);
        const auto bad = picture(64, 48, "mullion-reader:crash");
        std::atomic<int> right{ 0 };
        std::vector<std::thread> threads;
        for (auto t = 0; t < 8; ++t)
        {
            threads.emplace_back([&, t]() {
                for (auto i = 0; i < 25; ++i)
                {
                    const auto crash = (i + t) % 10 == 0;
                    Pixels pixels;
                    auto job = pictureJob(crash ? bad : good);
                    job.limit = 60s;
                    const auto answer = ReadPixels(client, job, pixels);
                    right += answer.outcome == (crash ? Outcome::Crashed : Outcome::Ok) && pixels.width == (crash ? 0u : 64u);
                }
            });
        }
        for (auto& thread : threads)
        {
            thread.join();
        }
        VERIFY_ARE_EQUAL(8 * 25, right.load());
        VERIFY_IS_LESS_THAN_OR_EQUAL(client.Resting().size(), 3u);
    }

    void ReaderTests::AReaderMayDoLittle()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        VERIFY_IS_TRUE(client.Run({ .op = Op::Ping }).outcome == Outcome::Ok);
        const auto ids = client.Resting();
        VERIFY_ARE_EQUAL(1u, ids.size());
        const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, ids[0]) };
        VERIFY_IS_TRUE(static_cast<bool>(process));

        wil::unique_handle token;
        VERIFY_IS_TRUE(OpenProcessToken(process.get(), TOKEN_QUERY, token.put()));
        BYTE buffer[1024]{};
        DWORD size = 0;
        VERIFY_IS_TRUE(GetTokenInformation(token.get(), TokenIntegrityLevel, &buffer[0], sizeof(buffer), &size));
        const auto label = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(&buffer[0]);
        VERIFY_ARE_EQUAL(DWORD{ SECURITY_MANDATORY_LOW_RID }, *GetSidSubAuthority(label->Label.Sid, 0));
        VERIFY_IS_TRUE(GetTokenInformation(token.get(), TokenPrivileges, &buffer[0], sizeof(buffer), &size));
        // The one that stays lets it walk through folders.
        VERIFY_IS_LESS_THAN_OR_EQUAL(reinterpret_cast<const TOKEN_PRIVILEGES*>(&buffer[0])->PrivilegeCount, 1u);

        JOBOBJECT_BASIC_LIMIT_INFORMATION limits{};
        BOOL inJob = FALSE;
        VERIFY_IS_TRUE(IsProcessInJob(process.get(), nullptr, &inJob));
        VERIFY_IS_TRUE(inJob);
        PROCESS_MITIGATION_CHILD_PROCESS_POLICY children{};
        VERIFY_IS_TRUE(GetProcessMitigationPolicy(process.get(), ProcessChildProcessPolicy, &children, sizeof(children)));
        VERIFY_IS_TRUE(children.NoChildProcessCreation);
    }

    void ReaderTests::ARestingReaderEnds()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe(), { .rest = 300ms } };
        VERIFY_IS_TRUE(client.Run({ .op = Op::Ping }).outcome == Outcome::Ok);
        const auto ids = client.Resting();
        VERIFY_ARE_EQUAL(1u, ids.size());
        const wil::unique_handle process{ OpenProcess(SYNCHRONIZE, FALSE, ids[0]) };
        VERIFY_ARE_EQUAL(DWORD{ WAIT_OBJECT_0 }, WaitForSingleObject(process.get(), 5000));
        VERIFY_IS_TRUE(client.Resting().empty());
        // And one that somebody else ended isn't the item's fault.
        VERIFY_IS_TRUE(client.Run({ .op = Op::Ping }).outcome == Outcome::Ok);
        const wil::unique_handle other{ OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, client.Resting().at(0)) };
        VERIFY_IS_TRUE(TerminateProcess(other.get(), 5));
        WaitForSingleObject(other.get(), 5000);
        VERIFY_IS_TRUE(client.Run({ .op = Op::Ping }).outcome == Outcome::Ok);
    }

    void ReaderTests::WithoutTheProgram()
    {
        Client client{ L"C:\\there is none\\mullion-reader.exe" };
        auto reports = 0;
        client.report = [&](auto&&, auto&&) { ++reports; };
        const auto png = picture(3, 2);
        Pixels pixels;
        VERIFY_IS_TRUE(ReadPixels(client, pictureJob(png), pixels).outcome == Outcome::NoReader);
        VERIFY_ARE_EQUAL(1, reports);
    }

    // Something on this PC lets them start, and then they say nothing.
    void ReaderTests::ReadersThatNeverAnswer()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe(), { .start = 300ms, .pause = 2s } };
        const auto png = picture(3, 2);
        Pixels pixels;
        const auto read = [&]() {
            const auto start = std::chrono::steady_clock::now();
            const auto outcome = ReadPixels(client, pictureJob(png), pixels).outcome;
            return std::pair{ outcome, milliseconds(start) };
        };
        {
            SetEnvironmentVariableW(L"MULLION_READER_TEST", L"silent");
            const auto restore = wil::scope_exit([]() noexcept { SetEnvironmentVariableW(L"MULLION_READER_TEST", L"1"); });
            for (auto i = 0; i < 3; ++i)
            {
                const auto [outcome, time] = read();
                VERIFY_IS_TRUE(outcome == Outcome::NoReader);
                VERIFY_IS_TRUE(time >= 250);
            }
            // From now on nobody waits for one.
            for (auto i = 0; i < 20; ++i)
            {
                const auto [outcome, time] = read();
                VERIFY_IS_TRUE(outcome == Outcome::NoReader);
                VERIFY_IS_TRUE(time < 100, std::to_wstring(time).c_str());
            }
        }
        Sleep(2100);
        VERIFY_IS_TRUE(read().first == Outcome::Ok);
        VERIFY_IS_TRUE(read().first == Outcome::Ok);
    }

    void ReaderTests::OneIsKeptForTerminals()
    {
        if (!thereIsAReader())
        {
            return;
        }
        Client client{ readerExe() };
        const auto stuck = picture(4, 4, "mullion-reader:hang");
        const auto good = picture(3, 2);
        std::vector<std::thread> threads;
        for (auto i = 0; i < 6; ++i)
        {
            threads.emplace_back([&]() {
                Pixels pixels;
                auto job = pictureJob(stuck);
                job.limit = 4s;
                ReadPixels(client, job, pixels);
            });
        }
        Sleep(1000);
        for (auto i = 0; i < 5; ++i)
        {
            Pixels pixels;
            auto job = pictureJob(good);
            job.forTerminal = true;
            const auto start = std::chrono::steady_clock::now();
            VERIFY_IS_TRUE(ReadPixels(client, job, pixels).outcome == Outcome::Ok);
            VERIFY_IS_TRUE(milliseconds(start) < 1000);
        }
        for (auto& thread : threads)
        {
            thread.join();
        }
        // And after that there is one for everybody again.
        Pixels pixels;
        VERIFY_IS_TRUE(ReadPixels(client, pictureJob(good), pixels).outcome == Outcome::Ok);
    }

    // Numbers for doc/process-isolation.md. Nothing here fails for being slow.
    void ReaderTests::HowFastItIs()
    {
        if (!thereIsAReader())
        {
            return;
        }
        const auto png = picture(640, 480);
        const auto large = picture(3840, 2160);
        const auto decodeHere = [](const std::string& data) {
            const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
            winrt::com_ptr<IWICStream> stream;
            winrt::check_hresult(factory->CreateStream(stream.put()));
            winrt::check_hresult(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(data.data())), static_cast<DWORD>(data.size())));
            winrt::com_ptr<IWICBitmapDecoder> decoder;
            winrt::check_hresult(factory->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
            winrt::com_ptr<IWICBitmapFrameDecode> frame;
            winrt::check_hresult(decoder->GetFrame(0, frame.put()));
            winrt::com_ptr<IWICBitmapSource> source;
            winrt::check_hresult(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, frame.get(), source.put()));
            UINT width = 0;
            UINT height = 0;
            winrt::check_hresult(source->GetSize(&width, &height));
            std::vector<BYTE> pixels(size_t{ width } * height * 4);
            winrt::check_hresult(source->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()));
        };
        const auto timed = [](const auto& work) {
            const auto start = std::chrono::steady_clock::now();
            work();
            return milliseconds(start);
        };

        for (auto round = 0; round < 3; ++round)
        {
            Client client{ readerExe() };
            Pixels pixels;
            const auto first = timed([&]() { ReadPixels(client, pictureJob(png), pixels); });
            const auto hundred = timed([&]() { for (auto i = 0; i < 100; ++i) ReadPixels(client, pictureJob(png), pixels); });
            const auto hundredHere = timed([&]() { for (auto i = 0; i < 100; ++i) decodeHere(png); });
            const auto big = timed([&]() { ReadPixels(client, pictureJob(large), pixels); });
            const auto bigHere = timed([&]() { decodeHere(large); });
            Log::Comment(fmt::format(FMT_COMPILE(L"first 640x480 picture {:.1f} ms, 100 more {:.1f} ms (in this process {:.1f} ms), one of 3840x2160 {:.1f} ms (in this process {:.1f} ms)"), first, hundred, hundredHere, big, bigHere).c_str());

            const auto memory = [&]() {
                PROCESS_MEMORY_COUNTERS_EX counters{};
                const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, client.Resting().at(0)) };
                GetProcessMemoryInfo(process.get(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
                return fmt::format(FMT_COMPILE(L"{:.1f} MB private, {:.1f} MB working set, {:.1f} MB at most"), counters.PrivateUsage / 1048576.0, counters.WorkingSetSize / 1048576.0, counters.PeakPagefileUsage / 1048576.0);
            };
            Log::Comment(fmt::format(FMT_COMPILE(L"the reader after pictures: {}"), memory()).c_str());
            const auto paper = pdf();
            const auto page = timed([&]() { ReadPixels(client, { .op = Op::PdfPage, .bytes = bytesOf(paper), .maxPixels = 16000000, .maxWidth = 1600, .limit = 60s }, pixels); });
            Log::Comment(fmt::format(FMT_COMPILE(L"the first page of a PDF {:.1f} ms, then the reader has {}"), page, memory()).c_str());
        }
    }
}
