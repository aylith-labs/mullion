// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// How many pixels wide and high a picture or video is, from its first bytes. A
// picture is not decoded for this: a file of a few kilobytes can claim to be
// billions of pixels, and a card only wants the numbers.

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <span>
#include <string_view>

namespace Microsoft::Terminal::PictureSize
{
    enum class Format
    {
        Unknown,
        Png,
        Jpeg,
        Gif,
        Bmp,
        Webp,
        Icon,
        Mp4
    };

    struct Result
    {
        Format format{ Format::Unknown };
        uint32_t width{ 0 };
        uint32_t height{ 0 };
    };

    // Reads up to buffer.size() bytes at an offset, and says how many there were.
    using Reader = std::function<size_t(uint64_t offset, std::span<uint8_t> buffer)>;

    namespace details
    {
        inline uint32_t Big16(const uint8_t* p) { return p[0] << 8 | p[1]; }
        inline uint32_t Little16(const uint8_t* p) { return p[1] << 8 | p[0]; }
        inline uint32_t Big32(const uint8_t* p) { return Big16(p) << 16 | Big16(p + 2); }
        inline uint32_t Little32(const uint8_t* p) { return Little16(p + 2) << 16 | Little16(p); }
        inline uint32_t Little24(const uint8_t* p) { return p[2] << 16 | Little16(p); }
        inline bool Is(const uint8_t* p, const std::string_view text) { return std::memcmp(p, text.data(), text.size()) == 0; }

        // A phone held sideways writes the picture unturned and says so in here.
        inline bool SidewaysExif(const Reader& read, const uint64_t offset, const uint32_t length)
        {
            uint8_t head[14];
            if (length < 14 || read(offset, head) < 14 || !Is(head, std::string_view{ "Exif\0\0", 6 }))
            {
                return false;
            }
            const auto little = head[6] == 'I';
            const auto u16 = [&](const uint8_t* p) { return little ? Little16(p) : Big16(p); };
            const auto u32 = [&](const uint8_t* p) { return little ? Little32(p) : Big32(p); };
            const auto table = u32(head + 10);
            if (table > length)
            {
                return false;
            }
            uint8_t count[2];
            if (read(offset + 6 + table, count) < 2)
            {
                return false;
            }
            for (uint32_t i = 0; i < std::min(u16(count), 64u); ++i)
            {
                uint8_t entry[12];
                if (read(offset + 6 + table + 2 + i * 12ull, entry) < 12)
                {
                    return false;
                }
                if (u16(entry) == 0x0112)
                {
                    const auto turn = u16(entry + 8);
                    return turn >= 5 && turn <= 8;
                }
            }
            return false;
        }

        inline Result Jpeg(const Reader& read)
        {
            Result result{ Format::Jpeg };
            auto sideways = false;
            uint64_t at = 2;
            for (auto i = 0; i < 512; ++i)
            {
                uint8_t marker[9]{};
                const auto got = read(at, marker);
                if (got < 4 || marker[0] != 0xff)
                {
                    break;
                }
                const auto kind = marker[1];
                if (kind == 0xff)
                {
                    ++at; // padding
                    continue;
                }
                if (kind == 0x01 || (kind >= 0xd0 && kind <= 0xd8))
                {
                    at += 2;
                    continue;
                }
                if (kind == 0xd9 || kind == 0xda)
                {
                    break; // the picture itself: a size would have come before it
                }
                const auto length = Big16(marker + 2);
                if (length < 2)
                {
                    break;
                }
                if (kind == 0xe1 && !sideways)
                {
                    sideways = SidewaysExif(read, at + 4, length - 2);
                }
                if (kind >= 0xc0 && kind <= 0xcf && kind != 0xc4 && kind != 0xc8 && kind != 0xcc)
                {
                    if (got == 9)
                    {
                        result.height = Big16(marker + 5);
                        result.width = Big16(marker + 7);
                        if (sideways)
                        {
                            std::swap(result.width, result.height);
                        }
                    }
                    break;
                }
                at += 2ull + length;
            }
            return result;
        }

