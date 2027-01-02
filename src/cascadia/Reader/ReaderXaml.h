// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Pictures for XAML, which decodes what it is given in the process that shows it. So it
// gets pixels that mullion-reader.exe read, or a file that the reader has read before.
//
// Everything here starts on the UI thread, and comes back to it.

#pragma once

#include "Reader.h"

#include <algorithm>
#include <map>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>

namespace Mullion::Reader
{
    namespace Imaging = winrt::Windows::UI::Xaml::Media::Imaging;
    namespace Streams = winrt::Windows::Storage::Streams;

    // The limits of the preview pane.
    inline constexpr uint64_t MaxPreviewFile = 50 * 1024 * 1024;
    inline constexpr uint64_t MaxPreviewPixels = 16'000'000;
    // And of the pictures that web pages have.
    inline constexpr uint64_t MaxCardPixels = 40'000'000;

    // Fills in what is read: these bytes, or the file at the path if there are none. Throws
    // with words for a person if there is no such file, or it is too large.
    inline wil::unique_hfile SetInput(Job& job, const winrt::hstring& path, const Streams::IBuffer& bytes)
    {
        if (bytes)
        {
            job.bytes = { reinterpret_cast<const std::byte*>(bytes.data()), bytes.Length() };
            return {};
        }
        auto file = OpenForReading(path.c_str());
        winrt::check_bool(file.is_valid());
        LARGE_INTEGER size{};
        winrt::check_bool(GetFileSizeEx(file.get(), &size));
        if (static_cast<uint64_t>(size.QuadPart) > MaxPreviewFile)
        {
            throw winrt::hresult_error(E_FAIL, L"File exceeds the 50 MiB preview limit.");
        }
        job.file = file.get();
        return file;
    }

    inline Streams::IBuffer ToBuffer(const std::span<const std::byte> bytes)
    {
        Streams::Buffer buffer{ static_cast<uint32_t>(bytes.size()) };
        buffer.Length(static_cast<uint32_t>(bytes.size()));
        if (!bytes.empty())
        {
            memcpy(buffer.data(), bytes.data(), bytes.size());
        }
        return buffer;
    }

    // Something for an Image to show, without any decoder. For large pictures.
    inline Imaging::WriteableBitmap ToBitmap(const Pixels& pixels)
    {
        const Imaging::WriteableBitmap bitmap{ static_cast<int32_t>(pixels.width), static_cast<int32_t>(pixels.height) };
        const auto buffer = bitmap.PixelBuffer();
        winrt::check_hresult(buffer.Capacity() >= pixels.bytes.size() ? S_OK : E_BOUNDS);
        memcpy(buffer.data(), pixels.bytes.data(), pixels.bytes.size());
        bitmap.Invalidate();
        return bitmap;
    }

    // A .bmp of pixels that aren't multiplied with their alpha. A BitmapImage that is shown
    // already can be filled with it, and there is nothing in it that was not written here.
    inline Streams::IBuffer ToBmp(const Pixels& pixels)
    {
        BITMAPV5HEADER info{};
        info.bV5Size = sizeof(info);
        info.bV5Width = static_cast<LONG>(pixels.width);
        info.bV5Height = -static_cast<LONG>(pixels.height); // the first row comes first
        info.bV5Planes = 1;
        info.bV5BitCount = 32;
        info.bV5Compression = BI_BITFIELDS;
        info.bV5SizeImage = static_cast<DWORD>(pixels.bytes.size());
        info.bV5RedMask = 0x00ff0000;
        info.bV5GreenMask = 0x0000ff00;
        info.bV5BlueMask = 0x000000ff;
        info.bV5AlphaMask = 0xff000000;
        info.bV5CSType = LCS_sRGB;
        info.bV5Intent = LCS_GM_IMAGES;
        BITMAPFILEHEADER header{};
        header.bfType = 0x4d42;
        header.bfOffBits = sizeof(header) + sizeof(info);
        header.bfSize = header.bfOffBits + info.bV5SizeImage;

        Streams::Buffer buffer{ header.bfSize };
        buffer.Length(header.bfSize);
        memcpy(buffer.data(), &header, sizeof(header));
        memcpy(buffer.data() + sizeof(header), &info, sizeof(info));
        memcpy(buffer.data() + header.bfOffBits, pixels.bytes.data(), pixels.bytes.size());
        return buffer;
    }

    inline bool IsWebAddress(const winrt::Windows::Foundation::Uri& uri)
    {
        const auto scheme = uri.SchemeName();
        return scheme == L"https" || scheme == L"http";
    }

