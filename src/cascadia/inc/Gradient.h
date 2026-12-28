// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The points of a gradient background, as they are written in settings.json:
// "#7a3cff 20% 30% 60%" is a color, how far it is from the left and from the
// top, and how far it reaches.

#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cwchar>
#include <optional>
#include <string>
#include <string_view>

namespace Gradient
{
    struct Point
    {
        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        uint8_t a = 255;
        // In percent. The size is one of the longer side of the pane.
        double x = 50;
        double y = 50;
        double size = 60;

        bool operator==(const Point&) const = default;
    };

    // More than these can't be told apart, and each is one more layer to blend.
    inline constexpr size_t MaxPoints = 12;
    inline constexpr double MinSize = 5;
    inline constexpr double MaxSize = 200;

    namespace details
    {
        inline std::optional<uint32_t> Hex(const std::wstring_view text) noexcept
        {
            uint32_t value = 0;
            for (const auto ch : text)
            {
                value <<= 4;
                if (ch >= L'0' && ch <= L'9')
                {
                    value += ch - L'0';
                }
                else if (ch >= L'a' && ch <= L'f')
                {
                    value += ch - L'a' + 10;
                }
                else if (ch >= L'A' && ch <= L'F')
                {
                    value += ch - L'A' + 10;
                }
                else
                {
                    return std::nullopt;
                }
            }
            return value;
        }

        inline std::wstring_view NextWord(std::wstring_view& text) noexcept
        {
            text.remove_prefix(std::min(text.find_first_not_of(L" \t,"), text.size()));
            const auto end = std::min(text.find_first_of(L" \t,"), text.size());
            const auto word = text.substr(0, end);
            text.remove_prefix(end);
            return word;
        }

        inline std::optional<double> Percent(std::wstring_view word)
        {
            if (word.ends_with(L'%'))
            {
                word.remove_suffix(1);
            }
            std::string narrow;
            for (const auto ch : word)
            {
                if ((ch < L'0' || ch > L'9') && ch != L'.' && ch != L'-')
                {
                    return std::nullopt;
                }
                narrow.push_back(static_cast<char>(ch));
            }
            double value = 0;
            const auto end = narrow.data() + narrow.size();
            const auto result = std::from_chars(narrow.data(), end, value);
            if (narrow.empty() || result.ec != std::errc{} || result.ptr != end)
            {
                return std::nullopt;
            }
            return value;
        }
    }

    inline std::optional<Point> Parse(std::wstring_view text)
    {
        auto color = details::NextWord(text);
        if (!color.starts_with(L'#'))
        {
            return std::nullopt;
        }
        color.remove_prefix(1);
        const auto value = details::Hex(color);
        if (!value)
        {
            return std::nullopt;
        }

        Point point;
        if (color.size() == 3)
        {
            point.r = static_cast<uint8_t>((*value >> 8 & 15) * 17);
            point.g = static_cast<uint8_t>((*value >> 4 & 15) * 17);
            point.b = static_cast<uint8_t>((*value & 15) * 17);
        }
        else if (color.size() == 6 || color.size() == 8)
        {
            const auto rgba = color.size() == 8 ? *value : *value << 8 | 255;
            point.r = static_cast<uint8_t>(rgba >> 24);
            point.g = static_cast<uint8_t>(rgba >> 16);
            point.b = static_cast<uint8_t>(rgba >> 8);
            point.a = static_cast<uint8_t>(rgba);
        }
        else
        {
            return std::nullopt;
        }

        for (const auto member : { &Point::x, &Point::y, &Point::size })
        {
            const auto word = details::NextWord(text);
            if (word.empty())
            {
                // What isn't there keeps its usual value.
                break;
            }
            const auto percent = details::Percent(word);
            if (!percent)
            {
                return std::nullopt;
            }
            point.*member = *percent;
        }
        if (!details::NextWord(text).empty())
        {
            return std::nullopt;
        }

        // A point may be outside the pane and still reach into it.
        point.x = std::clamp(point.x, -100.0, 200.0);
        point.y = std::clamp(point.y, -100.0, 200.0);
        point.size = std::clamp(point.size, MinSize, MaxSize);
        return point;
    }

    inline std::wstring Format(const Point& point)
    {
        wchar_t buffer[64];
        const auto percent = [](const double value) { return static_cast<int>(value < 0 ? value - 0.5 : value + 0.5); };
        const auto length = point.a == 255 ?
                                swprintf(&buffer[0], 64, L"#%02x%02x%02x %d%% %d%% %d%%", point.r, point.g, point.b, percent(point.x), percent(point.y), percent(point.size)) :
                                swprintf(&buffer[0], 64, L"#%02x%02x%02x%02x %d%% %d%% %d%%", point.r, point.g, point.b, point.a, percent(point.x), percent(point.y), percent(point.size));
        return { &buffer[0], static_cast<size_t>(std::max(length, 0)) };
    }
}