        // The largest image in the file. The list at its start holds sizes too, but
        // whoever decodes an image goes by what the image says.
        inline Result Icon(const Reader& read, const uint32_t count)
        {
            Result result{ Format::Icon };
            if (count > 256)
            {
                return result;
            }
            for (uint32_t i = 0; i < count; ++i)
            {
                uint8_t entry[16]{};
                if (read(6 + i * 16ull, entry) < 16)
                {
                    break;
                }
                result.width = std::max(result.width, entry[0] ? entry[0] : 256u);
                result.height = std::max(result.height, entry[1] ? entry[1] : 256u);

                uint8_t image[24]{};
                if (read(Little32(entry + 12), image) < 24)
                {
                    continue;
                }
                if (Is(image, "\x89PNG\r\n\x1a\n"))
                {
                    if (!Is(image + 12, "IHDR"))
                    {
                        // Something else comes first, so its size is not here. Decoders
                        // read on until they find it.
                        return { Format::Icon };
                    }
                    result.width = std::max(result.width, Big32(image + 16));
                    result.height = std::max(result.height, Big32(image + 20));
                    continue;
                }
                // A bitmap, with a mask of the same size below the picture.
                const auto old = Little32(image) == 12;
                const auto height = old ? Little16(image + 6) : Little32(image + 8);
                result.width = std::max(result.width, old ? Little16(image + 4) : Little32(image + 4));
                result.height = std::max(result.height, (height > 0x80000000u ? 0u - height : height) / 2);
            }
            return result;
        }

        // The screen of a GIF, or a frame that reaches beyond it. Nothing when there are
        // too many frames to play, or when this is not how a GIF goes on.
        inline Result GifFrames(const std::span<const uint8_t> bytes, Result result)
        {
            constexpr auto MaxBlocks = 1000; // a frame mostly has two
            const auto table = [](const uint8_t flags) -> size_t { return flags & 0x80 ? size_t{ 3 } << ((flags & 7) + 1) : 0; };
            auto blocks = 0;
            auto at = 13 + table(bytes.size() > 10 ? bytes[10] : uint8_t{ 0 });
            while (at < bytes.size() && bytes[at] != 0x3b)
            {
                const auto kind = bytes[at++];
                if (kind == 0)
                {
                    continue; // padding
                }
                if (kind == 0x2c)
                {
                    if (bytes.size() - at < 9)
                    {
                        break;
                    }
                    const auto frame = bytes.data() + at;
                    result.width = std::max(result.width, Little16(frame) + Little16(frame + 4));
                    result.height = std::max(result.height, Little16(frame + 2) + Little16(frame + 6));
                    at += 9 + table(frame[8]);
                }
                if ((kind != 0x2c && kind != 0x21) || ++blocks > MaxBlocks)
                {
                    return { Format::Gif };
                }
                ++at; // the size of a code, or the kind of extension
                while (at < bytes.size() && bytes[at] != 0)
                {
                    at += size_t{ 1 } + bytes[at];
                }
                ++at;
            }
            return result;
        }

