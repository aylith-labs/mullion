// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"
#include "GlyphProtocol.hpp"

#include <charconv>
#include <span>

using namespace Microsoft::Console::VirtualTerminal;
using Microsoft::Console::Render::CustomGlyph;
using Microsoft::Console::Render::CustomGlyphs;

namespace
{
    using Color = CustomGlyph::Color;
    using Layer = CustomGlyph::Layer;
    using Matrix = CustomGlyph::Matrix;
    using Paint = CustomGlyph::Paint;
    using Point = CustomGlyph::Point;
    using Segment = CustomGlyph::Segment;
    using Verb = CustomGlyph::Verb;

    // Why a glyph isn't accepted, in the words of the protocol.
    struct Refused
    {
        const char* reason;
    };
    constexpr Refused Malformed{ "malformed_payload" };
    constexpr Refused TooLarge{ "outline_too_large" };

    std::string_view NextField(std::string_view& text, const char separator) noexcept
    {
        const auto end = std::min(text.size(), text.find(separator));
        const auto field = text.substr(0, end);
        text.remove_prefix(std::min(text.size(), end + 1));
        return field;
    }

    std::optional<char32_t> ParseHex(const std::string_view text) noexcept
    {
        uint32_t value = 0;
        const auto end = text.data() + text.size();
        const auto [at, error] = std::from_chars(text.data(), end, value, 16);
        return error == std::errc{} && at == end && !text.empty() ? std::optional<char32_t>{ value } : std::nullopt;
    }

    std::string ToHex(const char32_t value)
    {
        char buffer[8];
        const auto [end, error] = std::to_chars(std::begin(buffer), std::end(buffer), static_cast<uint32_t>(value), 16);
        return { std::begin(buffer), end };
    }

    // The value of a key, if it is there.
    std::optional<std::string_view> FindKey(std::string_view keys, const std::string_view name) noexcept
    {
        while (!keys.empty())
        {
            auto value = NextField(keys, ';');
            if (NextField(value, '=') == name)
            {
                return value;
            }
        }
        return std::nullopt;
    }

    // Reads the numbers and names of a payload one after the other.
    class Reader
    {
    public:
        explicit Reader(const std::string_view text) noexcept :
            _text{ text }
        {
        }

        bool AtEnd() const noexcept
        {
            return _text.empty();
        }

        void SkipSpaces() noexcept
        {
            _text.remove_prefix(std::min(_text.size(), _text.find_first_not_of(' ')));
        }

        // What may be between two numbers.
        void SkipSeparator() noexcept
        {
            SkipSpaces();
            if (Take(','))
            {
                SkipSpaces();
            }
        }

        char Peek() const noexcept
        {
            return _text.empty() ? '\0' : _text.front();
        }

        bool Take(const char ch) noexcept
        {
            if (Peek() != ch)
            {
                return false;
            }
            _text.remove_prefix(1);
            return true;
        }

        bool Take(const std::string_view word) noexcept
        {
            if (!_text.starts_with(word))
            {
                return false;
            }
            _text.remove_prefix(word.size());
            return true;
        }

        void Expect(const char ch)
        {
            if (!Take(ch))
            {
                throw Malformed;
            }
        }

