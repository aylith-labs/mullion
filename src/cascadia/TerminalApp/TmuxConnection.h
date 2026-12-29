// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

namespace winrt::TerminalApp::implementation
{
    // What a pane of tmux is connected to: TmuxControl, which has the one connection there is.
    struct TmuxConnection : winrt::implements<TmuxConnection, Microsoft::Terminal::TerminalConnection::ITerminalConnection>
    {
        void Initialize(const Windows::Foundation::Collections::ValueSet& /*settings*/) const noexcept;
        void Start();
        void WriteInput(winrt::array_view<const char16_t> buffer);
        void Resize(uint32_t rows, uint32_t columns);
        void Close() noexcept;
        winrt::guid SessionId() const noexcept;
        Microsoft::Terminal::TerminalConnection::ConnectionState State() const noexcept;

        til::event<Microsoft::Terminal::TerminalConnection::TerminalOutputHandler> TerminalOutput;
        til::typed_event<Microsoft::Terminal::TerminalConnection::ITerminalConnection, IInspectable> StateChanged;

        void WriteOutput(std::wstring_view text);

        std::function<void()> Started;
        std::function<void(std::wstring_view)> Input;
        // There is room for another number of cells than before.
        std::function<void()> Resized;

    private:
        winrt::guid _sessionId{ ::Microsoft::Console::Utils::CreateGuid() };
        bool _writing{ false };
    };
}
