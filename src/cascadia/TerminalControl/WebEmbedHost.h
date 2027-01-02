/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- WebEmbedHost.h

Abstract:
- An integration's embeddable page, hosted in a XAML element through a WebView2
  composition controller. See WebEmbedHost.idl for the contract, and WebViewSurface.h
  for how the page gets into the element.

--*/
#pragma once

#include "WebEmbedHost.g.h"

#include "WebViewSurface.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct WebEmbedHost : WebEmbedHostT<WebEmbedHost>
    {
        WebEmbedHost(const Windows::UI::Xaml::FrameworkElement& host, uint64_t parentWindow);
        ~WebEmbedHost();

        static bool IsAvailable() noexcept;

        void Show(const winrt::hstring& url, bool dark);
        void Hide();
        void Close();

        til::typed_event<Control::WebEmbedHost, winrt::hstring> OpenLinkRequested;
        til::typed_event<Control::WebEmbedHost, winrt::Windows::Foundation::IInspectable> EscapePressed;
        til::typed_event<Control::WebEmbedHost, winrt::Windows::Foundation::IInspectable> PageShown;
        til::typed_event<Control::WebEmbedHost, winrt::Windows::Foundation::IInspectable> PageFailed;
        WINRT_PROPERTY(bool, IsWebPage, false);

    private:
        std::unique_ptr<::Microsoft::Terminal::WebViews::WebViewSurface> _surface;

        winrt::com_ptr<ICoreWebView2Environment> _environment;
        winrt::com_ptr<ICoreWebView2> _webView;

        // Handed to every asynchronous WebView2 callback: a completion that lands after
        // Close() or destruction does nothing. Everything runs on the UI thread.
        std::shared_ptr<bool> _alive{ std::make_shared<bool>(true) };
        bool _creating{ false };
        // The page at _loadedUrl got as far as having something to draw.
        bool _began{ false };
        bool _visible{ false };
        bool _dark{ false };
        winrt::hstring _url;
        winrt::hstring _loadedUrl;
        std::wstring _origin;
        HWND _focusBeforeShow{ nullptr };

        void _create();
        void _configure();
        void _confine();
        void _failed();
        void _navigate();
        bool _sameOrigin(LPCWSTR uri) const;
        void _openElsewhere(LPCWSTR uri);
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    BASIC_FACTORY(WebEmbedHost);
}