        bool AtNumber() const noexcept
        {
            const auto ch = Peek();
            return (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' || ch == '.';
        }

        float Number()
        {
            // The grammar of SVG, which isn't quite the one of from_chars.
            size_t length = 0;
            const auto digits = [&]() {
                const auto begin = length;
                while (length < _text.size() && _text[length] >= '0' && _text[length] <= '9')
                {
                    ++length;
                }
                return length != begin;
            };
            if (length < _text.size() && (_text[length] == '+' || _text[length] == '-'))
            {
                ++length;
            }
            const auto whole = digits();
            if (length < _text.size() && _text[length] == '.')
            {
                ++length;
                if (!digits())
                {
                    throw Malformed;
                }
            }
            else if (!whole)
            {
                throw Malformed;
            }
            // How far the point moves, but no further than any number that fits could need.
            auto exponent = 0;
            const auto mantissa = _text.substr(0, length);
            if (length < _text.size() && (_text[length] == 'e' || _text[length] == 'E'))
            {
                const auto before = length++;
                const auto negative = length < _text.size() && _text[length] == '-';
                if (negative || (length < _text.size() && _text[length] == '+'))
                {
                    ++length;
                }
                const auto begin = length;
                if (digits())
                {
                    for (const auto ch : _text.substr(begin, length - begin))
                    {
                        exponent = std::min(100'000, exponent * 10 + (ch - '0'));
                    }
                    exponent = negative ? -exponent : exponent;
                }
                else
                {
                    length = before;
                }
            }

            auto number = _text.substr(0, length);
            _text.remove_prefix(length);
            if (number.front() == '+')
            {
                number.remove_prefix(1);
            }

            float value = 0;
            const auto [_, error] = std::from_chars(number.data(), number.data() + number.size(), value);
            if (error == std::errc::result_out_of_range)
            {
                // Too large, or too small to be anything but 0. The first digit that counts tells.
                const auto point = static_cast<int>(std::min(mantissa.size(), mantissa.find('.')));
                const auto first = static_cast<int>(mantissa.find_first_of("123456789"));
                if (point - first + exponent > 0)
                {
                    throw TooLarge;
                }
                return 0;
            }
            return value;
        }

        // A number that follows another one.
        float NextNumber()
        {
            SkipSeparator();
            return Number();
        }

        bool Flag()
        {
            SkipSeparator();
            if (Take('1'))
            {
                return true;
            }
            Expect('0');
            return false;
        }

    private:
        std::string_view _text;
    };

    float ParseNumber(const std::string_view text)
    {
        Reader reader{ text };
        const auto value = reader.Number();
        if (!reader.AtEnd())
        {
            throw Malformed;
        }
        return value;
    }

    Point Transform(const Matrix& m, const Point p) noexcept
    {
        return { m.a * p.x + m.c * p.y + m.e, m.b * p.x + m.d * p.y + m.f };
    }

    // By how much a matrix stretches at most, and at least.
    std::pair<double, double> Stretch(const Matrix& m) noexcept
    {
        const auto a = static_cast<double>(m.a);
        const auto b = static_cast<double>(m.b);
        const auto c = static_cast<double>(m.c);
        const auto d = static_cast<double>(m.d);
        const auto sum = std::hypot(a + d, b - c);
        const auto difference = std::hypot(a - d, b + c);
        const auto most = (sum + difference) / 2;
        return { most, most > 0 ? std::abs(a * d - b * c) / most : 0 };
    }

    // The six numbers after the m.
    Matrix ParseMatrix(Reader& reader)
    {
        Matrix m;
        for (const auto value : { &m.a, &m.b, &m.c, &m.d, &m.e, &m.f })
        {
            *value = reader.NextNumber();
        }
        const auto [most, least] = Stretch(m);
        if (!(most <= 4096 && least >= 1.0 / 4096))
        {
            throw Malformed;
        }
        return m;
    }

    Color ParseSolid(Reader& reader)
    {
        Color color;
        if (reader.Take("fg"))
        {
            if (reader.Take('@'))
            {
                color.alpha = reader.Number();
                if (color.alpha < 0 || color.alpha > 1)
                {
                    throw Malformed;
                }
            }
            return color;
        }

        reader.Expect('#');
        std::array<float, 4> parts{ 0, 0, 0, 1 };
        size_t count = 0;
        for (; count < parts.size(); ++count)
        {
            const auto digit = [&]() -> int {
                const auto ch = reader.Peek();
                const auto value = ch >= '0' && ch <= '9' ? ch - '0' :
                                   ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 :
                                   ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 :
                                                            -1;
                if (value >= 0)
                {
                    reader.Take(ch);
                }
                return value;
            };
            const auto high = digit();
            if (high < 0)
            {
                break;
            }
            const auto low = digit();
            if (low < 0)
            {
                throw Malformed;
            }
            parts[count] = static_cast<float>(high * 16 + low) / 255.0f;
        }
        if (count < 3)
        {
            throw Malformed;
        }
        color.foreground = false;
        color.r = parts[0];
        color.g = parts[1];
        color.b = parts[2];
        color.alpha = parts[3];
        return color;
    }

    Paint ParsePaint(Reader& reader)
    {
        Paint paint;
        const auto linear = reader.Take("lin(");
        if (!linear && !reader.Take("rad("))
        {
            paint.color = ParseSolid(reader);
            return paint;
        }

        paint.kind = linear ? Paint::Kind::Linear : Paint::Kind::Radial;
        for (size_t i = 0; i < 2; ++i)
        {
            paint.points[i].x = reader.NextNumber();
            paint.points[i].y = reader.NextNumber();
            if (!linear)
            {
                paint.radii[i] = reader.NextNumber();
                if (paint.radii[i] < 0)
                {
                    throw Malformed;
                }
            }
        }

        reader.SkipSpaces();
        if (reader.Take("reflect"))
        {
            paint.spread = Paint::Spread::Reflect;
        }
        else if (reader.Take("repeat"))
        {
            paint.spread = Paint::Spread::Repeat;
        }
        else
        {
            reader.Take("pad");
        }
        reader.SkipSpaces();
        if (reader.Take('m'))
        {
            paint.matrix = ParseMatrix(reader);
            reader.SkipSpaces();
        }

        while (reader.Take('/'))
        {
            reader.SkipSpaces();
            auto& stop = paint.stops.emplace_back();
            stop.offset = reader.Number();
            if (stop.offset < 0 || stop.offset > 1 || (paint.stops.size() > 1 && stop.offset < paint.stops[paint.stops.size() - 2].offset))
            {
                throw Malformed;
            }
            if (paint.stops.size() > 16)
            {
                throw TooLarge;
            }
            if (reader.Peek() != ' ')
            {
                throw Malformed;
            }
            reader.SkipSpaces();
            stop.color = ParseSolid(reader);
            reader.SkipSpaces();
        }
        reader.Expect(')');
        if (paint.stops.size() < 2)
        {
            throw Malformed;
        }
        return paint;
    }

    // Collects the segments of a path, and counts what they take.
    class PathBuilder
    {
    public:
        struct Limits
        {
            // The box that all points have to be in.
            float left;
            float top;
            float right;
            float bottom;
            // What is left for all layers together.
            int segments;
            double length;
        };

        PathBuilder(Limits& limits, Layer& layer) noexcept :
            _limits{ limits },
            _layer{ layer },
            _strokeWidth{ layer.kind == Layer::Kind::Stroke ? layer.strokeWidth * Stretch(layer.matrix).first : 0.0 }
        {
        }

        Point Current() const noexcept
        {
            return _current;
        }

        void MoveTo(const Point p)
        {
            _begin = _current = p;
            _open = true;
            _add({ Verb::Move, { p } }, p, {});
        }

        void LineTo(const Point p)
        {
            _reopen();
            _add({ Verb::Line, { p } }, _current, { &p, 1 });
            _current = p;
        }

        void QuadraticTo(const Point c, const Point p)
        {
            _reopen();
            const std::array points{ c, p };
            _add({ Verb::Quadratic, { c, p } }, _current, points);
            _current = p;
        }

        void CubicTo(const Point c1, const Point c2, const Point p)
        {
            _reopen();
            const std::array points{ c1, c2, p };
            _add({ Verb::Cubic, { c1, c2, p } }, _current, points);
            _current = p;
        }

        void Close()
        {
            if (_open)
            {
                _add({ Verb::Close, {} }, _current, { &_begin, 1 });
                _current = _begin;
                _open = false;
            }
        }

        // An arc of an ellipse, as a curve for each quarter of it. From the notes on the
        // implementation of arcs in SVG 2, B.2.4 and B.2.5.
        void ArcTo(float radiusX, float radiusY, const float degrees, const bool large, const bool sweep, const Point p)
        {
            const auto from = _current;
            if (from == p)
            {
                return;
            }
            double rx = std::abs(radiusX);
            double ry = std::abs(radiusY);
            if (rx == 0 || ry == 0)
            {
                LineTo(p);
                return;
            }

            constexpr auto pi = 3.14159265358979323846;
            const auto angle = std::fmod(static_cast<double>(degrees), 360.0) * pi / 180;
            const auto cosine = std::cos(angle);
            const auto sine = std::sin(angle);
            const auto halfX = (static_cast<double>(from.x) - p.x) / 2;
            const auto halfY = (static_cast<double>(from.y) - p.y) / 2;
            const auto x1 = cosine * halfX + sine * halfY;
            const auto y1 = -sine * halfX + cosine * halfY;

            const auto needed = (x1 / rx) * (x1 / rx) + (y1 / ry) * (y1 / ry);
            if (needed > 1)
            {
                rx *= std::sqrt(needed);
                ry *= std::sqrt(needed);
            }

            const auto u = x1 / rx;
            const auto v = y1 / ry;
            const auto distance = u * u + v * v;
            const auto factor = (large == sweep ? -1 : 1) * std::sqrt(std::max(0.0, 1 / distance - 1));
            // The center, where the ellipse is a circle with a radius of 1.
            const auto cu = factor * v;
            const auto cv = -factor * u;
            const auto start = std::atan2(v - cv, u - cu);
            auto turn = std::atan2(-v - cv, -u - cu) - start;
            if (sweep && turn < 0)
            {
                turn += 2 * pi;
            }
            else if (!sweep && turn > 0)
            {
                turn -= 2 * pi;
            }

            const auto centerX = (static_cast<double>(from.x) + p.x) / 2;
            const auto centerY = (static_cast<double>(from.y) + p.y) / 2;
            const auto toPoint = [&](const double s, const double t) {
                const auto x = (s + cu) * rx;
                const auto y = (t + cv) * ry;
                return Point{ static_cast<float>(cosine * x - sine * y + centerX), static_cast<float>(sine * x + cosine * y + centerY) };
            };

            const auto count = std::clamp(static_cast<int>(std::ceil(std::abs(turn) / (pi / 2) - 1e-6)), 1, 4);
            const auto step = turn / count;
            const auto handle = 4.0 / 3.0 * std::tan(step / 4);
            for (auto i = 0; i < count; ++i)
            {
                const auto a = start + step * i;
                const auto b = a + step;
                const auto c1 = toPoint(std::cos(a) - handle * std::sin(a), std::sin(a) + handle * std::cos(a));
                const auto c2 = toPoint(std::cos(b) + handle * std::sin(b), std::sin(b) - handle * std::cos(b));
                CubicTo(c1, c2, i + 1 == count ? p : toPoint(std::cos(b), std::sin(b)));
            }
        }

    private:
        void _reopen()
        {
            if (!_open)
            {
                MoveTo(_current);
            }
        }

        void _add(const Segment& segment, const Point from, const std::span<const Point> points)
        {
            if (--_limits.segments < 0)
            {
                throw TooLarge;
            }
            auto last = _check(from);
            auto length = _strokeWidth;
            for (const auto& point : points)
            {
                const auto next = _check(point);
                length += std::hypot(static_cast<double>(next.x) - last.x, static_cast<double>(next.y) - last.y);
                last = next;
            }
            _limits.length -= length;
            if (!(_limits.length >= 0))
            {
                throw TooLarge;
            }
            _layer.path.emplace_back(segment);
        }

        Point _check(const Point point) const
        {
            const auto p = Transform(_layer.matrix, point);
            if (!(p.x >= _limits.left && p.x <= _limits.right && p.y >= _limits.top && p.y <= _limits.bottom))
            {
                throw TooLarge;
            }
            return p;
        }

        Limits& _limits;
        Layer& _layer;
        double _strokeWidth;
        Point _begin;
        Point _current;
        bool _open{ false };
    };

    // The path data of SVG 2.
    void ParsePath(const std::string_view text, PathBuilder& path)
    {
        Reader reader{ text };
        char command = '\0';
        char previous = '\0';
        // The last control point, for the curves that go on from the one before them.
        Point control;

        reader.SkipSpaces();
        if (reader.Peek() != 'M' && reader.Peek() != 'm')
        {
            throw Malformed;
        }
        while (!reader.AtEnd())
        {
            const auto ch = reader.Peek();
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))
            {
                reader.Take(ch);
                command = ch;
                reader.SkipSpaces();
            }
            else if (command == 'Z' || command == 'z')
            {
                throw Malformed;
            }
            else if (command == 'M' || command == 'm')
            {
                command = command == 'M' ? 'L' : 'l';
            }

            const auto relative = command >= 'a';
            const auto origin = relative ? path.Current() : Point{};
            const auto upper = static_cast<char>(relative ? command - 'a' + 'A' : command);
            const auto point = [&]() {
                const auto x = reader.Number();
                const auto y = reader.NextNumber();
                return Point{ origin.x + x, origin.y + y };
            };
            const auto nextPoint = [&]() {
                reader.SkipSeparator();
                return point();
            };
            const auto reflected = [&](const std::string_view after) {
                const auto at = path.Current();
                return after.find(previous) != std::string_view::npos ? Point{ 2 * at.x - control.x, 2 * at.y - control.y } : at;
            };

            switch (upper)
            {
            case 'M':
                path.MoveTo(point());
                break;
            case 'L':
                path.LineTo(point());
                break;
            case 'H':
                path.LineTo({ origin.x + reader.Number(), path.Current().y });
                break;
            case 'V':
                path.LineTo({ path.Current().x, origin.y + reader.Number() });
                break;
            case 'C':
            {
                const auto first = point();
                control = nextPoint();
                path.CubicTo(first, control, nextPoint());
                break;
            }
            case 'S':
            {
                const auto first = reflected("CS");
                control = point();
                path.CubicTo(first, control, nextPoint());
                break;
            }
            case 'Q':
                control = point();
                path.QuadraticTo(control, nextPoint());
                break;
            case 'T':
                control = reflected("QT");
                path.QuadraticTo(control, point());
                break;
            case 'A':
            {
                const auto rx = reader.Number();
                const auto ry = reader.NextNumber();
                const auto degrees = reader.NextNumber();
                const auto large = reader.Flag();
                const auto sweep = reader.Flag();
                path.ArcTo(rx, ry, degrees, large, sweep, nextPoint());
                break;
            }
            case 'Z':
                path.Close();
                break;
            default:
                throw Malformed;
            }
            previous = upper;

            // A comma has to be followed by another set of numbers for the same command.
            reader.SkipSpaces();
            if (reader.Take(','))
            {
                reader.SkipSpaces();
                if (!reader.AtNumber() || upper == 'Z')
                {
                    throw Malformed;
                }
            }
        }
    }

