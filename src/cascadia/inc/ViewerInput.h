// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a viewer pane needs to know before it touches a file: which files there is a
// viewer for, the address its page opens with, and what the page may ask for. See
// viewers/README.md for the pages. Nothing here needs a WebView2, so that it can be
// tested without one.

#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <til.h>
#include <til/string.h>
#include <til/u8u16convert.h>

namespace Microsoft::Terminal::ViewerInput
{
    // Where the pages seem to live. No machine has a name that ends in .invalid, and
    // every request is answered here.
    inline constexpr std::wstring_view Origin{ L"https://mullion-viewer.invalid/" };

    enum class Kind
    {
        None,
        Pdf,
        Model,
        Video,
        Svg,
    };

    namespace details
    {
        struct FileType
        {
            std::wstring_view extension;
            Kind kind;
            // May be a part of a model that lies beside it.
            bool part;
            std::wstring_view type;
        };

        // What is missing here is not shown, and not handed to a page either.
        inline constexpr std::array<FileType, 30> fileTypes{ {
            { L"pdf", Kind::Pdf, false, L"application/pdf" },
            { L"glb", Kind::Model, false, L"model/gltf-binary" },
            { L"gltf", Kind::Model, false, L"model/gltf+json" },
            { L"obj", Kind::Model, false, L"text/plain" },
            { L"stl", Kind::Model, false, L"model/stl" },
            { L"mp4", Kind::Video, false, L"video/mp4" },
            { L"m4v", Kind::Video, false, L"video/mp4" },
            // Said to be what it is, neither of them would be tried.
            { L"mov", Kind::Video, false, L"video/mp4" },
            { L"mkv", Kind::Video, false, L"video/webm" },
            { L"webm", Kind::Video, false, L"video/webm" },
            { L"ogv", Kind::Video, false, L"video/ogg" },
            { L"svg", Kind::Svg, false, L"image/svg+xml" },
            { L"bin", Kind::None, true, L"application/octet-stream" },
            { L"glbin", Kind::None, true, L"application/octet-stream" },
            { L"mtl", Kind::None, true, L"text/plain" },
            { L"png", Kind::None, true, L"image/png" },
            { L"jpg", Kind::None, true, L"image/jpeg" },
            { L"jpeg", Kind::None, true, L"image/jpeg" },
            { L"webp", Kind::None, true, L"image/webp" },
            { L"avif", Kind::None, true, L"image/avif" },
            { L"gif", Kind::None, true, L"image/gif" },
            { L"bmp", Kind::None, true, L"image/bmp" },
            // The pages themselves.
            { L"html", Kind::None, false, L"text/html; charset=utf-8" },
            { L"css", Kind::None, false, L"text/css; charset=utf-8" },
            { L"js", Kind::None, false, L"text/javascript; charset=utf-8" },
            { L"mjs", Kind::None, false, L"text/javascript; charset=utf-8" },
            { L"wasm", Kind::None, false, L"application/wasm" },
            { L"ttf", Kind::None, false, L"font/ttf" },
            { L"pfb", Kind::None, false, L"application/octet-stream" },
            { L"bcmap", Kind::None, false, L"application/octet-stream" },
        } };

        inline const FileType* fileTypeOf(const std::wstring_view path)
        {
            const auto name = path.substr(path.find_last_of(L"\\/") + 1);
            const auto dot = name.rfind(L'.');
            if (dot == name.npos || dot == 0)
            {
                return nullptr;
            }
            const auto extension = name.substr(dot + 1);
            const auto found = std::find_if(fileTypes.begin(), fileTypes.end(), [&](const auto& type) { return til::equals_insensitive_ascii(type.extension, extension); });
            return found == fileTypes.end() ? nullptr : &*found;
        }

        inline int hexOf(const wchar_t c) noexcept
        {
            return c >= L'0' && c <= L'9' ? c - L'0' :
                   c >= L'a' && c <= L'f' ? c - L'a' + 10 :
                   c >= L'A' && c <= L'F' ? c - L'A' + 10 :
                                            -1;
        }

