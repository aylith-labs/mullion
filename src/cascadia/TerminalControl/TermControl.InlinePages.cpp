// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Live pages and files over the output of this terminal: the question before one is shown,
// the small bar that says what it is, and the keyboard. See doc/inline-pages.md.

#include "pch.h"
#include "TermControl.h"
#include "ControlCore.h"
#include "ControlInteractivity.h"
#include "HyperlinkHtmlHost.h"
#include "InlinePages.h"
#include "OrzmaSocket.h"

#include <LibraryResources.h>
#include <winrt/Windows.UI.Text.h>

using namespace winrt::Windows::UI::Xaml;
namespace RichPlacement = ::Microsoft::Terminal::RichPlacement;
namespace WebViews = ::Microsoft::Terminal::WebViews;

namespace
{
    // Whoever clicks sooner was aiming at something else.
    constexpr ULONGLONG ReadingTime = 700;
    constexpr auto NoticeTime = std::chrono::seconds{ 6 };
    // Narrower than this, the buttons don't fit beside each other.
    constexpr auto RowWidth = 440.0;

    winrt::hstring questionFor(const std::wstring_view type)
    {
        if (type == L"url")
        {
            return RS_(L"PageQuestionUrl");
        }
        if (type == L"application/pdf")
        {
            return RS_(L"PageQuestionPdf");
        }
        if (type == L"image/svg+xml")
        {
            return RS_(L"PageQuestionSvg");
        }
        if (type.starts_with(L"video/"))
        {
            return RS_(L"PageQuestionVideo");
        }
        if (type.starts_with(L"model/"))
        {
            return RS_(L"PageQuestionModel");
        }
        return RS_(L"PageQuestionHtml");
    }

    winrt::hstring kindOf(const std::wstring_view type)
    {
        return type == L"application/pdf"     ? L"PDF" :
               type == L"image/svg+xml"       ? L"SVG" :
               type.starts_with(L"video/") ? RS_(L"PageKindVideo") :
               type.starts_with(L"model/") ? RS_(L"PageKindModel") :
                                                RS_(L"PageKindHtml");
    }

    std::wstring fromWhere(const RichPlacement::Metadata& meta)
    {
        std::wstring from{ meta.host == ::Microsoft::Terminal::Core::Terminal::ThisMachine() ? RS_(L"PageQuestionHere") : winrt::hstring{ RS_fmt(L"PageQuestionElsewhere", meta.host) } };
        if (!meta.IsUrl())
        {
            from += L' ';
            from += std::wstring_view{ RS_(L"PageQuestionNoNetwork") };
        }
        return from;
    }
}

namespace winrt::Microsoft::Terminal::Control::implementation
{
    Windows::Foundation::Collections::ValueSet TermControl::ProgramEnvironment(const winrt::guid& session)
    {
        const auto address = ::Microsoft::Terminal::Orzma::AddressFor(session);
        if (!address)
        {
            return nullptr;
        }
        Windows::Foundation::Collections::ValueSet environment;
        environment.Insert(L"ORZMA_SOCK", winrt::box_value(winrt::hstring{ address->path }));
        environment.Insert(L"ORZMA_TOKEN", winrt::box_value(winrt::hstring{ address->token }));
        return environment;
    }

