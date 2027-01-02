// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "BrowserPaneContent.h"
#include "BrowserPaneContent.g.cpp"
#include "Utils.h"

#include <BrowserInput.h>
#include <ViewerInput.h>

using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::Settings::Model;
namespace BrowserInput = ::Microsoft::Terminal::BrowserInput;
namespace ViewerInput = ::Microsoft::Terminal::ViewerInput;

namespace winrt
{
    namespace MUX = Microsoft::UI::Xaml;
    namespace WUX = Windows::UI::Xaml;
    using IInspectable = Windows::Foundation::IInspectable;
}

namespace winrt::TerminalApp::implementation
{
    BrowserPaneContent::BrowserPaneContent()
    {
        InitializeComponent();
        _updateReloadButton(false);
    }

    void BrowserPaneContent::Initialize(const uint64_t parentWindow, const bool elevated)
    {
        _elevated = elevated;
        _view = BrowserView{ PageHost(), parentWindow };

        // Every one of these arrives on this thread, and may arrive when the pane is gone.
        const auto weak = get_weak();
        _view.Changed([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_update();
            }
        });
        _view.FoundChanged([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_updateFound();
            }
        });
        _view.KeyPressed([weak](auto&&, const BrowserKeyEventArgs& e) {
            if (const auto self = weak.get())
            {
                // The keys of the pane first, so that they are the same everywhere.
                if (self->_ownKey(e.VirtualKey(), e.Ctrl(), e.Alt(), e.Shift(), e.Win()))
                {
                    e.Handled(true);
                }
                else
                {
                    self->KeyPressed.raise(*self, e);
                }
            }
        });
        _view.NewPageRequested([weak](auto&&, const BrowserNewPage& page) {
            if (const auto self = weak.get())
            {
                self->NewPageRequested.raise(*self, page);
            }
        });
        _view.LinkRequested([weak](auto&&, const winrt::hstring& address) {
            if (const auto self = weak.get())
            {
                self->LinkRequested.raise(*self, address);
            }
        });
        _view.Pressed([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_focusPage(WUX::FocusState::Pointer);
            }
        });
        _view.TabbedOut([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->FocusAddress();
            }
        });
        _view.CloseRequested([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_later(&BrowserPaneContent::Close);
            }
        });

        ActualThemeChanged([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_view.SetDark(self->ActualTheme() == WUX::ElementTheme::Dark);
            }
        });
        // A tab that isn't selected is not in the tree. Moving from one place to
        // another can raise the two in either order.
        PageArea().Loaded([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_updateVisible();
                if (const auto reason = std::exchange(self->_focusWhenLoaded, WUX::FocusState::Unfocused); reason != WUX::FocusState::Unfocused)
                {
                    self->Focus(reason);
                }
            }
        });
        PageArea().Unloaded([weak](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_later(&BrowserPaneContent::_updateVisible);
            }
        });

        _update();
    }

