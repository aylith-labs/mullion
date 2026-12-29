// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once
#include "TerminalPaneContent.g.h"
#include "BellEventArgs.g.h"
#include "NotificationEventArgs.g.h"
#include "BasicPaneEvents.h"
#include "../inc/PromptBox.h"

namespace Mullion::Agents
{
    struct Agent;
}

namespace winrt::Microsoft::Terminal::Settings
{
    struct TerminalSettings;
}

namespace winrt::TerminalApp::implementation
{
    struct TerminalSettingsCache;

    struct BellEventArgs : public BellEventArgsT<BellEventArgs>
    {
    public:
        BellEventArgs(bool flashTaskbar, bool sendNotification) :
            FlashTaskbar(flashTaskbar), SendNotification(sendNotification) {}

        til::property<bool> FlashTaskbar;
        til::property<bool> SendNotification;
    };

    struct NotificationEventArgs : public NotificationEventArgsT<NotificationEventArgs>
    {
    public:
        NotificationEventArgs(const winrt::hstring& title = {}, const winrt::hstring& body = {}) :
            Title(title), Body(body) {}

        til::property<winrt::hstring> Title;
        til::property<winrt::hstring> Body;
    };

    struct TerminalPaneContent : TerminalPaneContentT<TerminalPaneContent>, BasicPaneEvents
    {
        TerminalPaneContent(const winrt::Microsoft::Terminal::Settings::Model::Profile& profile,
                            const std::shared_ptr<TerminalSettingsCache>& cache,
                            const winrt::Microsoft::Terminal::Control::TermControl& control);

        winrt::Windows::UI::Xaml::FrameworkElement GetRoot();
        winrt::Microsoft::Terminal::Control::TermControl GetTermControl();
        winrt::Windows::Foundation::Size MinimumSize();
        void Focus(winrt::Windows::UI::Xaml::FocusState reason = winrt::Windows::UI::Xaml::FocusState::Programmatic);
        void Close();

        winrt::Microsoft::Terminal::Settings::Model::INewContentArgs GetNewTerminalArgs(BuildStartupKind kind) const;

        void UpdateSettings(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings,
                            const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);

        void MarkAsDefterm();
        // Not to close by itself when its program ends, whatever the profile says.
        void StayOpen() noexcept { _stayOpen = true; }
        // For a pane that isn't quite as its profile says. Called again for every settings reload.
        void AdjustSettings(std::function<void(winrt::Microsoft::Terminal::Settings::TerminalSettings&)> adjust) { _adjustSettings = std::move(adjust); }
        void RememberLaunch(const winrt::Microsoft::Terminal::Settings::Model::NewTerminalArgs& args);

        winrt::Microsoft::Terminal::Settings::Model::Profile GetProfile() const
        {
            return _profile;
        }

        // Set by TerminalPage's capture pass shortly before the layout is
        // written out, and read by GetNewTerminalArgs when it is. Kept here
        // rather than looked up at serialization time because working it out
        // means walking process trees and, for a WSL pane, launching a probe
        // inside the distro -- far too slow to do while building args.
        void ResumeCommand(const winrt::hstring& command) { _resumeCommand = command; }
        winrt::hstring ResumeCommand() const noexcept { return _resumeCommand; }
        // Where the resumed program was running, read from the program itself. Persisted
        // as the pane's starting directory, so the command runs where it belongs.
        void ResumeDirectory(const winrt::hstring& directory) { _resumeDirectory = directory; }

        // The program this pane runs, as TerminalPage last found it. See TerminalPage.Agents.cpp.
        struct ForegroundProgram
        {
            // Its name. Empty when there is only the shell.
            std::wstring Program;
            // To see when it is gone. Null in WSL, and while there is only the shell.
            wil::shared_handle Process;
            // Not before then, in WSL.
            std::chrono::steady_clock::time_point NextLook{};
        };
        ForegroundProgram Foreground;

        // What its agent's prompt holds. See TerminalPage.UnsentText.cpp.
        ::Mullion::PromptBox::Keeper UnsentText;

