// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads the shaders of an appearance, and has those that are GLSL translated.

#include "pch.h"
#include "ControlCore.h"

#include <d2derr.h>
#include <d3dcompiler.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>

#include "../../renderer/atlas/AtlasEngine.h"
#include "../Reader/Reader.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    namespace Reader = ::Mullion::Reader;
    using ::Microsoft::Console::Render::Atlas::CustomShader;

    struct LoadedShader
    {
        CustomShader shader;
        std::wstring error;
    };

    // The window waits for this one, which takes milliseconds.
    static constexpr std::chrono::seconds TranslationTime{ 3 };
    // Only the pane waits for this one, and the largest shaders take seconds.
    static constexpr std::chrono::seconds CompileTime{ 20 };

    static std::wstring _noAnswer(const Reader::Answer& answer)
    {
        switch (answer.outcome)
        {
        case Reader::Outcome::TimedOut:
            return L"The shader takes too long to compile.";
        case Reader::Outcome::Crashed:
            return L"The shader compiler stopped working on this shader.";
        default:
            return L"The shader could not be compiled.";
        }
    }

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

        // Another process does the work, see Reader/ReaderProtocol.h.
        std::vector<std::wstring> read;
        const auto answer = Reader::ReadStrings(Reader::Shared(), { .op = Reader::Op::Glsl, .bytes = std::as_bytes(std::span{ source }), .limit = TranslationTime }, read);
        if (answer.outcome == Reader::Outcome::Ok && read.size() == 2)
        {
            loaded.shader.hlsl = til::u16u8(read[0]);
        }
        if (loaded.shader.hlsl.empty())
        {
            loaded.error = fmt::format(FMT_COMPILE(L"{}\n{}"), path.filename().native(), read.size() == 2 ? read[1] : _noAnswer(answer));
        }
        return loaded;
    }

    // Gives what D3DCompile would, for the renderer.
    static HRESULT _compileShader(const char* target, const CustomShader& shader, ID3DBlob** code, ID3DBlob** error)
    try
    {
        // One that took the compiler down isn't tried again for each pane and each change of
        // the settings, or all of them would wait for it again.
        static std::mutex mutex;
        static std::unordered_map<std::wstring, std::wstring> given;
        auto key = fmt::format(FMT_COMPILE(L"{}\n{}"), shader.path, til::u8u16(shader.hlsl));
        if (shader.hlsl.empty())
        {
            std::error_code ec;
            key += std::to_wstring(std::filesystem::last_write_time(shader.path, ec).time_since_epoch().count());
        }
        const auto fail = [&](const std::wstring& message) {
            const auto narrow = til::u16u8(message);
            THROW_IF_FAILED(D3DCreateBlob(narrow.size(), error));
            memcpy((*error)->GetBufferPointer(), narrow.data(), narrow.size());
            return E_FAIL;
        };
        {
            const std::lock_guard lock{ mutex };
            if (const auto it = given.find(key); it != given.end())
            {
                return fail(it->second);
            }
        }

        auto what = til::u8u16(std::string_view{ target });
        if (shader.hlsl.empty())
        {
            what += L'\n';
            what += shader.path;
        }
        std::vector<std::byte> bytes;
        const auto answer = Reader::ReadBytes(Reader::Shared(), { .op = Reader::Op::Hlsl, .text = what, .bytes = std::as_bytes(std::span{ shader.hlsl }), .limit = CompileTime }, bytes);
        HRESULT hr = E_FAIL;
        if (answer.outcome != Reader::Outcome::Ok || bytes.size() < sizeof(hr))
        {
            const auto message = _noAnswer(answer);
            if (answer.outcome == Reader::Outcome::Crashed || answer.outcome == Reader::Outcome::TimedOut)
            {
                const std::lock_guard lock{ mutex };
                given.emplace(std::move(key), message);
            }
            return fail(message);
        }

        memcpy(&hr, bytes.data(), sizeof(hr));
        const auto content = std::span{ bytes }.subspan(sizeof(hr));
        if (content.empty())
        {
            return FAILED(hr) ? hr : E_UNEXPECTED;
        }
        static constexpr std::string_view magic{ "DXBC" };
        if (SUCCEEDED(hr) && (content.size() < magic.size() || memcmp(content.data(), magic.data(), magic.size()) != 0))
        {
            return E_UNEXPECTED;
        }
        const auto blob = SUCCEEDED(hr) ? code : error;
        RETURN_IF_FAILED(D3DCreateBlob(content.size(), blob));
        memcpy((*blob)->GetBufferPointer(), content.data(), content.size());
        return hr;
    }
    CATCH_RETURN()

    static std::vector<std::byte> _readShaderPicture(const wchar_t* path, ::Microsoft::Console::Render::Atlas::u32x2& size)
    {
        const auto file = Reader::OpenForReading(path);
        THROW_LAST_ERROR_IF(!file);
        Reader::Pixels pixels;
        const auto answer = Reader::ReadPixels(Reader::Shared(), { .op = Reader::Op::Picture, .file = file.get(), .maxWidth = Reader::MaxDimension, .maxHeight = Reader::MaxDimension, .limit = CompileTime }, pixels);
        THROW_HR_IF(E_FAIL, answer.outcome != Reader::Outcome::Ok);
        size = { pixels.width, pixels.height };
        return std::move(pixels.bytes);
    }

    void ControlCore::_compileShadersElsewhere()
    {
        ::Microsoft::Console::Render::Atlas::customShaderHelpers = { .compile = &_compileShader, .readPicture = &_readShaderPicture };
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
