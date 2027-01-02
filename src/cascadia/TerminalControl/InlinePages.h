// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The live pages and files between the lines of a terminal: doc/inline-pages.md.
//
// A page has to move with the text. That is drawn by a thread of its own, and XAML would put
// the page there a moment later. So that thread moves the page too, as a visual of the
// compositor and without asking XAML, right before it presents a frame. All the rest happens
// on the UI thread.

#pragma once

#include <winrt/Windows.UI.Composition.h>

#include "InlinePage.h"
#include "PageLayer.h"

namespace Microsoft::Terminal::WebViews
{
    class InlinePages final : public IPageLayer, public std::enable_shared_from_this<InlinePages>
    {
    public:
        using Content = ::Microsoft::Terminal::RichPlacement::Content;
        using Showing = ::Microsoft::Terminal::RichPlacement::Showing;
        using Shown = ::Microsoft::Terminal::RichPlacement::Shown;

        // The page under the pointer, for the small bar with its name.
        struct Hovered
        {
            std::shared_ptr<const Content> content;
            // Where a page from the web is now.
            std::wstring address;
            winrt::Windows::Foundation::Rect where;
        };

        struct Owner
        {
            // Somebody has to be asked about this. Nothing when there is no question, or none any more.
            std::function<void(const std::shared_ptr<const Content>&)> Ask;
            std::function<void(const std::optional<Hovered>&)> Hover;
            std::function<void(uint64_t serial, Showing showing)> ShowingChanged;
            std::function<void()> Pressed;
            std::function<void(const std::wstring&)> OpenLink;
            std::function<bool(const PageKey&)> KeyPressed;
            std::function<void(const ::Microsoft::Terminal::Orzma::PressedKey&)> ProgramKey;
            // Whether the keyboard is in a page of a program.
            std::function<void(bool)> ProgramFocused;
            // Whether somebody is typing in this terminal, or in a page in it.
            std::function<bool()> HasKeyboard;
        };

        InlinePages(const winrt::Windows::UI::Xaml::Controls::Canvas& layer, HWND window, std::wstring self, std::shared_ptr<PageAnswers> answers, Owner owner);
        ~InlinePages() override;

        void Present(const PageFrame& frame) noexcept override;
        void FocusPage(std::optional<std::wstring> instance) override;
        void NavigatePage(std::wstring instance, ::Microsoft::Terminal::Orzma::Navigation navigation) override;
        void TellPages(std::vector<std::wstring> instances, std::string message) override;
        void Close() noexcept;

        // After an answer was written down.
        void Answered();
        // What the terminal looks like, and a colour for the edge of a page in it.
        void Theme(bool dark, winrt::Windows::UI::Color edge);
        // Whether the terminal is on screen at all.
        void Visible(bool visible);
        void WindowMoved();

        // Each returns whether the pointer is a page's, and the terminal has to leave it alone.
        bool PointerMoved(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        bool PointerPressed(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        bool PointerReleased(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        bool PointerWheel(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void PointerLeft(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);

        // To the page that is next to the top, and from there back to the terminal.
        bool TakeFocus();
        bool ReturnFocus();
        bool HasFocus() const;
        // To the page that had it when somebody went to another window.
        bool ResumeFocus();

    private:
        // What the render thread moves.
        struct Place
        {
            uint64_t serial{ 0 };
            winrt::Windows::UI::Composition::Visual visual{ nullptr };
            winrt::Windows::UI::Composition::InsetClip clip{ nullptr };
        };

        struct Page
        {
            uint64_t serial{ 0 };
            int number{ 1 };
            std::shared_ptr<const Content> content;
            winrt::Windows::UI::Xaml::Controls::Border frame{ nullptr };
            winrt::Windows::UI::Xaml::Controls::Grid inside{ nullptr };
            winrt::Windows::UI::Xaml::Controls::TextBlock text{ nullptr };
            winrt::Windows::UI::Xaml::Controls::Image picture{ nullptr };
            // What was last drawn in there, or tried to be.
            std::shared_ptr<const Content> pictured;
            std::shared_ptr<InlinePage> view;
            Place place;
            Showing showing{ Showing::Wait };
            // When it was last on screen, and when its placement went away.
            ULONGLONG seen{ 0 };
            ULONGLONG gone{ 0 };
            // Whether its program knows that it is there.
            bool told{ false };
        };

        winrt::weak_ref<winrt::Windows::UI::Xaml::Controls::Canvas> _layer;
        winrt::Windows::UI::Core::CoreDispatcher _dispatcher;
        HWND _window;
        std::wstring _self;
        std::shared_ptr<PageAnswers> _answers;
        Owner _owner;
        std::shared_ptr<PageEnvironments> _environments{ std::make_shared<PageEnvironments>() };
        // In the order of the placements, and then those that were taken away a moment ago.
        std::vector<std::shared_ptr<Page>> _pages;
        std::vector<std::shared_ptr<Page>> _kept;
        std::shared_ptr<const Content> _asking;
        std::weak_ptr<Page> _pressed;
        std::weak_ptr<Page> _under;
        // The page that a program gives the keyboard to, once it is there. And since when there
        // is no such page, because it may come a moment later, but not at any time.
        std::wstring _focusNext;
        ULONGLONG _focusMissing{ 0 };
        bool _terminalPressed{ false };
        bool _closed{ false };
        bool _dark{ true };
        winrt::Windows::UI::Color _edge{};
        bool _visible{ true };
        bool _drawing{ false };
        // When the last browsers were started, and whether one has to wait for its turn.
        std::vector<ULONGLONG> _starts;
        bool _delayed{ false };
        SafeDispatcherTimer _timer;
        PageFrame _settled;

        // Both threads look at these.
        std::mutex _mutex;
        PageFrame _frame;
        std::vector<Place> _places;
        bool _updating{ false };
        bool _ticking{ false };

        static void _move(const Place& place, const Shown* shown, const PageFrame& frame);
        void _post();
        void _update();
        void _tick();
        void _wait();
        PageFrame _now();
        std::shared_ptr<Page> _make(const Shown& shown);
        void _reconcile(const std::shared_ptr<Page>& page, const Shown& shown, const PageFrame& frame);
        bool _mayStart();
        void _startView(const std::shared_ptr<Page>& page);
        void _stopView(Page& page);
        void _show(Page& page, const Shown& shown);
        safe_void_coroutine _drawPictures();
        void _setBounds(const PageFrame& frame);
        void _drop(const std::shared_ptr<Page>& page);
        void _tellShowing(Page& page, bool showing);
        void _focusNow();
        void _ask(const PageFrame& frame);
        std::shared_ptr<Page> _at(winrt::Windows::Foundation::Point point);
        std::optional<winrt::Windows::Foundation::Rect> _rectOf(const Page& page);
        void _hover(const std::shared_ptr<Page>& page);
        void _pointerGone(const winrt::Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
    };
}