#pragma region What is open

    void BrowserPaneContent::Open(const winrt::hstring& address)
    {
        if (_elevated || address.empty())
        {
            return;
        }

        auto typed = BrowserInput::Read(address);
        switch (typed.goes)
        {
        case BrowserInput::Goes::Search:
        {
            const auto escaped = winrt::Windows::Foundation::Uri::EscapeComponent(winrt::hstring{ typed.text });
            typed.text = BrowserInput::SearchAddress(typed.text, _windowSettings ? _windowSettings.SearchWebDefaultQueryUrl() : winrt::hstring{}, escaped);
            if (typed.text.empty())
            {
                _notice(RS_(L"BrowserPane_NoSearch"));
                return;
            }
            break;
        }
        case BrowserInput::Goes::Page:
            break;
        case BrowserInput::Goes::File:
            _notice(RS_(L"BrowserPane_NotAFile"));
            return;
        case BrowserInput::Goes::Refused:
            _notice(RS_(L"BrowserPane_NotAWebAddress"));
            return;
        default:
            return;
        }

        _load(winrt::hstring{ typed.text });
    }

    void BrowserPaneContent::OpenAddress(const winrt::hstring& address)
    {
        if (BrowserInput::LeadsTo(address) != BrowserInput::Leads::OnTheWeb)
        {
            Open(address);
        }
        else if (!_elevated)
        {
            _load(address);
        }
    }

    void BrowserPaneContent::_load(const winrt::hstring& address)
    {
        _typing = false;
        _notice({});
        _closeFind();
        _view.Load(address);
    }

    void BrowserPaneContent::OpenFile(const winrt::hstring& path)
    {
        _file = path;
        WUX::Automation::AutomationProperties::SetName(PageArea(), winrt::hstring{ ViewerInput::NameOf(path) });
        MessageButton().Content(winrt::box_value(RS_(L"ViewerPane_Reload")));
        if (!_elevated)
        {
            _view.OpenFile(path);
        }
        _update();
    }

    void BrowserPaneContent::Adopt(const BrowserNewPage& page)
    {
        _view.Adopt(page);
    }

    winrt::hstring BrowserPaneContent::Address() const
    {
        return _view ? _view.Address() : winrt::hstring{};
    }

    void BrowserPaneContent::_go()
    {
        // Enter without a change is the same page again.
        if (const auto text = AddressBox().Text(); text == _shownAddress)
        {
            OpenAddress(text);
        }
        else
        {
            Open(text);
        }
        if (Notice().Visibility() == WUX::Visibility::Collapsed && !Address().empty())
        {
            _focusPage();
        }
    }

    void BrowserPaneContent::_update()
    {
        const auto loading = _view.IsLoading();
        const auto hasPage = _view.State() == BrowserState::Ready || loading;

        BackButton().IsEnabled(_view.CanGoBack());
        ForwardButton().Visibility(_view.CanGoForward() ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        ReloadButton().IsEnabled(hasPage || _view.State() == BrowserState::Stopped);
        if (loading != _wasLoading)
        {
            _wasLoading = loading;
            _updateReloadButton(loading);
            Progress().IsIndeterminate(loading);
            Progress().Visibility(loading ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
            if (loading)
            {
                // What was found is on a page that is about to go away.
                _closeFind();
                if (AddressBox().FocusState() == WUX::FocusState::Unfocused)
                {
                    // Typed, and then never gone to.
                    _typing = false;
                }
            }
        }

        // A video that fills the page has no use for what is around it.
        Toolbar().Visibility(IsViewer() || _view.IsFullScreen() ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);

        _showAddress();
        _updateMessage();
        _updateTitle();
    }

    void BrowserPaneContent::_updateReloadButton(const bool loading)
    {
        ReloadIcon().Glyph(loading ? L"\xE711" : L"\xE72C");
        const auto name = loading ? RS_(L"BrowserPane_StopName") : RS_(L"BrowserPane_ReloadName");
        WUX::Automation::AutomationProperties::SetName(ReloadButton(), name);
        WUX::Controls::ToolTipService::SetToolTip(ReloadButton(), winrt::box_value(name));
    }

    // The tab says what the page calls itself, and until then where it is.
    void BrowserPaneContent::_updateTitle()
    {
        auto title = winrt::hstring{ BrowserInput::Clean(IsViewer() ? ViewerInput::NameOf(_file) : std::wstring_view{ _view.Title() }) };
        if (title.empty())
        {
            title = winrt::hstring{ BrowserInput::NameOf(_view.Address()) };
        }
        if (title.empty())
        {
            title = RS_(L"BrowserPane_Title");
        }
        if (title != _title)
        {
            _title = title;
            TitleChanged.raise(*this, nullptr);
        }
    }

    void BrowserPaneContent::_updateMessage()
    {
        winrt::hstring text;
        auto again = false;
        if (_elevated)
        {
            text = IsViewer() ? RS_(L"ViewerPane_Elevated") : RS_(L"BrowserPane_Elevated");
        }
        else if (_view.State() == BrowserState::Unavailable)
        {
            text = IsViewer() ? RS_(L"ViewerPane_Unavailable") : RS_(L"BrowserPane_Unavailable");
            again = true;
        }
        else if (_view.State() == BrowserState::Stopped)
        {
            text = IsViewer() ? RS_(L"ViewerPane_Stopped") : RS_(L"BrowserPane_Stopped");
            again = true;
        }
        else if (!IsViewer() && _view.State() == BrowserState::Empty && _view.Address().empty() && !_view.IsLoading())
        {
            text = RS_(L"BrowserPane_Empty");
        }
        MessageText().Text(text);
        MessageButton().Visibility(again ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        Message().Visibility(text.empty() ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
        AddressBox().IsEnabled(!_elevated);
        MoreButton().IsEnabled(!_elevated);
    }

    void BrowserPaneContent::_updateVisible()
    {
        _view.SetDark(ActualTheme() == WUX::ElementTheme::Dark);
        _view.Visible(PageArea().IsLoaded());
    }

    void BrowserPaneContent::_notice(const winrt::hstring& text)
    {
        Notice().Text(text);
        Notice().Visibility(text.empty() ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
    }

    void BrowserPaneContent::WindowMoved()
    {
        _view.WindowMoved();
    }

#pragma endregion

#pragma region Keyboard

    // After whatever is going on now, a callback of the page in particular: the page
    // can't be closed in one.
    void BrowserPaneContent::_later(void (BrowserPaneContent::*what)())
    {
        Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak = get_weak(), what]() {
            if (const auto self = weak.get())
            {
                (self.get()->*what)();
            }
        });
    }

    winrt::IInspectable BrowserPaneContent::_focused()
    {
        const auto root = XamlRoot();
        return root ? WUX::Input::FocusManager::GetFocusedElement(root) : nullptr;
    }

    void BrowserPaneContent::_focusPage(const WUX::FocusState reason)
    {
        if (_focused() == PageArea())
        {
            _enterPage();
        }
        else
        {
            PageArea().Focus(reason);
        }
    }

    void BrowserPaneContent::FocusAddress()
    {
        ReturnFocus();
        if (IsViewer())
        {
            // It has none. The pane keeps the focus, and its page doesn't get it.
            PageArea().Focus(WUX::FocusState::Programmatic);
            return;
        }
        AddressBox().Focus(WUX::FocusState::Keyboard);
        AddressBox().SelectAll();
    }

    void BrowserPaneContent::ReturnFocus()
    {
        _view.ReturnFocus();
    }

    void BrowserPaneContent::HoldFocus(const bool hold)
    {
        if (std::exchange(_holdFocus, hold) && !hold)
        {
            _later(&BrowserPaneContent::_enterPage);
        }
    }

    // PageArea has the focus, also when the whole window got it back. By the time this
    // runs something else may have it, if that was only on the way there.
    void BrowserPaneContent::_enterPage()
    {
        if (!_holdFocus && _focused() == PageArea())
        {
            _view.TakeFocus();
        }
    }

    // XAML moved its focus, and the page would keep the keyboard.
    void BrowserPaneContent::_leftPage()
    {
        const auto focused = _focused();
        if (focused && focused != PageArea())
        {
            _view.ReturnFocus();
        }
    }

    void BrowserPaneContent::_reload()
    {
        _view.Reload();
    }

    void BrowserPaneContent::_leavePage()
    {
        LeaveRequested.raise(*this, nullptr);
    }

    void BrowserPaneContent::_pageGotFocus(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _later(&BrowserPaneContent::_enterPage);
    }

    void BrowserPaneContent::_pageLostFocus(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _later(&BrowserPaneContent::_leftPage);
    }

    bool BrowserPaneContent::_ownKey(const int vkey, const bool ctrl, const bool alt, const bool shift, const bool win)
    {
        const auto key = BrowserInput::KeyOf(vkey, ctrl, alt, shift, win);
        if (IsViewer())
        {
            if (!win && !alt && !shift && ((vkey == VK_F5 && !ctrl) || (vkey == 'R' && ctrl)))
            {
                // The file may have changed.
                _later(&BrowserPaneContent::_reload);
                return true;
            }
            if (key != BrowserInput::Key::LeavePage)
            {
                return false;
            }
        }
        switch (key)
        {
        case BrowserInput::Key::LeavePage:
            _later(&BrowserPaneContent::_leavePage);
            return true;
        case BrowserInput::Key::Address:
            _later(&BrowserPaneContent::FocusAddress);
            return true;
        case BrowserInput::Key::Find:
            if (!_view.CanFind())
            {
                // An older WebView2, which has a box of its own for that.
                return false;
            }
            _later(&BrowserPaneContent::OpenFind);
            return true;
        case BrowserInput::Key::FindNext:
        case BrowserInput::Key::FindPrevious:
            if (FindBar().Visibility() == WUX::Visibility::Collapsed)
            {
                return false;
            }
            _view.FindNext(!shift);
            return true;
        default:
            return false;
        }
    }

    void BrowserPaneContent::GoThroughHistory(const KeyChord& keys)
    {
        if (IsViewer())
        {
            return;
        }
        using winrt::Windows::System::VirtualKeyModifiers;
        const auto has = [modifiers = keys.Modifiers()](const VirtualKeyModifiers modifier) { return (modifiers & modifier) == modifier; };
        const auto key = BrowserInput::KeyOf(keys.Vkey(), has(VirtualKeyModifiers::Control), has(VirtualKeyModifiers::Menu), has(VirtualKeyModifiers::Shift), has(VirtualKeyModifiers::Windows));
        if (key == BrowserInput::Key::Back && _view.CanGoBack())
        {
            _typing = false;
            _view.GoBack();
        }
        else if (key == BrowserInput::Key::Forward && _view.CanGoForward())
        {
            _typing = false;
            _view.GoForward();
        }
    }

    void BrowserPaneContent::_previewKeyDown(const winrt::IInspectable&, const WUX::Input::KeyRoutedEventArgs& e)
    {
        const auto isDown = [](const int key) { return ::GetKeyState(key) < 0; };
        if (_ownKey(static_cast<int>(e.OriginalKey()), isDown(VK_CONTROL), isDown(VK_MENU), isDown(VK_SHIFT), isDown(VK_LWIN) || isDown(VK_RWIN)))
        {
            e.Handled(true);
        }
    }

#pragma endregion

#pragma region Toolbar

    // Not while somebody is changing it.
    void BrowserPaneContent::_showAddress()
    {
        if (!_typing)
        {
            _shownAddress = _view.Address();
            if (_shownAddress != AddressBox().Text())
            {
                AddressBox().Text(_shownAddress);
            }
        }
    }

    void BrowserPaneContent::_addressTextChanged(const winrt::IInspectable&, const WUX::Controls::TextChangedEventArgs&)
    {
        if (AddressBox().Text() != _shownAddress)
        {
            _typing = true;
            _notice({});
        }
    }

    void BrowserPaneContent::_addressGotFocus(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        // Not when its menu gives the focus back: what was selected is what is copied.
        if (AddressBox().FocusState() != WUX::FocusState::Programmatic)
        {
            AddressBox().SelectAll();
        }
    }

    void BrowserPaneContent::_addressKeyDown(const winrt::IInspectable&, const WUX::Input::KeyRoutedEventArgs& e)
    {
        if (e.OriginalKey() == winrt::Windows::System::VirtualKey::Enter)
        {
            e.Handled(true);
            _go();
        }
        else if (e.OriginalKey() == winrt::Windows::System::VirtualKey::Escape)
        {
            e.Handled(true);
            _typing = false;
            _notice({});
            _showAddress();
            if (_view.State() == BrowserState::Ready)
            {
                _focusPage();
            }
        }
    }

    void BrowserPaneContent::_backClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _typing = false;
        _view.GoBack();
        _focusPage();
    }

    void BrowserPaneContent::_forwardClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _typing = false;
        _view.GoForward();
        _focusPage();
    }

    void BrowserPaneContent::_reloadClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        if (_view.IsLoading())
        {
            _view.Stop();
        }
        else
        {
            _typing = false;
            _view.Reload();
        }
        _focusPage();
    }

    void BrowserPaneContent::_moreOpening(const winrt::IInspectable&, const winrt::IInspectable&)
    {
        const auto hasPage = _view.State() == BrowserState::Ready;
        FindItem().IsEnabled(hasPage && _view.CanFind());
        OutsideItem().IsEnabled(!Address().empty());
        ClearItem().IsEnabled(hasPage);
    }

    void BrowserPaneContent::_outsideClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        LinkRequested.raise(*this, Address());
    }

    void BrowserPaneContent::_clearClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        WUX::Controls::Primitives::FlyoutBase::ShowAttachedFlyout(MoreButton());
    }

    void BrowserPaneContent::_clearConfirmed(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        ClearFlyout().Hide();
        _view.ClearData();
    }

