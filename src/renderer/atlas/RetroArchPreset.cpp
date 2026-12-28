// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "RetroArchPreset.h"

#include <fstream>
#include <unordered_set>

#include <til/unicode.h>

// It is only there for the architectures librashader's port builds for.
#if __has_include(<librashader.h>)
#define ATLAS_HAS_LIBRASHADER 1
#define LIBRA_RUNTIME_D3D11
#pragma warning(push)
#pragma warning(disable : 4100 4201 4324 26812)
#include <librashader.h>
#pragma warning(pop)
#else
#define ATLAS_HAS_LIBRASHADER 0
#endif

#pragma warning(disable : 26429 26446 26459 26481 26482 26490) // See BackendD3D.cpp.

using namespace Microsoft::Console::Render::Atlas;

namespace
{
#if ATLAS_HAS_LIBRASHADER
    struct Library
    {
        PFN_libra_preset_create presetCreate = nullptr;
        PFN_libra_preset_free presetFree = nullptr;
        PFN_libra_d3d11_filter_chain_create_deferred chainCreate = nullptr;
        PFN_libra_d3d11_filter_chain_frame chainFrame = nullptr;
        PFN_libra_d3d11_filter_chain_free chainFree = nullptr;
        PFN_libra_error_write errorWrite = nullptr;
        PFN_libra_error_free errorFree = nullptr;
        PFN_libra_error_free_string errorFreeString = nullptr;
        bool loaded = false;
    };

    template<typename T>
    bool getFunction(const HMODULE module, const char* name, T& function) noexcept
    {
        function = reinterpret_cast<T>(GetProcAddress(module, name));
        return function != nullptr;
    }

    Library loadLibrary() noexcept
    {
        Library l;

        // Next to the module this code is in, and not wherever the search path leads to.
        HMODULE self = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&loadLibrary), &self))
        {
            return l;
        }
        std::wstring path(32768, L'\0');
        const auto length = GetModuleFileNameW(self, path.data(), gsl::narrow_cast<DWORD>(path.size()));
        if (length == 0 || length >= path.size())
        {
            return l;
        }
        path.resize(length);
        path.resize(path.find_last_of(L'\\') + 1);
        path.append(L"librashader.dll");

        // It is never unloaded, because it has threads of its own.
        const auto module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module)
        {
            LOG_LAST_ERROR();
            return l;
        }

        PFN_libra_instance_abi_version abiVersion = nullptr;
        l.loaded = getFunction(module, "libra_instance_abi_version", abiVersion) &&
                   abiVersion() == LIBRASHADER_CURRENT_ABI &&
                   getFunction(module, "libra_preset_create", l.presetCreate) &&
                   getFunction(module, "libra_preset_free", l.presetFree) &&
                   getFunction(module, "libra_d3d11_filter_chain_create_deferred", l.chainCreate) &&
                   getFunction(module, "libra_d3d11_filter_chain_frame", l.chainFrame) &&
                   getFunction(module, "libra_d3d11_filter_chain_free", l.chainFree) &&
                   getFunction(module, "libra_error_write", l.errorWrite) &&
                   getFunction(module, "libra_error_free", l.errorFree) &&
                   getFunction(module, "libra_error_free_string", l.errorFreeString);
        return l;
    }

    const Library& library() noexcept
    {
        static const auto l = loadLibrary();
        return l;
    }

    // Takes the error and gives its text.
    std::wstring describe(libra_error_t error)
    {
        std::wstring text;
        char* message = nullptr;
        if (library().errorWrite(error, &message) == 0 && message)
        {
            text = til::u8u16(message);
            library().errorFreeString(&message);
        }
        library().errorFree(&error);
        return text;
    }