        inline std::wstring escape(const std::wstring_view text)
        {
            static constexpr std::wstring_view digits{ L"0123456789ABCDEF" };
            std::wstring out;
            for (const auto byte : til::u16u8(text))
            {
                const auto c = static_cast<unsigned char>(byte);
                if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~')
                {
                    out += static_cast<wchar_t>(c);
                }
                else
                {
                    out += L'%';
                    out += digits[c >> 4];
                    out += digits[c & 15];
                }
            }
            return out;
        }

        // Nothing when it isn't text.
        inline std::optional<std::wstring> unescape(const std::wstring_view text)
        {
            std::string bytes;
            for (size_t i = 0; i < text.size(); ++i)
            {
                if (text[i] == L'%')
                {
                    const auto high = i + 2 < text.size() ? hexOf(text[i + 1]) : -1;
                    const auto low = i + 2 < text.size() ? hexOf(text[i + 2]) : -1;
                    if (high < 0 || low < 0)
                    {
                        return std::nullopt;
                    }
                    bytes += static_cast<char>(high * 16 + low);
                    i += 2;
                }
                else if (text[i] < 0x80)
                {
                    bytes += static_cast<char>(text[i]);
                }
                else
                {
                    return std::nullopt;
                }
            }
            std::wstring out;
            // What isn't UTF-8 comes back as a replacement character.
            return SUCCEEDED(til::u8u16(bytes, out)) && out.find(L'\xfffd') == out.npos ? std::optional{ std::move(out) } : std::nullopt;
        }

        // Names of files and folders, one below the other, and nothing that leads out of
        // where they start.
        inline bool staysInside(const std::wstring_view path)
        {
            for (size_t from = 0; from <= path.size();)
            {
                const auto to = std::min(path.find(L'/', from), path.size());
                const auto name = path.substr(from, to - from);
                if (name.empty() || name.back() == L'.' || name.back() == L' ' ||
                    std::any_of(name.begin(), name.end(), [](const auto c) { return c < L' ' || std::wstring_view{ L"\\:*?\"<>|" }.find(c) != std::wstring_view::npos; }))
                {
                    return false;
                }
                from = to + 1;
            }
            return true;
        }
    }

    inline Kind KindOf(const std::wstring_view path)
    {
        const auto type = details::fileTypeOf(path);
        return type ? type->kind : Kind::None;
    }

    inline std::wstring_view NameOf(const std::wstring_view path)
    {
        return path.substr(path.find_last_of(L"\\/") + 1);
    }

    // What a page is told that a file is.
    inline std::wstring_view TypeOf(const std::wstring_view path)
    {
        const auto type = details::fileTypeOf(path);
        return type ? type->type : std::wstring_view{ L"application/octet-stream" };
    }

    // What a page knows the file as. SmartScreen may look up the address of a page, and
    // what somebody's files are called is not for that.
    inline std::wstring AliasOf(const std::wstring_view file)
    {
        return L"open" + std::wstring{ file.substr(std::min(file.rfind(L'.'), file.size())) };
    }

    // A name for content that comes without one, by its media type. Empty without a viewer.
    inline std::wstring_view NameForType(const std::wstring_view type) noexcept
    {
        static constexpr std::array<std::pair<std::wstring_view, std::wstring_view>, 7> names{ {
            { L"application/pdf", L"open.pdf" },
            { L"image/svg+xml", L"open.svg" },
            { L"video/mp4", L"open.mp4" },
            { L"video/webm", L"open.webm" },
            { L"model/gltf-binary", L"open.glb" },
            { L"model/obj", L"open.obj" },
            { L"model/stl", L"open.stl" },
        } };
        const auto found = std::find_if(names.begin(), names.end(), [&](const auto& name) { return name.first == type; });
        return found == names.end() ? std::wstring_view{} : found->second;
    }

    // The page for this file, which then asks for the file. Empty without a viewer.
    inline std::wstring PageAddress(const std::wstring_view file, const bool dark)
    {
        std::wstring_view folder;
        switch (KindOf(file))
        {
        case Kind::Pdf:
            folder = L"pdf";
            break;
        case Kind::Model:
            folder = L"3d";
            break;
        case Kind::Video:
            folder = L"video";
            break;
        case Kind::Svg:
            folder = L"svg";
            break;
        default:
            return {};
        }
        std::wstring address{ Origin };
        address += L"viewers/";
        address += folder;
        address += L"/index.html?src=";
        address += details::escape(L"../../file/" + AliasOf(file));
        address += dark ? L"&theme=dark" : L"&theme=light";
        return address;
    }