    // What comes before the colon of a layer.
    Layer ParseLayerHeader(const std::string_view text)
    {
        Reader reader{ text };
        Layer layer;
        const auto rule = [&]() {
            if (reader.Take("evenodd"))
            {
                layer.evenOdd = true;
            }
            else if (!reader.Take("nonzero"))
            {
                throw Malformed;
            }
        };

        if (reader.Take("fill="))
        {
            rule();
        }
        else if (reader.Take("stroke="))
        {
            layer.kind = Layer::Kind::Stroke;
            layer.strokeWidth = reader.Number();
            if (!(layer.strokeWidth > 0))
            {
                throw Malformed;
            }
            auto cap = false;
            auto join = false;
            std::optional<bool> round;
            for (auto i = 0; i < 2 && reader.Take('/'); ++i)
            {
                const auto once = [&](bool& seen) {
                    if (std::exchange(seen, true))
                    {
                        throw Malformed;
                    }
                };
                if (reader.Take("butt"))
                {
                    once(cap);
                    layer.cap = Layer::Cap::Butt;
                }
                else if (reader.Take("square"))
                {
                    once(cap);
                    layer.cap = Layer::Cap::Square;
                }
                else if (reader.Take("bevel"))
                {
                    once(join);
                    layer.join = Layer::Join::Bevel;
                }
                else if (reader.Take("miter"))
                {
                    once(join);
                    layer.join = Layer::Join::Miter;
                    if (reader.AtNumber())
                    {
                        layer.miterLimit = reader.Number();
                        if (layer.miterLimit < 1 || layer.miterLimit > 1000)
                        {
                            throw Malformed;
                        }
                    }
                }
                else if (!reader.Take("round"))
                {
                    throw Malformed;
                }
            }
        }
        else if (reader.Take("clip="))
        {
            layer.kind = Layer::Kind::Clip;
            const auto count = reader.Number();
            if (count < 1 || count > 127 || count != std::floor(count))
            {
                throw Malformed;
            }
            layer.clipped = static_cast<int>(count);
            reader.Expect(',');
            rule();
        }
        else
        {
            throw Malformed;
        }

        if (layer.kind != Layer::Kind::Clip)
        {
            reader.Expect(',');
            layer.paint = ParsePaint(reader);
        }
        if (reader.Take(','))
        {
            reader.Expect('m');
            layer.matrix = ParseMatrix(reader);
        }
        if (!reader.AtEnd())
        {
            throw Malformed;
        }
        return layer;
    }

