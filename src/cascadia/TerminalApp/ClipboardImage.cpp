// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ClipboardImage.h"

#include <til/io.h>

#pragma comment(lib, "windowscodecs.lib")

using winrt::Microsoft::Terminal::Control::PathTranslationStyle;

namespace clipboard
{
    static constexpr std::string_view PngSignature{ "\x89PNG\r\n\x1a\n" };

    Image readImage()
    {
        Image image;

        // Browsers and most capture tools offer the file itself, with its transparency.
        static const auto pngFormat = RegisterClipboardFormatW(L"PNG");
        if (const auto handle = pngFormat ? GetClipboardData(pngFormat) : nullptr)
        {
            const wil::unique_hglobal_locked lock{ handle };
            if (const auto data = static_cast<const char*>(lock.get()))
            {
                const std::string_view png{ data, GlobalSize(handle) };
                if (png.starts_with(PngSignature))
                {
                    image.png = png;
                    return image;
                }
            }
        }

        // Windows makes a CF_BITMAP from any other bitmap format.
        if (const auto handle = static_cast<HBITMAP>(GetClipboardData(CF_BITMAP)))
        {
            const auto com = wil::CoInitializeEx(COINIT_MULTITHREADED);
            const auto factory = wil::CoCreateInstance<IWICImagingFactory>(CLSID_WICImagingFactory);
            wil::com_ptr<IWICBitmap> source;
            THROW_IF_FAILED(factory->CreateBitmapFromHBITMAP(handle, nullptr, WICBitmapIgnoreAlpha, source.put()));
            // The clipboard owns the bitmap, so this takes a copy of the pixels.
            THROW_IF_FAILED(factory->CreateBitmapFromSource(source.get(), WICBitmapCacheOnLoad, image.bitmap.put()));
        }
        return image;
    }

    static void encode(IWICBitmap* bitmap, const std::filesystem::path& path)
    {
        const auto factory = wil::CoCreateInstance<IWICImagingFactory>(CLSID_WICImagingFactory);
        wil::com_ptr<IWICStream> stream;
        THROW_IF_FAILED(factory->CreateStream(stream.put()));
        THROW_IF_FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE));
        wil::com_ptr<IWICBitmapEncoder> encoder;
        THROW_IF_FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()));
        THROW_IF_FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
        wil::com_ptr<IWICBitmapFrameEncode> frame;
        THROW_IF_FAILED(encoder->CreateNewFrame(frame.put(), nullptr));
        THROW_IF_FAILED(frame->Initialize(nullptr));
        THROW_IF_FAILED(frame->WriteSource(bitmap, nullptr));
        THROW_IF_FAILED(frame->Commit());
        THROW_IF_FAILED(encoder->Commit());
    }

    std::filesystem::path saveImage(const Image& image)
    {
        const auto root = std::filesystem::temp_directory_path() / L"mullion-pasted-images";
        std::filesystem::create_directories(root);

        // The program reads the file when it likes, so it can't be deleted after the paste.
        // Those of last week are instead.
        const auto lastWeek = std::filesystem::file_time_type::clock::now() - std::chrono::hours{ 24 * 7 };
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator{ root, ec })
        {
            if (const auto written = entry.last_write_time(ec); !ec && written < lastWeek)
            {
                std::filesystem::remove(entry.path(), ec);
            }
        }

        // No spaces, so that the path needs no quotes.
        SYSTEMTIME now{};
        GetLocalTime(&now);
        const auto path = root / fmt::format(FMT_COMPILE(L"image-{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}.png"), now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
        if (image.png.empty())
        {
            const auto com = wil::CoInitializeEx(COINIT_MULTITHREADED);
            encode(image.bitmap.get(), path);
        }
        else
        {
            til::io::write_utf8_string_to_file(path, image.png);
        }
        return path;
    }

    std::wstring pathForPane(const std::filesystem::path& path, const PathTranslationStyle style)
    {
        std::wstring text{ path.native() };
        if (style != PathTranslationStyle::None)
        {
            std::ranges::replace(text, L'\\', L'/');
            if (style != PathTranslationStyle::MinGW && text.size() >= 2 && text[1] == L':')
            {
                // C:/foo -> /mnt/c/foo
                const auto prefix = style == PathTranslationStyle::WSL    ? L"/mnt/" :
                                    style == PathTranslationStyle::Cygwin ? L"/cygdrive/" :
                                                                            L"/";
                text = prefix + std::wstring{ til::tolower_ascii(text[0]) } + text.substr(2);
            }
        }
        if (text.find(L' ') != std::wstring::npos)
        {
            const auto quote = style == PathTranslationStyle::None ? L'"' : L'\'';
            text.insert(text.begin(), quote);
            text.push_back(quote);
        }
        return text;
    }
}
