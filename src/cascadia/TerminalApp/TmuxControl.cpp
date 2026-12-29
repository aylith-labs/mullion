// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TerminalPage.h"
#include "TmuxControl.h"

#include <LibraryResources.h>

#include "../../types/inc/utils.hpp"
#include "../TerminalSettingsAppAdapterLib/TerminalSettings.h"
#include "ActivityCause.h"
#include "Pane.h"
#include "TmuxConnection.h"

using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Microsoft::Terminal::TerminalConnection;
using namespace winrt::Windows::System;
using namespace winrt::Windows::UI::Xaml;
using namespace ::Mullion;

namespace winrt::TerminalApp::implementation
{
#pragma region The window

    void TerminalPage::_ListenForTmux(const winrt::TerminalApp::TerminalPaneContent& content)
    {
        // The control owns this handler, and the content owns the control.
        // It is called on the thread of the connection.
        content.GetTermControl().EnterTmuxControl([page = get_weak(), weakContent = winrt::make_weak(content), queue = DispatcherQueue::GetForCurrentThread()](auto&&, const EnterTmuxControlEventArgs& args) {
            const auto strong = weakContent.get();
            if (!strong)
            {
                return;
            }
            if (!winrt::get_self<TerminalPaneContent>(strong)->AllowTmuxControl())
            {
                queue.TryEnqueue([weakContent]() {
                    if (const auto host = weakContent.get())
                    {
                        host.GetTermControl().InjectTextAtCursor(RS_(L"TmuxControlOff") + L"\r\n");
                    }
                });
                return;
            }

            // It is over when the control lets go of the callback, whatever the reason.
            const auto tmux = std::make_shared<TmuxControl>(page, weakContent, queue);
            const std::shared_ptr<TmuxControl> feed{ tmux.get(), [tmux](TmuxControl*) { tmux->Lost(); } };
            args.InputCallback([feed](const winrt::array_view<const char16_t> text) {
                feed->Feed(winrt_array_to_wstring_view(text));
            });
        });
    }

    // The tmux that a tab is a window of.
    std::shared_ptr<TmuxControl> TerminalPage::_TmuxOf(const winrt::com_ptr<Tab>& tab) const
    {
        const auto it = std::ranges::find_if(_tmuxControls, [&](const auto& tmux) { return tmux->Owns(tab); });
        return it != _tmuxControls.end() ? *it : nullptr;
    }

    // The tmux that has a pane.
    std::shared_ptr<TmuxControl> TerminalPage::_TmuxOf(const IPaneContent& content) const
    {
        const auto it = std::ranges::find_if(_tmuxControls, [&](const auto& tmux) { return tmux->Owns(content); });
        return it != _tmuxControls.end() ? *it : nullptr;
    }

    // Also true for the tab that tmux itself runs in. Neither can go to another window.
    bool TerminalPage::_HeldByTmux(const winrt::com_ptr<Tab>& tab) const
    {
        return std::ranges::any_of(_tmuxControls, [&](const auto& tmux) { return tmux->Owns(tab) || tmux->IsHost(tab); });
    }

    // Whether a new terminal is just that, and not one of a profile or for a program.
    bool TerminalPage::_IsPlainTerminal(const INewContentArgs& args)
    {
        if (!args)
        {
            return true;
        }
        const auto terminal = args.try_as<NewTerminalArgs>();
        return terminal && !terminal.ProfileIndex() && terminal.Profile().empty() && terminal.Commandline().empty() && terminal.StartingDirectory().empty();
    }

#pragma endregion

    static constexpr std::wstring_view WindowFormat{ L"'#{window_id} #{window_active} #{pane_id} #{window_layout} #{window_visible_layout} #{window_flags} #{window_name}'" };

    // tmux has one cell between two panes, and so there is one around each pane here: the
    // borders, and this.
    static void _adjustSettings(winrt::Microsoft::Terminal::Settings::TerminalSettings& settings)
    {
        settings.Padding(L"2, 4");
        settings.ScrollState(ScrollbarState::Hidden);
    }

    // In here, because Tab and TmuxConnection are only known by name in the header.
    TmuxControl::TmuxPane::TmuxPane() = default;
    TmuxControl::TmuxPane::TmuxPane(TmuxPane&&) noexcept = default;
    TmuxControl::TmuxPane& TmuxControl::TmuxPane::operator=(TmuxPane&&) noexcept = default;
    TmuxControl::TmuxPane::~TmuxPane() = default;
    TmuxControl::TmuxWindow::TmuxWindow() = default;
    TmuxControl::TmuxWindow::TmuxWindow(TmuxWindow&&) noexcept = default;
    TmuxControl::TmuxWindow& TmuxControl::TmuxWindow::operator=(TmuxWindow&&) noexcept = default;
    TmuxControl::TmuxWindow::~TmuxWindow() = default;

    TmuxControl::TmuxControl(winrt::weak_ref<TerminalPage> page, winrt::weak_ref<winrt::TerminalApp::TerminalPaneContent> host, DispatcherQueue queue) :
        _page{ std::move(page) },
        _host{ std::move(host) },
        _queue{ std::move(queue) }
    {
    }

    TmuxControl::~TmuxControl() = default;

#pragma region Reading and writing

    void TmuxControl::Feed(const std::wstring_view text)
    {
        {
            const std::lock_guard lock{ _lock };
            _reader.Feed(text, [&](std::wstring line) { _incoming.emplace_back(std::move(line)); });
        }
        _wake(DispatcherQueuePriority::Normal);
    }

    void TmuxControl::_wake(const DispatcherQueuePriority priority)
    {
        if (!_awake.exchange(true))
        {
            _queue.TryEnqueue(priority, [self = shared_from_this()]() {
                self->_awake.store(false);
                self->_read();
            });
        }
    }