    void NoteColors(CustomGlyph& glyph) noexcept
    {
        const auto note = [&](const Color& color) {
            (color.foreground ? glyph.foreground : glyph.colored) = true;
        };
        for (const auto& layer : glyph.layers)
        {
            if (layer.kind == Layer::Kind::Clip)
            {
                continue;
            }
            if (layer.paint.kind == Paint::Kind::Solid)
            {
                note(layer.paint.color);
            }
            for (const auto& stop : layer.paint.stops)
            {
                note(stop.color);
            }
        }
    }

    void ParseVectorPlacement(const std::string_view keys, CustomGlyph& glyph)
    {
        const auto box = FindKey(keys, "vb");
        if (!box)
        {
            throw Malformed;
        }
        Reader reader{ *box };
        glyph.x = reader.Number();
        glyph.y = reader.NextNumber();
        glyph.width = reader.NextNumber();
        glyph.height = reader.NextNumber();
        if (!reader.AtEnd() || !(glyph.width > 0) || !(glyph.height > 0) || glyph.width > glyph.height * 4096 || glyph.height > glyph.width * 4096)
        {
            throw Malformed;
        }
        for (const auto value : { glyph.x, glyph.y, glyph.width, glyph.height })
        {
            if (std::abs(value) > 1'000'000)
            {
                throw Malformed;
            }
        }

        const auto fit = FindKey(keys, "fit").value_or("contain");
        if (fit == "contain")
        {
            glyph.fit = CustomGlyph::Fit::Contain;
        }
        else if (fit == "cover")
        {
            glyph.fit = CustomGlyph::Fit::Cover;
        }
        else if (fit == "stretch")
        {
            glyph.fit = CustomGlyph::Fit::Stretch;
        }
        else
        {
            throw Malformed;
        }
    }