        winrt::hstring Title() { return _control.Title(); }
        uint64_t TaskbarState() { return _control.TaskbarState(); }
        uint64_t TaskbarProgress() { return _control.TaskbarProgress(); }
        bool ReadOnly() { return _control.ReadOnly(); }
        winrt::hstring Icon() const;
        Windows::Foundation::IReference<winrt::Windows::UI::Color> TabColor() const noexcept;
        winrt::Windows::UI::Xaml::Media::Brush BackgroundBrush();
        bool AllowTmuxControl() const noexcept;

        float SnapDownToGrid(const TerminalApp::PaneSnapDirection direction, const float sizeToSnap);
        Windows::Foundation::Size GridUnitSize();

        til::typed_event<TerminalApp::TerminalPaneContent, winrt::Windows::Foundation::IInspectable> RestartTerminalRequested;

        // See BasicPaneEvents for most generic event definitions

    private:
        winrt::Microsoft::Terminal::Control::TermControl _control{ nullptr };
        winrt::Microsoft::Terminal::TerminalConnection::ConnectionState _connectionState{ winrt::Microsoft::Terminal::TerminalConnection::ConnectionState::NotConnected };
        winrt::Microsoft::Terminal::Settings::Model::Profile _profile{ nullptr };
        std::shared_ptr<TerminalSettingsCache> _cache{};
        bool _isDefTermSession{ false };
        bool _stayOpen{ false };
        std::function<void(winrt::Microsoft::Terminal::Settings::TerminalSettings&)> _adjustSettings;
        // The commandline, directory, title and tab color this pane was opened with,
        // each only if its profile has another one. See RememberLaunch.
        winrt::Microsoft::Terminal::Settings::Model::NewTerminalArgs _launch{ nullptr };
        winrt::hstring _resumeCommand{};
        winrt::hstring _resumeDirectory{};
        // The profile's, for the thread of the connection, which is where tmux says hello.
        std::atomic<bool> _allowTmuxControl{ false };

        struct ControlEventTokens
        {
            winrt::Microsoft::Terminal::Control::TermControl::ConnectionStateChanged_revoker _ConnectionStateChanged;
            winrt::Microsoft::Terminal::Control::TermControl::WarningBell_revoker _WarningBell;
            winrt::Microsoft::Terminal::Control::TermControl::CloseTerminalRequested_revoker _CloseTerminalRequested;
            winrt::Microsoft::Terminal::Control::TermControl::RestartTerminalRequested_revoker _RestartTerminalRequested;

            winrt::Microsoft::Terminal::Control::TermControl::TitleChanged_revoker _TitleChanged;
            winrt::Microsoft::Terminal::Control::TermControl::TabColorChanged_revoker _TabColorChanged;
            winrt::Microsoft::Terminal::Control::TermControl::SetTaskbarProgress_revoker _SetTaskbarProgress;
            winrt::Microsoft::Terminal::Control::TermControl::ReadOnlyChanged_revoker _ReadOnlyChanged;
            winrt::Microsoft::Terminal::Control::TermControl::FocusFollowMouseRequested_revoker _FocusFollowMouseRequested;
            winrt::Microsoft::Terminal::Control::TermControl::ShowNotification_revoker _ShowNotification;

        } _controlEvents;
        void _setupControlEvents();
        void _removeControlEvents();

        safe_void_coroutine _controlConnectionStateChangedHandler(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& /*args*/);
        void _controlWarningBellHandler(const winrt::Windows::Foundation::IInspectable& sender,
                                        const winrt::Windows::Foundation::IInspectable& e);
        void _controlReadOnlyChangedHandler(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& e);

        void _controlTitleChanged(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args);
        void _controlTabColorChanged(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args);
        void _controlSetTaskbarProgress(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args);
        void _controlReadOnlyChanged(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args);
        void _controlFocusFollowMouseRequested(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args);
        void _controlShowNotification(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Microsoft::Terminal::Control::ShowNotificationEventArgs& args);

        void _closeTerminalRequestedHandler(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& /*args*/);
        void _restartTerminalRequestedHandler(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& /*args*/);
    };
}