    // The connection that tmux was on is gone, or the pane it was in.
    void TmuxControl::Lost()
    try
    {
        _queue.TryEnqueue([self = shared_from_this()]() { self->_ended(); });
    }
    CATCH_LOG()

    void TmuxControl::_read()
    try
    {
        // Everything that opens and closes here does so because tmux said so.
        ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"tmux" } };

        // A program can print more than there is time for. The window has to stay usable.
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds{ 10 };
        while (!_over)
        {
            std::wstring line;
            {
                const std::lock_guard lock{ _lock };
                if (_incoming.empty())
                {
                    break;
                }
                line = std::move(_incoming.front());
                _incoming.pop_front();
            }
            _line(line);

            if (std::chrono::steady_clock::now() > until)
            {
                _wake(DispatcherQueuePriority::Low);
                break;
            }
        }
        _flushOutput();
    }
    CATCH_LOG()

    void TmuxControl::_line(const std::wstring& line)
    {
        if (line == L"\x1b")
        {
            _ended();
            return;
        }

        std::wstring_view rest{ line };
        const auto word = Tmux::NextWord(rest);

        // The answer to a command can have any text in it, even that of an end. It ends with
        // the numbers it began with.
        if (_block)
        {
            const auto failed = word == L"%error";
            if ((failed || word == L"%end") && rest == *_block)
            {
                _answered(!failed);
            }
            else
            {
                _answer.emplace_back(line);
            }
            return;
        }

        if (word == L"%output")
        {
            if (const auto pane = Tmux::Id(L'%', Tmux::NextWord(rest)))
            {
                _output(*pane, rest);
            }
            return;
        }
        _flushOutput();

        const auto page = _page.get();
        if (!page)
        {
            return;
        }

        if (word == L"%begin")
        {
            _block = std::wstring{ rest };
            _answer.clear();
        }
        else if (word == L"%session-changed")
        {
            if (const auto session = Tmux::Id(L'$', Tmux::NextWord(rest)))
            {
                _sessionChanged(*page, *session);
            }
        }
        else if (word == L"%window-add")
        {
            // Not for those that a new session starts with, which come before it.
            const auto window = Tmux::Id(L'@', Tmux::NextWord(rest));
            if (window && _session >= 0)
            {
                _send(fmt::format(FMT_COMPILE(L"display-message -p -t @{} {}"), *window, WindowFormat), [this](const bool succeeded, const Lines lines) {
                    const auto strong = _page.get();
                    if (strong && succeeded && !lines.empty())
                    {
                        _windowReported(*strong, lines.front());
                    }
                });
            }
        }
        else if (word == L"%window-close" || word == L"%unlinked-window-close")
        {
            if (const auto window = Tmux::Id(L'@', Tmux::NextWord(rest)))
            {
                _windowClosed(*window);
            }
        }
        else if (word == L"%window-renamed")
        {
            const auto window = Tmux::Id(L'@', Tmux::NextWord(rest));
            if (const auto it = _windows.find(window.value_or(-1)); it != _windows.end())
            {
                it->second.name = winrt::hstring{ rest };
                it->second.tab->SetTabText(it->second.name);
            }
        }
        else if (word == L"%window-pane-changed")
        {
            const auto window = Tmux::Id(L'@', Tmux::NextWord(rest));
            const auto pane = Tmux::Id(L'%', Tmux::NextWord(rest));
            if (const auto it = _windows.find(window.value_or(-1)); pane && it != _windows.end())
            {
                // It may not be here yet: a new pane is said to be the active one first.
                it->second.activePane = *pane;
                _activate(*page, *it);
            }
        }
        else if (word == L"%session-window-changed")
        {
            const auto session = Tmux::Id(L'$', Tmux::NextWord(rest));
            const auto window = Tmux::Id(L'@', Tmux::NextWord(rest));
            if (session == _session && window)
            {
                _activeWindow = *window;
                // Somebody who looks at another tab stays there.
                const auto it = _windows.find(*window);
                uint32_t index{};
                if (it != _windows.end() && Owns(page->_GetFocusedTabImpl()) && page->_tabs.IndexOf(*it->second.tab, index))
                {
                    page->_SelectTab(index);
                }
            }
        }
        else if (word == L"%layout-change")
        {
            const auto window = Tmux::Id(L'@', Tmux::NextWord(rest));
            auto layout = Tmux::ParseLayout(Tmux::NextWord(rest));
            const auto visible = Tmux::ParseLayout(Tmux::NextWord(rest));
            if (const auto it = _windows.find(window.value_or(-1)); layout && it != _windows.end())
            {
                const auto shown = visible.value_or(*layout);
                _arrange(*page, *it, std::move(*layout), shown, rest.find(L'Z') != std::wstring_view::npos);
            }
        }
        else if (word == L"%exit")
        {
            _exitReason = rest;
        }
    }

    void TmuxControl::_answered(const bool succeeded)
    {
        const auto numbers = std::exchange(_block, std::nullopt);
        auto lines = std::exchange(_answer, {});

        // The last number says whether it was asked for in here. The first answer isn't: it is
        // to the command that started tmux.
        const auto flags = Tmux::Number(std::wstring_view{ *numbers }.substr(numbers->rfind(L' ') + 1));
        if ((flags.value_or(1) & 1) == 0)
        {
            if (const auto control = _hostControl(); control && !succeeded)
            {
                for (const auto& line : lines)
                {
                    control.InjectTextAtCursor(winrt::hstring{ line + L"\r\n" });
                }
            }
            return;
        }

        if (!_answers.empty())
        {
            const auto answer = std::move(_answers.front());
            _answers.pop_front();
            if (answer)
            {
                answer(succeeded, std::move(lines));
            }
        }
    }

    void TmuxControl::_output(const int64_t id, const std::wstring_view text)
    {
        const auto it = _panes.find(id);
        if (it == _panes.end() || it->second.phase == TmuxPane::Phase::Waiting)
        {
            return;
        }
        if (it->second.phase == TmuxPane::Phase::Catching)
        {
            it->second.late += Tmux::Unescape(text);
            return;
        }

        if (_outputPane != id || _outputText.size() > 64 * 1024)
        {
            _flushOutput();
            _outputPane = id;
        }
        _outputText += Tmux::Unescape(text);
    }

    void TmuxControl::_flushOutput()
    {
        const auto text = std::exchange(_outputText, {});
        const auto it = _panes.find(std::exchange(_outputPane, -1));
        if (it != _panes.end() && !text.empty())
        {
            const auto connection = it->second.connection;
            connection->WriteOutput(text);
        }
    }

    void TmuxControl::_queueCommand(std::wstring command, Answer answer)
    {
        if (!command.ends_with(L'\n'))
        {
            command.push_back(L'\n');
        }
        _commands += command;
        _answers.emplace_back(std::move(answer));
    }

    void TmuxControl::_sendQueued()
    {
        const auto commands = std::exchange(_commands, {});
        const auto control = _hostControl();
        // Once tmux detaches, it is the shell that reads what comes next, and it would run that.
        if (!commands.empty() && !_over && !_detaching && control)
        {
            control.SendTmuxCommand(commands);
        }
    }

    void TmuxControl::_send(std::wstring command, Answer answer)
    {
        _queueCommand(std::move(command), std::move(answer));
        _sendQueued();
    }