    CustomGlyph::Align ParseAlign(const std::string_view text)
    {
        if (text == "start")
        {
            return CustomGlyph::Align::Start;
        }
        if (text == "center")
        {
            return CustomGlyph::Align::Center;
        }
        if (text == "end")
        {
            return CustomGlyph::Align::End;
        }
        if (text == "baseline")
        {
            return CustomGlyph::Align::Baseline;
        }
        throw Malformed;
    }

    // Both kinds of outlines have these.
    void ParseCommonPlacement(const std::string_view keys, CustomGlyph& glyph, const bool isVector)
    {
        const auto cells = FindKey(keys, "width").value_or("1");
        if (cells != "1" && cells != "2")
        {
            throw Malformed;
        }
        glyph.cells = cells == "2" ? 2 : 1;

        if (auto align = FindKey(keys, "align"))
        {
            const auto comma = align->find(',');
            if (comma == std::string_view::npos)
            {
                throw Malformed;
            }
            glyph.horizontal = ParseAlign(align->substr(0, comma));
            glyph.vertical = ParseAlign(align->substr(comma + 1));
            if (glyph.horizontal == CustomGlyph::Align::Baseline || (isVector && glyph.vertical == CustomGlyph::Align::Baseline))
            {
                throw Malformed;
            }
            // The y axis of a font points up, and what starts there is at the bottom.
            if (!isVector && glyph.vertical == CustomGlyph::Align::Start)
            {
                glyph.vertical = CustomGlyph::Align::End;
            }
            else if (!isVector && glyph.vertical == CustomGlyph::Align::End)
            {
                glyph.vertical = CustomGlyph::Align::Start;
            }
        }
    }

