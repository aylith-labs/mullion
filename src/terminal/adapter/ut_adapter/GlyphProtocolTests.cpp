// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"

#include <consoletaeftemplates.hpp>
#include <WexTestClass.h>

#include "../GlyphProtocol.hpp"

using namespace WEX::TestExecution;
using namespace WEX::Logging;
using namespace WEX::Common;
using namespace Microsoft::Console::VirtualTerminal;
using namespace Microsoft::Console::Render;

namespace
{
    std::string run(GlyphProtocol& protocol, const std::string_view command)
    {
        const auto reply = protocol.Execute("25a1;" + std::string{ command }, false);
        return reply.starts_with("25a1;") ? reply.substr(5) : reply;
    }

    void verify(GlyphProtocol& protocol, const std::string_view command, const std::string_view expected)
    {
        const auto actual = run(protocol, command);
        Log::Comment(NoThrowString().Format(L"%hs -> %hs", std::string{ command }.c_str(), actual.c_str()));
        VERIFY_IS_TRUE(actual == expected);
    }

    // Registers a path in a box of 24 by 24, and returns what was made of it.
    const CustomGlyph* draw(GlyphProtocol& protocol, const std::string_view layers)
    {
        run(protocol, "r;cp=100000;fmt=vg;vb=0,0,24,24;" + std::string{ layers });
        return protocol.Glyphs() ? protocol.Glyphs()->Find(0x100000) : nullptr;
    }

    void verifyNear(const double expected, const double actual)
    {
        Log::Comment(NoThrowString().Format(L"%f and %f", expected, actual));
        VERIFY_IS_TRUE(std::abs(expected - actual) < 0.001);
    }
}

class GlyphProtocolTests
{
    TEST_CLASS(GlyphProtocolTests);

    TEST_METHOD(AnswersWhatItSupports)
    {
        GlyphProtocol protocol;
        protocol.InFont = [](const char32_t ch) { return ch == U'A'; };
        verify(protocol, "s", "s;fmt=vg,glyf");
        verify(protocol, "x", "");
        verify(protocol, "q;cp=41", "q;cp=41;status=system");
        verify(protocol, "q;cp=100000", "q;cp=100000;status=");
        verify(protocol, "r;cp=100000;fmt=vg;vb=0,0,24,24;fill=nonzero,fg:M4 4h16v16h-16z", "r;cp=100000;status=0");
        verify(protocol, "q;cp=100000", "q;cp=100000;status=glossary");
        verify(protocol, "q;grapheme=1f468,200d", "q;grapheme=1f468,200d;reason=unsupported");
        // This would press Enter in a shell if it came back.
        verify(protocol, "q;grapheme=41\r", "q;reason=malformed_query");
        verify(protocol, "q", "q;reason=malformed_query");
        verify(protocol, "q;cp=d800", "q;reason=malformed_query");
    }

    TEST_METHOD(AnswersOnlyAsMuchAsAsked)
    {
        GlyphProtocol protocol;
        verify(protocol, "r;cp=100000;fmt=vg;vb=0,0,9,9;reply=2;fill=nonzero,fg:M4 4", "");
        verify(protocol, "r;cp=100000;fmt=vg;vb=0,0,9,9;reply=2;fill=nonzero,fg:", "r;cp=100000;status=1;reason=malformed_payload");
        verify(protocol, "r;cp=100000;fmt=vg;vb=0,0,9,9;reply=0;fill=nonzero,fg:", "");
        verify(protocol, "c;cp=100000;reply=0", "");
        VERIFY_IS_NULL(protocol.Glyphs()->Find(0x100000));
        verify(protocol, "c", "c;status=0");
        VERIFY_IS_TRUE(protocol.Glyphs() == nullptr);
    }

