/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- BrowserView.h

Abstract:
- The page of a browser pane. See BrowserView.idl for the contract, WebViewSurface.h
  for how the page gets into the element, and inc/BrowserInput.h for which addresses
  it goes to.

--*/
#pragma once

#include "BrowserKeyEventArgs.g.h"
#include "BrowserNewPage.g.h"
#include "BrowserView.g.h"

#include "WebViewSurface.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct BrowserKeyEventArgs : BrowserKeyEventArgsT<BrowserKeyEventArgs>
    {
        uint16_t VirtualKey() const noexcept { return virtualKey; }
        uint16_t ScanCode() const noexcept { return scanCode; }
        bool Ctrl() const noexcept { return ctrl; }
        bool Alt() const noexcept { return alt; }
        bool Shift() const noexcept { return shift; }
        bool Win() const noexcept { return win; }

        uint16_t virtualKey{ 0 };
        uint16_t scanCode{ 0 };
        bool ctrl{ false };
        bool alt{ false };
        bool shift{ false };
        bool win{ false };

        WINRT_PROPERTY(bool, Handled, false);
    };

    struct BrowserNewPage : BrowserNewPageT<BrowserNewPage>
    {
        BrowserNewPage(ICoreWebView2Environment* environment, ICoreWebView2NewWindowRequestedEventArgs* args, winrt::hstring address);
        ~BrowserNewPage();

        winrt::hstring Address() const noexcept { return _address; }

        ICoreWebView2Environment* Environment() const noexcept { return _environment.get(); }
        // Once. Without a page, the page that asked is told it was not opened.
        void Answer(ICoreWebView2* page) noexcept;

    private:
        winrt::com_ptr<ICoreWebView2Environment> _environment;
        winrt::com_ptr<ICoreWebView2NewWindowRequestedEventArgs> _args;
        winrt::com_ptr<ICoreWebView2Deferral> _deferral;
        winrt::hstring _address;
    };

    struct BrowserView : BrowserViewT<BrowserView>
    {
        BrowserView(const Windows::UI::Xaml::FrameworkElement& host, uint64_t parentWindow);
        ~BrowserView();

        static bool IsAvailable() noexcept;

        void Load(const winrt::hstring& address);
        void OpenFile(const winrt::hstring& path);
        void Adopt(const Control::BrowserNewPage& page);
        void GoBack();
        void GoForward();
        void Reload();
        void Stop();
        void ClearData();

        void TakeFocus();
        void ReturnFocus();

        void Find(const winrt::hstring& text);
        void FindNext(bool forward);
        void StopFinding();
        void OpenViewerFind();
        bool CanFind() const noexcept;
        int32_t FoundCount() const noexcept { return _foundCount; }
        int32_t FoundIndex() const noexcept { return _foundIndex; }

        void SetDark(bool dark);
        void WindowMoved();
        void Close();

        bool Visible() const noexcept { return _visible; }
        void Visible(bool visible);
        Control::BrowserState State() const noexcept { return _state; }
        winrt::hstring Address() const noexcept { return _address; }
        winrt::hstring File() const noexcept { return _file; }
        winrt::hstring Title() const noexcept { return _title; }
        bool CanGoBack() const noexcept { return _canGoBack; }
        bool CanGoForward() const noexcept { return _canGoForward; }
        bool IsLoading() const noexcept { return _loading; }
        bool HasFocus() const noexcept { return _hasFocus; }
        bool IsFullScreen() const noexcept { return _fullScreen; }

        til::typed_event<Control::BrowserView, winrt::Windows::Foundation::IInspectable> Changed;
        til::typed_event<Control::BrowserView, winrt::Windows::Foundation::IInspectable> FoundChanged;
        til::typed_event<Control::BrowserView, Control::BrowserKeyEventArgs> KeyPressed;
        til::typed_event<Control::BrowserView, Control::BrowserNewPage> NewPageRequested;
        til::typed_event<Control::BrowserView, winrt::hstring> LinkRequested;
        til::typed_event<Control::BrowserView, winrt::Windows::Foundation::IInspectable> Pressed;
        til::typed_event<Control::BrowserView, winrt::Windows::Foundation::IInspectable> TabbedOut;
        til::typed_event<Control::BrowserView, winrt::Windows::Foundation::IInspectable> CloseRequested;

    private:
        std::unique_ptr<::Microsoft::Terminal::WebViews::WebViewSurface> _surface;
        winrt::Windows::UI::Core::CoreDispatcher _dispatcher;
        winrt::com_ptr<ICoreWebView2Environment> _environment;
        winrt::com_ptr<ICoreWebView2> _webView;
        winrt::com_ptr<ICoreWebView2Find> _find;
        winrt::com_ptr<BrowserNewPage> _adopting;

        // Handed to every callback of the browser it belongs to: one that arrives after
        // that browser is gone does nothing. Everything runs on the UI thread.
        std::shared_ptr<bool> _alive{ std::make_shared<bool>(true) };
        bool _closed{ false };
        bool _creating{ false };
        bool _visible{ false };
        bool _dark{ false };
        bool _hasFocus{ false };
        bool _focusWhenReady{ false };
        bool _loading{ false };
        bool _canGoBack{ false };
        bool _canGoForward{ false };
        bool _fullScreen{ false };
        bool _openingProgram{ false };
        int32_t _foundCount{ 0 };
        int32_t _foundIndex{ 0 };
        Control::BrowserState _state{ Control::BrowserState::Empty };
        winrt::hstring _address;
        winrt::hstring _file;
        winrt::hstring _title;

        bool _isViewer() const noexcept { return !_file.empty(); }
        void _create();
        void _createController();
        HRESULT _configure();
        HRESULT _configureViewer(ICoreWebView2Settings* settings);
        void _tellTheme();
        HRESULT _listen();
        void _failed(HRESULT hr);
        void _drop();
        void _navigate();
        void _background(bool page);
        void _navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, bool inFrame);
        void _messageReceived(ICoreWebView2WebMessageReceivedEventArgs* args);
        void _newWindowRequested(ICoreWebView2NewWindowRequestedEventArgs* args);
        void _acceleratorKeyPressed(ICoreWebView2AcceleratorKeyPressedEventArgs* args);
        void _processFailed(ICoreWebView2ProcessFailedEventArgs* args);
        void _foundChanged();
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    BASIC_FACTORY(BrowserView);
}
