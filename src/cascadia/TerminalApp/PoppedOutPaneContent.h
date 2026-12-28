// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What stays where a pane was while the pane is in a small window of its own.
//
// The program moves, this keeps its place: closing the small window puts the
// program back here, and closing this closes the program with it. It also
// answers for the program where the tab and the saved layout ask, so the tab
// keeps its title and a restart brings the pane back where it belongs.
//
// All windows of a process share one UI thread, so the place and the small
// window can know each other directly.

#pragma once
#include "winrt/TerminalApp.h"
#include "BasicPaneEvents.h"

namespace winrt::TerminalApp::implementation
{
    class PoppedOutPaneContent : public winrt::implements<PoppedOutPaneContent, IPaneContent>, public BasicPaneEvents
    {
    public:
        PoppedOutPaneContent(const winrt::TerminalApp::TerminalPaneContent& program,
                             const winrt::Microsoft::Terminal::Control::IContentHandle& handle,
                             winrt::weak_ref<winrt::TerminalApp::TerminalPage> home);
        ~PoppedOutPaneContent();

        // The place kept for a program, or the place that is this content. Nothing if there is none.
        static winrt::com_ptr<PoppedOutPaneContent> Find(uint64_t contentId);
        static winrt::com_ptr<PoppedOutPaneContent> Find(const winrt::TerminalApp::IPaneContent& content);

        // The small window has the program now.
        void Arrived(const winrt::TerminalApp::TerminalPaneContent& program, winrt::weak_ref<winrt::TerminalApp::TerminalPage> window);
        // The program is on its way back, or went elsewhere: nothing to keep a place for.
        void Leave();
        void LeaveAndClose();

        winrt::TerminalApp::TerminalPaneContent Program() const { return _program; }
        winrt::TerminalApp::TerminalPage Window() const { return _window.get(); }
        winrt::TerminalApp::TerminalPage Home() const { return _home.get(); }

        winrt::Windows::UI::Xaml::FrameworkElement GetRoot() { return _root; }
        void UpdateSettings(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings&,
                            const winrt::Microsoft::Terminal::Settings::Model::WindowSettings&) {}
        winrt::Windows::Foundation::Size MinimumSize() { return { 1, 1 }; }
        void Focus(winrt::Windows::UI::Xaml::FocusState reason = winrt::Windows::UI::Xaml::FocusState::Programmatic);
        void Close();
        winrt::Microsoft::Terminal::Settings::Model::INewContentArgs GetNewTerminalArgs(const BuildStartupKind kind) const;

        winrt::hstring Title() { return _program ? _program.Title() : winrt::hstring{}; }
        uint64_t TaskbarState() { return _program ? _program.TaskbarState() : 0; }
        uint64_t TaskbarProgress() { return _program ? _program.TaskbarProgress() : 0; }
        bool ReadOnly() { return false; }
        winrt::hstring Icon() const { return _program ? _program.Icon() : winrt::hstring{}; }
        Windows::Foundation::IReference<winrt::Windows::UI::Color> TabColor() const { return _program ? _program.TabColor() : nullptr; }
        winrt::Windows::UI::Xaml::Media::Brush BackgroundBrush();

    private:
        uint64_t _contentId{ 0 };
        winrt::TerminalApp::TerminalPaneContent _program{ nullptr };
        winrt::weak_ref<winrt::TerminalApp::TerminalPage> _home;
        winrt::weak_ref<winrt::TerminalApp::TerminalPage> _window;
        winrt::Windows::UI::Xaml::Controls::Grid _root{ nullptr };
        winrt::Windows::UI::Xaml::Controls::Button _putBack{ nullptr };

        winrt::Microsoft::Terminal::Control::IContentHandle _handle{ nullptr };
        winrt::event_token _closedToken{};
        winrt::TerminalApp::IPaneContent::TitleChanged_revoker _titleChanged;
        winrt::TerminalApp::IPaneContent::TaskbarProgressChanged_revoker _progressChanged;
        winrt::TerminalApp::IPaneContent::TabColorChanged_revoker _tabColorChanged;

        void _follow(const winrt::TerminalApp::TerminalPaneContent& program);
        void _makeRoot();
    };
}