#endif

    std::string readFile(const std::filesystem::path& path)
    {
        static constexpr std::streamoff maxSize = 4 * 1024 * 1024;
        std::ifstream file{ path, std::ios::binary | std::ios::ate };
        const auto size = file ? static_cast<std::streamoff>(file.tellg()) : 0;
        if (size <= 0 || size > maxSize)
        {
            return {};
        }
        std::string text(gsl::narrow_cast<size_t>(size), '\0');
        file.seekg(0);
        file.read(text.data(), size);
        return text;
    }

    bool isWordChar(const char ch) noexcept
    {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
    }

    // Nearly every shader declares FrameCount, but only those that move read it.
    bool usesTime(const std::string_view text) noexcept
    {
        static constexpr std::string_view frameCount{ "FrameCount" };
        for (auto i = text.find(frameCount); i != std::string_view::npos; i = text.find(frameCount, i + 1))
        {
            if (i != 0 && text[i - 1] == '.')
            {
                return true;
            }
        }

        // OriginalHistory0 is the current frame, the others are those before it.
        static constexpr std::string_view history{ "OriginalHistory" };
        for (auto i = text.find(history); i != std::string_view::npos; i = text.find(history, i + 1))
        {
            const auto next = i + history.size();
            if (next < text.size() && text[next] >= '1' && text[next] <= '9')
            {
                return true;
            }
        }

        // PassFeedback0, or the name of a pass with "Feedback" after it: what it drew in the last frame.
        static constexpr std::string_view feedback{ "Feedback" };
        for (auto i = text.find(feedback); i != std::string_view::npos; i = text.find(feedback, i + 1))
        {
            const auto next = i + feedback.size();
            if (i != 0 && isWordChar(text[i - 1]) && (next == text.size() || !isWordChar(text[next]) || (text[next] >= '0' && text[next] <= '9')))
            {
                return true;
            }
        }
        return false;
    }

    // librashader doesn't say whether a preset moves. This looks through its files: a preset can
    // refer to others and to shaders, and these can include more.
    bool presetMoves(const std::filesystem::path& preset)
    {
        static constexpr size_t maxFiles = 1000;
        std::vector<std::filesystem::path> files{ preset };
        std::unordered_set<std::wstring> seen;

        for (size_t i = 0; i < files.size() && i < maxFiles; ++i)
        {
            const auto path = files[i].lexically_normal();
            if (!seen.insert(path.native()).second)
            {
                continue;
            }

            const auto text = readFile(path);
            const auto isPreset = RetroArchPreset::IsPreset(path.native());
            if (!isPreset && usesTime(text))
            {
                return true;
            }

            for (std::string_view rest{ text }; !rest.empty();)
            {
                const auto end = rest.find('\n');
                auto line = rest.substr(0, end);
                rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1);

                line.remove_prefix(std::min(line.find_first_not_of(" \t"), line.size()));
                const auto refers = line.starts_with("#reference") || line.starts_with("#include") ||
                                    (isPreset && line.starts_with("shader") && line.size() > 6 && line[6] >= '0' && line[6] <= '9');
                if (!refers)
                {
                    continue;
                }

                std::string_view name;
                if (const auto quote = line.find('"'); quote != std::string_view::npos)
                {
                    name = line.substr(quote + 1);
                    name = name.substr(0, name.find('"'));
                }
                else if (const auto equals = line.find('='); equals != std::string_view::npos)
                {
                    name = line.substr(equals + 1);
                    name.remove_prefix(std::min(name.find_first_not_of(" \t"), name.size()));
                    name = name.substr(0, name.find_first_of(" \t\r"));
                }
                if (!name.empty())
                {
                    files.emplace_back(path.parent_path() / til::u8u16(name));
                }
            }
        }
        return false;
    }
}

bool RetroArchPreset::IsPreset(const std::wstring_view path) noexcept
{
    static constexpr std::wstring_view extension{ L".slangp" };
    return til::ends_with_insensitive_ascii(path, extension);
}