    namespace details
    {
        // What is at a web address, up to a size.
        inline winrt::Windows::Foundation::IAsyncOperation<Streams::IBuffer> Fetch(const winrt::Windows::Foundation::Uri uri, const uint32_t most)
        {
            co_await winrt::resume_background();
            const auto stream = co_await Streams::RandomAccessStreamReference::CreateFromUri(uri).OpenReadAsync();
            std::vector<std::byte> bytes;
            while (true)
            {
                const auto part = co_await stream.ReadAsync(Streams::Buffer{ 64 * 1024 }, 64 * 1024, Streams::InputStreamOptions::Partial);
                if (part.Length() == 0)
                {
                    break;
                }
                const auto data = reinterpret_cast<const std::byte*>(part.data());
                bytes.insert(bytes.end(), data, data + part.Length());
                winrt::check_hresult(bytes.size() <= most ? S_OK : E_BOUNDS);
            }
            co_return ToBuffer(bytes);
        }

        // What XAML may have of this picture. Nothing if it can't be read.
        inline Streams::IBuffer Readable(const Streams::IBuffer& bytes, const uint32_t maxWidth, const uint32_t maxHeight) noexcept
        {
            try
            {
                if (bytes && bytes.Length())
                {
                    Job job{ .op = Op::Picture, .flags = Flags::Straight | Flags::EveryFrame, .maxPixels = MaxCardPixels, .maxWidth = maxWidth, .maxHeight = maxHeight };
                    SetInput(job, {}, bytes);
                    Pixels pixels;
                    if (ReadPixels(Shared(), job, pixels).outcome == Outcome::Ok)
                    {
                        return pixels.count > 1 ? bytes : ToBmp(pixels);
                    }
                }
            }
            catch (...)
            {
            }
            return nullptr;
        }

        inline std::wstring PathOf(const winrt::Windows::Foundation::Uri& uri)
        {
            std::wstring path{ winrt::Windows::Foundation::Uri::UnescapeComponent(uri.Path()) };
            std::replace(path.begin(), path.end(), L'/', L'\\');
            const auto host = uri.Host();
            return host.empty() ? path.substr(std::min<size_t>(path.size(), 1)) : L"\\\\" + std::wstring{ host } + path;
        }

        enum class Verdict
        {
            Bad,
            Good,
            // An animation that takes too long to go through: nobody knows about the rest.
            OnlyFirstFrame,
        };

        inline Verdict Check(const HANDLE file, const Streams::IBuffer& bytes)
        {
            // Small, since only whether it can be read matters.
            Job job{ .op = Op::Picture, .flags = Flags::EveryFrame, .file = file, .maxWidth = 64, .maxHeight = 64, .limit = std::chrono::seconds{ 20 } };
            if (!file)
            {
                SetInput(job, {}, bytes);
            }
            Pixels pixels;
            const auto answer = ReadPixels(Shared(), job, pixels);
            if (answer.outcome == Outcome::Ok && answer.reply.onlyFirst)
            {
                return Verdict::OnlyFirstFrame;
            }
            // Without a reader nothing was found out.
            return answer.outcome == Outcome::Ok || answer.outcome == Outcome::NoReader ? Verdict::Good : Verdict::Bad;
        }

        // The first frame alone, for a screen. Nothing if it can't be read.
        inline Streams::IBuffer FirstFrame(const HANDLE file, const Streams::IBuffer& bytes)
        {
            Job job{ .op = Op::Picture, .flags = Flags::Straight, .file = file, .maxWidth = 3840, .maxHeight = 3840 };
            if (!file)
            {
                SetInput(job, {}, bytes);
            }
            Pixels pixels;
            return ReadPixels(Shared(), job, pixels).outcome == Outcome::Ok ? ToBmp(pixels) : nullptr;
        }

        // Every pane of a profile shows the same one.
        inline Verdict CheckFile(const std::wstring& path)
        {
            struct Known
            {
                std::pair<uint64_t, uint64_t> version;
                Verdict verdict;
            };
            static std::mutex mutex;
            static std::map<std::wstring, Known> known;

            const auto file = OpenForReading(path.c_str());
            FILETIME time{};
            LARGE_INTEGER size{};
            if (!file || !GetFileTime(file.get(), nullptr, nullptr, &time) || !GetFileSizeEx(file.get(), &size))
            {
                // XAML will find the same, and that does no harm.
                return Verdict::Good;
            }
            const std::pair version{ uint64_t{ time.dwHighDateTime } << 32 | time.dwLowDateTime, static_cast<uint64_t>(size.QuadPart) };
            {
                const std::lock_guard lock{ mutex };
                if (const auto it = known.find(path); it != known.end() && it->second.version == version)
                {
                    return it->second.verdict;
                }
            }
            // Not with the lock: one that hangs would keep all the others from being shown.
            const auto verdict = Check(file.get(), nullptr);
            if (verdict != Verdict::Bad)
            {
                const std::lock_guard lock{ mutex };
                known.insert_or_assign(path, Known{ version, verdict });
            }
            return verdict;
        }