        // The largest track in a list of boxes. Only headers are read, so where the
        // file keeps its index makes no difference.
        inline void Mp4(const Reader& read, uint64_t at, const uint64_t end, const int depth, int& budget, Result& result)
        {
            while (at + 8 <= end && budget-- > 0)
            {
                uint8_t head[16]{};
                const auto got = read(at, head);
                if (got < 8)
                {
                    return;
                }
                uint64_t size = Big32(head);
                uint64_t header = 8;
                if (size == 1 && got == 16)
                {
                    size = static_cast<uint64_t>(Big32(head + 8)) << 32 | Big32(head + 12);
                    header = 16;
                }
                else if (size == 0)
                {
                    size = end - at;
                }
                if (size < header || size > end - at)
                {
                    return;
                }
                if (depth < 3 && (Is(head + 4, "moov") || Is(head + 4, "trak")))
                {
                    Mp4(read, at + header, at + size, depth + 1, budget, result);
                    if (depth == 0)
                    {
                        return;
                    }
                }
                else if (depth == 2 && Is(head + 4, "tkhd"))
                {
                    uint8_t version[1]{};
                    uint8_t matrixAndSize[44]{};
                    if (read(at + header, version) == 1 && read(at + header + (version[0] == 1 ? 52 : 40), matrixAndSize) == 44)
                    {
                        auto width = Big32(matrixAndSize + 36) >> 16;
                        auto height = Big32(matrixAndSize + 40) >> 16;
                        // A quarter turn has nothing on the diagonal.
                        if (Big32(matrixAndSize) == 0 && Big32(matrixAndSize + 4) != 0)
                        {
                            std::swap(width, height);
                        }
                        if (static_cast<uint64_t>(width) * height > static_cast<uint64_t>(result.width) * result.height)
                        {
                            result.width = width;
                            result.height = height;
                        }
                    }
                }
                at += size;
            }
        }
    }

    inline Result Read(const Reader& read, const uint64_t length = UINT64_MAX)
    {
        using namespace details;
        uint8_t head[32]{};
        const auto got = read(0, head);
        if (got >= 24 && Is(head, "\x89PNG\r\n\x1a\n") && Is(head + 12, "IHDR"))
        {
            return { Format::Png, Big32(head + 16), Big32(head + 20) };
        }
        if (got >= 10 && (Is(head, "GIF87a") || Is(head, "GIF89a")))
        {
            return { Format::Gif, Little16(head + 6), Little16(head + 8) };
        }
        if (got >= 4 && head[0] == 0xff && head[1] == 0xd8 && head[2] == 0xff)
        {
            return Jpeg(read);
        }
        if (got >= 26 && Is(head, "BM"))
        {
            if (Little32(head + 14) == 12)
            {
                return { Format::Bmp, Little16(head + 18), Little16(head + 20) };
            }
            const auto height = Little32(head + 22);
            return { Format::Bmp, Little32(head + 18), height > 0x80000000u ? 0u - height : height };
        }
        if (got >= 30 && Is(head, "RIFF") && Is(head + 8, "WEBP"))
        {
            if (Is(head + 12, "VP8X"))
            {
                return { Format::Webp, Little24(head + 24) + 1, Little24(head + 27) + 1 };
            }
            if (Is(head + 12, "VP8L") && head[20] == 0x2f)
            {
                const auto bits = Little32(head + 21);
                return { Format::Webp, (bits & 0x3fff) + 1, ((bits >> 14) & 0x3fff) + 1 };
            }
            if (Is(head + 12, "VP8 ") && head[23] == 0x9d && head[24] == 0x01 && head[25] == 0x2a)
            {
                return { Format::Webp, Little16(head + 26) & 0x3fff, Little16(head + 28) & 0x3fff };
            }
            return { Format::Webp };
        }
        if (got >= 22 && Little32(head) == 0x00010000 && Little16(head + 4) > 0 && head[9] == 0)
        {
            return Icon(read, Little16(head + 4));
        }
        if (got >= 12 && Is(head + 4, "ftyp"))
        {
            Result result{ Format::Mp4 };
            auto budget = 256;
            Mp4(read, 0, length, 0, budget, result);
            return result;
        }
        return {};
    }

    // For a picture from a stranger, before it goes to a decoder: also looks at every
    // frame of a GIF, which would take many reads of a file.
    inline Result Read(const std::span<const uint8_t> bytes)
    {
        const auto result = Read([&](const uint64_t offset, const std::span<uint8_t> buffer) -> size_t {
            if (offset >= bytes.size())
            {
                return 0;
            }
            const auto count = std::min<size_t>(buffer.size(), bytes.size() - static_cast<size_t>(offset));
            std::memcpy(buffer.data(), bytes.data() + offset, count);
            return count;
        },
                                 bytes.size());
        return result.format == Format::Gif ? details::GifFrames(bytes, result) : result;
    }
}
