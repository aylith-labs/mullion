// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Shaders in GLSL, the way shadertoy.com has them: a function
//     void mainImage(out vec4 fragColor, in vec2 fragCoord)
// that finds the terminal in iChannel0. The names it can use are those of
// Shadertoy, and those that Ghostty added for terminals. Their values come
// from ShaderGlobals in renderer/atlas/common.h, which has the same layout.

#pragma once

#include <string>
#include <string_view>

namespace GlslShader
{
    struct Translation
    {
        std::string hlsl;
        // What is wrong with it, if there is no hlsl. The lines are those of the source.
        std::string error;
    };

    Translation ToHlsl(std::string_view source);
}