    void TermControl::_startPages()
    {
        const auto weak = get_weak();
        WebViews::InlinePages::Owner owner;
        owner.Ask = [weak](const auto& content) {
            if (const auto self = weak.get())
            {
                self->_askAboutPage(content);
            }
        };
        owner.Hover = [weak](const auto& hovered) {
            if (const auto self = weak.get())
            {
                self->_hoverPage(hovered ? hovered->content : nullptr, hovered ? hovered->address : std::wstring{}, hovered ? hovered->where : Windows::Foundation::Rect{});
            }
        };
        owner.ShowingChanged = [weak](const uint64_t serial, const RichPlacement::Showing showing) {
            if (const auto self = weak.get(); self && !self->_IsClosing())
            {
                self->_core->PageShowing(serial, showing);
            }
        };
        owner.Pressed = [weak]() {
            // XAML gives the keyboard to the page only while it is ours.
            if (const auto self = weak.get(); self && !self->_focused)
            {
                self->Focus(FocusState::Pointer);
            }
        };
        owner.OpenLink = [weak](const std::wstring& address) {
            if (const auto self = weak.get())
            {
                self->_askAboutPageLink(address);
            }
        };
        owner.KeyPressed = [weak](const WebViews::PageKey& key) {
            const auto self = weak.get();
            return self && self->_pageKeyPressed(key);
        };
        owner.ProgramKey = [weak](const auto& key) {
            if (const auto self = weak.get(); self && !self->_IsClosing())
            {
                self->_core->SendPressedKey(key);
            }
        };
        owner.ProgramFocused = [weak](const bool focused) {
            if (const auto self = weak.get(); self && !self->_IsClosing())
            {
                self->_core->ProgramPageFocused(focused);
            }
        };
        owner.HasKeyboard = [weak]() {
            const auto self = weak.get();
            return self && (self->_focused || self->_inlinePages->HasFocus());
        };
        _inlinePages = std::make_shared<WebViews::InlinePages>(PagesCanvas(), reinterpret_cast<HWND>(OwningHwnd()), ::Microsoft::Terminal::Core::Terminal::ThisMachine(), _core->PageAnswers(), std::move(owner));
        _updatePagesTheme();
        _core->PageLayer(_inlinePages);
    }

    void TermControl::_stopPages()
    {
        if (const auto pages = std::exchange(_inlinePages, nullptr))
        {
            _core->PageLayer(nullptr);
            pages->Close();
        }
        _pageNoticeTimer.Destroy();
        _pageAsked = nullptr;
        _pageLinkAsked.clear();
        _pageHovered = nullptr;
    }

    // A page is as light or as dark as the terminal that it lies over, which needn't be what
    // the window is.
    void TermControl::_updatePagesTheme()
    {
        if (_inlinePages)
        {
            const til::color background{ _core->BackgroundColor() };
            const auto dark = background.r * 299 + background.g * 587 + background.b * 114 < 128 * 1000;
            // A quarter of the way to white or black, and not by being see-through: there can be
            // text below.
            const auto edge = [&](const uint8_t part) { return gsl::narrow_cast<uint8_t>((part * 3 + (dark ? 255 : 0)) / 4); };
            _inlinePages->Theme(dark, { 255, edge(background.r), edge(background.g), edge(background.b) });
        }
    }

    void TermControl::WindowMoved()
    {
        if (_inlinePages)
        {
            _inlinePages->WindowMoved();
        }
    }

#pragma region The question

    void TermControl::_askAboutPage(const std::shared_ptr<const RichPlacement::Content>& content)
    {
        _pageAsked = content;
        // The last answer is still there, with a button of its own.
        if (!_pageNoticeTimer.IsEnabled() && _pageLinkAsked.empty())
        {
            _showPageQuestion();
        }
    }

    // Somebody clicked in a page. Where that leads is up to the page, and the address may carry
    // what was typed there, so it is read before it opens.
    void TermControl::_askAboutPageLink(const std::wstring& address)
    {
        if (!_IsClosing() && RichPlacement::IsPlainAddress(address))
        {
            _pageNoticeTimer.Stop();
            _pageLinkAsked = address;
            _showPageQuestion();
        }
    }

    void TermControl::_answerPageLink(const bool open)
    {
        const auto address = std::exchange(_pageLinkAsked, {});
        // Comes back with what it was about before, if there is something.
        _showPageQuestion();
        if (open)
        {
            OpenHyperlink.raise(*this, winrt::make<OpenHyperlinkEventArgs>(winrt::hstring{ address }));
        }
    }