    TEST_METHOD(RefusesWithTheFirstReason)
    {
        GlyphProtocol protocol;
        verify(protocol, "r;cp=e0a0;fmt=svg;fill", "r;cp=e0a0;status=1;reason=out_of_namespace");
        verify(protocol, "c;cp=e0a0", "c;cp=e0a0;status=1;reason=out_of_namespace");
        verify(protocol, "r;cp=100000;fmt=svg;fill", "r;cp=100000;status=1;reason=unsupported_format");
        const std::string long_(GlyphProtocol::MaxPayload + 1, '0');
        verify(protocol, "r;cp=100000;fmt=vg;" + long_, "r;cp=100000;status=1;reason=malformed_payload");
        verify(protocol, "r;cp=100000;fmt=vg;vb=0,0,9,9;" + long_, "r;cp=100000;status=1;reason=payload_too_large");
        verify(protocol, "r;cp=100000;//8AAA==", "r;cp=100000;status=1;reason=composite_unsupported");
    }

    TEST_METHOD(RefusesPathsThatAreWrongOrTooLarge)
    {
        GlyphProtocol protocol;
        const auto reason = [&](const std::string& layers) {
            const auto reply = run(protocol, "r;cp=100000;fmt=vg;vb=0,0,24,24;" + layers);
            const auto at = reply.find("reason=");
            return at == std::string::npos ? std::string{ "none" } : reply.substr(at + 7);
        };
        for (const auto layers : {
                 "fill=nonzero,fg:L4 4",
                 "fill=nonzero,fg:M1. 4",
                 "fill=nonzero,fg:M4,4,L5 5",
                 "fill=nonzero,fg:M4 4 5",
                 "fill=nonzero,fg:M4 4Z5 5",
                 "fill=nonzero,#fff:M4 4",
                 "fill=nonzero,lin(0 0 1 1 / 0 fg):M4 4",
                 "fill=nonzero,lin(0 0 1 1 / 1 fg / 0 fg):M4 4",
                 "fill=nonzero,fg,m 0 0 0 0 1 1:M4 4",
                 "stroke=0,fg:M4 4",
                 "stroke=25,fg:M4 4",
                 "stroke=1/butt/square,fg:M4 4",
                 "clip=1,nonzero:M4 4",
                 "clip=2,nonzero:M4 4|clip=1,nonzero:M4 4|fill=nonzero,fg:M4 4",
             })
        {
            Log::Comment(NoThrowString().Format(L"%hs", layers));
            VERIFY_IS_TRUE(reason(layers) == "malformed_payload");
        }

        VERIFY_IS_TRUE(reason("fill=nonzero,fg:M49 4") == "outline_too_large");
        VERIFY_IS_TRUE(reason("fill=nonzero,fg:M1e39 4") == "outline_too_large");
        VERIFY_IS_TRUE(reason("fill=nonzero,fg:M1e-60 4") == "none");
        std::string zigzag{ "fill=nonzero,fg:M0 0" };
        for (auto i = 0; i < 32; ++i)
        {
            zigzag += "H24H0";
        }
        VERIFY_IS_TRUE(reason(zigzag) == "none");
        VERIFY_IS_TRUE(reason(zigzag + "H1") == "outline_too_large");
    }

    TEST_METHOD(ReadsPaths)
    {
        using Verb = CustomGlyph::Verb;
        GlyphProtocol protocol;

        // Numbers need nothing between them where the next one can't belong to the one before.
        const auto glyph = draw(protocol, "fill=evenodd,fg:m1.5.5 2-1zl1 1c1 0 2 1 2 2s1 2 2 2");
        VERIFY_IS_NOT_NULL(glyph);
        const auto& layer = glyph->layers.at(0);
        VERIFY_IS_TRUE(layer.evenOdd);
        const std::vector expected{ Verb::Move, Verb::Line, Verb::Close, Verb::Move, Verb::Line, Verb::Cubic, Verb::Cubic };
        VERIFY_ARE_EQUAL(expected.size(), layer.path.size());
        for (size_t i = 0; i < expected.size(); ++i)
        {
            VERIFY_IS_TRUE(expected[i] == layer.path[i].verb);
        }
        verifyNear(3.5, layer.path[1].points[0].x);
        verifyNear(-0.5, layer.path[1].points[0].y);
        // After it's closed, it goes on where it began.
        verifyNear(1.5, layer.path[3].points[0].x);
        // The first control point of an S mirrors the last one before it.
        verifyNear(4.5, layer.path[6].points[0].x);
        verifyNear(4.5, layer.path[6].points[0].y);
    }

