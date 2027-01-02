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
#include "../../renderer/atlas/DeviceLosses.h"
#include "../../renderer/atlas/ShaderTrials.h"
#include "../Reader/Reader.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    namespace Reader = ::Mullion::Reader;
    using ::Microsoft::Console::Render::Atlas::CustomShader;

    // It takes milliseconds, and until then the pane is drawn without it.
    static constexpr std::chrono::seconds TranslationTime{ 3 };
    // Only the pane waits for this one, and the largest shaders take seconds.
    static constexpr std::chrono::seconds CompileTime{ 20 };

    static std::vector<std::wstring> _pathsOf(const IControlAppearance& appearance)
    {
        std::vector<std::wstring> all;
        if (const auto paths = appearance.Shaders())
        {
            for (const auto& path : paths)
            {
                all.emplace_back(path);
            }
        }
        return all;
    }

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

    // The text of a GLSL shader. Nothing if it is something else, or can't be read: those are
    // left to the renderer, which then says what is wrong.
    static std::optional<std::string> _readGlsl(const std::filesystem::path& path)
    {
        static constexpr std::streamoff maxSize = 4 * 1024 * 1024;
        std::ifstream file{ path, std::ios::binary | std::ios::ate };
        const auto size = file ? static_cast<std::streamoff>(file.tellg()) : 0;
        if (size <= 0 || size > maxSize)
        {
            return std::nullopt;
        }
        std::string text(gsl::narrow_cast<size_t>(size), '\0');
        file.seekg(0);
        file.read(text.data(), size);

        if (text.starts_with("\xEF\xBB\xBF"))
        {
            text.erase(0, 3);
        }
        // This is what every GLSL shader has to have, and HLSL has "main" instead.
        if (text.find("mainImage") == std::string::npos)
        {
            return std::nullopt;
        }
        return text;
    }

    // Another process does the work, see Reader/ReaderProtocol.h.
    static LoadedShader _translate(const std::filesystem::path& path, const std::string& source, Reader::Outcome& outcome)
    {
        LoadedShader loaded{ .path = path.native() };
        std::vector<std::wstring> read;
        const auto answer = Reader::ReadStrings(Reader::Shared(), { .op = Reader::Op::Glsl, .bytes = std::as_bytes(std::span{ source }), .limit = TranslationTime }, read);
        outcome = answer.outcome;
        if (answer.outcome == Reader::Outcome::Ok && read.size() == 2)
        {
            loaded.hlsl = til::u16u8(read[0]);
        }
        if (loaded.hlsl.empty())
        {
            loaded.error = fmt::format(FMT_COMPILE(L"{}\n{}"), path.filename().native(), read.size() == 2 ? read[1] : _noAnswer(answer));
        }
        return loaded;
    }

    // What to remember of an item that failed. Another try is no use if the item itself was at
    // fault, and might be if the PC was busy.
    static constexpr ULONGLONG Forever = UINT64_MAX;
    static ULONGLONG _rememberUntil(const Reader::Outcome outcome, const ULONGLONG afterTimeout) noexcept
    {
        switch (outcome)
        {
        case Reader::Outcome::TimedOut:
            return GetTickCount64() + afterTimeout;
        case Reader::Outcome::NoReader:
        case Reader::Outcome::Cancelled:
            return 0;
        default:
            return Forever;
        }
    }

    // Gives what D3DCompile would, for the renderer.
    static HRESULT _compileShader(const char* target, const CustomShader& shader, const HANDLE cancel, ID3DBlob** code, ID3DBlob** error)
    try
    {
        // One that took the compiler down isn't tried again for each pane and each change of
        // the settings, or all of them would wait for it again.
        struct Failure
        {
            std::wstring message;
            ULONGLONG until;
        };
        static std::mutex mutex;
        static std::unordered_map<std::wstring, Failure> given;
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
            if (const auto it = given.find(key); it != given.end() && GetTickCount64() < it->second.until)
            {
                return fail(it->second.message);
            }
        }

        auto what = til::u8u16(std::string_view{ target });
        if (shader.hlsl.empty())
        {
            what += L'\n';
            what += shader.path;
        }
        std::vector<std::byte> bytes;
        const auto answer = Reader::ReadBytes(Reader::Shared(), { .op = Reader::Op::Hlsl, .text = what, .bytes = std::as_bytes(std::span{ shader.hlsl }), .limit = CompileTime, .cancel = cancel }, bytes);
        HRESULT hr = E_FAIL;
        if (answer.outcome != Reader::Outcome::Ok || bytes.size() < sizeof(hr))
        {
            const auto message = _noAnswer(answer);
            if (answer.outcome == Reader::Outcome::Crashed || answer.outcome == Reader::Outcome::TimedOut)
            {
                const std::lock_guard lock{ mutex };
                given.insert_or_assign(std::move(key), Failure{ message, _rememberUntil(answer.outcome, 10 * 60 * 1000) });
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

    static std::vector<std::byte> _readShaderPicture(const wchar_t* path, const HANDLE cancel, ::Microsoft::Console::Render::Atlas::u32x2& size)
    {
        const auto file = Reader::OpenForReading(path);
        THROW_LAST_ERROR_IF(!file);
        Reader::Pixels pixels;
        const auto answer = Reader::ReadPixels(Reader::Shared(), { .op = Reader::Op::Picture, .file = file.get(), .maxWidth = Reader::MaxDimension, .maxHeight = Reader::MaxDimension, .limit = CompileTime, .cancel = cancel }, pixels);
        THROW_HR_IF(E_FAIL, answer.outcome != Reader::Outcome::Ok);
        size = { pixels.width, pixels.height };
        return std::move(pixels.bytes);
    }

    void ControlCore::_compileShadersElsewhere()
    {
        ::Microsoft::Console::Render::Atlas::customShaderHelpers = { .compile = &_compileShader, .readPicture = &_readShaderPicture };
    }

    // Somebody wants them, also those that have ended Mullion.
    void ControlCore::_tryShadersAgain(const IControlAppearance& appearance)
    {
        namespace Atlas = ::Microsoft::Console::Render::Atlas;
        Atlas::shaderLosses.Forget();
        Atlas::shaderTrials.TryAgain(std::wstring{ appearance.PixelShaderPath() });
        for (const auto& path : _pathsOf(appearance))
        {
            Atlas::shaderTrials.TryAgain(path);
        }
    }

    // All panes of a profile have the same shaders, and get them again whenever the focus moves.
    // Returns nothing if this one has to be translated first, and `translate` is false.
    static std::optional<LoadedShader> _loadShader(const std::filesystem::path& path, const bool translate)
    {
        struct Entry
        {
            std::filesystem::file_time_type time;
            uintmax_t size = 0;
            ULONGLONG until = 0;
            LoadedShader loaded;
        };
        static std::mutex mutex;
        static std::unordered_map<std::wstring, Entry> cache;

        std::error_code timeError;
        std::error_code sizeError;
        const auto time = std::filesystem::last_write_time(path, timeError);
        const auto size = std::filesystem::file_size(path, sizeError);
        const auto known = [&]() -> std::optional<LoadedShader> {
            const std::lock_guard lock{ mutex };
            const auto it = cache.find(path.native());
            if (timeError || sizeError || it == cache.end() || it->second.time != time || it->second.size != size || GetTickCount64() >= it->second.until)
            {
                return std::nullopt;
            }
            return it->second.loaded;
        };
        const auto remember = [&](const LoadedShader& loaded, const ULONGLONG until) {
            if (!timeError && !sizeError)
            {
                const std::lock_guard lock{ mutex };
                cache.insert_or_assign(path.native(), Entry{ time, size, until, loaded });
            }
        };

        if (auto loaded = known())
        {
            return loaded;
        }
        const auto source = _readGlsl(path);
        if (!source)
        {
            LoadedShader loaded{ .path = path.native() };
            remember(loaded, Forever);
            return loaded;
        }
        if (!translate)
        {
            return std::nullopt;
        }

        // One after the other: all panes of a profile want the same one at the same time.
        static std::mutex turn;
        const std::lock_guard myTurn{ turn };
        if (auto loaded = known())
        {
            return loaded;
        }
        auto outcome = Reader::Outcome::NoReader;
        auto loaded = _translate(path, *source, outcome);
        remember(loaded, _rememberUntil(outcome, 60 * 1000));
        return loaded;
    }

    static LoadedShaders _findShaders(const std::vector<std::wstring>& paths, const bool translate)
    {
        std::vector<LoadedShader> shaders;
        for (const auto& path : paths)
        {
            try
            {
                auto loaded = _loadShader(path, translate);
                if (!loaded)
                {
                    return std::nullopt;
                }
                shaders.push_back(std::move(*loaded));
            }
            CATCH_LOG();
        }
        return shaders;
    }

    // Method Description:
    // - Finds the shaders that come after experimental.pixelShaderPath, as far as that is
    //   possible without waiting for another process. This is called on the UI thread.
    LoadedShaders ControlCore::_loadShaders(const IControlAppearance& appearance)
    {
        return _findShaders(_pathsOf(appearance), false);
    }

    // Until this is through, the pane goes on with the shaders that it has.
    safe_void_coroutine ControlCore::_translateShaders(const std::vector<std::wstring> paths, const uint64_t wanted)
    {
        const auto weak = get_weak();
        co_await winrt::resume_background();
        auto shaders = _findShaders(paths, true);
        if (const auto self = weak.get(); self && shaders)
        {
            const auto lock = self->_terminal->LockForWriting();
            if (self->_shadersWanted == wanted)
            {
                self->_showShadersUnderLock(std::move(*shaders));
                self->_renderer->TriggerRedrawAll();
            }
        }
    }

    // One that can't be translated is left out, and says why the first time.
    void ControlCore::_showShadersUnderLock(std::vector<LoadedShader> shaders)
    {
        ++_shadersWanted;
        std::vector<CustomShader> shown;
        for (auto& shader : shaders)
        {
            if (shader.error.empty())
            {
                shown.push_back({ std::move(shader.path), std::move(shader.hlsl) });
            }
            else if (_shaderErrors.insert(shader.error).second)
            {
                _rendererWarning(D2DERR_SHADER_COMPILE_FAILED, shader.error);
            }
        }
        _renderEngine->SetCustomShaders(std::move(shown));
    }

    void ControlCore::_applyShadersUnderLock(LoadedShaders shaders, const IControlAppearance& appearance)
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

        if (shaders)
        {
            _showShadersUnderLock(std::move(*shaders));
        }
        else
        {
            _translateShaders(_pathsOf(appearance), ++_shadersWanted);
        }
        _renderEngine->SetShaderAnimation(animation);
    }
}