    void TermControl::_showPageQuestion()
    {
        const auto link = !_pageLinkAsked.empty();
        if ((!_pageAsked && !link) || _IsClosing())
        {
            _hidePageQuestion();
            return;
        }
        if (!FindName(L"PageQuestion"))
        {
            return;
        }

        const auto isProgram = !link && _pageAsked->program;
        const auto isUrl = !isProgram && (link || _pageAsked->meta.IsUrl());
        PageQuestionTitle().Text(link ? RS_(L"PageQuestionLink") : isProgram ? RS_(L"PageQuestionProgram") : questionFor(_pageAsked->meta.type));
        const auto what = PageQuestionWhat();
        what.Inlines().Clear();
        const auto add = [&](const std::wstring_view text, const bool strong) {
            if (!text.empty())
            {
                Documents::Run run;
                run.Text(winrt::hstring{ text });
                if (strong)
                {
                    run.FontWeight(Windows::UI::Text::FontWeights::Bold());
                }
                what.Inlines().Append(run);
            }
        };
        if (isUrl)
        {
            // All of it. The part that says who it is stands out.
            const std::wstring_view url{ link ? _pageLinkAsked : _pageAsked->meta.url };
            const auto host = RichPlacement::HostOf(url);
            const auto start = gsl::narrow_cast<size_t>(host.data() - url.data());
            add(url.substr(0, start), false);
            add(host, true);
            add(url.substr(start + host.size()), false);
        }
        else if (isProgram)
        {
            const std::wstring_view path{ _pageAsked->program->path };
            const auto name = path.rfind(L'\\') + 1;
            add(path.substr(0, name), false);
            add(path.substr(name), true);
        }
        else
        {
            add(_pageAsked->meta.title, false);
        }
        PageQuestionWhatScroller().Visibility(what.Inlines().Size() ? Visibility::Visible : Visibility::Collapsed);
        PageQuestionWhatScroller().ChangeView(nullptr, 0.0, nullptr, true);
        PageQuestionFrom().Text(link ? winrt::hstring{} : isProgram ? RS_(L"PageQuestionProgramFrom") : winrt::hstring{ fromWhere(_pageAsked->meta) });
        PageQuestionFrom().Visibility(link ? Visibility::Collapsed : Visibility::Visible);
        PageQuestionShow().Content(winrt::box_value(link ? RS_(L"PageQuestionOpenLink") : RS_(L"PageQuestionShow/Content")));
        PageQuestionShow().Visibility(Visibility::Visible);
        PageQuestionShowAll().Visibility(isUrl || isProgram ? Visibility::Collapsed : Visibility::Visible);
        PageQuestionRefuse().Content(winrt::box_value(link ? RS_(L"PageQuestionLeaveLink") : RS_(L"PageQuestionRefuse/Content")));
        PageQuestionRefuse().Visibility(Visibility::Visible);
        PageQuestionRefuseAll().Visibility(Visibility::Collapsed);

        // Not over the line that is being typed.
        const auto low = _core->CursorPosition().Y * 2 >= _core->ViewportSize().Height;
        PageQuestion().VerticalAlignment(low ? VerticalAlignment::Top : VerticalAlignment::Bottom);
        PageQuestion().Visibility(Visibility::Visible);
        _pageAskedAt = GetTickCount64();

        if (const auto peer = Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(PageQuestionTitle()))
        {
            peer.RaiseAutomationEvent(Automation::Peers::AutomationEvents::LiveRegionChanged);
        }
    }

    void TermControl::_hidePageQuestion()
    {
        if (const auto question = PageQuestion())
        {
            const auto focused = std::exchange(_pageQuestionFocused, false);
            question.Visibility(Visibility::Collapsed);
            if (focused && !_IsClosing())
            {
                Focus(FocusState::Programmatic);
            }
        }
    }