    TEST_METHOD(ReadsArcs)
    {
        GlyphProtocol protocol;
        // Three quarters of a circle and then the last one, without spaces around the flags.
        const auto glyph = draw(protocol, "fill=nonzero,fg:M12 2a10 10 0 1010 10A10 10 0 0012 2");
        VERIFY_IS_NOT_NULL(glyph);
        const auto& path = glyph->layers.at(0).path;
        VERIFY_ARE_EQUAL(5u, path.size());
        constexpr std::array<CustomGlyph::Point, 4> ends{ { { 2, 12 }, { 12, 22 }, { 22, 12 }, { 12, 2 } } };
        for (size_t i = 0; i < ends.size(); ++i)
        {
            verifyNear(ends[i].x, path[i + 1].points[2].x);
            verifyNear(ends[i].y, path[i + 1].points[2].y);
        }
        verifyNear(12 - 10 * 0.5522847, path[1].points[0].x);
    }

    TEST_METHOD(ReadsPaints)
    {
        GlyphProtocol protocol;
        const auto glyph = draw(protocol, "stroke=2/miter10.5/butt,#ff000080:M4 4 20 20|clip=1,evenodd:M0 0H24V24Z|fill=nonzero,lin(0 0 24 0 reflect / 0 fg@0.5 / 1 #00FF00),m 2 0 0 2 0 0:M1 1H2V2Z");
        VERIFY_IS_NOT_NULL(glyph);
        VERIFY_ARE_EQUAL(3u, glyph->layers.size());
        VERIFY_IS_TRUE(glyph->colored);
        VERIFY_IS_TRUE(glyph->foreground);

        const auto& stroke = glyph->layers[0];
        VERIFY_IS_TRUE(stroke.cap == CustomGlyph::Layer::Cap::Butt);
        VERIFY_IS_TRUE(stroke.join == CustomGlyph::Layer::Join::Miter);
        verifyNear(10.5, stroke.miterLimit);
        verifyNear(1, stroke.paint.color.r);
        verifyNear(128 / 255.0, stroke.paint.color.alpha);
        VERIFY_ARE_EQUAL(1, glyph->layers[1].clipped);
        verifyNear(2, glyph->layers[2].matrix.a);

        const CustomGlyphGradient gradient{ glyph->layers[2].paint, {}, { 1, 0, 0 } };
        const auto middle = gradient.At(12, 5);
        verifyNear(0.5, middle[0]);
        verifyNear(0.5, middle[1]);
        verifyNear(0.75, middle[3]);
        // It comes back from the end.
        verifyNear(gradient.At(18, 0)[1], gradient.At(30, 0)[1]);
        verifyNear(gradient.At(6, 0)[1], gradient.At(-6, 0)[1]);

        VERIFY_IS_FALSE(draw(protocol, "fill=nonzero,fg@0.5:M1 1")->colored);
        VERIFY_IS_FALSE(draw(protocol, "fill=nonzero,#123456:M1 1")->foreground);
    }

