// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A web page in a pane, with an address box above it. The page itself is a
// Control::BrowserView; this is what is around it, and what TerminalPage has to know:
// its title, its address for the next start, and which keys are not the page's.
//
// Or a viewer: a page of Mullion's own that shows a file and brings its own buttons.
// What is around it is not shown then.
//
// The keyboard is in one of two places. XAML has it while the address box or a button
// does. Once PageArea is focused, the page has it, which XAML never notices: a key
// then arrives as the view's KeyPressed.

#pragma once

#include "BrowserPaneContent.g.h"
#include "BasicPaneEvents.h"

namespace winrt::TerminalApp::implementation
{
    struct BrowserPaneContent : BrowserPaneContentT<BrowserPaneContent>, BasicPaneEvents
    {
        BrowserPaneContent();

        // Once, before anything else. Whoever makes a pane says which window it is in,
        // and whether that runs as an administrator, where there are no pages.
        void Initialize(uint64_t parentWindow, bool elevated);
        // What a person typed or clicked, or what the last window had open.
        void Open(const winrt::hstring& address);
        // The same for an address that a page or a link had, which is taken as it is.
        void OpenAddress(const winrt::hstring& address);
        // From here on this is a viewer. Which files have one is up to the caller.
        void OpenFile(const winrt::hstring& path);
        bool IsViewer() const noexcept { return !_file.empty(); }
        void Adopt(const winrt::Microsoft::Terminal::Control::BrowserNewPage& page);
        void OpenFind();
        void FocusAddress();
        void WindowMoved();
        // Takes the keyboard from the page, for something that XAML is about to do.
        void ReturnFocus();
        // The page doesn't get the keyboard back while the rest of a shortcut made of
        // several keys is to come.
        void HoldFocus(bool hold);
        // Alt+Left and Alt+Right also move between panes, and lead back and forward when
        // there is no pane on that side.
        void GoThroughHistory(const winrt::Microsoft::Terminal::Control::KeyChord& keys);

        winrt::hstring Address() const;

#pragma region IPaneContent
        winrt::Windows::UI::Xaml::FrameworkElement GetRoot();
        void UpdateSettings(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings,
                            const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);
        winrt::Windows::Foundation::Size MinimumSize();
        void Focus(winrt::Windows::UI::Xaml::FocusState reason = winrt::Windows::UI::Xaml::FocusState::Programmatic);
        void Close();
        winrt::Microsoft::Terminal::Settings::Model::INewContentArgs GetNewTerminalArgs(BuildStartupKind kind) const;

        winrt::hstring Title() const noexcept { return _title; }
        uint64_t TaskbarState() { return 0; }
        uint64_t TaskbarProgress() { return 0; }
        bool ReadOnly() { return false; }
        winrt::hstring Icon() const;
        Windows::Foundation::IReference<winrt::Windows::UI::Color> TabColor() const noexcept { return nullptr; }
        winrt::Windows::UI::Xaml::Media::Brush BackgroundBrush();
#pragma endregion

        // A key that the pane has no use for. Handled, the page doesn't get it.
        til::typed_event<winrt::TerminalApp::BrowserPaneContent, winrt::Microsoft::Terminal::Control::BrowserKeyEventArgs> KeyPressed;
        // Back to the terminal.
        til::typed_event<winrt::TerminalApp::BrowserPaneContent, winrt::Windows::Foundation::IInspectable> LeaveRequested;
        til::typed_event<winrt::TerminalApp::BrowserPaneContent, winrt::Microsoft::Terminal::Control::BrowserNewPage> NewPageRequested;
        // This page, or a link in a file, in the browser that Windows has for it.
        til::typed_event<winrt::TerminalApp::BrowserPaneContent, winrt::hstring> LinkRequested;

    private:
        friend struct BrowserPaneContentT<BrowserPaneContent>; // for Xaml to bind events

        winrt::Microsoft::Terminal::Control::BrowserView _view{ nullptr };
        winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings _settings{ nullptr };
        winrt::Microsoft::Terminal::Settings::Model::WindowSettings _windowSettings{ nullptr };
        winrt::hstring _title;
        winrt::hstring _file;
        winrt::hstring _shownAddress;
        bool _elevated{ false };
        bool _holdFocus{ false };
        bool _typing{ false };
        bool _wasLoading{ false };
        winrt::Windows::UI::Xaml::FocusState _focusWhenLoaded{ winrt::Windows::UI::Xaml::FocusState::Unfocused };

        void _update();
        void _updateTitle();
        void _updateMessage();
        void _updateReloadButton(bool loading);
        void _updateFound();
        void _updateVisible();
        void _notice(const winrt::hstring& text);
        void _go();
        void _load(const winrt::hstring& address);
        void _showAddress();
        void _focusPage(winrt::Windows::UI::Xaml::FocusState reason = winrt::Windows::UI::Xaml::FocusState::Programmatic);
        void _closeFind();
        void _later(void (BrowserPaneContent::*what)());
        void _reload();
        void _enterPage();
        void _leftPage();
        void _leavePage();
        bool _ownKey(int vkey, bool ctrl, bool alt, bool shift, bool win);
        winrt::Windows::Foundation::IInspectable _focused();

        void _previewKeyDown(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _addressKeyDown(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _addressGotFocus(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _addressTextChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::TextChangedEventArgs& e);
        void _pageGotFocus(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _pageLostFocus(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _backClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _forwardClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _reloadClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _moreOpening(const Windows::Foundation::IInspectable& sender, const Windows::Foundation::IInspectable& e);
        void _findClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _outsideClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _clearClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _clearConfirmed(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _findKeyDown(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _findTextChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::TextChangedEventArgs& e);
        void _findPreviousClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _findNextClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _findCloseClick(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(BrowserPaneContent);
}
