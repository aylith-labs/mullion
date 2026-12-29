// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A shader preset of RetroArch (.slangp): a chain of shaders in the Slang dialect of GLSL,
// with textures, history and feedback. librashader runs it, a DLL that is loaded with the
// first preset.

#pragma once

#include <atomic>
#include <memory>

#include "common.h"

namespace Microsoft::Console::Render::Atlas
{
    class RetroArchPreset
    {
    public:
        enum class State
        {
            Loading,
            Ready,
            Failed,
        };

        static bool IsPreset(std::wstring_view path) noexcept;
        // Compiling a big preset for the first time can take some seconds, and so this returns at
        // once and does it on another thread. The device must not be a single-threaded one.
        static std::shared_ptr<RetroArchPreset> Load(ID3D11Device* device, std::wstring path);

        RetroArchPreset() = default;
        ~RetroArchPreset();
        RetroArchPreset(const RetroArchPreset&) = delete;
        RetroArchPreset& operator=(const RetroArchPreset&) = delete;

        State GetState() const noexcept;
        // Why it failed.
        const std::wstring& Error() const noexcept;
        // Whether it looks different with every frame, even if the text stays the same.
        bool Moves() const noexcept;
        // Changes any state of the context. Fails at most once, and then the state is Failed.
        bool Draw(ID3D11DeviceContext* context, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output, u16x2 size, size_t frame) noexcept;

    private:
        void _load(ID3D11Device* device, const std::wstring& path);
        void _fail(std::wstring error) noexcept;

        std::atomic<State> _state{ State::Loading };
        // These belong to the other thread until the state changes.
        void* _chain = nullptr;
        wil::com_ptr<ID3D11CommandList> _commands;
        std::wstring _error;
        bool _moves = false;
    };
}
