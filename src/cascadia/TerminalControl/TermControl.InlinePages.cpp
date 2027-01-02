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
                self->_hoverPage(hovered ? hovered->content : nullptr, hovered ? hovered->where : Windows::Foundation::Rect{});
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
                self->OpenHyperlink.raise(*self, winrt::make<OpenHyperlinkEventArgs>(winrt::hstring{ address }));
            }
        };
        owner.KeyPressed = [weak](const UINT vkey, const UINT scanCode) {
            const auto self = weak.get();
            return self && self->_pageKeyPressed(vkey, scanCode);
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
        _pageHovered = nullptr;
    }

    // A page is as light or as dark as the terminal that it lies over, which needn't be what
    // the window is.
    void TermControl::_updatePagesTheme()
    {
        if (_inlinePages)
        {
            const til::color background{ _core->BackgroundColor() };
            _inlinePages->Dark(background.r * 299 + background.g * 587 + background.b * 114 < 128 * 1000);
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
        if (!_pageNoticeTimer.IsEnabled())
        {
            _showPageQuestion();
        }
    }

    void TermControl::_showPageQuestion()
    {
        if (!_pageAsked || _IsClosing())
        {
            _hidePageQuestion();
            return;
        }
        if (!FindName(L"PageQuestion"))
        {
            return;
        }

        const auto& meta = _pageAsked->meta;
        PageQuestionTitle().Text(questionFor(meta.type));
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
        if (meta.IsUrl())
        {
            // All of it. The part that says who it is stands out.
            const std::wstring_view url{ meta.url };
            const auto host = RichPlacement::HostOf(url);
            const auto start = gsl::narrow_cast<size_t>(host.data() - url.data());
            add(url.substr(0, start), false);
            add(host, true);
            add(url.substr(start + host.size()), false);
        }
        else
        {
            add(meta.title, false);
        }
        PageQuestionWhatScroller().Visibility(what.Inlines().Size() ? Visibility::Visible : Visibility::Collapsed);
        PageQuestionWhatScroller().ChangeView(nullptr, 0.0, nullptr, true);
        PageQuestionFrom().Text(fromWhere(meta));
        PageQuestionFrom().Visibility(Visibility::Visible);
        PageQuestionShow().Visibility(Visibility::Visible);
        PageQuestionShowAll().Visibility(meta.IsUrl() ? Visibility::Collapsed : Visibility::Visible);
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

    void TermControl::_hoverPage(const std::shared_ptr<const RichPlacement::Content>& content, const Windows::Foundation::Rect where)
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
        const auto origin = RichPlacement::OriginOf(meta.url);
        const auto name = meta.IsUrl() ? std::wstring_view{ origin } : !meta.title.empty() ? std::wstring_view{ meta.title } : std::wstring_view{ meta.text };
        PageChipName().Text(winrt::hstring{ name });
        const auto from = fromWhere(meta);
        Controls::ToolTipService::SetToolTip(PageChipName(), winrt::box_value(winrt::hstring{ meta.IsUrl() ? meta.url + L"\n" + from : from }));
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
    bool TermControl::_pageKeyPressed(const UINT vkey, const UINT scanCode)
    {
        const auto modifiers = _GetPressedModifierKeys();
        const auto ctrl = modifiers.IsCtrlPressed();
        const auto alt = modifiers.IsAltPressed();
        const auto shift = modifiers.IsShiftPressed();
        const auto win = modifiers.IsWinPressed();
        // F6 goes around the parts of a window, and the text is the next one.
        if (vkey == VK_F6 && !ctrl && !alt && !shift && !win)
        {
            _inlinePages->ReturnFocus();
            return true;
        }
        if (!vkey || !_keyBindings || !_keyBindings.TryKeyChordInPage({ ctrl, alt, shift, win, gsl::narrow_cast<int32_t>(vkey), gsl::narrow_cast<int32_t>(scanCode) }))
        {
            return false;
        }
        // XAML has to have the keyboard before it can give it to something else.
        _inlinePages->ReturnFocus();
        return true;
    }

#pragma endregion
}