    void TermControl::_answerPageQuestion(const std::function<void(WebViews::PageAnswers&, const RichPlacement::Content&)>& answer)
    {
        if (!_pageAsked || !_inlinePages || GetTickCount64() - _pageAskedAt < ReadingTime)
        {
            return;
        }
        const auto asked = std::exchange(_pageAsked, nullptr);
        answer(*_core->PageAnswers(), *asked);
        _hidePageQuestion();
        // Comes back with the next question, if there is one.
        _inlinePages->Answered();
    }

    void TermControl::_PageQuestionShowClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (!_pageLinkAsked.empty())
        {
            if (GetTickCount64() - _pageAskedAt >= ReadingTime)
            {
                _answerPageLink(true);
            }
            return;
        }
        _answerPageQuestion([](auto& answers, const auto& content) { answers.Set(content, true); });
    }

    void TermControl::_PageQuestionShowAllClick(const IInspectable&, const RoutedEventArgs&)
    {
        _answerPageQuestion([](auto& answers, const auto& content) {
            answers.Set(content, true);
            answers.AllowFiles();
        });
    }

    void TermControl::_PageQuestionRefuseClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (!_pageLinkAsked.empty())
        {
            _answerPageLink(false);
            return;
        }
        if (!_pageAsked || GetTickCount64() - _pageAskedAt < ReadingTime)
        {
            return;
        }
        // Whoever said no once may want to say it for good.
        _pageNoticeTimer.Interval(NoticeTime);
        _pageNoticeTimer.Tick([weak = get_weak()](auto&&, auto&&) {
            if (const auto self = weak.get())
            {
                self->_pageNoticeTimer.Stop();
                self->_showPageQuestion();
            }
        });
        _pageNoticeTimer.Start();
        _answerPageQuestion([](auto& answers, const auto& content) { answers.Set(content, false); });

        PageQuestionTitle().Text(RS_(L"PageRefused"));
        PageQuestionWhatScroller().Visibility(Visibility::Collapsed);
        PageQuestionFrom().Visibility(Visibility::Collapsed);
        PageQuestionShow().Visibility(Visibility::Collapsed);
        PageQuestionShowAll().Visibility(Visibility::Collapsed);
        PageQuestionRefuse().Visibility(Visibility::Collapsed);
        PageQuestionRefuseAll().Visibility(Visibility::Visible);
        PageQuestion().Visibility(Visibility::Visible);
        // A second click on the button that was there is no answer to this one.
        _pageAskedAt = GetTickCount64();
    }

    void TermControl::_PageQuestionRefuseAllClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (GetTickCount64() - _pageAskedAt < ReadingTime)
        {
            return;
        }
        _pageNoticeTimer.Stop();
        _pageAsked = nullptr;
        _core->PageAnswers()->RefuseAll();
        _hidePageQuestion();
        if (_inlinePages)
        {
            _inlinePages->Answered();
        }
    }

    void TermControl::_PageQuestionSizeChanged(const IInspectable&, const SizeChangedEventArgs& args)
    {
        PageQuestionButtons().Orientation(args.NewSize().Width < RowWidth ? Controls::Orientation::Vertical : Controls::Orientation::Horizontal);
    }

    // None of these is the terminal's, or the page's below.
    void TermControl::_PagePartPointer(const IInspectable&, const Input::PointerRoutedEventArgs& args)
    {
        RestorePointerCursor.raise(*this, nullptr);
        args.Handled(true);
    }

    void TermControl::_PageQuestionGotFocus(const IInspectable&, const RoutedEventArgs&)
    {
        _pageQuestionFocused = true;
    }

    void TermControl::_PageQuestionLostFocus(const IInspectable&, const RoutedEventArgs&)
    {
        _pageQuestionFocused = false;
    }

    void TermControl::_PageQuestionKeyDown(const IInspectable&, const Input::KeyRoutedEventArgs& args)
    {
        if (args.OriginalKey() == Windows::System::VirtualKey::Escape || args.OriginalKey() == Windows::System::VirtualKey::F6)
        {
            // The question stays. Only the keyboard goes back.
            args.Handled(true);
            _linkCardKey = gsl::narrow_cast<WORD>(args.OriginalKey());
            Focus(FocusState::Programmatic);
        }
    }