std::shared_ptr<RetroArchPreset> RetroArchPreset::Load(ID3D11Device* const device, std::wstring path)
{
    struct Work
    {
        std::shared_ptr<RetroArchPreset> preset;
        wil::com_ptr<ID3D11Device> device;
        std::wstring path;
    };

    auto preset = std::make_shared<RetroArchPreset>();
    auto work = std::make_unique<Work>(preset, device, std::move(path));

    const auto callback = [](PTP_CALLBACK_INSTANCE instance, void* context) noexcept {
        CallbackMayRunLong(instance);
        const std::unique_ptr<Work> work{ static_cast<Work*>(context) };
        try
        {
            work->preset->_load(work->device.get(), work->path);
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            work->preset->_fail(std::move(work->path));
        }
    };
    THROW_IF_WIN32_BOOL_FALSE(TrySubmitThreadpoolCallback(callback, work.get(), nullptr));
    // The callback has it now.
    static_cast<void>(work.release());
    return preset;
}

RetroArchPreset::~RetroArchPreset()
{
#if ATLAS_HAS_LIBRASHADER
    if (_chain)
    {
        auto chain = static_cast<libra_d3d11_filter_chain_t>(_chain);
        library().chainFree(&chain);
    }
#endif
}

RetroArchPreset::State RetroArchPreset::GetState() const noexcept
{
    return _state.load(std::memory_order_acquire);
}

const std::wstring& RetroArchPreset::Error() const noexcept
{
    return _error;
}

bool RetroArchPreset::Moves() const noexcept
{
    return _moves;
}

void RetroArchPreset::_fail(std::wstring error) noexcept
{
    _error = std::move(error);
    _state.store(State::Failed, std::memory_order_release);
}

void RetroArchPreset::_load(ID3D11Device* const device, const std::wstring& path)
{
    const std::filesystem::path file{ path };
    const auto fail = [&](const std::wstring_view reason) {
        _fail(fmt::format(FMT_COMPILE(L"{}\n{}"), file.filename().native(), reason));
    };

#if ATLAS_HAS_LIBRASHADER
    const auto& l = library();
    if (!l.loaded)
    {
        fail(L"librashader.dll could not be loaded");
        return;
    }

    libra_shader_preset_t preset = nullptr;
    if (const auto error = l.presetCreate(til::u16u8(path).c_str(), &preset))
    {
        fail(describe(error));
        return;
    }
    // Making the chain takes the preset, unless it doesn't get that far.
    const auto freePreset = wil::scope_exit([&]() noexcept {
        if (preset)
        {
            if (auto error = l.presetFree(&preset))
            {
                l.errorFree(&error);
            }
        }
    });

    wil::com_ptr<ID3D11DeviceContext> context;
    THROW_IF_FAILED(device->CreateDeferredContext(0, context.addressof()));

    const filter_chain_d3d11_opt_t options{ .version = LIBRASHADER_CURRENT_VERSION };
    libra_d3d11_filter_chain_t chain = nullptr;
    if (const auto error = l.chainCreate(&preset, device, context.get(), &options, &chain))
    {
        fail(describe(error));
        return;
    }
    _chain = chain;
    THROW_IF_FAILED(context->FinishCommandList(FALSE, _commands.addressof()));

    _moves = presetMoves(file);
    _state.store(State::Ready, std::memory_order_release);
#else
    fail(L"This build has no librashader.dll");
#endif
}

bool RetroArchPreset::Draw(ID3D11DeviceContext* const context, ID3D11ShaderResourceView* const input, ID3D11RenderTargetView* const output, const u16x2 size, const size_t frame) noexcept
try
{
#if ATLAS_HAS_LIBRASHADER
    if (_commands)
    {
        // This fills the textures that come with the preset.
        context->ExecuteCommandList(_commands.get(), FALSE);
        _commands.reset();
    }

    auto chain = static_cast<libra_d3d11_filter_chain_t>(_chain);
    const libra_viewport_t viewport{ .x = 0, .y = 0, .width = size.x, .height = size.y };
    if (const auto error = library().chainFrame(&chain, context, frame, input, output, &viewport, nullptr, nullptr))
    {
        _fail(describe(error));
        return false;
    }
    return true;
#else
    return false;
#endif
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    _fail({});
    return false;
}