    void ParseVector(std::string_view payload, CustomGlyph& glyph)
    {
        for (const auto ch : payload)
        {
            if (ch < 0x20 || ch > 0x7e)
            {
                throw Malformed;
            }
        }

        const auto size = glyph.fit == CustomGlyph::Fit::Contain ? std::max(glyph.width, glyph.height) : std::min(glyph.width, glyph.height);
        PathBuilder::Limits limits{
            .left = glyph.x - size,
            .top = glyph.y - size,
            .right = glyph.x + glyph.width + size,
            .bottom = glyph.y + glyph.height + size,
            .segments = 2048,
            .length = 64.0 * size,
        };

        auto clipped = 0;
        auto more = true;
        while (more)
        {
            const auto end = payload.find('|');
            more = end != std::string_view::npos;
            auto path = payload.substr(0, end);
            payload.remove_prefix(more ? end + 1 : payload.size());
            const auto colon = path.find(':');
            if (colon == std::string_view::npos)
            {
                throw Malformed;
            }

            auto layer = ParseLayerHeader(path.substr(0, colon));
            path.remove_prefix(colon + 1);
            if (layer.kind == Layer::Kind::Clip)
            {
                if (clipped)
                {
                    throw Malformed;
                }
                clipped = layer.clipped;
            }
            else if (clipped)
            {
                --clipped;
            }
            if (layer.kind == Layer::Kind::Stroke && layer.strokeWidth * Stretch(layer.matrix).first > size)
            {
                throw Malformed;
            }

            PathBuilder builder{ limits, layer };
            ParsePath(path, builder);
            glyph.layers.emplace_back(std::move(layer));
            if (glyph.layers.size() > 128)
            {
                throw TooLarge;
            }
        }
        if (clipped)
        {
            throw Malformed;
        }
    }

    void ParseFontPlacement(const std::string_view keys, CustomGlyph& glyph)
    {
        const auto integer = [&](const std::string_view name) -> std::optional<int> {
            const auto text = FindKey(keys, name);
            if (!text)
            {
                return std::nullopt;
            }
            auto value = 0;
            const auto end = text->data() + text->size();
            const auto [at, error] = std::from_chars(text->data(), end, value);
            if (error != std::errc{} || at != end)
            {
                throw Malformed;
            }
            return value;
        };

        const auto unitsPerEm = integer("upm").value_or(1000);
        const auto advance = integer("aw");
        const auto lineHeight = integer("lh");
        const auto bottom = integer("ymin");
        if (unitsPerEm <= 0 || advance.value_or(1) <= 0 || lineHeight.value_or(1) <= 0)
        {
            throw Malformed;
        }
        if (advance || lineHeight || bottom)
        {
            glyph.x = 0;
            glyph.width = static_cast<float>(advance.value_or(unitsPerEm));
            glyph.height = static_cast<float>(lineHeight.value_or(unitsPerEm));
            glyph.y = -(static_cast<float>(bottom.value_or(0)) + glyph.height);
        }
        else
        {
            // The outline says how large it is, but not how large it was meant to be.
            glyph.em = static_cast<float>(unitsPerEm);
        }

        const auto size = FindKey(keys, "size").value_or("contain");
        if (size == "height")
        {
            glyph.fit = CustomGlyph::Fit::Height;
        }
        else if (size == "advance")
        {
            glyph.fit = CustomGlyph::Fit::Width;
        }
        else if (size == "contain")
        {
            glyph.fit = CustomGlyph::Fit::Contain;
        }
        else if (size == "cover")
        {
            glyph.fit = CustomGlyph::Fit::Cover;
        }
        else if (size == "stretch")
        {
            glyph.fit = CustomGlyph::Fit::Stretch;
        }
        else
        {
            throw Malformed;
        }

        if (auto padding = FindKey(keys, "pad"))
        {
            for (size_t i = 0; i < glyph.padding.size(); ++i)
            {
                const auto last = i + 1 == glyph.padding.size();
                if (padding->empty() || (padding->find(',') == std::string_view::npos) != last)
                {
                    throw Malformed;
                }
                glyph.padding[i] = ParseNumber(NextField(*padding, ','));
                if (!(glyph.padding[i] >= 0 && glyph.padding[i] <= 1))
                {
                    throw Malformed;
                }
            }
        }
    }

    std::vector<uint8_t> DecodeBase64(std::string_view text)
    {
        while (text.ends_with('='))
        {
            text.remove_suffix(1);
        }
        std::vector<uint8_t> bytes;
        bytes.reserve(text.size() / 4 * 3 + 2);
        uint32_t bits = 0;
        auto count = 0;
        for (const auto ch : text)
        {
            const auto value = ch >= 'A' && ch <= 'Z' ? ch - 'A' :
                               ch >= 'a' && ch <= 'z' ? ch - 'a' + 26 :
                               ch >= '0' && ch <= '9' ? ch - '0' + 52 :
                               ch == '+'              ? 62 :
                               ch == '/'              ? 63 :
                                                        -1;
            if (value < 0)
            {
                throw Malformed;
            }
            bits = bits << 6 | static_cast<uint32_t>(value);
            count += 6;
            if (count >= 8)
            {
                count -= 8;
                bytes.push_back(static_cast<uint8_t>(bits >> count));
            }
        }
        if (count >= 6)
        {
            throw Malformed;
        }
        return bytes;
    }

