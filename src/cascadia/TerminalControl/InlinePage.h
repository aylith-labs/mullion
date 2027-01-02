// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// One page between the lines of a terminal: what shows it, and what it may do there.
// Anything that is printed can ask for one, so it may do little. A file has no network at
// all. An address has one, and only that of the machine it was meant for. Neither gets
// downloads, permissions, windows, dialogs or the keyboard. See doc/inline-pages.md.

#pragma once

#include <array>

#include "PageLayer.h"
#include "WebViewSurface.h"

namespace Microsoft::Terminal::WebViews
{
    enum class PageNetwork
    {
        None, // what was sent, and nothing else
        Here, // as from any program on this computer
        Public, // only addresses that are the same everywhere: inc/PublicProxy.h
    };

    PageNetwork NetworkFor(const ::Microsoft::Terminal::RichPlacement::Metadata& meta, std::wstring_view self);

    // One browser for each kind of network, shared by all the pages in a terminal. They are
    // made when the first page needs them.
    class PageEnvironments : public std::enable_shared_from_this<PageEnvironments>
    {
    public:
        using Then = std::function<void(ICoreWebView2Environment*)>;
        // Calls back with nothing when there is no WebView2, or it doesn't start.
        void Get(PageNetwork which, Then then);
        // It is gone. The next page starts another.
        void Forget(PageNetwork which);

    private:
        struct Entry
        {
            winrt::com_ptr<ICoreWebView2Environment> environment;
            std::vector<Then> waiting;
        };
        std::array<Entry, 3> _entries;
    };

    class InlinePage : public std::enable_shared_from_this<InlinePage>
    {
    public:
        enum class State
        {
            Starting,
            Live,
            Stopped,
        };

        struct Owner
        {
            std::function<void()> Changed;
            std::function<void()> Pressed;
            // A link that somebody clicked, which leads out of the page.
            std::function<void(const std::wstring&)> OpenLink;
            // Returns whether the key is taken.
            std::function<bool(UINT vkey, UINT scanCode)> KeyPressed;
        };

        InlinePage(std::shared_ptr<PageEnvironments> environments,
                   std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content> content,
                   PageNetwork network,
                   const winrt::Windows::UI::Xaml::FrameworkElement& host,
                   HWND window,
                   const winrt::Windows::UI::Xaml::FrameworkElement& around,
                   Owner owner);
        ~InlinePage();

        void Start(bool dark);
        // The same placement with something else in it.
        void Show(std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content> content);
        void Visible(bool visible);
        void Dark(bool dark);
        void Close() noexcept;

        State Current() const noexcept { return _state; }
        WebViewSurface& Surface() noexcept { return *_surface; }
        // The page itself never gets the keyboard by asking for it.
        void TakeFocus();
        void ReturnFocus();
        bool HasFocus() const noexcept { return _hasFocus; }

    private:
        std::shared_ptr<PageEnvironments> _environments;
        std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content> _content;
        PageNetwork _network;
        Owner _owner;
        std::unique_ptr<WebViewSurface> _surface;
        winrt::Windows::UI::Core::CoreDispatcher _dispatcher;
        winrt::com_ptr<ICoreWebView2Environment> _environment;
        winrt::com_ptr<ICoreWebView2> _webView;
        std::shared_ptr<bool> _alive{ std::make_shared<bool>(true) };
        State _state{ State::Starting };
        // Where a page that was sent seems to live, and the name of a file that was.
        std::wstring _address;
        std::wstring _file;
        bool _creating{ false };
        bool _dark{ false };
        bool _visible{ true };
        bool _hasFocus{ false };
        // When somebody last gave it the keyboard.
        ULONGLONG _focusGiven{ 0 };
        bool _heard{ false };

        void _setState(State state);
        void _createController();
        HRESULT _configure();
        HRESULT _lockDown();
        HRESULT _listen();
        void _navigate();
        void _navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, bool inFrame);
        void _messageReceived(ICoreWebView2WebMessageReceivedEventArgs* args);
        void _background();
        void _tellTheme();
        void _processFailed(ICoreWebView2ProcessFailedEventArgs* args);
        void _openLink(std::wstring_view address);
    };
}
