// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A WebView2 drawn in a XAML element, with the pointer handed to it. What is shown,
// and what it may do, is up to the owner: WebEmbedHost for a link card, BrowserView
// for a browser pane, InlinePage for a page between the lines of a terminal.
//
// Why composition and not a child window: the Terminal's top-level window is
// WS_EX_NOREDIRECTIONBITMAP and its XAML island does not clip siblings, so a WebView2
// *window* parented there loads its page and is never seen. As a visual in the
// element's own composition tree the page is drawn by XAML's compositor, clips and
// scrolls with its container, and sits under anything XAML draws above it. The price
// is input: XAML receives the pointer, and every event is forwarded here. The
// keyboard goes to the page by itself, as soon as it has the focus.

#pragma once

// Neither is in the pch, and a forward-declared projection compiles until the first
// call. Composition for the visual, Hosting for ElementCompositionPreview.
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

#include "WebViewCallbacks.h"

namespace Microsoft::Terminal::WebViews
{
    // Everything runs on the UI thread.
    class WebViewSurface
    {
    public:
        WebViewSurface(const winrt::Windows::UI::Xaml::FrameworkElement& host, HWND parent);
        // For an element that the compositor moves inside `around`, which XAML knows nothing
        // of. So the owner says where it is, and hands on the pointer.
        WebViewSurface(const winrt::Windows::UI::Xaml::FrameworkElement& host, HWND parent, const winrt::Windows::UI::Xaml::FrameworkElement& around);
        ~WebViewSurface();
        WebViewSurface(const WebViewSurface&) = delete;
        WebViewSurface& operator=(const WebViewSurface&) = delete;

        // The Terminal's window. Zero was given when a pane didn't know it.
        HWND Parent() const noexcept { return _parent; }
        // Null until a browser is attached, and after Close.
        ICoreWebView2Controller* Controller() const noexcept { return _controller.get(); }

        // Takes the browser, which is drawn in the element from here on.
        void Attach(ICoreWebView2CompositionController* composition);
        // Lets go of the browser. Another one can be attached.
        void Detach() noexcept;
        // Lets go of the element as well.
        void Close() noexcept;

        // Tells the page where it is. It opens its menus, and the input method its
        // list of words, by that.
        void ApplyBounds();
        void WindowMoved();
        // Where the element is in `around`.
        void MoveTo(winrt::Windows::Foundation::Point corner);

        void PointerMoved(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void PointerPressed(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void PointerReleased(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void PointerWheel(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void PointerLeft(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);

        // The element was pressed, and the page is about to get that and the keyboard.
        std::function<void()> Pressed;

    private:
        struct PointerInput
        {
            COREWEBVIEW2_MOUSE_EVENT_KIND kind;
            COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS keys;
            uint32_t data;
            POINT where;
        };

        winrt::weak_ref<winrt::Windows::UI::Xaml::FrameworkElement> _host;
        winrt::weak_ref<winrt::Windows::UI::Xaml::FrameworkElement> _around;
        winrt::Windows::Foundation::Point _corner{};
        HWND _parent{ nullptr };
        HWND _island{ nullptr };
        winrt::Windows::UI::Composition::ContainerVisual _visual{ nullptr };
        winrt::com_ptr<ICoreWebView2CompositionController> _composition;
        winrt::com_ptr<ICoreWebView2Controller> _controller;
        std::shared_ptr<bool> _alive{ std::make_shared<bool>(true) };
        HCURSOR _cursor{ nullptr };
        bool _pointerCaptured{ false };
        // A press, and what came after it, until the page has the keyboard.
        bool _holding{ false };
        std::vector<PointerInput> _held;
        RECT _bounds{};
        double _boundsScale{ 0 };

        winrt::Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _sizeChanged;
        winrt::Windows::UI::Xaml::FrameworkElement::LayoutUpdated_revoker _layoutUpdated;
        winrt::Windows::UI::Xaml::UIElement::PointerMoved_revoker _pointerMovedRevoker;
        winrt::Windows::UI::Xaml::UIElement::PointerPressed_revoker _pointerPressedRevoker;
        winrt::Windows::UI::Xaml::UIElement::PointerReleased_revoker _pointerReleasedRevoker;
        winrt::Windows::UI::Xaml::UIElement::PointerWheelChanged_revoker _pointerWheelRevoker;
        winrt::Windows::UI::Xaml::UIElement::PointerExited_revoker _pointerExitedRevoker;
        winrt::Windows::UI::Xaml::UIElement::PointerCaptureLost_revoker _pointerCaptureLost;

        double _scale() const;
        winrt::Windows::UI::Xaml::FrameworkElement _pointerSpace() const;
        void _pressedOrReleased(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args, bool pressed);
        void _forwardPointer(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args, COREWEBVIEW2_MOUSE_EVENT_KIND kind, uint32_t mouseData);
        void _letGo();
        void _send(const PointerInput& input);
    };

    // What the message said, and what the keyboard says: a key that a page got comes from
    // another process, and either of the two can be a moment behind.
    bool IsDown(int vkey) noexcept;

    // A browser's menu over something that is no website has a dozen entries that are about
    // one. This leaves those that are about what is selected.
    void KeepEditingItems(ICoreWebView2ContextMenuRequestedEventArgs* args);
}