    // A simple glyph of the glyf table of OpenType.
    void ParseFontGlyph(const std::span<const uint8_t> bytes, CustomGlyph& glyph)
    {
        size_t at = 0;
        const auto byte = [&]() {
            if (at >= bytes.size())
            {
                throw Malformed;
            }
            return bytes[at++];
        };
        const auto word = [&]() {
            const auto high = byte();
            return static_cast<uint16_t>(high << 8 | byte());
        };

        const auto contours = static_cast<int16_t>(word());
        if (contours < 0)
        {
            throw Refused{ "composite_unsupported" };
        }
        // The bounds of the outline, which aren't to be trusted.
        for (auto i = 0; i < 4; ++i)
        {
            word();
        }

        std::vector<uint16_t> ends;
        for (auto i = 0; i < contours; ++i)
        {
            ends.push_back(word());
            if (i > 0 && ends[i] <= ends[i - 1])
            {
                throw Malformed;
            }
        }
        const auto count = ends.empty() ? size_t{ 0 } : size_t{ ends.back() } + 1;
        if (count > 64 * 1024 / 12)
        {
            throw TooLarge;
        }
        if (contours > 0 && word() != 0)
        {
            throw Refused{ "hinting_unsupported" };
        }

        enum : uint8_t
        {
            OnCurve = 0x01,
            ShortX = 0x02,
            ShortY = 0x04,
            Repeat = 0x08,
            SameX = 0x10,
            SameY = 0x20,
        };
        std::vector<uint8_t> flags;
        flags.reserve(count);
        while (flags.size() < count)
        {
            const auto flag = byte();
            const auto times = flag & Repeat ? size_t{ byte() } + 1 : size_t{ 1 };
            if (times > count - flags.size())
            {
                throw Malformed;
            }
            flags.insert(flags.end(), times, flag);
        }

        std::vector<Point> points(count);
        const auto coordinates = [&](float Point::*const member, const uint8_t isShort, const uint8_t same, const float direction) {
            auto value = 0;
            for (size_t i = 0; i < count; ++i)
            {
                if (flags[i] & isShort)
                {
                    const auto delta = byte();
                    value += flags[i] & same ? delta : -static_cast<int>(delta);
                }
                else if (!(flags[i] & same))
                {
                    value += static_cast<int16_t>(word());
                }
                points[i].*member = static_cast<float>(value) * direction;
            }
        };
        coordinates(&Point::x, ShortX, SameX, 1);
        coordinates(&Point::y, ShortY, SameY, -1);

        auto& layer = glyph.layers.emplace_back();
        const auto add = [&](const Verb verb, const std::array<Point, 3>& to) {
            layer.path.push_back({ verb, to });
        };
        size_t begin = 0;
        for (const auto end : ends)
        {
            const auto length = size_t{ end } + 1 - begin;
            const auto contour = std::span{ points }.subspan(begin, length);
            const auto onCurve = [&](const size_t i) { return (flags[begin + i % length] & OnCurve) != 0; };
            const auto middle = [](const Point a, const Point b) { return Point{ (a.x + b.x) / 2, (a.y + b.y) / 2 }; };

            // It can begin anywhere, also between two points that aren't on the outline.
            size_t first = 0;
            while (first < length && !onCurve(first))
            {
                ++first;
            }
            const auto none = first == length;
            const auto start = none ? middle(contour[length - 1], contour[0]) : contour[first];
            add(Verb::Move, { start });
            std::optional<Point> control;
            for (size_t i = none ? 0 : 1; i < length + (none ? 0 : 1); ++i)
            {
                const auto index = (none ? i : first + i) % length;
                const auto point = contour[index];
                if (onCurve(index))
                {
                    control ? add(Verb::Quadratic, { *control, point }) : add(Verb::Line, { point });
                    control.reset();
                }
                else
                {
                    if (control)
                    {
                        add(Verb::Quadratic, { *control, middle(*control, point) });
                    }
                    control = point;
                }
            }
            if (control)
            {
                add(Verb::Quadratic, { *control, start });
            }
            add(Verb::Close, {});
            begin = size_t{ end } + 1;
        }

        if (glyph.em > 0)
        {
            glyph.x = glyph.y = glyph.width = glyph.height = 0;
            if (!points.empty())
            {
                const auto [left, right] = std::ranges::minmax(points, {}, &Point::x);
                const auto [top, bottom] = std::ranges::minmax(points, {}, &Point::y);
                glyph.x = left.x;
                glyph.y = top.y;
                glyph.width = right.x - left.x;
                glyph.height = bottom.y - top.y;
            }
        }
    }
}