    inline bool IsViewerAddress(const std::wstring_view address)
    {
        return address.starts_with(Origin);
    }

    struct Wanted
    {
        enum class From
        {
            Nowhere,
            Viewers, // `path` is below the folder with the pages
            File, // `path` is the whole path
        };
        From from{ From::Nowhere };
        std::wstring path;
    };

    // What an address asks for, while `file` is open. That is the pages, the file, and
    // for a model the parts of it that lie beside it or below.
    inline Wanted Find(std::wstring_view address, const std::wstring_view file)
    {
        if (!IsViewerAddress(address))
        {
            return {};
        }
        address.remove_prefix(Origin.size());
        address = address.substr(0, address.find_first_of(L"?#"));

        static constexpr std::wstring_view pages{ L"viewers/" }, files{ L"file/" };
        const auto fromPages = address.starts_with(pages);
        if (!fromPages && !address.starts_with(files))
        {
            return {};
        }
        auto path = details::unescape(address.substr(fromPages ? pages.size() : files.size()));
        const auto name = NameOf(file);
        if (path && !fromPages && *path == AliasOf(file))
        {
            return { Wanted::From::File, std::wstring{ file } };
        }
        if (!path || !details::staysInside(*path))
        {
            return {};
        }
        std::replace(path->begin(), path->end(), L'/', L'\\');
        if (fromPages)
        {
            return { Wanted::From::Viewers, std::move(*path) };
        }

        const auto whole = name.substr(name.rfind(L'.') + 1);
        const auto type = details::fileTypeOf(*path);
        if (type && type->part && (til::equals_insensitive_ascii(whole, L"gltf") || til::equals_insensitive_ascii(whole, L"obj")))
        {
            return { Wanted::From::File, std::wstring{ file.substr(0, file.size() - name.size()) } + *path };
        }
        return {};
    }

    struct Range
    {
        enum class Kind
        {
            Whole,
            Part,
            Outside,
        };
        Kind kind{ Kind::Whole };
        uint64_t first{ 0 };
        uint64_t size{ 0 };
    };

    // The header of the same name, for a file of this size. Several parts at once are
    // answered with all of it, which is allowed.
    inline Range ReadRange(std::wstring_view header, const uint64_t size)
    {
        const Range whole{ Range::Kind::Whole, 0, size };
        static constexpr std::wstring_view unit{ L"bytes=" };
        if (!header.starts_with(unit) || size == 0)
        {
            return whole;
        }
        header.remove_prefix(unit.size());

        const auto dash = header.find(L'-');
        if (dash == header.npos)
        {
            return whole;
        }
        const auto read = [](const std::wstring_view text) -> std::optional<uint64_t> {
            if (text.empty() || text.size() > 19 || !std::all_of(text.begin(), text.end(), [](const auto c) { return c >= L'0' && c <= L'9'; }))
            {
                return std::nullopt;
            }
            uint64_t value = 0;
            for (const auto c : text)
            {
                value = value * 10 + (c - L'0');
            }
            return value;
        };
        const auto from = header.substr(0, dash);
        const auto to = header.substr(dash + 1);
        const auto first = read(from);
        const auto last = read(to);
        if ((!from.empty() && !first) || (!to.empty() && !last) || (!first && !last) || (first && last && *last < *first))
        {
            return whole;
        }
        if (!first)
        {
            // That many from the end.
            const auto count = std::min(*last, size);
            return count ? Range{ Range::Kind::Part, size - count, count } : Range{ Range::Kind::Outside, 0, 0 };
        }
        if (*first >= size)
        {
            return { Range::Kind::Outside, 0, 0 };
        }
        const auto end = last ? std::min(*last, size - 1) : size - 1;
        return { Range::Kind::Part, *first, end - *first + 1 };
    }
}
