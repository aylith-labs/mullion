// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// How Mullion and mullion-reader.exe talk. The reader opens what a stranger may have
// made - pictures, PDF pages, Office files, web pages, shaders - so that a mistake in
// that code ends the reader and not the terminal. doc/process-isolation.md says more.
//
// One pipe, one item at a time:
//
//   Mullion                                reader
//   Request, then its text        ->
//                                 <-       Reply: how large the result is, or what is wrong
//   Delivery: a place to put it   ->       (only if the result has bytes)
//                                 <-       Done
//
// The bytes never go through the pipe. Mullion makes the shared memory for them, as large
// as the Reply said, after it found that size sensible. So whatever the reader writes, and
// wherever it stops, Mullion reads only memory that is there.
//
// Everything that comes from the reader is as trustworthy as the file that it read.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Mullion::Reader
{
    // Both programs are of one build, so this only tells a broken message from a good one.
    inline constexpr uint32_t Magic = 0x3152444d; // "MDR1"

    // Files that are read, text that goes along, and what comes back.
    inline constexpr uint64_t MaxInput = 400ull * 1024 * 1024;
    inline constexpr uint32_t MaxText = 5 * 1024 * 1024;
    inline constexpr uint64_t MaxResult = 512ull * 1024 * 1024;
    inline constexpr uint32_t MaxDimension = 16384;
    inline constexpr uint32_t MaxStrings = 4096;

    enum class Op : uint32_t
    {
        // Nothing. Says that the reader is there.
        Ping,
        // A picture file to premultiplied BGRA pixels.
        Picture,
        // One page of a PDF to the same. With CountOnly only the number of pages.
        PdfPage,
        // .docx, .xlsx and .pptx to pairs of strings: a label and its text. `text` is the extension.
        Office,
        // The head of a web page to strings, in the order of WebLinks::PageHead. `text` is
        // the content type the server gave.
        PageHead,
        // A shader in GLSL to one in HLSL, both in UTF-8.
        Glsl,
        // A shader in HLSL to bytecode. `text` is the target ("ps_5_0"), and if there is no
        // input, a line break and the path of the file.
        Hlsl,
        Last = Hlsl
    };

    namespace Flags
    {
        // Picture: which formats. Without this it is any that Windows can read.
        inline constexpr uint32_t OnlyPng = 1;
        inline constexpr uint32_t OnlyCommon = 2; // PNG, JPEG, GIF, BMP
        // Picture: the pixels aren't multiplied with their alpha.
        inline constexpr uint32_t Straight = 4;
        // Picture: read every frame of an animation, to know that they can be read.
        inline constexpr uint32_t EveryFrame = 8;
        // PdfPage
        inline constexpr uint32_t CountOnly = 16;
        // `input` is a file, and otherwise shared memory.
        inline constexpr uint32_t InputIsFile = 32;
    }

    struct Request
    {
        uint32_t magic{ Magic };
        Op op{ Op::Ping };
        uint32_t flags{ 0 };
        uint32_t textLength{ 0 }; // in wchar_t, and it follows
        uint64_t input{ 0 }; // a handle in the reader
        uint64_t inputSize{ 0 };
        // More pixels than this aren't read at all.
        uint64_t maxPixels{ 0 };
        // What is larger is made smaller to fit, and keeps its shape. 0 is no limit.
        uint32_t maxWidth{ 0 };
        uint32_t maxHeight{ 0 };
        uint32_t page{ 0 };
        uint32_t unused{ 0 };
    };

    enum class Status : uint32_t
    {
        Ok,
        // It isn't what it says it is, or it is damaged. `message` may say more.
        Unreadable,
        TooLarge
    };

    struct Reply
    {
        uint32_t magic{ Magic };
        Status status{ Status::Ok };
        // Of the pixels that come.
        uint32_t width{ 0 };
        uint32_t height{ 0 };
        // Of the picture in the file.
        uint32_t fullWidth{ 0 };
        uint32_t fullHeight{ 0 };
        // Pages or frames.
        uint32_t count{ 0 };
        uint32_t messageLength{ 0 };
        uint64_t bytes{ 0 };
        // With EveryFrame: going through all frames took too long. So nobody knows whether they
        // can be read, and only the first one, which is what comes, may be shown.
        uint32_t onlyFirst{ 0 };
        uint32_t unused{ 0 };
        wchar_t message[256]{};
    };

    struct Delivery
    {
        uint32_t magic{ Magic };
        uint32_t unused{ 0 };
        uint64_t section{ 0 }; // a handle in the reader, or 0: forget about it
    };

    struct Done
    {
        uint32_t magic{ Magic };
        uint32_t written{ 0 };
    };

    constexpr bool GivesPixels(const Op op) noexcept
    {
        return op == Op::Picture || op == Op::PdfPage;
    }

    // The most that an item can turn into. For pixels that depends on what was asked for.
    constexpr uint64_t MostBytes(const Op op) noexcept
    {
        switch (op)
        {
        case Op::Picture:
        case Op::PdfPage:
            return MaxResult;
        case Op::Office:
            // A few sheets, or a megabyte of text.
            return 64 * 1024 * 1024;
        case Op::Glsl:
        case Op::Hlsl:
            return 32 * 1024 * 1024;
        case Op::PageHead:
            return 1024 * 1024;
        default:
            return 0;
        }
    }

    // Whether a reply can be believed at all. Everything after this works with its numbers.
    constexpr bool IsSensible(const Request& request, const Reply& reply) noexcept
    {
        if (reply.magic != Magic || reply.status > Status::TooLarge || reply.messageLength > std::size(reply.message) || reply.bytes > MostBytes(request.op))
        {
            return false;
        }
        if (reply.status != Status::Ok)
        {
            return reply.bytes == 0;
        }
        if (!GivesPixels(request.op))
        {
            return true;
        }
        if (request.flags & Flags::CountOnly)
        {
            return reply.bytes == 0;
        }
        if (reply.width == 0 || reply.height == 0 || reply.width > MaxDimension || reply.height > MaxDimension ||
            reply.fullWidth == 0 || reply.fullHeight == 0 || reply.fullWidth > INT32_MAX || reply.fullHeight > INT32_MAX)
        {
            return false;
        }
        if ((request.maxWidth && reply.width > request.maxWidth) || (request.maxHeight && reply.height > request.maxHeight))
        {
            return false;
        }
        const auto pixels = uint64_t{ reply.width } * reply.height;
        return (request.maxPixels == 0 || pixels <= request.maxPixels) && reply.bytes == pixels * 4;
    }

    // The size that fits into the limits with the shape kept.
    struct Size
    {
        uint32_t width{ 0 };
        uint32_t height{ 0 };
    };
    constexpr Size Fit(const uint32_t width, const uint32_t height, const uint32_t maxWidth, const uint32_t maxHeight) noexcept
    {
        uint64_t w = width;
        uint64_t h = height;
        const auto shrink = [](uint64_t& first, uint64_t& second, const uint64_t limit) {
            if (limit && first > limit)
            {
                second = second * limit / first;
                second = second ? second : 1;
                first = limit;
            }
        };
        shrink(w, h, maxWidth ? maxWidth : MaxDimension);
        shrink(h, w, maxHeight ? maxHeight : MaxDimension);
        return { static_cast<uint32_t>(w), static_cast<uint32_t>(h) };
    }

#pragma region Strings

    // Several strings as bytes: how many, and then each with its length in front.
    inline std::vector<std::byte> Pack(const std::span<const std::wstring> strings)
    {
        size_t size = sizeof(uint32_t);
        for (const auto& text : strings)
        {
            size += sizeof(uint32_t) + text.size() * sizeof(wchar_t);
        }
        std::vector<std::byte> bytes(size);
        auto at = bytes.data();
        const auto put = [&](const void* data, const size_t length) {
            if (length)
            {
                std::memcpy(at, data, length);
                at += length;
            }
        };
        const auto count = static_cast<uint32_t>(strings.size());
        put(&count, sizeof(count));
        for (const auto& text : strings)
        {
            const auto length = static_cast<uint32_t>(text.size());
            put(&length, sizeof(length));
            put(text.data(), text.size() * sizeof(wchar_t));
        }
        return bytes;
    }

    // Nothing if they aren't what Pack makes, to the last byte.
    inline std::optional<std::vector<std::wstring>> Unpack(std::span<const std::byte> bytes)
    {
        const auto take = [&](uint32_t& value) {
            if (bytes.size() < sizeof(value))
            {
                return false;
            }
            std::memcpy(&value, bytes.data(), sizeof(value));
            bytes = bytes.subspan(sizeof(value));
            return true;
        };
        uint32_t count = 0;
        if (!take(count) || count > MaxStrings)
        {
            return std::nullopt;
        }
        std::vector<std::wstring> strings;
        strings.reserve(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            uint32_t length = 0;
            if (!take(length) || length > bytes.size() / sizeof(wchar_t))
            {
                return std::nullopt;
            }
            std::wstring text(length, L'\0');
            if (length)
            {
                std::memcpy(text.data(), bytes.data(), length * sizeof(wchar_t));
            }
            bytes = bytes.subspan(length * sizeof(wchar_t));
            strings.push_back(std::move(text));
        }
        if (!bytes.empty())
        {
            return std::nullopt;
        }
        return strings;
    }

#pragma endregion
}
