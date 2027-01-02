// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// One page between the lines of a terminal: what shows it, and what it may do there.
// Anything that is printed can ask for one, so it may do little. A file has no network at
// all. An address has one, and only that of the machine it was meant for. Neither gets
// downloads, permissions, windows, dialogs or the keyboard. See doc/inline-pages.md.
//
// The page of a program written for orzma isn't printed, and that program runs here. It may
// use the network, and it and its program can talk to each other.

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
        Program, // as Here, and with addresses of its own: inc/OrzmaProtocol.h
    };

    // A key that somebody pressed in a page, and that may be one of ours.
    struct PageKey
    {
        UINT vkey;
        UINT scanCode;
        bool ctrl;
        bool alt;
        bool shift;
        bool win;
    };

    PageNetwork NetworkFor(const ::Microsoft::Terminal::RichPlacement::Content& content, std::wstring_view self);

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
        std::array<Entry, 4> _entries;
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
            // Its state, or its address.
            std::function<void()> Changed;
            std::function<void()> Pressed;
            // Where a click in the page would lead, out of it. The page chose that, and not
            // whoever clicked, so it is a question and not yet a link to open.
            std::function<void(const std::wstring&)> OpenLink;
            // Returns whether the key is taken.
            std::function<bool(const PageKey&)> KeyPressed;
            // A key that the page's program wants for itself.
            std::function<void(const ::Microsoft::Terminal::Orzma::PressedKey&)> ProgramKey;
            // The keyboard came to a program's page, or went away from it.
            std::function<void()> FocusChanged;
            // It took the keyboard. Returns whether that is back in another page, which had it.
            std::function<bool()> FocusTaken;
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
        // Where a page from the web is now, which needn't be where it was asked to go.
        std::wstring Address() const;
        WebViewSurface& Surface() noexcept { return *_surface; }
        // The page itself never gets the keyboard by asking for it.
        void TakeFocus();
        void ReturnFocus();
        // The window is in front again. Returns whether the keyboard was here before.
        bool ResumeFocus();
        bool HasFocus() const noexcept { return _hasFocus; }

        // From its program.
        void Navigate(const ::Microsoft::Terminal::Orzma::Navigation& navigation);
        void Tell(const std::wstring& message);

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
        // What keeps it from the clipboard is in place, and it may go to its address.
        bool _ready{ false };
        bool _dark{ false };
        bool _visible{ true };
        bool _hasFocus{ false };
        // It had the keyboard when somebody went to another window.
        bool _hadFocus{ false };
        // When somebody last gave it the keyboard.
        ULONGLONG _focusGiven{ 0 };
        bool _heard{ false };
        // What only our script in a program's page knows, and how many of its scripts aren't in place yet.
        std::wstring _secret;
        size_t _scripts{ 0 };
        // The frames in a program's page, and the keys that they know of.
        std::vector<winrt::com_ptr<ICoreWebView2Frame2>> _frames;
        std::shared_ptr<const ::Microsoft::Terminal::Orzma::Chords> _frameKeys;

        void _setState(State state);
        void _createController();
        HRESULT _configure();
        HRESULT _lockDown();
        HRESULT _listen();
        HRESULT _addScripts();
        HRESULT _answerProgram(ICoreWebView2_18* webView);
        void _frameCreated(ICoreWebView2FrameCreatedEventArgs* args);
        void _programMessage(ICoreWebView2WebMessageReceivedEventArgs* args, ICoreWebView2Frame2* frame);
        void _focusIsHere(bool here);
        void _focusTerminal();
        void _navigate();
        void _navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, bool inFrame);
        void _messageReceived(ICoreWebView2WebMessageReceivedEventArgs* args);
        void _background();
        void _tellTheme();
        void _processFailed(ICoreWebView2ProcessFailedEventArgs* args);
        void _stop();
        void _openLink(std::wstring_view address);
    };
}