#pragma endregion

#pragma region The session

    void TmuxControl::_attached(TerminalPage& page)
    {
        const auto content = _host.get();
        const auto control = _hostControl();
        if (!content || !control)
        {
            _ended();
            return;
        }
        _profile = content.GetProfile();

        page._tmuxControls.emplace_back(shared_from_this());
        page._CreateNewTabFlyout();
        control.InjectTextAtCursor(RS_(L"TmuxControlInfo") + L"\r\n");

        const auto weak = weak_from_this();
        // What is typed there doesn't reach tmux. See ControlCore::_sendInputToConnection.
        _charSent = control.CharSent(winrt::auto_revoke, [weak](auto&&, const CharSentEventArgs& args) {
            const auto self = weak.lock();
            if (self && (args.Character() == L'q' || args.Character() == L'Q'))
            {
                self->_send(L"detach-client");
                self->_detaching = true;
            }
        });
        _connectionStateChanged = control.ConnectionStateChanged(winrt::auto_revoke, [weak](auto&&, auto&&) {
            const auto self = weak.lock();
            const auto host = self ? self->_hostControl() : nullptr;
            if (host && host.ConnectionState() >= ConnectionState::Closed)
            {
                self->Lost();
            }
        });
        _sizeChanged = page._tabContent.SizeChanged(winrt::auto_revoke, [weak](auto&&, auto&&) {
            if (const auto self = weak.lock())
            {
                self->_sizesChanged();
            }
        });
        _sizeTimer.Interval(std::chrono::milliseconds{ 100 });
        _sizeTimer.Tick([weak](auto&&, auto&&) {
            if (const auto self = weak.lock())
            {
                self->_settleSizes();
            }
        });
    }

    void TmuxControl::_ended()
    try
    {
        if (std::exchange(_over, true))
        {
            return;
        }
        ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"tmux" } };
        const auto self = shared_from_this();

        _sizeChanged.revoke();
        _charSent.revoke();
        _connectionStateChanged.revoke();
        _sizeTimer.Destroy();
        _answers.clear();
        _commands.clear();

        const auto page = _page.get();
        const auto windows = std::exchange(_windows, {});
        const auto panes = std::exchange(_panes, {});
        if (!page)
        {
            return;
        }

        const auto erased = std::erase(page->_tmuxControls, self);
        const auto focused = page->_GetFocusedTabImpl();
        const auto lookedAtTmux = std::ranges::any_of(windows, [&](const auto& window) { return window.second.tab == focused; });
        for (const auto& [_, window] : windows)
        {
            window.tab->Close();
        }

        const auto host = _host.get();
        const auto hostTab = host ? page->_FindPaneWith(host).first : nullptr;
        uint32_t index{};
        if (lookedAtTmux && hostTab && page->_tabs.IndexOf(*hostTab, index))
        {
            page->_SelectTab(index);
        }
        if (const auto control = _hostControl(); control && !_exitReason.empty())
        {
            control.InjectTextAtCursor(winrt::hstring{ L"tmux: " + _exitReason + L"\r\n" });
        }
        if (erased)
        {
            page->_CreateNewTabFlyout();
        }
    }
    CATCH_LOG()

    void TmuxControl::_sessionChanged(TerminalPage& page, const int64_t session)
    {
        if (_session < 0)
        {
            _attached(page);
            if (_over)
            {
                return;
            }
        }
        if (_session == session)
        {
            return;
        }

        _session = session;
        _activeWindow = -1;
        while (!_windows.empty())
        {
            _windowClosed(_windows.begin()->first);
        }

        _sendSize(page);
        _send(fmt::format(FMT_COMPILE(L"list-windows -t ${} -F {}"), session, WindowFormat), [this](const bool /*succeeded*/, const Lines lines) {
            const auto strong = _page.get();
            if (!strong)
            {
                return;
            }
            for (const auto& line : lines)
            {
                _windowReported(*strong, line);
            }
            const auto active = _windows.find(_activeWindow);
            uint32_t index{};
            if (active != _windows.end() && strong->_tabs.IndexOf(*active->second.tab, index))
            {
                strong->_SelectTab(index);
            }
        });
    }

    void TmuxControl::_windowReported(TerminalPage& page, std::wstring_view line)
    {
        const auto id = Tmux::Id(L'@', Tmux::NextWord(line));
        const auto active = Tmux::NextWord(line) == L"1";
        const auto activePane = Tmux::Id(L'%', Tmux::NextWord(line));
        auto layout = Tmux::ParseLayout(Tmux::NextWord(line));
        const auto visible = Tmux::ParseLayout(Tmux::NextWord(line));
        const auto zoomed = Tmux::NextWord(line).find(L'Z') != std::wstring_view::npos;
        if (!id || !layout)
        {
            return;
        }
        if (active)
        {
            _activeWindow = *id;
        }

        auto it = _windows.find(*id);
        if (it == _windows.end())
        {
            // Behind the others of this session, or the tab that tmux is in.
            uint32_t position{};
            const auto behind = [&](const winrt::com_ptr<Tab>& tab) {
                uint32_t index{};
                if (tab && page._tabs.IndexOf(*tab, index))
                {
                    position = std::max(position, index + 1);
                }
            };
            for (const auto& [_, other] : _windows)
            {
                behind(other.tab);
            }
            if (const auto host = _host.get(); host && position == 0)
            {
                behind(page._FindPaneWith(host).first);
            }

            const auto before = page._GetFocusedTab();
            const auto first = layout->FirstPane();
            std::shared_ptr<Pane> pane;
            layout->ForEachPane([&](const Layout& leaf) {
                if (leaf.pane == first)
                {
                    pane = _newPane(page, *id, leaf);
                }
            });
            const auto tab = page._GetTabImpl(page._CreateNewTabFromPane(pane, position));

            it = _windows.try_emplace(*id).first;
            it->second.tab = tab;
            it->second.name = winrt::hstring{ line };
            tab->HidePaneTitlebars();
            tab->SetTabText(it->second.name);
            tab->TabTextChanged([weak = weak_from_this(), window = *id](const winrt::hstring& text) {
                if (const auto self = weak.lock())
                {
                    self->_renamedByUser(window, text);
                }
            });
            tab->ClosePaneInstead = [weak = weak_from_this()](const std::shared_ptr<Pane>& closing) {
                const auto self = weak.lock();
                return self && self->ClosePane(closing);
            };

            // A new tab is selected. This one may be somebody else's.
            uint32_t index{};
            if (!active && before && page._tabs.IndexOf(before, index))
            {
                page._SelectTab(index);
            }
        }

        it->second.activePane = activePane.value_or(-1);
        const auto shown = visible.value_or(*layout);
        _arrange(page, *it, std::move(*layout), shown, zoomed);
    }

    void TmuxControl::_windowClosed(const int64_t id)
    {
        if (const auto window = _windows.extract(id))
        {
            std::erase_if(_panes, [&](const auto& pane) { return pane.second.window == id; });
            window.mapped().tab->Close();
        }
    }

    void TmuxControl::_renamedByUser(const int64_t id, const winrt::hstring& name)
    {
        const auto it = _windows.find(id);
        if (it == _windows.end() || it->second.name == name)
        {
            return;
        }
        if (name.empty())
        {
            // The name that tmux gives it, which it will tell.
            _send(fmt::format(FMT_COMPILE(L"set-window-option -t @{} automatic-rename on"), id));
            it->second.tab->SetTabText(it->second.name);
            return;
        }
        it->second.name = name;
        _send(fmt::format(FMT_COMPILE(L"rename-window -t @{} {}"), id, Tmux::Quote(name)));
    }

    void TmuxControl::_focused(const int64_t id)
    {
        const auto pane = _panes.find(id);
        const auto window = pane != _panes.end() ? _windows.find(pane->second.window) : _windows.end();
        // The focus goes from one to the next while panes are arranged. Only where it ends counts,
        // or what the user clicked.
        const auto focus = pane != _panes.end() ? pane->second.control.FocusState() : FocusState::Unfocused;
        if (window == _windows.end() || focus == FocusState::Unfocused || (window->second.settling && focus != FocusState::Pointer))
        {
            return;
        }
        if (std::exchange(window->second.activePane, id) != id)
        {
            _queueCommand(fmt::format(FMT_COMPILE(L"select-pane -t %{}"), id));
        }
        if (std::exchange(_activeWindow, window->first) != window->first)
        {
            _queueCommand(fmt::format(FMT_COMPILE(L"select-window -t @{}"), window->first));
        }
        _sendQueued();
    }

    void TmuxControl::_keys(const int64_t id, const std::wstring_view keys)
    {
        for (auto& command : Tmux::SendKeys(id, keys))
        {
            _queueCommand(std::move(command));
        }
        _sendQueued();
    }

    // Asks for what a pane shows, and what scrolled out of it.
    void TmuxControl::_restore(const int64_t id)
    {
        struct Parts
        {
            Lines scrolled;
            Lines saved;
            Lines screen;
        };
        const auto parts = std::make_shared<Parts>();
        const auto history = std::max(1, _profile.HistorySize());

        const auto started = _panes.find(id);
        if (started == _panes.end())
        {
            return;
        }
        started->second.started = true;

        _queueCommand(fmt::format(FMT_COMPILE(L"capture-pane -epqCJ -S -{} -E -1 -t %{}"), history, id), [parts](const bool succeeded, Lines lines) {
            if (succeeded)
            {
                parts->scrolled = std::move(lines);
            }
        });
        _queueCommand(fmt::format(FMT_COMPILE(L"capture-pane -aepqCJ -t %{}"), id), [parts](const bool succeeded, Lines lines) {
            if (succeeded)
            {
                parts->saved = std::move(lines);
            }
        });
        _queueCommand(fmt::format(FMT_COMPILE(L"capture-pane -epqCJ -t %{}"), id), [this, id, parts](const bool succeeded, Lines lines) {
            if (succeeded)
            {
                parts->screen = std::move(lines);
            }
            if (const auto it = _panes.find(id); it != _panes.end())
            {
                it->second.phase = TmuxPane::Phase::Catching;
            }
        });
        _queueCommand(fmt::format(FMT_COMPILE(L"display-message -p -t %{} '{}'"), id, Tmux::PaneStateFormat), [this, id, parts](const bool succeeded, const Lines lines) {
            const auto it = _panes.find(id);
            if (it == _panes.end())
            {
                return;
            }
            const auto state = succeeded && !lines.empty() ? Tmux::PaneState::Parse(lines.front()) : std::nullopt;
            auto text = state.value_or(Tmux::PaneState{}).Restore(parts->scrolled, parts->saved, parts->screen);
            text += std::exchange(it->second.late, {});
            it->second.phase = TmuxPane::Phase::Live;
            const auto connection = it->second.connection;
            connection->WriteOutput(text);
        });
        _sendQueued();
    }