#pragma endregion

#pragma region Finding

    void BrowserPaneContent::OpenFind()
    {
        if (IsViewer())
        {
            _view.OpenViewerFind();
            _focusPage();
            return;
        }
        if (!_view.CanFind())
        {
            return;
        }
        ReturnFocus();
        const auto wasOpen = FindBar().Visibility() == WUX::Visibility::Visible;
        FindBar().Visibility(WUX::Visibility::Visible);
        FindBox().Focus(WUX::FocusState::Programmatic);
        FindBox().SelectAll();
        if (!wasOpen)
        {
            _view.Find(FindBox().Text());
        }
        _updateFound();
    }

    void BrowserPaneContent::_closeFind()
    {
        if (FindBar().Visibility() == WUX::Visibility::Visible)
        {
            FindBar().Visibility(WUX::Visibility::Collapsed);
            _view.StopFinding();
        }
    }

    void BrowserPaneContent::_updateFound()
    {
        const auto count = _view.FoundCount();
        const auto empty = FindBox().Text().empty();
        FindCount().Text(empty ? winrt::hstring{} :
                         count ? winrt::hstring{ RS_fmt(L"BrowserPane_FoundCount", std::max(_view.FoundIndex(), 1), count) } :
                                 RS_(L"BrowserPane_FoundNone"));
        FindNextButton().IsEnabled(count != 0);
        FindPreviousButton().IsEnabled(count != 0);
    }

    void BrowserPaneContent::_findTextChanged(const winrt::IInspectable&, const WUX::Controls::TextChangedEventArgs&)
    {
        _view.Find(FindBox().Text());
    }

    void BrowserPaneContent::_findKeyDown(const winrt::IInspectable& sender, const WUX::Input::KeyRoutedEventArgs& e)
    {
        if (e.OriginalKey() == winrt::Windows::System::VirtualKey::Enter)
        {
            e.Handled(true);
            _view.FindNext(::GetKeyState(VK_SHIFT) >= 0);
        }
        else if (e.OriginalKey() == winrt::Windows::System::VirtualKey::Escape)
        {
            e.Handled(true);
            _findCloseClick(sender, nullptr);
        }
    }

    void BrowserPaneContent::_findClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        // The menu gives the focus back to its button as it closes.
        _later(&BrowserPaneContent::OpenFind);
    }

    void BrowserPaneContent::_findPreviousClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _view.FindNext(false);
    }

    void BrowserPaneContent::_findNextClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _view.FindNext(true);
    }

    void BrowserPaneContent::_findCloseClick(const winrt::IInspectable&, const WUX::RoutedEventArgs&)
    {
        _closeFind();
        _focusPage();
    }

