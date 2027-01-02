// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The live pages and files between the lines of a terminal: doc/inline-pages.md.
//
// A page is a visual of the compositor and no XAML element, because it has to move with the
// text. That is drawn by a thread of its own, and XAML would put the page there a moment
// later. So that thread moves the visuals too, right before it presents a frame. All the
// rest happens on the UI thread.

#pragma once

#include <winrt/Windows.UI.Composition.h>

#include "PageLayer.h"
#include "WebViewCallbacks.h"

namespace Microsoft::Terminal::WebViews
{
    class InlinePages final : public IPageLayer, public std::enable_shared_from_this<InlinePages>
    {
    public:
        InlinePages(const winrt::Windows::UI::Xaml::FrameworkElement& layer, HWND window);
        ~InlinePages() override;

        void Present(const PageFrame& frame) noexcept override;
        void Close() noexcept;

    private:
        struct Page
        {
            uint64_t serial{ 0 };
            std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content> content;
            // The part that is on screen, and in it all of the page.
            winrt::Windows::UI::Composition::ContainerVisual window{ nullptr };
            winrt::Windows::UI::Composition::ContainerVisual whole{ nullptr };
            winrt::com_ptr<ICoreWebView2CompositionController> composition;
            winrt::com_ptr<ICoreWebView2Controller> controller;
            winrt::com_ptr<ICoreWebView2> webView;
        };

        winrt::weak_ref<winrt::Windows::UI::Xaml::FrameworkElement> _layer;
        winrt::Windows::UI::Core::CoreDispatcher _dispatcher;
        HWND _window;
        winrt::Windows::UI::Composition::Compositor _compositor{ nullptr };
        winrt::Windows::UI::Composition::ContainerVisual _root{ nullptr };
        winrt::com_ptr<ICoreWebView2Environment> _environment;
        bool _closed{ false };

        // Both threads look at these.
        std::mutex _mutex;
        PageFrame _frame;
        bool _updating{ false };
        std::vector<std::shared_ptr<Page>> _pages;

        static void _place(const Page& page, const ::Microsoft::Terminal::RichPlacement::Shown& shown, til::size cell);
        void _update();
        void _create(const std::shared_ptr<Page>& page, til::size size);
        void _createController(const std::shared_ptr<Page>& page, til::size size);
        HRESULT _configure(const std::shared_ptr<Page>& page, til::size size);
    };
}