#pragma endregion

#pragma region Tabs and panes

    TmuxControl::WindowEntry* TmuxControl::_windowOf(const winrt::com_ptr<Tab>& tab)
    {
        const auto it = std::ranges::find_if(_windows, [&](const auto& window) { return tab && window.second.tab == tab; });
        return it != _windows.end() ? &*it : nullptr;
    }

    const TmuxControl::WindowEntry* TmuxControl::_windowOf(const winrt::com_ptr<Tab>& tab) const
    {
        const auto it = std::ranges::find_if(_windows, [&](const auto& window) { return tab && window.second.tab == tab; });
        return it != _windows.end() ? &*it : nullptr;
    }

    int64_t TmuxControl::_idOf(const IPaneContent& content) const
    {
        const auto it = std::ranges::find_if(_panes, [&](const auto& pane) { return content && pane.second.content == content; });
        return it != _panes.end() ? it->first : -1;
    }

    // Looked for each time: a pane that is split or gets the place of another is another object.
    std::shared_ptr<Pane> TmuxControl::_leafOf(const WindowEntry& window, const int64_t id) const
    {
        const auto it = _panes.find(id);
        const auto root = window.second.tab->GetRootPane();
        if (it == _panes.end() || !root)
        {
            return nullptr;
        }
        std::shared_ptr<Pane> found;
        root->WalkTree([&](const auto& pane) {
            if (pane->GetContent() == it->second.content)
            {
                found = pane;
            }
        });
        return found;
    }

    TermControl TmuxControl::_hostControl() const
    {
        const auto host = _host.get();
        return host ? host.GetTermControl() : nullptr;
    }

    std::shared_ptr<Pane> TmuxControl::_newPane(TerminalPage& page, const int64_t window, const Layout& leaf)
    {
        const auto id = leaf.pane;
        auto& pane = _panes[id];
        pane = TmuxPane{};
        pane.window = window;
        pane.connection = winrt::make_self<TmuxConnection>();

        const auto settings = winrt::Microsoft::Terminal::Settings::TerminalSettings::CreateWithProfile(page._settings, page._currentWindowSettings(), _profile);
        _adjustSettings(*settings.DefaultSettings());
        pane.control = page._CreateNewControlAndContent(settings, *pane.connection);
        pane.control.SetFixedSize(leaf.width, leaf.height);

        const auto content = winrt::make_self<TerminalPaneContent>(_profile, page._terminalSettingsCache, pane.control);
        content->AdjustSettings(_adjustSettings);
        pane.content = content.as<IPaneContent>();

        const auto weak = weak_from_this();
        pane.connection->Started = [weak, id]() {
            if (const auto self = weak.lock())
            {
                self->_restore(id);
            }
        };
        pane.connection->Input = [weak, id, queue = _queue](const std::wstring_view keys) {
            if (!queue.HasThreadAccess())
            {
                queue.TryEnqueue([weak, id, keys = std::wstring{ keys }]() {
                    if (const auto self = weak.lock())
                    {
                        self->_keys(id, keys);
                    }
                });
            }
            else if (const auto self = weak.lock())
            {
                self->_keys(id, keys);
            }
        };
        pane.connection->Resized = [weak, queue = _queue]() {
            queue.TryEnqueue([weak]() {
                if (const auto self = weak.lock())
                {
                    self->_sizesChanged();
                }
            });
        };
        pane.control.GotFocus([weak, id](auto&&, auto&&) {
            if (const auto self = weak.lock())
            {
                self->_focused(id);
            }
        });

        auto result = std::make_shared<Pane>(pane.content);
        page._recordPaneOpened(result);
        return result;
    }

    void TmuxControl::_arrange(TerminalPage& page, WindowEntry& window, Layout layout, const Layout& visible, const bool zoomed)
    {
        const auto tab = window.second.tab;
        const auto changed = !window.second.arranged || !window.second.layout.SameShape(layout);
        if (changed)
        {
            window.second.settling = true;
            window.second.arrangedAt = std::chrono::steady_clock::now();
            window.second.wantsFocus = window.second.wantsFocus || !window.second.arranged || std::ranges::any_of(_panes, [&](const auto& pane) {
                return pane.second.window == window.first && pane.second.control.FocusState() != FocusState::Unfocused;
            });
        }
        window.second.layout = std::move(layout);
        window.second.arranged = true;
        window.second.asked.clear();

        if (tab->IsZoomed() && (changed || !zoomed))
        {
            tab->ExitZoom();
        }
        if (changed)
        {
            _arrangePanes(page, window);
        }

        const auto setSize = [&](const Layout& leaf) {
            if (const auto it = _panes.find(leaf.pane); it != _panes.end())
            {
                it->second.control.SetFixedSize(leaf.width, leaf.height);
            }
        };
        window.second.layout.ForEachPane([&](const Layout& leaf) {
            // The others keep the size they had before one of them was zoomed.
            if (!visible.Contains(leaf.pane))
            {
                setSize(leaf);
            }
        });
        visible.ForEachPane(setSize);
        _matches(tab->GetRootPane(), window.second.layout, true);

        if (zoomed)
        {
            window.second.activePane = visible.FirstPane();
        }
        _activate(page, window);
        if (zoomed && !tab->IsZoomed() && tab->GetLeafPaneCount() > 1)
        {
            tab->EnterZoom();
        }

        if (changed)
        {
            // XAML looks for another one to focus once a pane that had the focus is taken out. That
            // is after this, and what is typed would go there.
            _queue.TryEnqueue(DispatcherQueuePriority::Low, [weak = weak_from_this(), id = window.first]() {
                const auto self = weak.lock();
                const auto strong = self ? self->_page.get() : nullptr;
                if (!strong)
                {
                    return;
                }
                if (const auto it = self->_windows.find(id); it != self->_windows.end())
                {
                    self->_refocus(*strong, *it);
                }
            });
            _sizesChanged();
        }
    }

    // Gives the focus back to the pane that tmux says is the active one.
    void TmuxControl::_refocus(TerminalPage& page, WindowEntry& window)
    {
        const auto tab = window.second.tab;
        const auto pane = _leafOf(window, window.second.activePane);
        if (!pane)
        {
            return;
        }
        tab->ActivatePane(pane);
        const auto it = _panes.find(window.second.activePane);
        if (window.second.wantsFocus && page._GetFocusedTabImpl() == tab && it->second.control.FocusState() == FocusState::Unfocused)
        {
            pane->GetContent().Focus(FocusState::Programmatic);
        }
    }

    // False while a new pane still slides in. Its size, and that of the one next to it, is only
    // right once it is there.
    bool TmuxControl::_settle(TerminalPage& page)
    {
        for (auto& window : _windows)
        {
            if (!window.second.settling)
            {
                continue;
            }
            auto slides = false;
            if (const auto root = window.second.tab->GetRootPane())
            {
                root->WalkTree([&](const auto& pane) {
                    const auto element = pane->GetRootElement();
                    slides = slides || !std::isnan(element.Width()) || !std::isnan(element.Height());
                });
            }
            if (slides && std::chrono::steady_clock::now() - window.second.arrangedAt < std::chrono::seconds{ 1 })
            {
                return false;
            }
            _refocus(page, window);
            window.second.settling = false;
            window.second.wantsFocus = false;
        }
        return true;
    }

    void TmuxControl::_activate(TerminalPage& page, WindowEntry& window)
    {
        const auto tab = window.second.tab;
        const auto pane = _leafOf(window, window.second.activePane);
        if (pane && pane != tab->GetActivePane())
        {
            tab->ActivatePane(pane);
            if (page._GetFocusedTabImpl() == tab)
            {
                pane->GetContent().Focus(FocusState::Programmatic);
            }
        }
    }

    // Makes the panes of the tab those of the layout, at the places they have there.
    void TmuxControl::_arrangePanes(TerminalPage& page, WindowEntry& window)
    {
        const auto tab = window.second.tab;
        const auto& layout = window.second.layout;

        std::vector<Layout> added;
        layout.ForEachPane([&](const Layout& leaf) {
            // One that was in another window is made anew. The other one will lose it.
            if (const auto it = _panes.find(leaf.pane); it != _panes.end() && it->second.window != window.first)
            {
                _panes.erase(it);
            }
            if (!_leafOf(window, leaf.pane))
            {
                added.emplace_back(leaf);
            }
        });

        const auto contents = [&]() {
            std::vector<IPaneContent> found;
            tab->GetRootPane()->WalkTree([&](const auto& pane) {
                if (const auto content = pane->GetContent())
                {
                    found.emplace_back(content);
                }
            });
            return found;
        };
        const auto find = [&](const IPaneContent& content) {
            std::shared_ptr<Pane> found;
            tab->GetRootPane()->WalkTree([&](const auto& pane) {
                if (pane->GetContent() == content)
                {
                    found = pane;
                }
            });
            return found;
        };
        const auto remove = [&](const IPaneContent& content) {
            const auto pane = find(content);
            if (pane && tab->GetLeafPaneCount() > 1)
            {
                const auto detached = tab->DetachPane(pane);
                _panes.erase(_idOf(content));
                if (detached)
                {
                    detached->Shutdown();
                }
            }
        };

        // Most of the time, one pane was split or one was closed. All others stay as they are.
        if (added.size() == 1 && contents().size() + 1 == static_cast<size_t>(layout.Panes()))
        {
            const auto [parent, index] = layout.ParentOf(added.front().pane);
            if (parent)
            {
                const auto after = index > 0;
                const auto sibling = _leafOf(window, parent->children[after ? index - 1 : index + 1].pane);
                if (sibling)
                {
                    const auto columns = parent->kind == Layout::Kind::Columns;
                    const auto direction = columns ? (after ? SplitDirection::Right : SplitDirection::Left) : (after ? SplitDirection::Down : SplitDirection::Up);
                    const auto first = after ? index - 1 : index;
                    const auto share = parent->Share(first, first + 1, first + 2);
                    tab->SplitPaneAt(sibling, direction, after ? 1.0f - share : share, _newPane(page, window.first, added.front()));
                }
            }
        }
        else if (added.empty())
        {
            for (const auto& content : contents())
            {
                if (!layout.Contains(_idOf(content)))
                {
                    remove(content);
                }
            }
        }
        if (_matches(tab->GetRootPane(), layout, false))
        {
            return;
        }

        // Anything else: take the panes apart, and put them together again from the first one.
        const auto sizeOf = [&](const int64_t id) {
            Layout found;
            layout.ForEachPane([&](const Layout& leaf) {
                if (leaf.pane == id)
                {
                    found = leaf;
                }
            });
            return found;
        };
        const auto first = layout.FirstPane();
        if (!_leafOf(window, first))
        {
            tab->SplitPaneAt(find(contents().front()), SplitDirection::Right, 0.5f, _newPane(page, window.first, sizeOf(first)));
        }

        std::map<int64_t, std::shared_ptr<Pane>> parts;
        for (const auto& content : contents())
        {
            const auto id = _idOf(content);
            if (id == first)
            {
                continue;
            }
            if (layout.Contains(id))
            {
                parts[id] = tab->DetachPane(find(content));
            }
            else
            {
                remove(content);
            }
        }
        layout.ForEachPane([&](const Layout& leaf) {
            if (leaf.pane != first && !parts.contains(leaf.pane))
            {
                parts[leaf.pane] = _newPane(page, window.first, leaf);
            }
        });
        _build(window, layout, parts);
    }

    void TmuxControl::_build(WindowEntry& window, const Layout& layout, std::map<int64_t, std::shared_ptr<Pane>>& parts)
    {
        // The first pane of each part has all of its place, until it is that part's turn.
        const auto direction = layout.kind == Layout::Kind::Columns ? SplitDirection::Right : SplitDirection::Down;
        for (size_t i = 1; i < layout.children.size(); ++i)
        {
            const auto before = _leafOf(window, layout.children[i - 1].FirstPane());
            const auto pane = parts[layout.children[i].FirstPane()];
            if (before && pane)
            {
                window.second.tab->SplitPaneAt(before, direction, 1.0f - layout.Share(i - 1, i, layout.children.size()), pane);
            }
        }
        for (const auto& child : layout.children)
        {
            _build(window, child, parts);
        }
    }

    // Whether a pane is divided as the layout says, however the splits are nested: tmux divides a
    // part into any number of columns, and a pane has two halves. Can set how large they are, too.
    bool TmuxControl::_matches(const std::shared_ptr<Pane>& pane, const Layout& layout, const bool apply) const
    {
        if (!pane)
        {
            return false;
        }
        if (layout.kind == Layout::Kind::Pane)
        {
            const auto content = pane->GetContent();
            return content && _idOf(content) == layout.pane;
        }
        return _matches(pane, layout, 0, layout.children.size(), apply);
    }

    bool TmuxControl::_matches(const std::shared_ptr<Pane>& pane, const Layout& layout, const size_t begin, const size_t end, const bool apply) const
    {
        if (end - begin == 1)
        {
            return _matches(pane, layout.children[begin], apply);
        }
        const auto first = pane->FirstChild();
        const auto second = pane->SecondChild();
        if (!first || !second || pane->SplitsColumns() != (layout.kind == Layout::Kind::Columns))
        {
            return false;
        }

        const auto panes = first->GetLeafPaneCount();
        auto middle = begin;
        for (auto counted = 0; middle < end && counted < panes; ++middle)
        {
            counted += layout.children[middle].Panes();
        }
        if (middle == end || !_matches(first, layout, begin, middle, apply) || !_matches(second, layout, middle, end, apply))
        {
            return false;
        }
        if (apply)
        {
            pane->SplitPosition(layout.Share(begin, middle, end));
        }
        return true;
    }