#pragma endregion

#pragma region The page under the pointer

    void TermControl::_hoverPage(const std::shared_ptr<const RichPlacement::Content>& content, const std::wstring_view address, const Windows::Foundation::Rect where)
    {
        _pageHovered = content;
        _pageHoveredAt = where;
        if (!content)
        {
            if (const auto chip = PageChip())
            {
                chip.Visibility(Visibility::Collapsed);
            }
            return;
        }
        _core->ClearHoveredCell();
        if (!FindName(L"PageChip"))
        {
            return;
        }

        const auto& meta = content->meta;
        // A page from the web can have gone somewhere else since. What a file is called is up to
        // the program, so it must not look like an address that was checked.
        const std::wstring url{ address.empty() ? std::wstring_view{ meta.url } : address };
        const std::wstring kind{ kindOf(meta.type) };
        const auto& name = meta.title.empty() ? meta.text : meta.title;
        PageChipName().Text(winrt::hstring{ meta.IsUrl() ? RichPlacement::OriginOf(url) : std::wstring{ RS_fmt(L"PageChipFile", kind, name) } });
        const auto from = fromWhere(meta);
        Controls::ToolTipService::SetToolTip(PageChipName(), winrt::box_value(winrt::hstring{ meta.IsUrl() ? url + L"\n" + from : from }));
        PageChip().Visibility(Visibility::Visible);
        _placePageChip();
    }

    // Above its corner, where it hides nothing of the page. Without a line there, in the corner.
    void TermControl::_placePageChip()
    {
        const auto chip = PageChip();
        if (!chip)
        {
            return;
        }
        const auto above = _pageHoveredAt.Y - static_cast<float>(chip.Height());
        Controls::Canvas::SetLeft(chip, std::max(0.0, _pageHoveredAt.X + _pageHoveredAt.Width - chip.ActualWidth()));
        Controls::Canvas::SetTop(chip, above >= 0 ? above : _pageHoveredAt.Y);
    }

    void TermControl::_PageChipSizeChanged(const IInspectable&, const SizeChangedEventArgs&)
    {
        _placePageChip();
    }

    void TermControl::_PageChipCloseClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (_pageHovered && _inlinePages)
        {
            _core->PageAnswers()->Set(*_pageHovered, false);
            _inlinePages->Answered();
        }
    }

#pragma endregion

#pragma region The keyboard

    // To the question, or else to the first page on screen.
    bool TermControl::_focusPages()
    {
        if (const auto question = PageQuestion(); question && question.Visibility() == Visibility::Visible)
        {
            // Return does the lesser thing.
            const auto refuse = PageQuestionRefuse();
            return (refuse.Visibility() == Visibility::Visible ? refuse : PageQuestionRefuseAll()).Focus(FocusState::Keyboard);
        }
        return _inlinePages && _inlinePages->TakeFocus();
    }

    // The page has the keyboard, and asks whether it may have this key as well.
    bool TermControl::_pageKeyPressed(const WebViews::PageKey& key)
    {
        // F6 goes around the parts of a window, and the text is the next one.
        if (key.vkey == VK_F6 && !key.ctrl && !key.alt && !key.shift && !key.win)
        {
            _inlinePages->ReturnFocus();
            return true;
        }
        if (!key.vkey || !_keyBindings || !_keyBindings.TryKeyChordInPage({ key.ctrl, key.alt, key.shift, key.win, gsl::narrow_cast<int32_t>(key.vkey), gsl::narrow_cast<int32_t>(key.scanCode) }))
        {
            return false;
        }
        // XAML has to have the keyboard before it can give it to something else.
        _inlinePages->ReturnFocus();
        return true;
    }

#pragma endregion
}
