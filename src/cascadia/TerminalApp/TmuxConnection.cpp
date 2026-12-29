// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "../../types/inc/utils.hpp"
#include "TmuxConnection.h"

using namespace winrt::Microsoft::Terminal::TerminalConnection;

namespace winrt::TerminalApp::implementation
{
    void TmuxConnection::Initialize(const Windows::Foundation::Collections::ValueSet&) const noexcept
    {
    }

    void TmuxConnection::Start()
    {
        if (Started)
        {
            Started();
        }
    }

    void TmuxConnection::WriteInput(const winrt::array_view<const char16_t> buffer)
    {
        // tmux is the terminal of the program, and answers what it asks. The terminal in the
        // pane sees the question as well, and its answer would arrive as something typed.
        if (Input && !_writing)
        {
            Input(winrt_array_to_wstring_view(buffer));
        }
    }

    void TmuxConnection::Resize(uint32_t /*rows*/, uint32_t /*columns*/)
    {
        if (Resized)
        {
            Resized();
        }
    }

    // The pane of tmux lives on. What the user closes, TmuxControl asks tmux to close.
    void TmuxConnection::Close() noexcept
    {
        Started = nullptr;
        Input = nullptr;
        Resized = nullptr;
    }

    winrt::guid TmuxConnection::SessionId() const noexcept
    {
        return _sessionId;
    }

    ConnectionState TmuxConnection::State() const noexcept
    {
        return ConnectionState::Connected;
    }

    void TmuxConnection::WriteOutput(const std::wstring_view text)
    {
        if (!text.empty())
        {
            _writing = true;
            const auto done = wil::scope_exit([this]() noexcept { _writing = false; });
            TerminalOutput.raise(winrt_wstring_to_array_view(text));
        }
    }
}