#pragma endregion

#pragma region Sizes

    winrt::Windows::Foundation::Size TmuxControl::_cellSize() const
    {
        // tmux has one size for all, so the largest one has to fit.
        winrt::Windows::Foundation::Size cell{};
        for (const auto& [_, pane] : _panes)
        {
            if (pane.started)
            {
                const auto size = pane.control.CharacterDimensions();
                cell.Width = std::max(cell.Width, size.Width);
                cell.Height = std::max(cell.Height, size.Height);
            }
        }
        const auto control = _hostControl();
        return cell.Width > 0 || !control ? cell : control.CharacterDimensions();
    }

    // Tells tmux how large its windows can be. False if it knows.
    bool TmuxControl::_sendSize(TerminalPage& page)
    {
        const auto cell = _cellSize();
        const auto width = page._tabContent.ActualWidth();
        const auto height = page._tabContent.ActualHeight();
        if (width <= 0 || height <= 0 || cell.Width <= 0 || cell.Height <= 0)
        {
            return false;
        }
        const auto columns = Tmux::CellsIn(width, cell.Width);
        const auto rows = Tmux::CellsIn(height, cell.Height);
        if (columns == _columns && rows == _rows)
        {
            return false;
        }
        _columns = columns;
        _rows = rows;
        _send(fmt::format(FMT_COMPILE(L"refresh-client -C {},{}"), columns, rows));
        return true;
    }

    void TmuxControl::_sizesChanged()
    {
        if (!_over && _sizeTimer)
        {
            _sizeTimer.Start();
        }
    }

    // Once nothing changes size any more: tells tmux about a window of another size, or about panes
    // that the user gave another one.
    void TmuxControl::_settleSizes()
    try
    {
        _sizeTimer.Stop();
        const auto page = _page.get();
        if (!page || _over)
        {
            return;
        }
        if (!_settle(*page))
        {
            _sizeTimer.Start();
            return;
        }
        if (_sendSize(*page))
        {
            return;
        }
        if (!_answers.empty())
        {
            _sizeTimer.Start();
            return;
        }

        const auto window = _windowOf(page->_GetFocusedTabImpl());
        if (!window || window->second.tab->IsZoomed())
        {
            return;
        }
        const auto& layout = window->second.layout;
        const auto root = window->second.tab->GetRootPane()->GetRootElement();
        const auto cellWidth = root.ActualWidth() / (layout.width + 1);
        const auto cellHeight = root.ActualHeight() / (layout.height + 1);
        if (cellWidth <= 0 || cellHeight <= 0)
        {
            return;
        }

        std::vector<PaneSize> asked;
        layout.ForEachPane([&](const Layout& leaf) {
            if (const auto pane = _leafOf(*window, leaf.pane))
            {
                const auto element = pane->GetRootElement();
                const auto columns = std::max(1, static_cast<int>(std::lround(element.ActualWidth() / cellWidth)) - 1);
                const auto rows = std::max(1, static_cast<int>(std::lround(element.ActualHeight() / cellHeight)) - 1);
                if (columns != leaf.width || rows != leaf.height)
                {
                    asked.push_back({ leaf.pane, columns, rows });
                }
            }
        });

        if (asked.empty())
        {
            return;
        }
        if (asked == window->second.asked)
        {
            // tmux had its reasons not to.
            window->second.asked.clear();
            _matches(window->second.tab->GetRootPane(), layout, true);
            return;
        }
        layout.ForEachPane([&](const Layout& leaf) {
            for (const auto& [pane, columns, rows] : asked)
            {
                if (pane == leaf.pane)
                {
                    std::wstring command = fmt::format(FMT_COMPILE(L"resize-pane -t %{}"), pane);
                    if (columns != leaf.width)
                    {
                        fmt::format_to(std::back_inserter(command), FMT_COMPILE(L" -x {}"), columns);
                    }
                    if (rows != leaf.height)
                    {
                        fmt::format_to(std::back_inserter(command), FMT_COMPILE(L" -y {}"), rows);
                    }
                    _queueCommand(std::move(command));
                }
            }
        });
        window->second.asked = std::move(asked);
        _sendQueued();
        _sizeTimer.Start();
    }
    CATCH_LOG()

