// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalControl/GlslShader.h"

using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class GlslShaderTests
    {
        BEGIN_TEST_CLASS(GlslShaderTests)
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        TEST_METHOD(TranslatesShadertoy)
        {
            const auto result = GlslShader::ToHlsl(R"(
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    fragColor = texture2D(iChannel0, uv) * (0.5 + 0.5 * sin(iTime));
})");
            VERIFY_ARE_EQUAL(std::string{}, result.error);
            VERIFY_ARE_NOT_EQUAL(std::string::npos, result.hlsl.find("SV_Target0"));
            VERIFY_ARE_NOT_EQUAL(std::string::npos, result.hlsl.find("register(b1)"));
        }

        // The renderer fills in a struct of its own, see ShaderGlobals.
        TEST_METHOD(ValuesAreWhereTheRendererPutsThem)
        {
            const auto result = GlslShader::ToHlsl("void mainImage(out vec4 c, in vec2 p) { c = vec4(iSelectionBackgroundColor, iTimeCursorChange) + iCurrentCursor; }");
            VERIFY_ARE_NOT_EQUAL(std::string::npos, result.hlsl.find("iCurrentCursor : packoffset(c13)"));
            VERIFY_ARE_NOT_EQUAL(std::string::npos, result.hlsl.find("iTimeCursorChange : packoffset(c17.w)"));
            VERIFY_ARE_NOT_EQUAL(std::string::npos, result.hlsl.find("iSelectionBackgroundColor : packoffset(c280)"));
        }

        TEST_METHOD(ErrorsNameTheLineOfTheFile)
        {
            const auto result = GlslShader::ToHlsl("void mainImage(out vec4 c, in vec2 p)\n{\n    c = nothing;\n}");
            VERIFY_ARE_EQUAL(std::string{}, result.hlsl);
            VERIFY_IS_TRUE(result.error.starts_with("line 3: "), til::u8u16(result.error).c_str());
        }
    };
}