#pragma endregion

#pragma region IPaneContent

    winrt::WUX::FrameworkElement BrowserPaneContent::GetRoot()
    {
        return *this;
    }

    void BrowserPaneContent::UpdateSettings(const CascadiaSettings& settings, const WindowSettings& windowSettings)
    {
        _settings = settings;
        _windowSettings = windowSettings;
    }

    winrt::Windows::Foundation::Size BrowserPaneContent::MinimumSize()
    {
        return { 200, 120 };
    }

    void BrowserPaneContent::Focus(const winrt::WUX::FocusState reason)
    {
        if (!PageArea().IsLoaded())
        {
            // The pane is being made, or its tab is being selected.
            _focusWhenLoaded = reason;
        }
        else if (Message().Visibility() == WUX::Visibility::Visible && !_elevated && !IsViewer())
        {
            AddressBox().Focus(reason);
        }
        else
        {
            _focusPage(reason);
        }
    }

    void BrowserPaneContent::Close()
    {
        _view.Close();
        CloseRequested.raise(*this, nullptr);
    }

    INewContentArgs BrowserPaneContent::GetNewTerminalArgs(BuildStartupKind /*kind*/) const
    {
        BaseContentArgs args{ IsViewer() ? L"viewer" : L"browser" };
        if (IsViewer())
        {
            args.Path(_file);
        }
        else
        {
            args.Url(Address());
        }
        return args;
    }

    winrt::hstring BrowserPaneContent::Icon() const
    {
        switch (ViewerInput::KindOf(_file))
        {
        case ViewerInput::Kind::Pdf:
            return L"\xEA90"; // PDF
        case ViewerInput::Kind::Model:
            return L"\xF158"; // a cube
        case ViewerInput::Kind::Video:
            return L"\xE714"; // Video
        case ViewerInput::Kind::Svg:
            return L"\xEB9F"; // Photo2
        default:
            return L"\xE774"; // Globe
        }
    }

    winrt::WUX::Media::Brush BrowserPaneContent::BackgroundBrush()
    {
        static const auto key = winrt::box_value(L"SettingsUiTabBrush");
        return ThemeLookup(WUX::Application::Current().Resources(),
                           _settings.GlobalSettings().CurrentTheme(_windowSettings).RequestedTheme(),
                           key)
            .try_as<winrt::WUX::Media::Brush>();
    }

#pragma endregion
}
