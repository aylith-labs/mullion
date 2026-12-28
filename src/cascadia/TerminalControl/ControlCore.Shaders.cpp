// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads the shaders of an appearance, and translates those that are GLSL.

#include "pch.h"
#include "ControlCore.h"
#include "GlslShader.h"

#include <d2derr.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>

#include "../../renderer/atlas/AtlasEngine.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    using ::Microsoft::Console::Render::Atlas::CustomShader;

    struct LoadedShader
    {
        CustomShader shader;
        std::wstring error;
    };

    static LoadedShader _readShader(const std::filesystem::path& path)
    {
        // One that can't be read is left to the renderer, which then says so.
        LoadedShader loaded{ .shader{ .path = path.native() } };

        static constexpr std::streamoff maxSize = 4 * 1024 * 1024;
        std::ifstream file{ path, std::ios::binary | std::ios::ate };
        const auto size = file ? static_cast<std::streamoff>(file.tellg()) : 0;
        if (size <= 0 || size > maxSize)
        {
            return loaded;
        }
        std::string text(gsl::narrow_cast<size_t>(size), '\0');
        file.seekg(0);
        file.read(text.data(), size);

        std::string_view source{ text };
        if (source.starts_with("\xEF\xBB\xBF"))
        {
            source.remove_prefix(3);
        }
        // This is what every GLSL shader has to have, and HLSL has "main" instead.
        if (source.find("mainImage") == std::string_view::npos)
        {
            return loaded;
        }

        auto translation = ::GlslShader::ToHlsl(source);
        loaded.shader.hlsl = std::move(translation.hlsl);
        if (loaded.shader.hlsl.empty())
        {
            loaded.error = fmt::format(FMT_COMPILE(L"{}\n{}"), path.filename().native(), til::u8u16(translation.error));
        }
        return loaded;
    }

    // All panes of a profile have the same shaders, and get them again whenever the focus moves.
    static LoadedShader _loadShader(const std::filesystem::path& path)
    {
        struct Entry
        {
            std::filesystem::file_time_type time;
            uintmax_t size = 0;
            LoadedShader loaded;
        };
        static std::mutex mutex;
        static std::unordered_map<std::wstring, Entry> cache;

        std::error_code timeError;
        std::error_code sizeError;
        const auto time = std::filesystem::last_write_time(path, timeError);
        const auto size = std::filesystem::file_size(path, sizeError);
        if (timeError || sizeError)
        {
            return _readShader(path);
        }

        const std::lock_guard lock{ mutex };
        auto& entry = cache[path.native()];
        if (entry.time != time || entry.size != size)
        {
            entry = { time, size, _readShader(path) };
        }
        return entry.loaded;
    }

    // Method Description:
    // - Loads the shaders that come after experimental.pixelShaderPath. One that
    //   can't be translated is left out, and says why the first time.
    std::vector<CustomShader> ControlCore::_loadShaders(const IControlAppearance& appearance)
    {
        std::vector<CustomShader> shaders;
        if (const auto paths = appearance.Shaders())
        {
            for (const auto& path : paths)
            {
                try
                {
                    auto loaded = _loadShader(std::filesystem::path{ std::wstring_view{ path } });
                    if (loaded.error.empty())
                    {
                        shaders.push_back(std::move(loaded.shader));
                    }
                    else if (_shaderErrors.insert(loaded.error).second)
                    {
                        _rendererWarning(D2DERR_SHADER_COMPILE_FAILED, loaded.error);
                    }
                }
                CATCH_LOG();
            }
        }
        return shaders;
    }

    void ControlCore::_applyShadersUnderLock(std::vector<CustomShader> shaders, const IControlAppearance& appearance)
    {
        using ::Microsoft::Console::Render::Atlas::ShaderAnimation;

        auto animation = ShaderAnimation::Focused;
        switch (appearance.ShaderAnimation())
        {
        case Control::ShaderAnimation::Always:
            animation = ShaderAnimation::Always;
            break;
        case Control::ShaderAnimation::Never:
            animation = ShaderAnimation::Never;
            break;
        default:
            break;
        }

        _renderEngine->SetCustomShaders(std::move(shaders));
        _renderEngine->SetShaderAnimation(animation);
    }
}