        // Nothing at all: the image then says that it failed, as with any other damaged file.
        inline safe_void_coroutine Give(const Imaging::BitmapImage image, const Streams::IBuffer bytes)
        {
            try
            {
                const Streams::InMemoryRandomAccessStream stream;
                if (bytes)
                {
                    co_await stream.WriteAsync(bytes);
                    stream.Seek(0);
                }
                co_await image.SetSourceAsync(stream);
            }
            catch (...)
            {
            }
        }
    }

    // Fills an image from an encoded picture: with its pixels, or if it moves, with the
    // picture itself once all of its frames could be read.
    inline safe_void_coroutine Fill(const Imaging::BitmapImage image, const Streams::IBuffer bytes, const uint32_t maxWidth, const uint32_t maxHeight)
    {
        const auto dispatcher = image.Dispatcher();
        co_await winrt::resume_background();
        const auto shown = details::Readable(bytes, maxWidth, maxHeight);
        co_await winrt::resume_foreground(dispatcher);
        details::Give(image, shown);
    }

    // The same for somebody who waits for it, and throws if it can't be shown.
    inline winrt::Windows::Foundation::IAsyncAction FillAndWait(const Imaging::BitmapImage image, const Streams::IBuffer bytes, const uint32_t maxWidth, const uint32_t maxHeight)
    {
        const auto dispatcher = image.Dispatcher();
        co_await winrt::resume_background();
        const auto shown = details::Readable(bytes, maxWidth, maxHeight);
        co_await winrt::resume_foreground(dispatcher);
        winrt::check_hresult(shown ? S_OK : HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        const Streams::InMemoryRandomAccessStream stream;
        co_await stream.WriteAsync(shown);
        stream.Seek(0);
        co_await image.SetSourceAsync(stream);
    }

    // The same for what is at a web address. A view that is drawn again asks for its icons
    // again, so the last ones stay here.
    inline safe_void_coroutine FillFromWeb(const Imaging::BitmapImage image, const winrt::Windows::Foundation::Uri uri, const uint32_t maxHeight)
    {
        static std::mutex mutex;
        static std::map<std::wstring, Streams::IBuffer> kept;

        const auto dispatcher = image.Dispatcher();
        const std::wstring key{ uri.AbsoluteUri() };
        Streams::IBuffer shown{ nullptr };
        {
            const std::lock_guard lock{ mutex };
            if (const auto it = kept.find(key); it != kept.end())
            {
                shown = it->second;
            }
        }
        if (!shown)
        {
            try
            {
                const auto bytes = co_await details::Fetch(uri, 10 * 1024 * 1024);
                co_await winrt::resume_background();
                shown = details::Readable(bytes, 0, maxHeight);
                if (shown && shown.Length() < 256 * 1024)
                {
                    const std::lock_guard lock{ mutex };
                    if (kept.size() >= 64)
                    {
                        kept.clear();
                    }
                    kept.insert_or_assign(key, shown);
                }
            }
            catch (...)
            {
            }
            co_await winrt::resume_foreground(dispatcher);
        }
        details::Give(image, shown);
    }

    // Shows a picture that somebody chose in the settings. It is large, and XAML shares one
    // between all who show the same file, so it isn't turned into pixels here. The reader
    // has to get through it first; what stops the reader is not shown.
    inline safe_void_coroutine ShowAfterCheck(const Imaging::BitmapImage image, const winrt::Windows::Foundation::Uri uri)
    {
        const auto dispatcher = image.Dispatcher();
        const auto web = IsWebAddress(uri);
        const auto file = uri.SchemeName() == L"file";
        if (!web && !file)
        {
            // Part of Mullion itself.
            image.UriSource(uri);
            co_return;
        }
        Streams::IBuffer bytes{ nullptr };
        auto verdict = details::Verdict::Bad;
        try
        {
            co_await winrt::resume_background();
            if (web)
            {
                bytes = co_await details::Fetch(uri, static_cast<uint32_t>(MaxPreviewFile));
            }
            verdict = web ? details::Check(nullptr, bytes) : details::CheckFile(details::PathOf(uri));
            if (verdict == details::Verdict::OnlyFirstFrame)
            {
                const auto opened = web ? wil::unique_hfile{} : OpenForReading(details::PathOf(uri).c_str());
                bytes = details::FirstFrame(web ? nullptr : opened.get(), bytes);
            }
        }
        catch (...)
        {
            verdict = details::Verdict::Bad;
        }
        co_await winrt::resume_foreground(dispatcher);
        if (verdict == details::Verdict::Good && !web)
        {
            image.UriSource(uri);
        }
        else
        {
            details::Give(image, verdict == details::Verdict::Bad ? nullptr : bytes);
        }
    }
}
