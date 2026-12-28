// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "GlslShader.h"

// These are other people's headers, and not written for our warning level.
// This one comes up while code is generated, which is after the pop below.
#pragma warning(disable : 4702) // unreachable code
#pragma warning(push, 0)
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <spirv_cross/spirv_hlsl.hpp>
#pragma warning(pop)

#include <algorithm>
#include <cstdint>
#include <exception>
#include <mutex>
#include <utility>
#include <vector>

// Comes before every shader. The #line at its end makes errors count from the
// first line of the file.
static constexpr std::string_view s_prefix{ R"(#version 450
layout(binding = 1, std140) uniform Globals
{
    vec3 iResolution;
    float iTime;
    float iTimeDelta;
    float iFrameRate;
    int iFrame;
    float iChannelTime[4];
    vec3 iChannelResolution[4];
    vec4 iMouse;
    vec4 iDate;
    float iSampleRate;
    vec4 iCurrentCursor;
    vec4 iPreviousCursor;
    vec4 iCurrentCursorColor;
    vec4 iPreviousCursorColor;
    int iCurrentCursorStyle;
    int iPreviousCursorStyle;
    int iCursorVisible;
    float iTimeCursorChange;
    float iTimeFocus;
    int iFocus;
    vec3 iPalette[256];
    vec3 iBackgroundColor;
    vec3 iForegroundColor;
    vec3 iCursorColor;
    vec3 iCursorText;
    vec3 iSelectionForegroundColor;
    vec3 iSelectionBackgroundColor;
};
layout(binding = 0) uniform sampler2D iChannel0;
layout(location = 0) out vec4 mullion_fragColor;
#define CURSORSTYLE_BLOCK 0
#define CURSORSTYLE_BLOCK_HOLLOW 1
#define CURSORSTYLE_BAR 2
#define CURSORSTYLE_UNDERLINE 3
#define CURSORSTYLE_LOCK 4
#define texture2D texture
void mainImage(out vec4 fragColor, in vec2 fragCoord);
void main()
{
    mullion_fragColor = vec4(0.0);
    mainImage(mullion_fragColor, gl_FragCoord.xy);
}
#line 1
)" };

// "ERROR: 0:12: 'foo' : undeclared identifier" becomes "line 12: 'foo' : undeclared identifier".
static std::string _readableLog(const std::string_view log)
{
    std::string text;
    size_t count = 0;
    for (size_t beg = 0; beg < log.size() && count < 5;)
    {
        const auto end = std::min(log.find('\n', beg), log.size());
        auto line = log.substr(beg, end - beg);
        beg = end + 1;

        static constexpr std::string_view error{ "ERROR: " };
        // The last ones only say that it gave up, and how many there were.
        if (!line.starts_with(error) || line.find("compilation errors") != std::string_view::npos || line.find("compilation terminated") != std::string_view::npos)
        {
            continue;
        }
        line.remove_prefix(error.size());

        if (!text.empty())
        {
            text.push_back('\n');
        }
        // Which of the strings it is in, which is always the shader.
        if (const auto digits = line.find_first_not_of("0123456789"); digits != 0 && digits != std::string_view::npos && line[digits] == ':')
        {
            line.remove_prefix(digits + 1);
            text.append("line ");
        }
        text.append(line);
        count++;
    }
    return text.empty() ? std::string{ log } : text;
}

GlslShader::Translation GlslShader::ToHlsl(const std::string_view source)
try
{
    static std::once_flag initialized;
    std::call_once(initialized, []() { glslang::InitializeProcess(); });

    const char* const strings[]{ s_prefix.data(), source.data() };
    const int lengths[]{ static_cast<int>(s_prefix.size()), static_cast<int>(source.size()) };
    static constexpr auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);

    glslang::TShader shader{ EShLangFragment };
    shader.setStringsWithLengths(&strings[0], &lengths[0], 2);
    shader.setEnvInput(glslang::EShSourceGlsl, EShLangFragment, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);
    if (!shader.parse(GetDefaultResources(), 450, false, messages))
    {
        return { .error = _readableLog(shader.getInfoLog()) };
    }

    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(messages))
    {
        return { .error = _readableLog(program.getInfoLog()) };
    }

    std::vector<uint32_t> spirv;
    glslang::GlslangToSpv(*program.getIntermediate(EShLangFragment), spirv);

    spirv_cross::CompilerHLSL compiler{ std::move(spirv) };
    spirv_cross::CompilerHLSL::Options options;
    options.shader_model = 50;
    compiler.set_hlsl_options(options);
    // GLSL lets a variable be read that nothing was written to. HLSL doesn't.
    auto common = compiler.get_common_options();
    common.force_zero_initialized_variables = true;
    compiler.set_common_options(common);
    return { .hlsl = compiler.compile() };
}
catch (const std::exception& e)
{
    return { .error = e.what() };
}