#pragma endregion

#pragma region What the user does

    bool TmuxControl::Owns(const winrt::com_ptr<Tab>& tab) const
    {
        return _windowOf(tab) != nullptr;
    }

    bool TmuxControl::Owns(const IPaneContent& content) const
    {
        return _idOf(content) >= 0;
    }

    bool TmuxControl::IsHost(const winrt::com_ptr<Tab>& tab) const
    {
        const auto page = _page.get();
        const auto host = _host.get();
        return page && host && tab && page->_FindPaneWith(host).first == tab;
    }

    void TmuxControl::TabRemoved(const winrt::com_ptr<Tab>& tab)
    {
        if (const auto window = _windowOf(tab))
        {
            const auto id = window->first;
            std::erase_if(_panes, [&](const auto& pane) { return pane.second.window == id; });
            _windows.erase(id);
        }
        else if (IsHost(tab))
        {
            Lost();
        }
    }

    void TmuxControl::NewWindow(const bool sameDirectory)
    {
        _send(sameDirectory ? L"new-window -c '#{pane_current_path}'" : L"new-window");
    }

    void TmuxControl::SplitPane(const winrt::com_ptr<Tab>& tab, const SplitDirection direction, const float size, const bool sameDirectory)
    {
        const auto window = _windowOf(tab);
        const auto page = _page.get();
        if (!window || !page)
        {
            return;
        }
        const winrt::Windows::Foundation::Size space{ static_cast<float>(page->_tabContent.ActualWidth()), static_cast<float>(page->_tabContent.ActualHeight()) };
        const auto real = tab->PreCalculateCanSplit(direction, size, space);
        if (!real)
        {
            return;
        }

        std::wstring command{ L"split-window" };
        command += *real == SplitDirection::Left || *real == SplitDirection::Right ? L" -h" : L" -v";
        if (*real == SplitDirection::Left || *real == SplitDirection::Up)
        {
            command += L" -b";
        }
        if (const auto percent = std::clamp(static_cast<int>(std::lround(size * 100)), 1, 99); percent != 50)
        {
            fmt::format_to(std::back_inserter(command), FMT_COMPILE(L" -l {}%"), percent);
        }
        if (sameDirectory)
        {
            command += L" -c '#{pane_current_path}'";
        }
        fmt::format_to(std::back_inserter(command), FMT_COMPILE(L" -t %{}"), window->second.activePane);
        _send(std::move(command));
    }

    void TmuxControl::CloseWindow(const winrt::com_ptr<Tab>& tab)
    {
        if (const auto window = _windowOf(tab))
        {
            _send(fmt::format(FMT_COMPILE(L"kill-window -t @{}"), window->first));
        }
    }

    bool TmuxControl::ClosePane(const std::shared_ptr<Pane>& pane)
    {
        // It can be one that has others in it.
        auto found = false;
        pane->WalkTree([&](const auto& leaf) {
            if (const auto id = _idOf(leaf->GetContent()); id >= 0)
            {
                found = true;
                _queueCommand(fmt::format(FMT_COMPILE(L"kill-pane -t %{}"), id));
            }
        });
        _sendQueued();
        return found;
    }

    void TmuxControl::ToggleZoom(const winrt::com_ptr<Tab>& tab)
    {
        if (const auto window = _windowOf(tab))
        {
            _send(fmt::format(FMT_COMPILE(L"resize-pane -Z -t %{}"), window->second.activePane));
        }
    }

    void TmuxControl::SwapPane(const winrt::com_ptr<Tab>& tab, const FocusDirection direction)
    {
        const auto window = _windowOf(tab);
        const auto where = direction == FocusDirection::Left  ? L"left" :
                           direction == FocusDirection::Right ? L"right" :
                           direction == FocusDirection::Up    ? L"up" :
                           direction == FocusDirection::Down  ? L"down" :
                                                                nullptr;
        if (window && where)
        {
            // -d: it stays the active one, at its new place.
            _send(fmt::format(FMT_COMPILE(L"swap-pane -d -s %{} -t '{{{}-of}}'"), window->second.activePane, std::wstring_view{ where }));
        }
    }

    void TmuxControl::EqualizePanes(const winrt::com_ptr<Tab>& tab)
    {
        if (const auto window = _windowOf(tab))
        {
            _send(fmt::format(FMT_COMPILE(L"select-layout -E -t %{}"), window->second.activePane));
        }
    }

#pragma endregion
}
