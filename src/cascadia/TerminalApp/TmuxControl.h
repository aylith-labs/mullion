// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// tmux in control mode (tmux -CC): its windows are tabs here, and its panes are panes.
//
// tmux decides. What the user does to a tab or pane of it is sent as a command, and the tabs only
// change when tmux says that something did. So a tab that goes away for any other reason, such as
// its window being closed, leaves the session as it is.

#pragma once

#include "TmuxProtocol.h"

class Pane;

namespace winrt::TerminalApp::implementation
{
    struct Tab;
    struct TerminalPage;
    struct TmuxConnection;

    struct TmuxControl : std::enable_shared_from_this<TmuxControl>
    {
        TmuxControl(winrt::weak_ref<TerminalPage> page, winrt::weak_ref<winrt::TerminalApp::TerminalPaneContent> host, winrt::Windows::System::DispatcherQueue queue);
        ~TmuxControl();

        // These two are called on any thread.
        void Feed(std::wstring_view text);
        void Lost();

        bool Owns(const winrt::com_ptr<Tab>& tab) const;
        bool Owns(const winrt::TerminalApp::IPaneContent& content) const;
        bool IsHost(const winrt::com_ptr<Tab>& tab) const;
        void TabRemoved(const winrt::com_ptr<Tab>& tab);

        void NewWindow(bool sameDirectory);
        void SplitPane(const winrt::com_ptr<Tab>& tab, winrt::Microsoft::Terminal::Settings::Model::SplitDirection direction, float size, bool sameDirectory);
        void CloseWindow(const winrt::com_ptr<Tab>& tab);
        // False if it isn't one of tmux.
        bool ClosePane(const std::shared_ptr<Pane>& pane);
        void ToggleZoom(const winrt::com_ptr<Tab>& tab);
        void SwapPane(const winrt::com_ptr<Tab>& tab, winrt::Microsoft::Terminal::Settings::Model::FocusDirection direction);
        void EqualizePanes(const winrt::com_ptr<Tab>& tab);

    private:
        using Layout = ::Mullion::Tmux::Layout;
        using Lines = std::vector<std::wstring>;
        using Answer = std::function<void(bool succeeded, Lines lines)>;

        struct TmuxPane
        {
            // What it shows is asked for once its terminal has started. What tmux sends before that
            // is part of the answer.
            enum class Phase
            {
                Waiting,
                Catching,
                Live,
            };

            int64_t window{ -1 };
            winrt::com_ptr<TmuxConnection> connection;
            winrt::Microsoft::Terminal::Control::TermControl control{ nullptr };
            winrt::TerminalApp::IPaneContent content{ nullptr };
            Phase phase{ Phase::Waiting };
            bool started{ false };
            std::wstring late;

            TmuxPane();
            TmuxPane(TmuxPane&&) noexcept;
            TmuxPane& operator=(TmuxPane&&) noexcept;
            ~TmuxPane();
        };

        struct PaneSize
        {
            int64_t pane;
            int columns;
            int rows;
            bool operator==(const PaneSize&) const = default;
        };

        struct TmuxWindow
        {
            winrt::com_ptr<Tab> tab;
            winrt::hstring name;
            Layout layout;
            bool arranged{ false };
            int64_t activePane{ -1 };
            std::vector<PaneSize> asked;
            // Its panes were just put together anew, and the focus still goes from one to the next.
            bool settling{ false };
            bool wantsFocus{ false };
            std::chrono::steady_clock::time_point arrangedAt;

            TmuxWindow();
            TmuxWindow(TmuxWindow&&) noexcept;
            TmuxWindow& operator=(TmuxWindow&&) noexcept;
            ~TmuxWindow();
        };
        using WindowEntry = std::pair<const int64_t, TmuxWindow>;

        void _wake(winrt::Windows::System::DispatcherQueuePriority priority);
        void _read();
        void _line(const std::wstring& line);
        void _answered(bool succeeded);
        void _output(int64_t pane, std::wstring_view text);
        void _flushOutput();

        void _queueCommand(std::wstring command, Answer answer = {});
        void _sendQueued();
        void _send(std::wstring command, Answer answer = {});

        void _attached(TerminalPage& page);
        void _ended();
        void _sessionChanged(TerminalPage& page, int64_t session);
        void _windowReported(TerminalPage& page, std::wstring_view line);
        void _windowClosed(int64_t window);
        void _renamedByUser(int64_t window, const winrt::hstring& name);
        void _focused(int64_t pane);
        void _keys(int64_t pane, std::wstring_view keys);
        void _restore(int64_t pane);

        void _arrange(TerminalPage& page, WindowEntry& window, Layout layout, const Layout& visible, bool zoomed);
        void _arrangePanes(TerminalPage& page, WindowEntry& window);
        void _build(WindowEntry& window, const Layout& layout, std::map<int64_t, std::shared_ptr<Pane>>& parts);
        bool _matches(const std::shared_ptr<Pane>& pane, const Layout& layout, bool apply) const;
        bool _matches(const std::shared_ptr<Pane>& pane, const Layout& layout, size_t begin, size_t end, bool apply) const;
        void _activate(TerminalPage& page, WindowEntry& window);
        void _refocus(TerminalPage& page, WindowEntry& window);
        bool _settle(TerminalPage& page);
        std::shared_ptr<Pane> _newPane(TerminalPage& page, int64_t window, const Layout& leaf);

        winrt::Windows::Foundation::Size _cellSize() const;
        bool _sendSize(TerminalPage& page);
        void _sizesChanged();
        void _settleSizes();

        WindowEntry* _windowOf(const winrt::com_ptr<Tab>& tab);
        const WindowEntry* _windowOf(const winrt::com_ptr<Tab>& tab) const;
        int64_t _idOf(const winrt::TerminalApp::IPaneContent& content) const;
        std::shared_ptr<Pane> _leafOf(const WindowEntry& window, int64_t pane) const;
        winrt::Microsoft::Terminal::Control::TermControl _hostControl() const;

        winrt::weak_ref<TerminalPage> _page;
        // The pane that tmux itself runs in.
        winrt::weak_ref<winrt::TerminalApp::TerminalPaneContent> _host;
        winrt::Windows::System::DispatcherQueue _queue;

        std::mutex _lock;
        ::Mullion::Tmux::LineReader _reader;
        std::deque<std::wstring> _incoming;
        std::atomic<bool> _awake{ false };

        // All below is for the UI thread.
        winrt::Microsoft::Terminal::Settings::Model::Profile _profile{ nullptr };
        std::map<int64_t, TmuxWindow> _windows;
        std::map<int64_t, TmuxPane> _panes;
        int64_t _session{ -1 };
        int64_t _activeWindow{ -1 };
        bool _over{ false };
        bool _detaching{ false };
        std::wstring _exitReason;

        std::optional<std::wstring> _block;
        Lines _answer;
        std::deque<Answer> _answers;
        std::wstring _commands;

        int64_t _outputPane{ -1 };
        std::wstring _outputText;

        int _columns{ 0 };
        int _rows{ 0 };
        SafeDispatcherTimer _sizeTimer;

        winrt::Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _sizeChanged;
        winrt::Microsoft::Terminal::Control::TermControl::CharSent_revoker _charSent;
        winrt::Microsoft::Terminal::Control::TermControl::ConnectionStateChanged_revoker _connectionStateChanged;
    };
}