    TEST_METHOD(DrawsRadialGradients)
    {
        GlyphProtocol protocol;
        const auto ring = draw(protocol, "fill=nonzero,rad(12 12 4 12 12 12 / 0 #ff0000 / 1 #0000ff):M0 0");
        VERIFY_IS_NOT_NULL(ring);
        const CustomGlyphGradient gradient{ ring->layers[0].paint, {}, {} };
        // Inside of the first circle there is nothing but its color, and between them it's even.
        verifyNear(1, gradient.At(12, 13)[0]);
        verifyNear(0.5, gradient.At(12, 20)[0]);
        verifyNear(0.5, gradient.At(4, 12)[2]);
        verifyNear(1, gradient.At(0, 0)[2]);

        // Two circles of the same size are a tube, with nothing around it.
        const auto tube = draw(protocol, "fill=nonzero,rad(4 12 4 20 12 4 / 0 #ff0000 / 1 #0000ff):M0 0");
        VERIFY_IS_NOT_NULL(tube);
        const CustomGlyphGradient beside{ tube->layers[0].paint, {}, {} };
        verifyNear(0, beside.At(12, 2)[3]);
        verifyNear(1, beside.At(12, 12)[3]);
    }

    TEST_METHOD(ReadsFontGlyphs)
    {
        GlyphProtocol protocol;
        // A square from 0,0 to 1000,1000 whose first corner is a curve:
        // one contour, bounds, the last point, no instructions, flags, and x and y as words.
        constexpr std::array<uint8_t, 35> bytes{
            // clang-format off
            0, 1, 0, 0, 0, 0, 3, 0xe8, 3, 0xe8,
            0, 3,
            0, 0,
            0x00, 0x01, 0x01, 0x01,
            0, 0, 3, 0xe8, 0, 0, 0xfc, 0x18,
            0, 0, 0, 0, 3, 0xe8, 0, 0,
            0,
            // clang-format on
        };
        static constexpr std::string_view alphabet{ "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/" };
        std::string text;
        for (size_t i = 0; i < 33; i += 3)
        {
            const auto bits = bytes[i] << 16 | bytes[i + 1] << 8 | bytes[i + 2];
            for (auto shift = 18; shift >= 0; shift -= 6)
            {
                text += alphabet[(bits >> shift) & 63];
            }
        }
        const auto last = bytes[33] << 10 | bytes[34] << 2;
        text += alphabet[(last >> 12) & 63];
        text += alphabet[(last >> 6) & 63];
        text += alphabet[last & 63];
        text += '=';

        verify(protocol, "r;cp=100001;" + text, "r;cp=100001;status=0");
        const auto glyph = protocol.Glyphs()->Find(0x100001);
        VERIFY_IS_NOT_NULL(glyph);
        const auto& path = glyph->layers.at(0).path;
        // To the first point that isn't a control point, two lines, a curve, and the end.
        VERIFY_ARE_EQUAL(5u, path.size());
        VERIFY_IS_TRUE(path[3].verb == CustomGlyph::Verb::Quadratic);
        verifyNear(1000, path[0].points[0].x);
        verifyNear(-1000, path[1].points[0].y);
        verifyNear(1000, glyph->height);
        VERIFY_IS_FALSE(glyph->colored);

        // A cell of 10 by 20 has room for an em of 10, in the middle.
        const auto m = glyph->Place(10, 20, 15);
        verifyNear(0.01, m.a);
        verifyNear(0, m.e);
        verifyNear(15, m.f);
    }

    TEST_METHOD(PlacesBoxes)
    {
        GlyphProtocol protocol;
        const auto place = [&](const std::string& keys) {
            run(protocol, "r;cp=100000;fmt=vg;vb=2 2 10 10;" + keys + ";fill=nonzero,fg:M2 2");
            return protocol.Glyphs()->Find(0x100000)->Place(10, 20, 15);
        };
        // The point 2,2 is the corner of the box, so it says where the box is.
        const auto left = [](const CustomGlyph::Matrix& m) { return m.a * 2 + m.e; };
        const auto top = [](const CustomGlyph::Matrix& m) { return m.d * 2 + m.f; };

        verifyNear(5, top(place("width=1")));
        verifyNear(0, top(place("align=start,start")));
        verifyNear(10, top(place("align=start,end")));
        verifyNear(-5, left(place("fit=cover")));
        verifyNear(0, left(place("fit=cover;align=start,center")));
        verifyNear(2, place("fit=stretch").d);
        verifyNear(1, place("fit=stretch").a);
    }
};
