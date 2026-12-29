// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A glyph that a program drew itself, with the glyph protocol. See GlyphProtocol.hpp, which reads
// them, and CustomGlyphs.cpp in atlas, which draws them.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace Microsoft::Console::Render
{
    struct CustomGlyph
    {
        // As in SVG: x' = a*x + c*y + e and y' = b*x + d*y + f.
        struct Matrix
        {
            float a{ 1 };
            float b{ 0 };
            float c{ 0 };
            float d{ 1 };
            float e{ 0 };
            float f{ 0 };

            bool operator==(const Matrix&) const = default;
        };

        struct Point
        {
            float x{ 0 };
            float y{ 0 };

            bool operator==(const Point&) const = default;
        };

        enum class Verb : uint8_t
        {
            Move,
            Line,
            Quadratic,
            Cubic,
            Close,
        };

        // The last of the points is where it goes to.
        struct Segment
        {
            Verb verb{ Verb::Move };
            std::array<Point, 3> points{};
        };

        struct Color
        {
            // Of the text. Only the alpha is its own, then.
            bool foreground{ true };
            float r{ 0 };
            float g{ 0 };
            float b{ 0 };
            float alpha{ 1 };
        };

        struct Paint
        {
            enum class Kind : uint8_t
            {
                Solid,
                Linear,
                Radial,
            };

            enum class Spread : uint8_t
            {
                Pad,
                Reflect,
                Repeat,
            };

            struct Stop
            {
                float offset{ 0 };
                Color color;
            };

            Kind kind{ Kind::Solid };
            Color color;

            // Linear: from the first to the second point.
            // Radial: from the circle around the first to the one around the second.
            std::array<Point, 2> points{};
            std::array<float, 2> radii{};
            Spread spread{ Spread::Pad };
            Matrix matrix;
            std::vector<Stop> stops;
        };

        struct Layer
        {
            enum class Kind : uint8_t
            {
                Fill,
                Stroke,
                Clip,
            };

            enum class Cap : uint8_t
            {
                Round,
                Butt,
                Square,
            };

            enum class Join : uint8_t
            {
                Round,
                Bevel,
                Miter,
            };

            Kind kind{ Kind::Fill };
            bool evenOdd{ false };
            Cap cap{ Cap::Round };
            Join join{ Join::Round };
            float miterLimit{ 4 };
            float strokeWidth{ 0 };
            // How many of the layers after a clip are only drawn inside of it.
            int clipped{ 0 };
            Matrix matrix;
            Paint paint;
            std::vector<Segment> path;
        };

        enum class Fit : uint8_t
        {
            Contain,
            Cover,
            Stretch,
            Width,
            Height,
        };

        enum class Align : uint8_t
        {
            // The left, or the top.
            Start,
            Center,
            End,
            Baseline,
        };

        // Different for each registration, so that a drawn one can be told from its successor.
        uint32_t id{ 0 };
        std::vector<Layer> layers;

        // What is fitted into the cell. The y axis points down, and text sits at y = 0.
        float x{ 0 };
        float y{ 0 };
        float width{ 1 };
        float height{ 1 };
        // If not 0, this many units may be no larger than the smaller side of the cell.
        float em{ 0 };
        int cells{ 1 };
        Fit fit{ Fit::Contain };
        Align horizontal{ Align::Center };
        Align vertical{ Align::Center };
        // Top, right, bottom and left, as parts of the cell.
        std::array<float, 4> padding{};

        // Whether it has the color of the text, and whether it has any other.
        bool foreground{ false };
        bool colored{ false };

        // From its own coordinates to those of a cell of this size, whose text sits at `baseline`.
        Matrix Place(const float cellWidth, const float cellHeight, const float baseline) const noexcept
        {
            auto [top, right, bottom, left] = padding;
            if (left + right >= 1 || top + bottom >= 1)
            {
                top = right = bottom = left = 0;
            }
            const auto spaceWidth = cellWidth * (1 - left - right);
            const auto spaceHeight = cellHeight * (1 - top - bottom);
            // An outline can be a line, or nothing at all.
            constexpr auto infinity = std::numeric_limits<float>::infinity();
            const auto scaleX = width > 0 ? spaceWidth / width : infinity;
            const auto scaleY = height > 0 ? spaceHeight / height : infinity;

            auto sx = scaleX;
            auto sy = scaleY;
            switch (fit)
            {
            case Fit::Contain:
                sx = sy = std::min(scaleX, scaleY);
                if (em > 0)
                {
                    sx = sy = std::min(sx, std::min(spaceWidth, spaceHeight) / em);
                }
                break;
            case Fit::Cover:
                sx = sy = std::max(scaleX, scaleY);
                break;
            case Fit::Width:
                sx = sy = scaleX;
                break;
            case Fit::Height:
                sx = sy = scaleY;
                break;
            case Fit::Stretch:
                break;
            }
            if (!std::isfinite(sx))
            {
                sx = 1;
            }
            if (!std::isfinite(sy))
            {
                sy = 1;
            }

            const auto place = [](const Align align, const float start, const float space, const float size) {
                return align == Align::Start ? start :
                       align == Align::End   ? start + space - size :
                                               start + (space - size) / 2;
            };
            Matrix result;
            result.a = sx;
            result.d = sy;
            result.e = place(horizontal, cellWidth * left, spaceWidth, width * sx) - x * sx;
            result.f = vertical == Align::Baseline ? baseline : place(vertical, cellHeight * top, spaceHeight, height * sy) - y * sy;
            return result;
        }
    };

    // All that a terminal has at one time.
    struct CustomGlyphs
    {
        static constexpr char32_t First = 0x100000;
        static constexpr char32_t Last = 0x1003ff;

        std::array<std::shared_ptr<const CustomGlyph>, Last - First + 1> glyphs;

        static constexpr bool Contains(const char32_t ch) noexcept
        {
            return ch >= First && ch <= Last;
        }

        const CustomGlyph* Find(const char32_t ch) const noexcept
        {
            return Contains(ch) ? glyphs[ch - First].get() : nullptr;
        }
    };

    // Which color a gradient has where. Direct2D has gradients of its own, but not ones that begin at
    // a circle, and a cell has few enough pixels to work out each.
    class CustomGlyphGradient
    {
    public:
        // The matrix goes from the coordinates of the paint to those of the points.
        CustomGlyphGradient(const CustomGlyph::Paint& paint, const CustomGlyph::Matrix& matrix, const std::array<float, 3>& foreground) :
            _paint{ paint },
            _dx{ paint.points[1].x - paint.points[0].x },
            _dy{ paint.points[1].y - paint.points[0].y },
            _dr{ paint.radii[1] - paint.radii[0] }
        {
            const auto determinant = static_cast<double>(matrix.a) * matrix.d - static_cast<double>(matrix.b) * matrix.c;
            const auto inverse = determinant != 0 ? 1 / determinant : 0;
            _a = matrix.d * inverse;
            _b = -matrix.b * inverse;
            _c = -matrix.c * inverse;
            _d = matrix.a * inverse;
            _e = matrix.e;
            _f = matrix.f;

            _stops.reserve(paint.stops.size());
            for (const auto& [offset, color] : paint.stops)
            {
                _stops.push_back({ offset,
                                   { color.foreground ? foreground[0] : color.r,
                                     color.foreground ? foreground[1] : color.g,
                                     color.foreground ? foreground[2] : color.b,
                                     color.alpha } });
            }
        }

        // Red, green, blue and alpha. The alpha isn't in the colors yet.
        std::array<float, 4> At(const double pointX, const double pointY) const noexcept
        {
            const auto x = _a * (pointX - _e) + _c * (pointY - _f) - _paint.points[0].x;
            const auto y = _b * (pointX - _e) + _d * (pointY - _f) - _paint.points[0].y;
            const auto radial = _paint.kind == CustomGlyph::Paint::Kind::Radial;
            const auto length = _dx * _dx + _dy * _dy;
            double t;

            if (length == 0 && (!radial || _dr == 0))
            {
                // It has no extent.
                return _stops.back().color;
            }
            if (!radial)
            {
                t = (x * _dx + y * _dy) / length;
            }
            else
            {
                // The largest t whose circle, with a radius that isn't negative, goes through the point.
                const double r0 = _paint.radii[0];
                const auto a = length - _dr * _dr;
                const auto b = x * _dx + y * _dy + r0 * _dr;
                const auto c = x * x + y * y - r0 * r0;
                if (std::abs(a) <= 1e-9 * (length + _dr * _dr))
                {
                    t = c / (2 * b);
                    if (!(r0 + t * _dr >= 0))
                    {
                        return {};
                    }
                }
                else
                {
                    const auto discriminant = b * b - a * c;
                    if (!(discriminant >= 0))
                    {
                        return {};
                    }
                    const auto root = std::sqrt(discriminant);
                    const auto t1 = (b + root) / a;
                    const auto t2 = (b - root) / a;
                    t = std::max(t1, t2);
                    if (!(r0 + t * _dr >= 0))
                    {
                        t = std::min(t1, t2);
                        if (!(r0 + t * _dr >= 0))
                        {
                            return {};
                        }
                    }
                }
            }
            if (!std::isfinite(t))
            {
                return {};
            }

            switch (_paint.spread)
            {
            case CustomGlyph::Paint::Spread::Repeat:
                t -= std::floor(t);
                break;
            case CustomGlyph::Paint::Spread::Reflect:
                t = std::abs(t - 2 * std::floor(t / 2 + 0.5));
                break;
            default:
                break;
            }

            const auto next = std::ranges::upper_bound(_stops, t, {}, &Stop::offset);
            if (next == _stops.begin())
            {
                return next->color;
            }
            const auto& before = *std::prev(next);
            if (next == _stops.end())
            {
                return before.color;
            }
            const auto part = static_cast<float>((t - before.offset) / (next->offset - before.offset));
            std::array<float, 4> color{};
            for (size_t i = 0; i < color.size(); ++i)
            {
                color[i] = before.color[i] + (next->color[i] - before.color[i]) * part;
            }
            return color;
        }

    private:
        struct Stop
        {
            double offset;
            std::array<float, 4> color;
        };

        const CustomGlyph::Paint& _paint;
        std::vector<Stop> _stops;
        double _a, _b, _c, _d, _e, _f;
        double _dx, _dy, _dr;
    };
}