std::string GlyphProtocol::Execute(std::string_view command, const bool cut)
{
    if (!command.starts_with(Prefix))
    {
        return {};
    }
    command.remove_prefix(Prefix.size());

    const auto verb = NextField(command, ';');
    if (verb == "s")
    {
        return std::string{ Prefix } + "s;fmt=vg,glyf";
    }
    if (verb == "q")
    {
        return _query(command);
    }
    if (verb == "r")
    {
        return _register(command, cut);
    }
    if (verb == "c")
    {
        return _clear(command);
    }
    return {};
}

const std::shared_ptr<const CustomGlyphs>& GlyphProtocol::Glyphs() const noexcept
{
    return _glyphs;
}

void GlyphProtocol::Reset() noexcept
{
    _glyphs = nullptr;
}

std::string GlyphProtocol::_query(const std::string_view keys) const
{
    auto reply = std::string{ Prefix } + "q";
    const auto grapheme = FindKey(keys, "grapheme");
    const auto text = FindKey(keys, "cp");
    // It goes back to where a shell reads what is typed, so it can't be just anything.
    if (grapheme && !text && !grapheme->empty() && grapheme->find_first_not_of("0123456789abcdefABCDEF,") == std::string_view::npos)
    {
        return reply + ";grapheme=" + std::string{ *grapheme } + ";reason=unsupported";
    }
    const auto ch = text && !grapheme ? ParseHex(*text) : std::nullopt;
    if (!ch || *ch > 0x10ffff || (*ch >= 0xd800 && *ch <= 0xdfff))
    {
        return reply + ";reason=malformed_query";
    }

    reply += ";cp=" + ToHex(*ch) + ";status=";
    if (InFont && InFont(*ch))
    {
        reply += "system";
    }
    if (_glyphs && _glyphs->Find(*ch))
    {
        reply += reply.ends_with('=') ? "glossary" : ",glossary";
    }
    return reply;
}

std::string GlyphProtocol::_register(std::string_view keys, const bool cut)
{
    // The last one is what it draws, whatever it looks like.
    const auto last = keys.rfind(';');
    const auto payload = keys.substr(last == std::string_view::npos ? 0 : last + 1);
    keys = last == std::string_view::npos ? std::string_view{} : keys.substr(0, last);

    const auto level = FindKey(keys, "reply").value_or("1");
    const auto text = FindKey(keys, "cp");
    const auto ch = text ? ParseHex(*text) : std::nullopt;
    auto reply = std::string{ Prefix } + "r" + (ch ? ";cp=" + ToHex(*ch) : std::string{});

    try
    {
        if (!ch || !CustomGlyphs::Contains(*ch))
        {
            throw Refused{ "out_of_namespace" };
        }
        const auto format = FindKey(keys, "fmt").value_or("glyf");
        const auto isVector = format == "vg";
        if (!isVector && format != "glyf")
        {
            throw Refused{ "unsupported_format" };
        }

        const auto glyph = std::make_shared<CustomGlyph>();
        try
        {
            ParseCommonPlacement(keys, *glyph, isVector);
            isVector ? ParseVectorPlacement(keys, *glyph) : ParseFontPlacement(keys, *glyph);
        }
        catch (const Refused&)
        {
            throw Malformed;
        }

        const auto padding = payload.size() - (payload.find_last_not_of('=') + 1);
        const auto size = isVector ? payload.size() : (payload.size() - std::min<size_t>(padding, 2)) * 3 / 4;
        if (cut || size > MaxPayload)
        {
            throw Refused{ "payload_too_large" };
        }
        isVector ? ParseVector(payload, *glyph) : ParseFontGlyph(DecodeBase64(payload), *glyph);

        NoteColors(*glyph);
        glyph->id = ++_lastId;
        const auto glyphs = _glyphs ? std::make_shared<CustomGlyphs>(*_glyphs) : std::make_shared<CustomGlyphs>();
        glyphs->glyphs[*ch - CustomGlyphs::First] = glyph;
        _glyphs = glyphs;
        return level == "0" || level == "2" ? std::string{} : reply + ";status=0";
    }
    catch (const Refused& refused)
    {
        return level == "0" ? std::string{} : reply + ";status=1;reason=" + refused.reason;
    }
}

std::string GlyphProtocol::_clear(const std::string_view keys)
{
    const auto level = FindKey(keys, "reply").value_or("1");
    auto reply = std::string{ Prefix } + "c";
    if (const auto text = FindKey(keys, "cp"))
    {
        const auto ch = ParseHex(*text);
        if (ch)
        {
            reply += ";cp=" + ToHex(*ch);
        }
        if (!ch || !CustomGlyphs::Contains(*ch))
        {
            return level == "0" ? std::string{} : reply + ";status=1;reason=out_of_namespace";
        }
        if (_glyphs && _glyphs->Find(*ch))
        {
            const auto glyphs = std::make_shared<CustomGlyphs>(*_glyphs);
            glyphs->glyphs[*ch - CustomGlyphs::First] = nullptr;
            _glyphs = glyphs;
        }
    }
    else
    {
        Reset();
    }
    return level == "0" || level == "2" ? std::string{} : reply + ";status=0";
}
