// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "OutsidePanel.h"

#include <winrt/Windows.UI.Xaml.Automation.Peers.h>

using namespace winrt::Windows::UI::Xaml;
using namespace OutsideParts;
namespace WF = winrt::Windows::Foundation;
namespace WUXI = winrt::Windows::UI::Xaml::Input;
namespace Peers = winrt::Windows::UI::Xaml::Automation::Peers;
using winrt::hstring;
using winrt::Windows::System::VirtualKey;
using Kind = MTSM::OutsideKind;
using MTSM::OutsideAnswer;
using winrt::Microsoft::Terminal::UI::HiddenText;

namespace OutsidePanel
{
    // As long as the engine's own.
    static constexpr int64_t RestTime = 700;
    static constexpr int64_t NotSeen = std::numeric_limits<int64_t>::max();
    static constexpr int64_t Minute = 60'000;
    static constexpr double Gap = 8;
    static constexpr size_t RowsAtOnce = 40;
    static constexpr size_t MaxRefusedRows = 20;
    static constexpr int64_t SecondsShown = 120;

    static hstring _tabName(const MTSM::OutsideRequest& request)
    {
        return request.TabTitle().empty() ? RS_(L"OutsideControl_ATab") : request.TabTitle();
    }

    // What a yes for good would cover: "type in any tab".
    static hstring _mayDo(const MTSM::OutsideQuestion& question)
    {
        const auto asks = question.Asks();
        const auto request = asks.GetAt(0).Request();
        for (const auto& ask : asks)
        {
            if (ask.Request().Kind() != request.Kind() || ask.Request().ActionName() != request.ActionName())
            {
                return RS_(L"OutsideControl_MayThings");
            }
        }
        switch (request.Kind())
        {
        case Kind::Type:
            return RS_(L"OutsideControl_MayType");
        case Kind::Act:
            // With every argument it can be long, and the question shows it whole.
            return Did(request).size() > 60 ? RS_(L"OutsideControl_MayThisAct") : Plain(RS_(L"OutsideControl_MayAct"), { Did(request) });
        case Kind::Front:
            return RS_(L"OutsideControl_MayFront");
        case Kind::See:
        default:
            return RS_(L"OutsideControl_MayRead");
        }
    }

    // Its answers for good can't be tied to anything, so an hour is the most.
    static bool _hasNoKey(const MTSM::OutsideQuestion& question)
    {
        return !question.Offers(OutsideAnswer::Always);
    }

    static bool _getsKey(const MTSM::OutsideQuestion& question)
    {
        return !question.Client().IsOwnProgram() && !question.HasKey() && question.CanKeepKey();
    }

    static bool _isSameTab(const MTSM::OutsideQuestion& question)
    {
        const auto asks = question.Asks();
        const auto tab = asks.GetAt(0).Request().Tab();
        return std::all_of(begin(asks), end(asks), [&](const MTSM::OutsideAsk& ask) { return ask.Request().Tab() == tab; });
    }

    static hstring _seconds(int64_t left)
    {
        const auto seconds = std::max<int64_t>((left + 999) / 1000, 0);
        return seconds > SecondsShown ? hstring{ RS_fmt(L"OutsideControl_MinutesLeft", (seconds + 59) / 60) } :
                                        hstring{ RS_fmt(L"OutsideControl_SecondsLeft", seconds) };
    }

    static hstring _titleFormat(const MTSM::OutsideQuestion& question)
    {
        const auto request = question.Asks().GetAt(0).Request();
        if (question.Asks().Size() > 1)
        {
            return RS_(L"OutsideControl_WantsThings");
        }
        switch (request.Kind())
        {
        case Kind::Type:
            return RS_(L"OutsideControl_WantsType");
        case Kind::Front:
            return RS_(L"OutsideControl_WantsFront");
        case Kind::Act:
            return request.Tab() == 0 ? RS_(L"OutsideControl_WantsActAnywhere") : RS_(L"OutsideControl_WantsAct");
        case Kind::See:
        default:
            return request.Op() == L"list-panes" ? RS_(L"OutsideControl_WantsList") : RS_(L"OutsideControl_WantsRead");
        }
    }

    static hstring _titleText(const MTSM::OutsideQuestion& question)
    {
        const auto asks = question.Asks();
        return Plain(_titleFormat(question), { NameOf(question), asks.Size() > 1 ? winrt::to_hstring(asks.Size()) : _tabName(asks.GetAt(0).Request()) });
    }

    // The text to type on one line. What has no picture is in there by its name.
    static hstring _typedText(const MTSM::OutsideRequest& request)
    {
        std::wstring text;
        for (const auto& run : request.Typed())
        {
            text.append(run.Named ? L" \x2039" + std::wstring{ run.Text } + L"\x203A " : std::wstring{ run.Text });
        }
        while (!text.empty() && text.back() == L' ')
        {
            text.pop_back();
        }
        return hstring{ text };
    }

    static std::wstring _sameKey(const MTSM::OutsideEntry& entry, bool withOutcome)
    {
        const auto request = entry.Request();
        std::wstring key;
        for (const auto& part : { entry.Name(), entry.Client().Path(), request.Op(), request.Action(), request.Text(), request.TabTitle(), withOutcome ? entry.Result() : hstring{} })
        {
            key.append(part);
            key.push_back(L'\n');
        }
        key.append(std::to_wstring(request.Tab()));
        if (withOutcome)
        {
            key.push_back(L'\n');
            key.append(std::to_wstring(static_cast<int>(entry.Outcome())));
        }
        return key;
    }

#pragma region The badge

    Badge BadgeOf(const MTSM::OutsideControl& control)
    {
        Badge badge;
        badge.tip = RS_(L"OutsideControl_BadgeTip");
        if (const auto count = control.Questions().Size())
        {
            badge.kind = BadgeKind::Asking;
            badge.text = count == 1 ? RS_(L"OutsideControl_OneQuestion") : hstring{ RS_fmt(L"OutsideControl_Questions", count) };
            return badge;
        }
        if (const auto until = control.AllowAllUntil(); until > control.Now())
        {
            badge.kind = BadgeKind::AllAllowed;
            badge.text = RS_(L"OutsideControl_BadgeAll");
            badge.number = hstring{ RS_fmt(L"OutsideControl_Until", std::wstring_view{ ClockOf(until) }) };
            return badge;
        }
        if (const auto count = control.RefusedWhileAway().Size())
        {
            badge.kind = BadgeKind::Refused;
            badge.text = hstring{ RS_fmt(L"OutsideControl_BadgeRefused", count) };
            return badge;
        }
        if (const auto count = control.Unseen())
        {
            badge.number = count > 99 ? hstring{ L"99+" } : winrt::to_hstring(count);
            badge.tip = count == 1 ? RS_(L"OutsideControl_BadgeOneNew") : hstring{ RS_fmt(L"OutsideControl_BadgeNew", count) };
        }
        return badge;
    }

    void PaintBadge(const WUXC::Button& button, const Kit& kit, const Badge& badge)
    {
        const auto back = badge.kind == BadgeKind::Asking ? Tone::Accent :
                          badge.kind == BadgeKind::Quiet  ? Tone::Hover :
                                                            Tone::Warm;
        const auto text = badge.kind == BadgeKind::Asking ? Tone::OnAccent :
                          badge.kind == BadgeKind::Quiet  ? Tone::Text :
                                                            Tone::WarmText;
        const auto quiet = badge.kind == BadgeKind::Quiet;

        // Set first: the button's style looks its colours up there.
        button.Resources(kit.Resources());
        button.Style(kit.Style(L"OutsideSubtle"));
        button.Background(kit.Brush(back));
        button.BorderBrush(kit.Brush(quiet ? Tone::Divider : Tone::Clear));
        button.CornerRadius(CornerRadiusHelper::FromUniformRadius(3));
        button.MinWidth(0);
        button.Height(24);
        button.Padding(Sides(6, 0, 6, 0));
        button.AllowFocusOnInteraction(false);

        const auto row = Row(6);
        row.Children().Append(kit.Icon(badge.kind == BadgeKind::Asking ? Mark::Shield : Mark::Remote, text, 14));
        if (!badge.text.empty())
        {
            row.Children().Append(kit.Text(badge.text, text, 12, true));
        }
        if (!badge.number.empty())
        {
            row.Children().Append(kit.Text(badge.number, quiet ? Tone::Accent : text, 12, true));
        }
        button.Content(row);
        Name(button, badge.text.empty() ? badge.tip : hstring{ std::wstring{ badge.text } + L" " + badge.number + L". " + badge.tip });
        Tip(button, badge.tip);
    }

    Notice NoticeOf(const MTSM::OutsideQuestion& question)
    {
        static constexpr size_t MaxChars = 200;
        const auto oneLine = [](std::wstring text) {
            text = HiddenText::Of(hstring{ text });
            std::replace(text.begin(), text.end(), L'\n', L' ');
            if (text.size() > MaxChars)
            {
                // Not in the middle of a character.
                text.resize(IS_HIGH_SURROGATE(text[MaxChars - 1]) ? MaxChars - 1 : MaxChars);
                text.append(L"\x2026");
            }
            return hstring{ text };
        };

        std::wstring what;
        std::wstring why;
        for (const auto& ask : question.Asks())
        {
            const auto request = ask.Request();
            const auto text = request.Kind() == Kind::Type ? _typedText(request) : question.Asks().Size() > 1 || request.Kind() == Kind::Act ? Did(request) : hstring{};
            if (!text.empty())
            {
                what.append(what.empty() ? L"" : L", ").append(text);
            }
            if (why.empty() && !IsSilent(request.Reason()))
            {
                for (const auto& block : request.Reason().Blocks())
                {
                    why.append(why.empty() ? L"" : L" ");
                    for (const auto& span : block.Spans())
                    {
                        why.append(span.Text);
                    }
                }
            }
        }
        const auto name = NameOf(question);
        return {
            HiddenText::Of(_titleText(question)),
            oneLine(std::move(what)),
            why.empty() ? Plain(RS_(L"OutsideParts_GivesNoReason"), { name }) : Plain(RS_(L"OutsideControl_NoticeWhy"), { name, oneLine(std::move(why)) }),
        };
    }

#pragma endregion

#pragma region Life

    std::shared_ptr<Panel> Panel::Make(const MTSM::OutsideControl& control, Host host)
    {
        const std::shared_ptr<Panel> panel{ new Panel{ control, std::move(host) } };
        panel->_start();
        return panel;
    }

    Panel::Panel(const MTSM::OutsideControl& control, Host host) :
        _control{ control },
        _host{ std::move(host) }
    {
    }

    void Panel::_start()
    {
        _root = WUXC::Grid{};
        _root.HorizontalAlignment(HorizontalAlignment::Left);
        _root.VerticalAlignment(VerticalAlignment::Top);
        _root.Visibility(Visibility::Collapsed);

        _frame = WUXC::ContentControl{};
        _frame.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        _frame.VerticalContentAlignment(VerticalAlignment::Stretch);
        _frame.IsTabStop(true);
        _frame.AllowFocusOnInteraction(false);
        _frame.UseSystemFocusVisuals(true);
        _frame.FocusVisualSecondaryThickness(Sides(0, 0, 0, 0));
        _frame.FocusVisualMargin(Sides(1, 1, 1, 1));
        _frame.CornerRadius(CornerRadiusHelper::FromUniformRadius(8));

        // The soft shadow of the link card: ThemeShadow can't fall on what is behind this.
        for (const auto [around, down] : std::array<std::pair<double, double>, 6>{ { { 12, 8 }, { 7, 8 }, { 4, 8 }, { 1, 8 }, { -2, 8 }, { -4, 8 } } })
        {
            WUXC::Border shadow;
            shadow.Margin(Sides(-around, down - around, -around, -down - around));
            shadow.CornerRadius(CornerRadiusHelper::FromUniformRadius(8 + around));
            shadow.IsHitTestVisible(false);
            _root.Children().Append(shadow);
            _shadows.push_back(shadow);
        }
        _plate = WUXC::Border{};
        _plate.BackgroundSizing(WUXC::BackgroundSizing::OuterBorderEdge);
        _plate.BorderThickness(ThicknessHelper::FromUniformLength(1));
        _plate.CornerRadius(CornerRadiusHelper::FromUniformRadius(8));
        _plate.Margin(ThicknessHelper::FromUniformLength(-1));
        // It stays where it is for good: the focus would leave with it.
        _plate.Child(_frame);
        _root.Children().Append(_plate);

        _timer = DispatcherTimer{};
        _timer.Interval(std::chrono::milliseconds{ 100 });

        const auto weak = weak_from_this();
        const auto on = [weak](auto action) {
            return Guarded([weak, action](auto&&... args) {
                if (const auto self = weak.lock(); self && !self->_closed)
                {
                    action(*self, std::forward<decltype(args)>(args)...);
                }
            });
        };
        _timer.Tick(on([](Panel& self, auto&&, auto&&) { self._onTimer(); }));
        _root.ActualThemeChanged(on([](Panel& self, auto&&, auto&&) {
            self._kit.reset();
            self._lastTop.clear();
            self._draw(true);
        }));
        // Whatever moved the buttons: another tab title, a longer text, the window.
        _root.LayoutUpdated(on([](Panel& self, auto&&, auto&&) { self._lookWhere(); }));
        _frame.PreviewKeyDown(on([](Panel& self, auto&&, const WUXI::KeyRoutedEventArgs& e) { self._onKey(e); }));
        // Nothing done here is a click, a selection or a scroll in the terminal behind it.
        const auto keep = on([](Panel&, auto&&, const WUXI::PointerRoutedEventArgs& e) { e.Handled(true); });
        _root.PointerPressed(keep);
        _root.PointerReleased(keep);
        _root.PointerMoved(keep);
        _root.PointerWheelChanged(keep);
        _root.RightTapped(on([](Panel&, auto&&, const WUXI::RightTappedRoutedEventArgs& e) { e.Handled(true); }));
        _root.DoubleTapped(on([](Panel&, auto&&, const WUXI::DoubleTappedRoutedEventArgs& e) { e.Handled(true); }));
        Refresh();
    }

    void Panel::Close()
    {
        _closed = true;
        if (_timer)
        {
            _timer.Stop();
        }
        if (_menu)
        {
            _menu.Hide();
            _menu = nullptr;
        }
    }

    void Panel::Refresh()
    {
        if (_closed)
        {
            return;
        }
        _questions.clear();
        for (const auto& question : _control.Questions())
        {
            _questions.push_back(question);
        }
        if (_result && _result->undo != 0 && !_control.CanTakeBack(_result->undo))
        {
            // Something else was decided since then.
            _result->undo = 0;
        }
        _refused.clear();
        for (const auto& entry : _control.RefusedWhileAway())
        {
            _refused.push_back(entry);
        }
        if (_list && _control.Unseen() != 0)
        {
            // This comes back here, with nothing unseen.
            _control.MarkSeen();
        }
        _draw(true);
    }

    void Panel::Lead(bool leads)
    {
        if (std::exchange(_leads, leads) != leads)
        {
            _draw(false);
        }
    }

    void Panel::ToggleList()
    {
        if (_list)
        {
            CloseList();
            return;
        }
        _list = true;
        _result.reset();
        _openRow.clear();
        _control.MarkSeen();
        _draw(true);
    }

    void Panel::CloseList()
    {
        if (_list)
        {
            _list = false;
            _result.reset();
            _draw(false);
        }
    }

    bool Panel::TakeFocus()
    {
        if (_closed)
        {
            return false;
        }
        if (_root.Visibility() == Visibility::Collapsed && !_questions.empty())
        {
            // The question stands in another window. Here it is on top of the list.
            ToggleList();
        }
        return _root.Visibility() == Visibility::Visible && _frame.Focus(FocusState::Keyboard);
    }

    void Panel::MoveTo(const Place& place)
    {
        if (_place != place)
        {
            _place = place;
            _layOut();
        }
    }

    // Not from inside of an event of a button that this takes away.
    void Panel::_later(std::function<void()> action)
    {
        if (const auto dispatcher = _root.Dispatcher())
        {
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::High, Guarded([weak = weak_from_this(), action = std::move(action)]() {
                                    if (const auto self = weak.lock(); self && !self->_closed)
                                    {
                                        action();
                                    }
                                }));
        }
    }

    void Panel::Active(bool active)
    {
        if (std::exchange(_active, active) != active && _root.Visibility() == Visibility::Visible)
        {
            // Whoever comes to the window presses where it was a moment ago.
            _rest();
        }
    }

    // Being told is not enough: after a screen reader pressed something, Windows says
    // nothing to this window when the person goes on to another program.
    void Panel::_lookInFront()
    {
        if (const auto inFront = _host.inFront ? _host.inFront() : std::nullopt)
        {
            Active(*inFront);
        }
    }

    // The time the engine counts, from when it was told that a card shows it.
    int64_t Panel::_askedUntil() const
    {
        const auto question = _current();
        return question ? question->RestsUntil() : 0;
    }

    // What counts for nothing yet looks like it.
    void Panel::_showRest()
    {
        const auto resting = _isResting();
        const auto now = _now();
        for (const auto& [key, button] : _resting)
        {
            const auto spot = _spots.find(key);
            button.Opacity(resting || (spot != _spots.end() && now < spot->second.until) ? 0.5 : 1.0);
        }
    }

    void Panel::_rest()
    {
        _restsUntil = NotSeen;
        _showRest();
        _onceSeen();
    }

    // Whether one of the buttons that allow something stands somewhere else than
    // before. A click that was meant for what stood there allows nothing.
    void Panel::_lookWhere()
    {
        if (_root.Visibility() == Visibility::Collapsed)
        {
            _spots.clear();
            return;
        }
        std::unordered_map<std::wstring, Spot> spots;
        auto moved = false;
        for (const auto& [key, button] : _resting)
        {
            if (button.ActualWidth() <= 0 || !Media::VisualTreeHelper::GetParent(button))
            {
                continue;
            }
            const auto at = button.TransformToVisual(nullptr).TransformPoint({ 0, 0 });
            Spot spot{ at.X, at.Y, button.ActualWidth(), NotSeen };
            const auto before = _spots.find(key);
            // A number that is a little wider than the one before is no move.
            const auto isNear = [](double one, double other) { return std::abs(one - other) <= 4; };
            if (before != _spots.end() && isNear(before->second.left, spot.left) && isNear(before->second.top, spot.top) && isNear(before->second.width, spot.width))
            {
                spot = before->second;
            }
            else
            {
                moved = true;
            }
            spots.emplace(key, spot);
        }
        _spots = std::move(spots);
        if (moved)
        {
            _showRest();
            _onceSeen();
        }
    }

    // What was kept in place goes back to its own size: the person did something.
    void Panel::_letGo()
    {
        _upper = 0;
        _lower = 0;
        _onceWidth = 0;
    }

    // Drawn anew, it goes on where somebody was reading.
    void Panel::_holdScroll(std::wstring key, const WUXC::ScrollViewer& scroll)
    {
        scroll.ViewChanged(Guarded([weak = weak_from_this(), key](const winrt::Windows::Foundation::IInspectable& sender, auto&&) {
            if (const auto self = weak.lock())
            {
                // Not one that was taken away already.
                if (const auto held = self->_scrolls.find(key); held != self->_scrolls.end() && held->second == sender)
                {
                    self->_offsets.insert_or_assign(key, held->second.VerticalOffset());
                }
            }
        }));
        _scrolls.insert_or_assign(std::move(key), scroll);
    }

    void Panel::_scrollBack(std::wstring_view prefix)
    {
        for (const auto& [key, scroll] : _scrolls)
        {
            if (const auto offset = _offsets.find(key); offset != _offsets.end() && offset->second > 0 && key.starts_with(prefix))
            {
                scroll.UpdateLayout();
                scroll.ChangeView(nullptr, offset->second, nullptr, true);
            }
        }
    }

    // Counts from when it stands on the screen, not from when it was made: a click
    // that waits for a busy thread comes before this, and was meant for what was
    // there before. In a window that is behind others it counts from when that comes
    // forward. The engine is told then too, and until it is, it takes no yes.
    void Panel::_onceSeen()
    {
        _timer.Start();
        const auto dispatcher = _root.Dispatcher();
        if (!_active || !dispatcher)
        {
            return;
        }
        const auto turn = ++_restTurn;
        dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low, Guarded([weak = weak_from_this(), turn]() {
                                const auto self = weak.lock();
                                if (!self || self->_closed)
                                {
                                    return;
                                }
                                self->_lookInFront();
                                if (!self->_active || self->_restTurn != turn || self->_root.Visibility() == Visibility::Collapsed)
                                {
                                    return;
                                }
                                const auto until = self->_now() + RestTime;
                                if (self->_restsUntil == NotSeen)
                                {
                                    self->_restsUntil = until;
                                }
                                for (auto& [key, spot] : self->_spots)
                                {
                                    if (spot.until == NotSeen)
                                    {
                                        spot.until = until;
                                    }
                                }
                                self->_timer.Start();
                                if (self->_drawnQuestion != 0 && !self->_hidden && self->_hiding == HiddenText::On())
                                {
                                    self->_control.Shown(self->_drawnQuestion, self->_drawnRevision);
                                }
                            }));
    }

    void Panel::_onTimer()
    {
        if (_root.Visibility() == Visibility::Collapsed)
        {
            _timer.Stop();
            return;
        }
        _lookInFront();
        const auto now = _now();
        for (const auto& clock : _clocks)
        {
            if (const auto text = _seconds(clock.deadline - now); clock.text.Text() != text)
            {
                clock.text.Text(text);
            }
        }
        if (const auto question = _current(); question && _readyOf(*question) != _ready)
        {
            // One more has been there long enough to be allowed with the others.
            _draw(false);
            return;
        }
        _showRest();
        if (!_isResting() && _clocks.empty() && std::none_of(_spots.begin(), _spots.end(), [&](const auto& one) { return now < one.second.until; }))
        {
            _timer.Stop();
        }
    }

    const MTSM::OutsideQuestion* Panel::_current() const
    {
        for (const auto& question : _questions)
        {
            if (question.Id() == _shown)
            {
                return &question;
            }
        }
        return _questions.empty() ? nullptr : &_questions.front();
    }

#pragma endregion

#pragma region Input

    uint32_t Panel::_readyOf(const MTSM::OutsideQuestion& question) const
    {
        const auto now = _now();
        uint32_t count = 0;
        for (const auto& ask : question.Asks())
        {
            count += ask.RestsUntil() <= now;
        }
        return count != 0 ? count : question.Asks().Size();
    }

    // Whether a yes counts that was pressed at that time.
    bool Panel::_mayAllow(int64_t pressed, bool byPointer, const std::wstring& key)
    {
        _lookInFront();
        if ((_hidden && !key.starts_with(L"row:")) || _hiding != HiddenText::On())
        {
            return false;
        }
        if (pressed < std::max(_restsUntil, _askedUntil()) || _isResting())
        {
            return false;
        }
        if (const auto spot = _spots.find(key); byPointer && spot != _spots.end() && pressed < spot->second.until)
        {
            return false;
        }
        // The button still says how many it was a moment ago.
        const auto question = _current();
        return !question || _readyOf(*question) == _ready;
    }

    // `rests`: this button allows something, so it has to have been on screen for
    // a moment before it is pressed. When the press began counts, not when it
    // ended. A screen reader presses without a pointer or a key. What refuses or
    // blocks works at once.
    void Panel::_guard(const WUXC::Primitives::ButtonBase& button, std::wstring key, bool rests, std::function<void(Panel&)> action)
    {
        button.AllowFocusOnInteraction(false);
        _keys.insert_or_assign(key, winrt::make_weak(button.as<WUXC::Control>()));
        if (rests)
        {
            button.Opacity(_isResting() ? 0.5 : 1.0);
            _resting.insert_or_assign(key, button);
        }

        struct Pressed
        {
            int64_t at{ 0 };
            bool byPointer{ false };
        };
        const auto began = std::make_shared<std::optional<Pressed>>();
        const auto weak = weak_from_this();
        const auto note = [weak, began](bool byPointer) {
            if (const auto self = weak.lock())
            {
                *began = Pressed{ self->_now(), byPointer };
            }
        };
        button.AddHandler(UIElement::PointerPressedEvent(), winrt::box_value(WUXI::PointerEventHandler{ Guarded([note](auto&&, auto&&) { note(true); }) }), true);
        button.PreviewKeyDown(Guarded([note](auto&&, const WUXI::KeyRoutedEventArgs& e) {
            if (IsHeldPress(e))
            {
                e.Handled(true);
            }
            else if (!e.KeyStatus().WasKeyDown)
            {
                note(false);
            }
        }));
        button.Click(Guarded([weak, began, rests, key, action = std::move(action)](auto&&, auto&&) {
            const auto self = weak.lock();
            if (!self || self->_closed)
            {
                return;
            }
            const auto from = std::exchange(*began, std::nullopt).value_or(Pressed{ self->_now() });
            if (rests && !self->_mayAllow(from.at, from.byPointer, key))
            {
                return;
            }
            if (from.at - self->_answeredAt < static_cast<int64_t>(GetDoubleClickTime()) && from.byPointer)
            {
                // The second half of a double click, on what came after the answer.
                return;
            }
            // The action draws again, which takes this button away under its own event.
            self->_later([weak, action]() {
                if (const auto strong = weak.lock())
                {
                    strong->_letGo();
                    action(*strong);
                }
            });
        }));
    }

    WUXC::Button Panel::_button(std::wstring_view style, const hstring& text, const hstring& tip, std::wstring key, bool rests, std::function<void(Panel&)> action)
    {
        const auto button = TextButton(*_kit, style, text, tip, {});
        _guard(button, std::move(key), rests, std::move(action));
        return button;
    }

    WUXC::Button Panel::_icon(Mark mark, const hstring& name, std::wstring key, bool rests, std::function<void(Panel&)> action)
    {
        const auto button = IconButton(*_kit, mark, name, {});
        _guard(button, std::move(key), rests, std::move(action));
        return button;
    }

    WUXC::MenuFlyoutItem Panel::_item(const hstring& text, const hstring& right, bool rests, std::function<void(Panel&)> action)
    {
        WUXC::MenuFlyoutItem item;
        item.Text(HiddenText::Of(text));
        if (!right.empty())
        {
            item.KeyboardAcceleratorTextOverride(right);
        }
        IgnoreHeldKeys(item);
        item.Click(Guarded([weak = weak_from_this(), rests, action = std::move(action)](auto&&, auto&&) {
            if (const auto self = weak.lock(); self && !self->_closed && !(rests && !self->_mayAllow(self->_now(), false)))
            {
                self->_later([weak, action]() {
                    if (const auto strong = weak.lock())
                    {
                        action(*strong);
                    }
                });
            }
        }));
        return item;
    }

    void Panel::_openMenu(const FrameworkElement& at, const WUXC::MenuFlyout& menu)
    {
        _menu = menu;
        menu.Closed(Guarded([weak = weak_from_this(), menu = winrt::make_weak(menu)](auto&&, auto&&) {
            if (const auto self = weak.lock(); self && self->_menu == menu.get())
            {
                self->_menu = nullptr;
            }
        }));
        menu.Placement(WUXC::Primitives::FlyoutPlacementMode::BottomEdgeAlignedLeft);
        menu.ShowAt(at);
    }

    // Empty: the panel itself. Nothing: the focus is somewhere else.
    std::optional<std::wstring> Panel::_focusedKey() const
    {
        const auto root = _root.XamlRoot();
        if (!root)
        {
            return std::nullopt;
        }
        const auto focused = WUXI::FocusManager::GetFocusedElement(root).try_as<DependencyObject>();
        for (auto element = focused; element; element = Media::VisualTreeHelper::GetParent(element))
        {
            if (element == _frame)
            {
                for (const auto& [key, weak] : _keys)
                {
                    if (const auto control = weak.get(); control && control == focused)
                    {
                        return key;
                    }
                }
                return std::wstring{};
            }
        }
        return std::nullopt;
    }

    void Panel::_onKey(const WUXI::KeyRoutedEventArgs& e)
    {
        const auto key = e.OriginalKey();
        const auto isPress = key == VirtualKey::Enter || key == VirtualKey::Space;
        if (IsHeldPress(e) || (isPress && e.OriginalSource() == _frame))
        {
            // The question itself has nothing to press.
            e.Handled(true);
            return;
        }
        if (key == VirtualKey::Escape)
        {
            // The question stays, and goes on waiting.
            e.Handled(true);
            const auto list = _list;
            if (_host.focusTerminal)
            {
                _host.focusTerminal();
            }
            if (list)
            {
                CloseList();
            }
            return;
        }
        if (key != VirtualKey::Left && key != VirtualKey::Right)
        {
            return;
        }
        const auto focused = WUXI::FocusManager::GetFocusedElement(_root.XamlRoot());
        const auto count = static_cast<int>(_answers.size());
        auto at = -1;
        for (auto i = 0; i < count; ++i)
        {
            at = _answers[i] == focused ? i : at;
        }
        if (count != 0 && (at >= 0 || focused == _frame))
        {
            const auto next = at < 0 ? 0 : (at + (key == VirtualKey::Right ? 1 : count - 1)) % count;
            _answers[next].Focus(FocusState::Keyboard);
            e.Handled(true);
        }
    }

    // Said once for each question. The focus stays where it is.
    void Panel::_announce()
    {
        const auto question = _current();
        if (!question || question->Id() == _announced)
        {
            return;
        }
        _announced = question->Id();
        std::wstring text{ _titleText(*question) };
        const auto request = question->Asks().GetAt(0).Request();
        if (question->Asks().Size() == 1 && request.Kind() == Kind::Type)
        {
            text.append(L": ").append(_typedText(request));
        }
        if (const auto keys = _host.shortcut ? _host.shortcut() : hstring{}; !keys.empty())
        {
            text.append(L". ").append(RS_fmt(L"OutsideControl_AnnounceKeys", std::wstring_view{ keys }));
        }
        text = HiddenText::Of(hstring{ text });
        if (_hidden)
        {
            text.append(L". ").append(RS_(L"OutsideControl_SecretsFirst"));
        }
        if (const auto peer = Peers::FrameworkElementAutomationPeer::CreatePeerForElement(_frame))
        {
            peer.RaiseNotificationEvent(Peers::AutomationNotificationKind::Other, Peers::AutomationNotificationProcessing::All, hstring{ text }, L"OutsideControlQuestion");
        }
    }

    void Panel::_answer(uint64_t question, uint32_t revision, OutsideAnswer answer)
    {
        const auto found = std::find_if(_questions.begin(), _questions.end(), [&](const auto& one) { return one.Id() == question; });
        if (found == _questions.end())
        {
            return;
        }
        const auto asked = *found;
        const auto answered = _control.GiveAnswer(question, revision, answer);
        if (!answered.Done)
        {
            return;
        }
        _answeredAt = _now();
        // A yes leaves what came too late to be read, and the question with it.
        Refresh();

        Result result;
        result.undo = answered.Undo;
        const auto name = NameOf(asked);
        const auto request = asked.Asks().GetAt(0).Request();
        const auto until = answered.Until > 0 ? ClockOf(answered.Until) : hstring{};
        const auto tab = _isSameTab(asked) ? _tabName(request) : RS_(L"OutsideControl_TheseTabs");
        const auto what = _mayDo(asked);
        if (asked.IsTest())
        {
            // Nothing was saved.
            answer = OutsideAnswer::AllowOnce;
        }
        // Only the names are bold: the texts below put what may be done in plain.
        const auto fill = [&](const hstring& format) {
            return Plain(format, { L"{0}", what, L"{1}", until });
        };
        switch (answer)
        {
        case OutsideAnswer::Always:
            result.mark = answered.KeyGiven ? Mark::Key : Mark::Check;
            result.format = fill(answered.KeyGiven ? RS_(L"OutsideControl_DoneKey") : RS_(L"OutsideControl_DoneAlways"));
            result.pieces = { name };
            break;
        case OutsideAnswer::AlwaysInThisTab:
            result.format = fill(request.Kind() == Kind::Type ? RS_(L"OutsideControl_DoneTabType") : RS_(L"OutsideControl_DoneTab"));
            result.pieces = { name, tab };
            break;
        case OutsideAnswer::OneHour:
            result.mark = Mark::Clock;
            if (_hasNoKey(asked))
            {
                result.format = Plain(RS_(L"OutsideControl_DoneHourAll"), { AllOf(asked.Client().Host()), what, L"{0}", until });
                result.pieces = { tab };
            }
            else
            {
                result.format = fill(RS_(L"OutsideControl_DoneHour"));
                result.pieces = { name };
            }
            break;
        case OutsideAnswer::EverythingOneHour:
            result.mark = Mark::Clock;
            result.format = fill(RS_(L"OutsideControl_AllUntil"));
            break;
        case OutsideAnswer::Block:
            result.mark = Mark::No;
            result.format = RS_(L"OutsideControl_DoneBlock");
            result.pieces = { name };
            break;
        default:
            break;
        }
        // The next question comes first.
        if (!result.format.empty() && _questions.empty())
        {
            _result = std::move(result);
            _draw(false);
        }
    }

#pragma endregion

#pragma region Drawing

    // What stands where. When it changes, whatever is under the pointer changes too.
    std::wstring Panel::_shape() const
    {
        std::wstring out;
        const auto add = [&](uint64_t value) { out.append(std::to_wstring(value)).push_back(L' '); };
        add(_list);
        add(_result.has_value());
        add(_reasonOpen);
        add(_place.up && _details);
        add(_control.AllowAllUntil() != 0);
        if (const auto question = _current())
        {
            add(question->Id());
        }
        out.push_back(L'|');
        add(_refused.size());
        add(_control.WantsFirstStart() && !_firstLater);
        return out;
    }

    // What can come and go without anything else becoming another thing: requests
    // that join, and other programs that wait.
    std::wstring Panel::_parts() const
    {
        std::wstring out;
        for (const auto& question : _questions)
        {
            out.append(std::to_wstring(question.Id())).append(L".").append(std::to_wstring(question.Revision())).push_back(L' ');
        }
        return out;
    }

    void Panel::_draw(bool rows)
    {
        if (_closed)
        {
            return;
        }
        const auto contrast = OutsideParts::details::IsContrast();
        if (!_kit || std::exchange(_contrast, contrast) != contrast)
        {
            _kit.emplace(_root.ActualTheme());
            _root.Resources(_kit->Resources());
            _frame.FocusVisualPrimaryBrush(_kit->Brush(Tone::Text));
            _plate.Background(_kit->Brush(Tone::Card));
            _plate.BorderBrush(_kit->Brush(Tone::Edge));
            for (const auto& shadow : _shadows)
            {
                shadow.Background(_kit->Brush(Tone::Shadow));
            }
            _lastTop.clear();
        }

        const auto question = _current();
        const auto shown = question ? question->Id() : 0;
        const auto isNew = shown != _shown;
        if (isNew)
        {
            _letGo();
            _offsets.clear();
            _shown = shown;
            _details = false;
            _reasonOpen = false;
        }
        if (question)
        {
            _result.reset();
        }
        const auto first = !_firstLater && _control.WantsFirstStart() && _control.FirstStart().Size() != 0;

        enum class What
        {
            Nothing,
            List,
            First,
            Result,
            Away,
            Question,
        };
        const auto what = _list                ? What::List :
                          !_leads              ? What::Nothing :
                          question             ? What::Question :
                          first                ? What::First :
                          _result              ? What::Result :
                          !_refused.empty()    ? What::Away :
                                                 What::Nothing;

        const auto tab = question && question->Asks().GetAt(0).Request().Tab() != 0 ? question->Asks().GetAt(0).Request().Tab() : 0;
        _tabAsked = tab;

        // Everything above the rows, to leave it alone when nothing of it changed: the
        // list goes on for as long as programs ask.
        const auto shape = _shape() + L" " + std::to_wstring(static_cast<int>(what));
        const auto isHiding = HiddenText::On();
        if (!isHiding)
        {
            _unhidden.clear();
            _unhiddenAsks.clear();
            _rowUnhidden = false;
        }
        const auto parts = _parts() + (isHiding ? L"*" : L"") + _unhidden + (question && _isUnhidden(*question) ? L"+" : L"");
        _ready = question ? _readyOf(*question) : 0;
        auto top = shape + parts + std::to_wstring(_ready) + L" " + std::to_wstring(static_cast<int>(what)) + L" " + std::to_wstring(_details);
        for (const auto& entry : _refused)
        {
            top.append(L" ").append(std::to_wstring(entry.Id())).append(entry.AllowedNextTime() ? L"+" : L"");
        }
        for (const auto& [id, pick] : _picks)
        {
            top.append(L" ").append(std::to_wstring(id)).append(pick ? L"+" : L"-");
        }
        if (_result)
        {
            top.append(_result->format).append(std::to_wstring(_result->undo));
        }

        if (top != _lastTop)
        {
            _lastTop = top;
            const auto focused = _focusedKey();
            const auto scrolled = _rows ? _rows.VerticalOffset() : 0.0;
            if (_menu)
            {
                // It was about what stood there before.
                _menu.Hide();
            }
            if (focused)
            {
                // Taking a focused button away would send the focus anywhere.
                _frame.Focus(FocusState::Programmatic);
            }
            if (shape != _lastShape)
            {
                _lastShape = shape;
                _restsUntil = NotSeen;
            }
            _scrolls.clear();
            _drawnQuestion = 0;
            _hidden = false;
            _hiding = isHiding;
            _clocks.clear();
            _resting.clear();
            _answers.clear();
            _keys.clear();
            _top = nullptr;
            _rows = nullptr;
            _rowsPanel = nullptr;
            _frame.Content(nullptr);

            if (what == What::Nothing)
            {
                _root.Visibility(Visibility::Collapsed);
                _lastLeft = -1;
                _spots.clear();
                if (focused && _host.focusTerminal)
                {
                    _host.focusTerminal();
                }
                if (_host.changed)
                {
                    _host.changed();
                }
                return;
            }

            FrameworkElement content{ nullptr };
            _wanted = 496;
            if (what == What::List)
            {
                _wanted = 780;
                WUXC::Grid grid;
                const auto add = [&](const FrameworkElement& element, bool rest = false) {
                    WUXC::RowDefinition row;
                    row.Height(rest ? GridLengthHelper::FromValueAndType(1, GridUnitType::Star) : GridLengthHelper::Auto());
                    grid.RowDefinitions().Append(row);
                    WUXC::Grid::SetRow(element, static_cast<int32_t>(grid.RowDefinitions().Size()) - 1);
                    grid.Children().Append(element);
                };
                const auto line = [&](const FrameworkElement& element, bool below) {
                    WUXC::Border border;
                    border.BorderBrush(_kit->Brush(Tone::Divider));
                    border.BorderThickness(Sides(0, below ? 0 : 1, 0, below ? 1 : 0));
                    border.Child(element);
                    return border;
                };
                add(line(_listHeading(), true));
                if (_control.AllowAllUntil() != 0)
                {
                    add(_allAllowed());
                }
                const auto waiting = Column();
                if (_result)
                {
                    waiting.Children().Append(line(_resultLine(), true));
                }
                if (question)
                {
                    waiting.Children().Append(line(_question(*question), true));
                }
                if (!_refused.empty())
                {
                    waiting.Children().Append(line(_away(), true));
                }
                if (waiting.Children().Size() != 0)
                {
                    _top = WUXC::ScrollViewer{};
                    _top.Content(waiting);
                    add(_top);
                }
                _rowsPanel = Column();
                _rowsPanel.Padding(Sides(6, 4, 6, 4));
                _rows = WUXC::ScrollViewer{};
                _rows.Content(_rowsPanel);
                _rows.MinHeight(120);
                _rows.IsTabStop(false);
                Name(_rows, RS_(L"OutsideControl_LatestRequests"));
                _rows.ViewChanged(Guarded([weak = weak_from_this()](auto&&, auto&&) {
                    if (const auto self = weak.lock(); self && self->_rows && self->_rows.VerticalOffset() + self->_rows.ViewportHeight() + 200 > self->_rows.ExtentHeight())
                    {
                        self->_addRows();
                    }
                }));
                add(_rows, true);

                const auto all = _button(L"OutsideSubtle", RS_(L"OutsideControl_ShowAll"), {}, L"all", false, [](Panel& self) {
                    self.CloseList();
                    self._host.openActivity({});
                });
                all.Content().as<WUXC::TextBlock>().Foreground(_kit->Brush(Tone::Accent));
                all.Margin(Sides(6, 4, 6, 4));
                add(line(all, false));
                content = grid;
                rows = true;
            }
            else
            {
                _top = WUXC::ScrollViewer{};
                switch (what)
                {
                case What::First:
                    _wanted = 560;
                    _top.Content(_firstStart());
                    break;
                case What::Result:
                    _wanted = 540;
                    _top.Content(_resultLine());
                    break;
                case What::Away:
                    _wanted = 560;
                    _top.Content(_away());
                    break;
                default:
                    _top.Content(_question(*question));
                    break;
                }
                content = _top;
            }
            if (_top)
            {
                _top.HorizontalScrollMode(WUXC::ScrollMode::Disabled);
                _top.HorizontalScrollBarVisibility(WUXC::ScrollBarVisibility::Disabled);
                _top.VerticalScrollBarVisibility(WUXC::ScrollBarVisibility::Auto);
                _top.IsTabStop(false);
                _holdScroll(L"top" + std::to_wstring(static_cast<int>(what)), _top);
            }
            if (_hidden)
            {
                _notAllowing();
            }

            WUXC::Grid clip;
            clip.CornerRadius(CornerRadiusHelper::FromUniformRadius(7));
            clip.Children().Append(content);
            _frame.Content(clip);
            Name(_frame, HiddenText::Of(what == What::List     ? RS_(L"OutsideControl_Title") :
                         what == What::First    ? RS_(L"OutsideControl_FirstTitle") :
                         what == What::Away     ? RS_(L"OutsideControl_AwayName") :
                         what == What::Question ? Plain(RS_(L"OutsideControl_QuestionName"), { _titleText(*question) }) :
                                                  _resultText()));
            _root.Visibility(Visibility::Visible);
            _layOut();
            if (rows && what == What::List)
            {
                _drawRows();
                if (scrolled > 0)
                {
                    _rows.UpdateLayout();
                    _rows.ChangeView(nullptr, scrolled, nullptr, true);
                }
            }
            _root.UpdateLayout();
            _scrollBack({});
            _lookWhere();
            _onceSeen();

            if (focused)
            {
                const auto found = _keys.find(*focused);
                const auto control = !isNew && !focused->empty() && found != _keys.end() ? found->second.get() : WUXC::Control{ nullptr };
                if (control)
                {
                    // A button that has not been laid out yet doesn't keep the focus.
                    _root.UpdateLayout();
                }
                if (!control || !control.Focus(FocusState::Keyboard))
                {
                    _frame.Focus(FocusState::Keyboard);
                }
            }
            _announce();
        }
        else if (rows && what == What::List)
        {
            _drawRows();
        }
        if (_host.changed)
        {
            _host.changed();
        }
    }

    void Panel::_layOut()
    {
        if (!_root || _root.Visibility() == Visibility::Collapsed || _place.width <= 0)
        {
            return;
        }
        const auto width = std::min(_wanted, std::max(_place.width - 2 * Gap, 200.0));
        // The badge moves whenever a tab gets another title, and programs do that all
        // the time. A question stays where it is as long as it hangs under the badge.
        const auto stays = _current() && _lastLeft >= 0 && _lastWidth == width && _place.badge >= _lastLeft && _place.badge <= _lastLeft + width;
        const auto left = std::clamp(stays ? _lastLeft : _place.badge - 24, Gap, std::max(Gap, _place.width - width - Gap));
        const auto tall = std::max(_place.height - _place.edge - 2 * Gap, 160.0);
        _root.Width(width);
        _root.MaxHeight(tall);
        _root.VerticalAlignment(_place.up ? VerticalAlignment::Bottom : VerticalAlignment::Top);
        _root.Margin(_place.up ? Sides(left, 0, 0, _place.edge + 4) : Sides(left, _place.edge + 4, 0, 0));
        if (_top && _list)
        {
            // The heading, the last line and three rows of the list stay in view.
            _top.MaxHeight(std::max(tall - 49 - 41 - 120, 120.0));
        }
        if (_lastWidth != width)
        {
            // Other lines, so another height.
            _letGo();
        }
        _lastLeft = left;
        _lastWidth = width;
    }

    WUXC::TextBlock Panel::_timeLeft(int64_t deadline)
    {
        const auto text = _kit->Text(_seconds(deadline - _now()), Tone::Quiet, 12);
        Tip(text, RS_(L"OutsideControl_TimeTip"));
        _clocks.push_back({ text, deadline });
        return text;
    }

    WUXC::TextBlock Panel::_title(const MTSM::OutsideQuestion& question)
    {
        const auto asks = question.Asks();
        const auto request = asks.GetAt(0).Request();
        const auto block = _kit->Wrapped(_kit->Text({}, Tone::Text));
        const auto name = NameOf(question);
        const auto inlines = block.Inlines();
        Sentence(
            _titleFormat(question),
            [&](const hstring& text) { inlines.Append(RunOf(text)); },
            [&](size_t index) {
                if (index == 0)
                {
                    inlines.Append(RunOf(name, true));
                }
                else if (asks.Size() > 1)
                {
                    inlines.Append(RunOf(winrt::to_hstring(asks.Size())));
                }
                else
                {
                    // Leads to the tab and says nothing about the question.
                    Documents::Hyperlink link;
                    link.Inlines().Append(RunOf(_tabName(request), true));
                    link.Foreground(_kit->Brush(Tone::Text));
                    link.UnderlineStyle(Documents::UnderlineStyle::Single);
                    Tip(link, RS_(L"OutsideControl_GoToTab"));
                    link.Click(Guarded([weak = weak_from_this(), tab = request.Tab()](auto&&, auto&&) {
                        if (const auto self = weak.lock(); self && !self->_closed && self->_host.goToTab)
                        {
                            self->_host.goToTab(tab);
                        }
                    }));
                    inlines.Append(link);
                }
            });
        return block;
    }

    // The text itself, all of it. What has no picture stands there by its name.
    WUXC::TextBlock Panel::_typed(const MTSM::OutsideRequest& request, double size)
    {
        const auto block = _kit->Wrapped(_kit->Mono({}, Tone::Text, size, true));
        block.LineHeight(size > 13 ? 22 : 20);
        block.FlowDirection(FlowDirection::LeftToRight);
        block.TextReadingOrder(TextReadingOrder::UseFlowDirection);
        Documents::TextHighlighter names;
        names.Background(_kit->Brush(Tone::Selected));
        names.Foreground(_kit->Brush(Tone::Text));
        const auto runs = request.Typed();
        int32_t at = 0;
        for (uint32_t i = 0; i < runs.Size(); ++i)
        {
            const auto one = runs.GetAt(i);
            if (!one.Named)
            {
                block.Inlines().Append(RunOf(one.Text, true));
                at += static_cast<int32_t>(one.Text.size());
                continue;
            }
            const auto text = hstring{ L"\x2009" + std::wstring{ one.Text } + L"\x2009" };
            const auto run = RunOf(text);
            run.FontWeight(winrt::Windows::UI::Text::FontWeights::Normal());
            run.FontSize(12);
            block.Inlines().Append(run);
            names.Ranges().Append({ at, static_cast<int32_t>(text.size()) });
            at += static_cast<int32_t>(text.size());
            if (i + 1 < runs.Size() && (one.Text == L"Enter" || one.Text == L"Line break"))
            {
                block.Inlines().Append(RunOf(L"\n"));
                ++at;
            }
        }
        if (names.Ranges().Size() != 0)
        {
            block.TextHighlighters().Append(names);
        }
        return block;
    }

    static WUXC::ScrollViewer _scrolled(const UIElement& content, double tall)
    {
        WUXC::ScrollViewer scroll;
        scroll.Content(content);
        scroll.MaxHeight(tall);
        scroll.HorizontalScrollMode(WUXC::ScrollMode::Disabled);
        scroll.HorizontalScrollBarVisibility(WUXC::ScrollBarVisibility::Disabled);
        scroll.VerticalScrollBarVisibility(WUXC::ScrollBarVisibility::Auto);
        scroll.IsTabStop(false);
        return scroll;
    }

    // Up to three or four lines of it, and the rest by scrolling. It says so: the
    // end of it may be what matters.
    WUX::FrameworkElement Panel::_whole(const FrameworkElement& content, std::wstring key)
    {
        const auto scroll = _scrolled(content, 120);
        _holdScroll(std::move(key), scroll);
        const auto more = _kit->Text(RS_(L"OutsideControl_ScrollForAll"), Tone::Need, 12);
        more.Visibility(Visibility::Collapsed);
        more.Margin(Sides(0, 4, 0, 0));
        Name(scroll, RS_(L"OutsideControl_ScrollForAll"));
        // It owns the note: a weak reference to a text block that nobody else holds
        // is empty at once, although the block is still on screen.
        content.SizeChanged(Guarded([more](const winrt::Windows::Foundation::IInspectable& sender, const SizeChangedEventArgs& e) {
            const auto element = sender.as<FrameworkElement>();
            const auto margin = element.Margin();
            const auto isLong = e.NewSize().Height + margin.Top + margin.Bottom > 120.5;
            more.Visibility(isLong ? Visibility::Visible : Visibility::Collapsed);
            if (const auto box = element.Parent().try_as<WUXC::ScrollViewer>())
            {
                // With the keyboard too.
                box.IsTabStop(isLong);
            }
        }));
        const auto column = Column();
        column.Children().Append(scroll);
        column.Children().Append(more);
        return column;
    }

    WUXC::TextBlock Panel::_stops(const MTSM::OutsideRequest& request)
    {
        const auto stops = _kit->Wrapped(_kit->Text({}, Tone::Need, 13));
        Sentence(
            RS_(L"OutsideControl_Stops"),
            [&](const hstring& text) { stops.Inlines().Append(RunOf(text)); },
            [&](size_t) {
                const auto run = RunOf(request.Ends());
                run.FontFamily(Media::FontFamily{ hstring{ MonoFamily } });
                stops.Inlines().Append(run);
            });
        return stops;
    }

    // What is worth knowing about an action beside what it is.
    void Panel::_addNotes(const WUXC::StackPanel& to, const MTSM::OutsideRequest& request)
    {
        const auto add = [&](const hstring& text) {
            const auto line = Columns({ 14, -1 }, 5);
            At(line, 0, _kit->Icon(Mark::Warn, Tone::Need, 14)).VerticalAlignment(VerticalAlignment::Top);
            At(line, 1, _kit->Wrapped(_kit->Text(text, Tone::Need, 13)));
            to.Children().Append(line);
        };
        if (request.AskedAgain())
        {
            add(RS_(L"OutsideControl_AskedAgain"));
        }
        if (request.AlsoFront())
        {
            add(RS_(L"OutsideControl_AlsoFront"));
        }
    }

    WUX::FrameworkElement Panel::_what(const MTSM::OutsideQuestion& question)
    {
        const auto ask = std::to_wstring(question.Asks().GetAt(0).Id());
        const auto request = question.Asks().GetAt(0).Request();
        WUXC::Border box;
        box.MinHeight(42);
        box.Padding(Sides(11, 7, 11, 7));
        box.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        box.Background(_kit->Brush(Tone::Code));
        box.BorderBrush(_kit->Brush(Tone::FieldEdge));
        box.BorderThickness(ThicknessHelper::FromUniformLength(1));

        const auto types = [&]() {
            const auto line = Columns({ -1, 0 }, 8);
            // Only as wide as the text, so that the Enter stands right behind it.
            line.HorizontalAlignment(HorizontalAlignment::Left);
            At(line, 0, _whole(_typed(request, 15), L"text" + ask)).VerticalAlignment(VerticalAlignment::Center);
            if (question.CoversEnter())
            {
                WUXC::Border chip;
                chip.BorderBrush(_kit->Brush(Tone::FieldEdge));
                chip.BorderThickness(ThicknessHelper::FromUniformLength(1));
                chip.CornerRadius(CornerRadiusHelper::FromUniformRadius(3));
                chip.Padding(Sides(5, 0, 5, 1));
                chip.VerticalAlignment(VerticalAlignment::Center);
                chip.Background(_kit->Brush(Tone::Clear));
                chip.Child(_kit->Text(RS_(L"OutsideControl_Enter"), Tone::Quiet, 12));
                Name(chip, RS_(L"OutsideControl_EnterTip"));
                Tip(chip, RS_(L"OutsideControl_EnterTip"));
                At(line, 1, chip);
            }
            return line;
        };

        switch (request.Kind())
        {
        case Kind::Type:
            box.Child(types());
            break;
        case Kind::Act:
        {
            const auto lines = Column(4);
            lines.VerticalAlignment(VerticalAlignment::Center);
            const auto name = _kit->Text(Did(request), Tone::Text, 14, true);
            const auto stops = request.Ends().empty() ? nullptr : _stops(request);
            const auto sign = stops ? _kit->Icon(Mark::Warn, Tone::Need, 14) : nullptr;
            if (stops && Did(request).size() > 24)
            {
                const auto line = Columns({ 14, -1 }, 5);
                At(line, 0, sign);
                At(line, 1, stops);
                lines.Children().Append(_whole(_kit->Wrapped(name), L"what" + ask));
                lines.Children().Append(line);
            }
            else if (stops)
            {
                const auto line = Columns({ 0, 0, -1 }, 8);
                At(line, 0, name);
                At(line, 1, sign);
                At(line, 2, stops).Margin(Sides(-3, 0, 0, 0));
                lines.Children().Append(line);
            }
            else
            {
                lines.Children().Append(_whole(_kit->Wrapped(name), L"what" + ask));
            }
            _addNotes(lines, request);
            if (request.AlsoTypes() && !request.Text().empty())
            {
                lines.Children().Append(types());
            }
            box.Child(lines);
            break;
        }
        case Kind::Front:
            box.Child(_kit->Text(RS_(L"OutsideControl_NothingChanges")));
            break;
        case Kind::See:
        default:
            box.Child(_kit->Wrapped(_kit->Text(request.Op() == L"list-panes" ? RS_(L"OutsideControl_SeesList") :
                                               request.Op() == L"hover-cell" ? RS_(L"OutsideControl_SeesLink") :
                                               request.Lines() > 0           ? hstring{ RS_fmt(L"OutsideControl_SeesLines", request.Lines()) } :
                                                                               RS_(L"OutsideControl_SeesScreen"))));
            break;
        }
        ClipToSize(box);
        return box;
    }

    WUX::FrameworkElement Panel::_asks(const MTSM::OutsideQuestion& question)
    {
        const auto list = Column(4);
        const auto id = question.Id();
        for (const auto& ask : question.Asks())
        {
            const auto request = ask.Request();
            const auto which = std::to_wstring(ask.Id());
            const auto hasText = !request.Text().empty();
            const auto types = hasText && request.Kind() == Kind::Type;
            // Beside its text, or as wide as the row: nothing here is ever cut.
            const auto line = types ? Columns({ 16, 0, -1, 28 }, 8) : Columns({ 16, -1, 0, 28 }, 8);
            line.MinHeight(30);
            const auto sign = At(line, 0, _kit->Icon(MarkOf(request.Kind()), Tone::Text, 16));
            sign.VerticalAlignment(VerticalAlignment::Top);
            sign.Margin(Sides(0, 7, 0, 0));
            const auto what = _kit->Wrapped(_kit->Text({}, Tone::Text));
            what.Margin(Sides(0, 4, 0, 4));
            if (types)
            {
                what.MaxWidth(200);
                At(line, 1, what).VerticalAlignment(VerticalAlignment::Top);
            }
            what.Inlines().Append(RunOf(Did(request) + L" "));
            const auto where = RunOf(Where(request));
            where.Foreground(_kit->Brush(Tone::Quiet));
            what.Inlines().Append(where);
            if (types)
            {
                const auto text = _typed(request, 13);
                text.Margin(Sides(0, 5, 0, 5));
                At(line, 2, _whole(text, L"text" + which));
            }
            else
            {
                const auto parts = At(line, 1, Column());
                parts.VerticalAlignment(VerticalAlignment::Center);
                parts.Children().Append(_whole(what, L"what" + which));
                if (hasText)
                {
                    const auto text = _typed(request, 13);
                    text.Margin(Sides(0, 0, 0, 5));
                    parts.Children().Append(_whole(text, L"text" + which));
                }
                if (!request.Ends().empty())
                {
                    const auto stops = Columns({ 14, -1 }, 5);
                    stops.Margin(Sides(0, 0, 0, 5));
                    At(stops, 0, _kit->Icon(Mark::Warn, Tone::Need, 14));
                    At(stops, 1, _stops(request));
                    parts.Children().Append(stops);
                }
                _addNotes(parts, request);
            }
            const auto out = _icon(Mark::Close, RS_(L"OutsideControl_LeaveOut"), L"out" + std::to_wstring(ask.Id()), false, [id, one = ask.Id()](Panel& self) {
                self._answeredAt = self._now();
                self._control.LeaveOut(id, one);
            });
            out.Width(28);
            out.MinWidth(28);
            out.Height(28);
            Name(out, Plain(RS_(L"OutsideControl_LeaveOutName"), { what.Text() }));
            out.VerticalAlignment(VerticalAlignment::Top);
            At(line, 3, out);

            const auto row = Column();
            row.Children().Append(line);
            if (ask.OtherProcess())
            {
                // The name is all that says these belong together.
                const auto note = Columns({ 16, -1 }, 8);
                note.Margin(Sides(0, 0, 8, 6));
                At(note, 0, _kit->Icon(Mark::Warn, Tone::Need, 14)).VerticalAlignment(VerticalAlignment::Top);
                At(note, 1, _kit->Wrapped(_kit->Text(RS_(L"OutsideControl_OtherProcess"), Tone::Need, 12)));
                row.Children().Append(note);
            }

            WUXC::Border box;
            // It came later, and a yes doesn't cover it yet.
            box.Opacity(_ready != question.Asks().Size() && ask.RestsUntil() > _now() ? 0.5 : 1.0);
            box.Padding(Sides(9, 0, 1, 0));
            box.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
            box.Background(_kit->Brush(Tone::Code));
            box.BorderBrush(_kit->Brush(Tone::Divider));
            box.BorderThickness(ThicknessHelper::FromUniformLength(1));
            box.Child(row);
            ClipToSize(box);
            list.Children().Append(box);
        }
        return list;
    }

    WUX::FrameworkElement Panel::_answersOf(const MTSM::OutsideQuestion& question)
    {
        const auto id = question.Id();
        const auto revision = question.Revision();
        const auto all = question.Asks().Size();
        const auto count = _ready;
        const auto client = question.Client();
        const auto name = NameOf(question);
        const auto request = question.Asks().GetAt(0).Request();
        const auto tab = _isSameTab(question) ? _tabName(request) : RS_(L"OutsideControl_TheseTabs");
        // Nothing by reference: the menu asks again when it is opened.
        const auto say = [id, revision](OutsideAnswer answer) {
            return [id, revision, answer](Panel& self) { self._answer(id, revision, answer); };
        };

        const auto line = Columns({ 0, 0, 0, -1, 0 }, 8);
        const auto once = _button(L"OutsideButton", all > 1 ? hstring{ RS_fmt(L"OutsideControl_AllowSome", count) } : RS_(L"OutsideControl_AllowOnce"), {}, L"once", true, say(OutsideAnswer::AllowOnce));
        // "Allow once" and "Allow 2 once" are the same size, or the others would move.
        once.MinWidth(std::max(once.MinWidth(), _onceWidth));
        once.SizeChanged(Guarded([weak = weak_from_this()](auto&&, const SizeChangedEventArgs& e) {
            if (const auto self = weak.lock())
            {
                self->_onceWidth = std::max<double>(self->_onceWidth, e.NewSize().Width);
            }
        }));
        _answers.push_back(At(line, 0, once));

        if (question.Offers(OutsideAnswer::Always))
        {
            const auto key = _getsKey(question);
            const auto always = _button(L"OutsideButton", key ? RS_(L"OutsideControl_AlwaysKey") : RS_(L"OutsideControl_Always"), Plain(key ? RS_(L"OutsideControl_AlwaysKeyTip") : RS_(L"OutsideControl_AlwaysTip"), { name, _mayDo(question) }), L"always", true, say(OutsideAnswer::Always));
            always.CornerRadius(CornerRadiusHelper::FromRadii(4, 0, 0, 4));
            const auto more = Pressable(*_kit, L"OutsideButton", _kit->Icon(Mark::Down, Tone::Text, 16), RS_(L"OutsideControl_OtherWays"), RS_(L"OutsideControl_OtherWays"), {});
            more.CornerRadius(CornerRadiusHelper::FromRadii(0, 4, 4, 0));
            more.MinWidth(0);
            more.Width(28);
            more.Padding(ThicknessHelper::FromUniformLength(0));
            more.Margin(Sides(-1, 0, 0, 0));
            const auto inTab = question.Offers(OutsideAnswer::AlwaysInThisTab);
            const auto hour = question.Offers(OutsideAnswer::OneHour);
            _guard(more, L"ways", true, [say, inTab, hour, tab, at = winrt::make_weak(always)](Panel& self) {
                const auto where = at.get();
                if (!where)
                {
                    return;
                }
                WUXC::MenuFlyout menu;
                if (inTab)
                {
                    menu.Items().Append(self._item(Plain(RS_(L"OutsideControl_OnlyInTab"), { tab }), {}, true, say(OutsideAnswer::AlwaysInThisTab)));
                }
                if (hour)
                {
                    menu.Items().Append(self._item(RS_(L"OutsideControl_ForOneHour"), {}, true, say(OutsideAnswer::OneHour)));
                }
                if (menu.Items().Size() != 0)
                {
                    menu.Items().Append(WUXC::MenuFlyoutSeparator{});
                }
                menu.Items().Append(self._item(RS_(L"OutsideControl_EverythingOneHour"), {}, true, say(OutsideAnswer::EverythingOneHour)));
                self._openMenu(where, menu);
            });
            const auto split = Row();
            split.Children().Append(always);
            split.Children().Append(more);
            At(line, 1, split);
            _answers.push_back(always);
            _answers.push_back(more);
        }
        else if (question.Offers(OutsideAnswer::OneHour))
        {
            const auto hour = _button(L"OutsideButton", RS_(L"OutsideControl_AllowOneHour"), Plain(RS_(L"OutsideControl_OneHourTip"), { ClockOf(_now() + 60 * Minute), AllOf(client.Host()), tab }), L"always", true, say(OutsideAnswer::OneHour));
            _answers.push_back(At(line, 1, hour));
        }
        if (question.Offers(OutsideAnswer::Block))
        {
            const auto block = _button(L"OutsideButton", RS_(L"OutsideControl_Block"), Plain(client.IsOwnProgram() ? RS_(L"OutsideControl_BlockTip") : RS_(L"OutsideControl_BlockNameTip"), { name }), L"block", false, say(OutsideAnswer::Block));
            const auto isAlone = !question.Offers(OutsideAnswer::Always) && !question.Offers(OutsideAnswer::OneHour);
            _answers.push_back(At(line, isAlone ? 1 : 2, block));
        }

        const auto label = Row(4);
        label.Children().Append(_kit->Text(RS_(L"OutsideControl_Details"), Tone::Text, 13));
        label.Children().Append(_kit->Icon(_details ? Mark::Up : Mark::Down, Tone::Text, 14));
        const auto details = Pressable(*_kit, L"OutsideSubtle", label, _details ? RS_(L"OutsideControl_HideDetails") : RS_(L"OutsideControl_ShowDetails"), {}, {});
        _guard(details, L"details", false, [](Panel& self) {
            self._details = !self._details;
            self._draw(false);
        });
        _answers.push_back(At(line, 4, details));
        return line;
    }

    WUX::FrameworkElement Panel::_detailsOf(const MTSM::OutsideQuestion& question)
    {
        const auto client = question.Client();
        const auto own = client.IsOwnProgram();
        const auto none = RS_(L"OutsideControl_None");
        const auto section = [&](Mark mark, const hstring& title, const FrameworkElement& content) {
            const auto column = Column(6);
            const auto heading = Row(6);
            heading.Children().Append(_kit->Icon(mark, Tone::Text, 14));
            heading.Children().Append(_kit->Text(title, Tone::Text, 12, true));
            column.Children().Append(heading);
            column.Children().Append(content);
            return column;
        };

        const auto parts = Column(12);
        parts.Children().Append(section(Mark::Check, RS_(L"OutsideControl_Confirms"), Facts(*_kit, { { RS_(L"OutsideControl_Program"), client.Path().empty() ? RS_(L"OutsideControl_NotKnown") : client.Path() }, { RS_(L"OutsideControl_Publisher"), client.Path().empty() ? RS_(L"OutsideControl_NotKnown") : client.Publisher().empty() ? none : client.Publisher() } }, 84, 4, false)));

        std::vector<Fact> loose;
        loose.push_back({ RS_(L"OutsideControl_LooksLike"), client.LooksLike().empty() ? client.Ancestry() : client.LooksLike() });
        const auto caller = question.Asks().GetAt(0).Request().Caller();
        loose.push_back({ RS_(L"OutsideControl_Name"), caller.empty() ? question.Name() : caller });
        if (question.SeveralProcesses())
        {
            loose.push_back({ RS_(L"OutsideControl_Processes"), RS_(L"OutsideControl_SeveralProcesses") });
        }
        parts.Children().Append(section(Mark::Warn, RS_(L"OutsideControl_MadeUp"), Facts(*_kit, loose, 84, 4, false)));

        const auto tied = own ? client.Publisher().empty() ? RS_(L"OutsideControl_TiedFile") : Plain(RS_(L"OutsideControl_TiedPublisher"), { client.Publisher() }) :
                          client.Host() == MTSM::OutsideHost::Unknown ? RS_(L"OutsideControl_TiedUnknown") :
                          question.HasKey()     ? RS_(L"OutsideControl_TiedOldKey") :
                          question.CanKeepKey() ? Plain(RS_(L"OutsideControl_TiedKey"), { NameOf(question) }) :
                                                  RS_(L"OutsideControl_TiedNothing");
        parts.Children().Append(section(Mark::Key, RS_(L"OutsideControl_Tied"), _kit->Wrapped(_kit->Text(tied, Tone::Text, 13))));

        WUXC::Border box;
        box.Background(_kit->Brush(Tone::Band));
        box.BorderBrush(_kit->Brush(Tone::Divider));
        box.BorderThickness(Sides(0, 1, 0, 0));
        box.Padding(Sides(44, 11, 14, 14));
        box.Child(parts);
        return box;
    }

    WUX::FrameworkElement Panel::_othersOf(const MTSM::OutsideQuestion& question)
    {
        const auto column = Column();
        const auto count = _questions.size() - 1;
        const auto heading = _kit->Text(count == 1 ? RS_(L"OutsideControl_OneMore") : hstring{ RS_fmt(L"OutsideControl_More", count) }, Tone::Quiet, 12, true);
        heading.Margin(Sides(8, 0, 8, 6));
        column.Children().Append(heading);
        for (const auto& other : _questions)
        {
            if (other.Id() == question.Id())
            {
                continue;
            }
            const auto request = other.Asks().GetAt(0).Request();
            const auto line = Columns({ 20, 0, -1, 0, 16 }, 10);
            At(line, 0, ProgramIcon(*_kit, other.Client().Host(), other.Client().Path(), 20));
            At(line, 1, _kit->Text(NameOf(other), Tone::Text, 14, true)).MaxWidth(220);
            const auto what = other.Asks().Size() > 1 ? hstring{ RS_fmt(L"OutsideControl_Things", other.Asks().Size()) } : hstring{ std::wstring{ Did(request) } + L" " + Where(request) };
            At(line, 2, _kit->Text(what, Tone::Quiet));
            At(line, 3, _timeLeft(other.Deadline()));
            At(line, 4, _kit->Icon(Mark::Right, Tone::Text, 16));
            const auto row = Pressable(*_kit, L"OutsideRow", line, hstring{ std::wstring{ NameOf(other) } + L", " + what }, {}, {});
            _guard(row, L"turn" + std::to_wstring(other.Id()), false, [id = other.Id()](Panel& self) {
                self._answeredAt = self._now();
                self._shown = id;
                self._details = false;
                self._reasonOpen = false;
                self._draw(false);
            });
            column.Children().Append(row);
        }
        WUXC::Border box;
        box.Background(_kit->Brush(Tone::Band));
        box.BorderBrush(_kit->Brush(Tone::Divider));
        box.BorderThickness(Sides(0, 1, 0, 0));
        box.Padding(Sides(6, 9, 6, 6));
        box.Child(column);
        return box;
    }

    // The first line of everything that hangs here: icon, text, time, close.
    static WUXC::Grid _headingOf(const FrameworkElement& icon, const FrameworkElement& text, const FrameworkElement& time, const FrameworkElement& close)
    {
        const auto line = Columns({ 20, -1, 0, 0 }, 10);
        line.Padding(Sides(14, 10, 8, 0));
        At(line, 0, icon);
        icon.VerticalAlignment(VerticalAlignment::Top);
        icon.HorizontalAlignment(HorizontalAlignment::Center);
        icon.Margin(Sides(0, 6, 0, 0));
        text.Margin(Sides(0, 6, 0, 6));
        ClipToSize(text);
        At(line, 1, text);
        if (time)
        {
            time.VerticalAlignment(VerticalAlignment::Top);
            time.Margin(Sides(0, 8, 0, 0));
            At(line, 2, time);
        }
        close.VerticalAlignment(VerticalAlignment::Top);
        At(line, 3, close);
        return line;
    }

    // Only what somebody asked to see, and what joined it with nothing to hide.
    bool Panel::_isUnhidden(const MTSM::OutsideQuestion& question) const
    {
        auto any = false;
        for (const auto& ask : question.Asks())
        {
            if (_unhiddenAsks.contains(ask.Id()))
            {
                any = true;
                continue;
            }
            const auto request = ask.Request();
            const auto reason = request.Reason();
            for (const auto& text : { request.Text(), request.ActionName(), request.Ends(), request.TabTitle(), request.Caller(), reason ? reason.Plain() : hstring{} })
            {
                if (HiddenText::Of(text) != text)
                {
                    return false;
                }
            }
        }
        return any;
    }

    // The buttons that allow something, while nobody can see what.
    void Panel::_notAllowing()
    {
        for (const auto& [key, button] : _resting)
        {
            if (!key.starts_with(L"row:"))
            {
                button.IsEnabled(false);
                button.Opacity(1);
                std::erase_if(_answers, [&](const auto& one) { return one == button; });
            }
        }
        std::erase_if(_resting, [](const auto& one) { return !one.first.starts_with(L"row:"); });
    }

    // With streamer mode on, dots for what looks like a secret, as in a pane. Who
    // has to decide about it can have it shown, and has to before allowing it
    // (`blocks`): the dots may cover the command itself. The line about it stays
    // where it is then, or the buttons would move under the pointer.
    WUX::FrameworkElement Panel::_hideSecrets(const FrameworkElement& content, const WUXC::Panel& notes, bool isShown, bool blocks, std::wstring key, std::function<void(Panel&)> toggle)
    {
        if (!HiddenText::On())
        {
            return content;
        }
        if (!isShown)
        {
            HiddenText::Apply(content);
            if (!HasHidden(content))
            {
                return content;
            }
            _hidden = _hidden || blocks;
        }
        const auto line = Columns({ 16, 0, 0 }, 7);
        At(line, 0, _kit->Icon(Mark::Eye, Tone::Quiet, 16));
        At(line, 1, _kit->Text(isShown ? RS_(L"OutsideControl_SecretsShown") : blocks ? RS_(L"OutsideControl_SecretsFirst") : RS_(L"OutsideControl_SecretsHidden"), Tone::Quiet, 13));
        const auto button = _button(L"OutsideSubtle", isShown ? RS_(L"OutsideControl_HideSecrets") : RS_(L"OutsideControl_ShowSecrets"), {}, std::move(key), false, std::move(toggle));
        button.Content().as<WUXC::TextBlock>().Foreground(_kit->Brush(Tone::Accent));
        Name(button, isShown ? RS_(L"OutsideControl_HideSecretsName") : RS_(L"OutsideControl_ShowSecretsName"));
        button.Height(24);
        button.Padding(Sides(4, 0, 4, 0));
        At(line, 2, button);
        notes.Children().Append(line);
        return content;
    }

    WUX::FrameworkElement Panel::_question(const MTSM::OutsideQuestion& question)
    {
        const auto client = question.Client();
        const auto asks = question.Asks();
        const auto name = NameOf(question);
        const auto card = Column();
        _drawnQuestion = question.Id();
        _drawnRevision = question.Revision();
        // Never less tall than it was for this question, so that the buttons below it
        // stay where they are when a request goes again.
        const auto keep = [weak = weak_from_this()](const FrameworkElement& element, double Panel::*tall) {
            element.SizeChanged(Guarded([weak, tall](auto&&, const SizeChangedEventArgs& e) {
                if (const auto self = weak.lock())
                {
                    (*self).*tall = std::max<double>((*self).*tall, e.NewSize().Height);
                }
            }));
        };
        const auto upper = Column();
        upper.MinHeight(_upper);
        keep(upper, &Panel::_upper);
        card.Children().Append(upper);

        const auto icon = question.IsTest() ? FrameworkElement{ _kit->Icon(Mark::Terminal, Tone::Text, 18) } : ProgramIcon(*_kit, client.Host(), client.Path(), 20);
        const auto refuse = _icon(Mark::Close, RS_(L"OutsideControl_RefuseOnce"), L"refuse", false, [id = question.Id(), revision = question.Revision()](Panel& self) {
            self._answer(id, revision, OutsideAnswer::RefuseOnce);
        });
        upper.Children().Append(_headingOf(icon, _title(question), _timeLeft(question.Deadline()), refuse));

        const auto body = Column(10);
        body.Padding(Sides(44, 4, 14, 0));
        body.Children().Append(asks.Size() > 1 ? _asks(question) : _what(question));

        std::vector<Reason> reasons;
        for (const auto& ask : asks)
        {
            const auto request = ask.Request();
            const auto text = !request.Text().empty() && request.Kind() == Kind::Type;
            reasons.push_back({ text ? _typedText(request) : hstring{ std::wstring{ Did(request) } + L" " + request.TabTitle() }, text, request.Reason() });
        }
        ReasonLook look;
        look.open = _reasonOpen;
        look.wire = [this](const WUXC::Button& button, bool open) {
            _guard(button, L"fold", false, [open](Panel& self) {
                self._reasonOpen = !open;
                self._draw(false);
            });
        };
        look.scrolls = [this](const WUXC::ScrollViewer& scroll) { _holdScroll(L"reason", scroll); };
        body.Children().Append(ReasonCallout(*_kit, name, reasons, look));

        // An action that closes something is only allowed once at a time, whoever asks.
        // That says nothing about the program.
        const auto isUnknown = client.Host() == MTSM::OutsideHost::Unknown;
        if (isUnknown || (_hasNoKey(question) && question.Offers(OutsideAnswer::OneHour)))
        {
            const auto line = Columns({ 16, -1 }, 7);
            const auto sign = At(line, 0, _kit->Icon(Mark::Warn, Tone::Need, 16));
            sign.VerticalAlignment(VerticalAlignment::Top);
            sign.Margin(Sides(0, 1, 0, 0));
            At(line, 1, _kit->Wrapped(_kit->Text(isUnknown ? RS_(L"OutsideControl_UnknownNote") : Plain(RS_(L"OutsideControl_NoKeyNote"), { AllOf(client.Host()) }), Tone::Need, 13)));
            body.Children().Append(line);
        }
        upper.Children().Append(body);

        const auto answers = _answersOf(question);
        answers.Margin(Sides(44, 12, 8, 12));
        card.Children().Append(answers);
        const auto lower = Column();
        if (_place.up)
        {
            // It stands on its lower edge, so what is below moves the buttons.
            lower.MinHeight(_lower);
            keep(lower, &Panel::_lower);
        }
        card.Children().Append(lower);
        if (_details)
        {
            lower.Children().Append(_detailsOf(question));
        }
        _hideSecrets(card, body, _isUnhidden(question), true, L"unhide", [id = question.Id()](Panel& self) {
            const auto shown = self._current();
            if (!shown || shown->Id() != id)
            {
                return;
            }
            if (self._isUnhidden(*shown))
            {
                self._unhiddenAsks.clear();
            }
            else
            {
                // These. What joins them with something to hide is hidden again.
                for (const auto& ask : shown->Asks())
                {
                    self._unhiddenAsks.insert(ask.Id());
                }
            }
            self._draw(false);
        });
        if (_questions.size() > 1)
        {
            const auto others = _othersOf(question);
            HiddenText::Apply(others);
            lower.Children().Append(others);
        }
        return card;
    }

    hstring Panel::_resultText() const
    {
        return _result ? Plain(_result->format, _result->pieces) : hstring{};
    }

    WUX::FrameworkElement Panel::_resultLine()
    {
        const auto line = Columns({ 20, -1, 0, 0 }, 10);
        line.MinHeight(48);
        line.Padding(Sides(14, 8, 8, 8));
        At(line, 0, _kit->Icon(_result->mark, Tone::Accent, 18));
        const auto text = At(line, 1, _kit->Wrapped(_kit->Text({}, Tone::Text)));
        Say(text, _result->format, _result->pieces);
        Automation::AutomationProperties::SetLiveSetting(text, Peers::AutomationLiveSetting::Polite);
        if (_result->undo != 0)
        {
            const auto undo = _button(L"OutsideButton", RS_(L"OutsideControl_Undo"), {}, L"undo", false, [undo = _result->undo](Panel& self) {
                Result undone;
                undone.mark = Mark::Retry;
                undone.format = self._control.TakeBack(undo) ? RS_(L"OutsideControl_Undone") : RS_(L"OutsideControl_NotUndone");
                if (self._questions.empty())
                {
                    self._result = std::move(undone);
                    self._draw(false);
                }
            });
            At(line, 2, undo);
        }
        At(line, 3, _icon(Mark::Close, RS_(L"OutsideControl_Close"), L"closeresult", false, [](Panel& self) {
               self._result.reset();
               self._draw(false);
           }));
        HiddenText::Apply(line);
        return line;
    }

    WUX::FrameworkElement Panel::_away()
    {
        const auto card = Column();
        const auto count = _refused.size();
        const auto title = _kit->Wrapped(_kit->Text(count == 1 ? RS_(L"OutsideControl_AwayOne") : hstring{ RS_fmt(L"OutsideControl_AwayMany", count) }, Tone::Text, 14, true));
        const auto close = _icon(Mark::Close, RS_(L"OutsideControl_Close"), L"closeaway", false, [](Panel& self) { self._control.ForgetRefusedWhileAway(); });
        card.Children().Append(_headingOf(_kit->Icon(Mark::Clock, Tone::Accent, 18), title, nullptr, close));

        const auto rows = Column(2);
        rows.Padding(Sides(14, 4, 14, 12));
        std::unordered_map<std::wstring, uint32_t> seen;
        for (const auto& entry : _refused)
        {
            ++seen[_sameKey(entry, false)];
        }
        std::unordered_map<std::wstring, bool> drawn;
        for (const auto& entry : _refused)
        {
            const auto key = _sameKey(entry, false);
            if (drawn.size() == MaxRefusedRows || !drawn.emplace(key, true).second)
            {
                continue;
            }
            const auto request = entry.Request();
            const auto line = Columns({ 20, -1, 0, 0, 0 }, 10);
            line.MinHeight(48);
            line.Padding(Sides(0, 4, 0, 4));
            At(line, 0, ProgramIcon(*_kit, entry.Client().Host(), entry.Client().Path(), 20));

            const auto texts = At(line, 1, Column());
            texts.VerticalAlignment(VerticalAlignment::Center);
            const auto what = _kit->Wrapped(_kit->Text({}, Tone::Text));
            const auto format = request.Kind() == Kind::Type   ? RS_(L"OutsideControl_WantedType") :
                                request.Kind() == Kind::Front  ? RS_(L"OutsideControl_WantedFront") :
                                request.Kind() == Kind::See    ? request.Op() == L"list-panes" ? RS_(L"OutsideControl_WantedList") : RS_(L"OutsideControl_WantedRead") :
                                                                 RS_(L"OutsideControl_WantedAct");
            Sentence(
                format,
                [&](const hstring& text) { what.Inlines().Append(RunOf(text)); },
                [&](size_t index) {
                    what.Inlines().Append(index == 0 ? RunOf(NameOf(entry.Name(), entry.Client().Host()), true) :
                                          index == 1 ? RunOf(_tabName(request)) :
                                                       RunOf(Did(request)));
                });
            const auto which = std::to_wstring(entry.Id());
            texts.Children().Append(_whole(what, L"what" + which));
            const auto text = !request.Text().empty() ? _kit->Mono(_typedText(request), Tone::Quiet, 13) : _kit->Text(request.Reason() ? request.Reason().Plain() : hstring{}, Tone::Quiet, 13);
            if (!request.Text().empty())
            {
                // It can be allowed for the next time, so all of it is here.
                texts.Children().Append(_whole(_kit->Wrapped(text), L"text" + which));
            }
            else
            {
                text.TextWrapping(TextWrapping::NoWrap);
                text.MaxLines(1);
                TipWhenCut(text, text.Text());
                texts.Children().Append(text);
            }

            if (const auto repeats = seen[key]; repeats > 1)
            {
                At(line, 2, _count(repeats));
            }
            At(line, 3, _kit->Text(ClockOf(entry.When()), Tone::Quiet, 12));
            if (entry.CanAllowNextTime())
            {
                const auto on = entry.AllowedNextTime();
                WUXC::Button next{ nullptr };
                const auto act = [id = entry.Id(), on](Panel& self) { self._control.AllowNextTime(id, !on); };
                const auto keyOf = L"next" + std::to_wstring(entry.Id());
                if (on)
                {
                    const auto label = Row(6);
                    label.Children().Append(_kit->Icon(Mark::Check, Tone::Good, 16));
                    label.Children().Append(_kit->Text(RS_(L"OutsideControl_AllowedNextTime"), Tone::Good));
                    next = Pressable(*_kit, L"OutsideButton", label, RS_(L"OutsideControl_AllowedNextTime"), RS_(L"OutsideControl_AllowedNextTimeTip"), {});
                    next.BorderBrush(_kit->Brush(Tone::Good));
                    _guard(next, keyOf, false, act);
                }
                else
                {
                    next = _button(L"OutsideButton", RS_(L"OutsideControl_AllowNextTime"), RS_(L"OutsideControl_AllowNextTimeTip"), keyOf, true, act);
                }
                At(line, 4, next);
            }
            WUXC::Border box;
            box.BorderBrush(_kit->Brush(Tone::Divider));
            box.BorderThickness(Sides(0, rows.Children().Size() == 0 ? 0 : 1, 0, 0));
            box.Child(line);
            rows.Children().Append(box);
        }
        if (seen.size() > MaxRefusedRows)
        {
            const auto more = _kit->Text(hstring{ RS_fmt(L"OutsideControl_AwayMore", seen.size() - MaxRefusedRows) }, Tone::Quiet, 13);
            more.Margin(Sides(30, 6, 0, 0));
            rows.Children().Append(more);
        }
        card.Children().Append(rows);
        const auto key = L"away" + std::to_wstring(count);
        return _hideSecrets(card, rows, _unhidden == key, true, L"unhide", [key](Panel& self) {
            self._unhidden = self._unhidden == key ? std::wstring{} : key;
            self._draw(false);
        });
    }

    WUX::FrameworkElement Panel::_firstStart()
    {
        const auto card = Column();
        const auto title = Column();
        title.Children().Append(_kit->Wrapped(_kit->Text(RS_(L"OutsideControl_FirstTitle"), Tone::Text, 14, true)));
        title.Children().Append(_kit->Wrapped(_kit->Text(RS_(L"OutsideControl_FirstText"), Tone::Quiet, 13)));
        const auto later = _icon(Mark::Close, RS_(L"OutsideControl_FirstLater"), L"later", false, [](Panel& self) {
            self._firstLater = true;
            self._draw(false);
        });
        card.Children().Append(_headingOf(_kit->Icon(Mark::Shield, Tone::Accent, 18), title, nullptr, later));

        const auto rows = Column();
        rows.Padding(Sides(6, 6, 6, 0));
        std::vector<uint64_t> keep;
        std::vector<MTSM::OutsideCandidate> candidates;
        for (const auto& one : _control.FirstStart())
        {
            candidates.push_back(one);
        }
        // Those with something to decide first.
        std::stable_partition(candidates.begin(), candidates.end(), [](const auto& one) { return one.CanKeep(); });
        for (const auto& one : candidates)
        {
            const auto client = one.Client();
            const auto id = one.Id();
            const auto kinds = static_cast<int>(one.Did(Kind::Type)) + one.Did(Kind::Act) + one.Did(Kind::Front);
            const auto once = one.Requests() == 1;
            const auto many = winrt::to_hstring(one.Requests());
            auto did = kinds != 1          ? once ? RS_(L"OutsideControl_AskedOnce") : Plain(RS_(L"OutsideControl_AskedTimes"), { many }) :
                       one.Did(Kind::Type) ? once ? RS_(L"OutsideControl_TypedOnce") : Plain(RS_(L"OutsideControl_TypedTimes"), { many }) :
                       one.Did(Kind::Act)  ? once ? RS_(L"OutsideControl_RanOnce") : Plain(RS_(L"OutsideControl_RanTimes"), { many }) :
                                             once ? RS_(L"OutsideControl_FrontOnce") : Plain(RS_(L"OutsideControl_FrontTimes"), { many });
            if (one.CanKeep() && client.Publisher().empty())
            {
                did = Plain(RS_(L"OutsideControl_NoPublisher"), { did });
            }

            const auto line = Columns({ 20, 0, -1, 0 }, 10);
            At(line, 0, ProgramIcon(*_kit, client.Host(), client.Path(), 20));
            const auto name = At(line, 1, _kit->Text(NameOf(one.Name(), client.Host()), Tone::Text, 14, true));
            name.MaxWidth(220);
            TipWhenCut(name, name.Text());
            At(line, 2, _kit->Text(did, Tone::Quiet));
            if (one.CanKeep())
            {
                const auto pick = _picks.find(id);
                const auto ticked = pick == _picks.end() ? one.Ticked() : pick->second;
                if (ticked)
                {
                    keep.push_back(id);
                }
                At(line, 3, _kit->Text(AgoOf(one.LastRequest(), _now()), Tone::Quiet, 12));
                WUXC::CheckBox box;
                box.MinWidth(0);
                // Its box is drawn for 32, so the rest of the row is margin.
                box.Height(32);
                box.Padding(Sides(10, 0, 0, 0));
                box.Margin(Sides(10, 4, 10, 4));
                box.HorizontalAlignment(HorizontalAlignment::Stretch);
                box.HorizontalContentAlignment(HorizontalAlignment::Stretch);
                box.VerticalContentAlignment(VerticalAlignment::Center);
                box.Content(line);
                box.IsChecked(ticked);
                Name(box, hstring{ std::wstring{ name.Text() } + L", " + did });
                _guard(box, L"pick" + std::to_wstring(id), false, [id, ticked](Panel& self) {
                    self._picks.insert_or_assign(id, !ticked);
                    self._draw(false);
                });
                rows.Children().Append(box);
                if (const auto actions = one.Actions(); actions.Size() != 0)
                {
                    // What it would go on being allowed to do, before anybody keeps it.
                    std::wstring all;
                    for (const auto& action : actions)
                    {
                        all.append(all.empty() ? L"" : L"\n").append(action);
                    }
                    const auto list = _kit->Wrapped(_kit->Text(hstring{ all }, Tone::Quiet, 13));
                    list.Margin(Sides(70, 0, 10, 6));
                    rows.Children().Append(list);
                }
            }
            else
            {
                const auto asks = At(line, 3, _kit->Text(RS_(L"OutsideControl_AsksOnce"), Tone::Quiet, 12));
                Tip(asks, Plain(RS_(L"OutsideControl_AsksOnceTip"), { AllOf(client.Host()) }));
                line.Height(40);
                line.Padding(Sides(40, 0, 10, 0));
                rows.Children().Append(line);
            }
        }
        card.Children().Append(_scrolled(rows, 400));
        {
            const auto notes = Column();
            notes.Padding(Sides(46, 6, 14, 0));
            card.Children().Append(notes);
            _hideSecrets(rows, notes, _unhidden == L"first", true, L"unhide", [](Panel& self) {
                self._unhidden = self._unhidden.empty() ? L"first" : L"";
                self._draw(false);
            });
        }

        const auto answers = Row(8);
        answers.Padding(Sides(44, 12, 14, 14));
        if (!keep.empty())
        {
            const auto count = keep.size();
            const auto some = _button(L"OutsideAccentButton", hstring{ RS_fmt(L"OutsideControl_Keep", count) }, {}, L"keep", true, [keep](Panel& self) {
                self._control.AnswerFirstStart(winrt::single_threaded_vector(std::vector<uint64_t>{ keep }).GetView());
                Result result;
                result.format = keep.size() == 1 ? RS_(L"OutsideControl_KeptOne") : hstring{ RS_fmt(L"OutsideControl_KeptSome", keep.size()) };
                self._result = std::move(result);
                self._draw(false);
            });
            answers.Children().Append(some);
            _answers.push_back(some);
        }
        const auto none = _button(L"OutsideButton", RS_(L"OutsideControl_AskForAll"), {}, L"askall", false, [](Panel& self) {
            self._control.AnswerFirstStart(winrt::single_threaded_vector<uint64_t>().GetView());
            Result result;
            result.mark = Mark::Shield;
            result.format = RS_(L"OutsideControl_AllAsk");
            self._result = std::move(result);
            self._draw(false);
        });
        answers.Children().Append(none);
        _answers.push_back(none);
        card.Children().Append(answers);
        return card;
    }

#pragma endregion

#pragma region The list

    WUX::FrameworkElement Panel::_listHeading()
    {
        const auto line = Columns({ -1, 0, 0, 0 }, 4);
        line.Padding(Sides(14, 8, 8, 8));
        At(line, 0, _kit->Text(RS_(L"OutsideControl_Title"), Tone::Text, 14, true));
        if (_control.AllowAllUntil() == 0)
        {
            const auto label = Row(6);
            label.Children().Append(_kit->Text(RS_(L"OutsideControl_AllowAll")));
            label.Children().Append(_kit->Icon(Mark::Down, Tone::Text, 12));
            const auto all = Pressable(*_kit, L"OutsideButton", label, RS_(L"OutsideControl_AllowAll"), {}, {});
            all.Margin(Sides(0, 0, 4, 0));
            _guard(all, L"allowall", true, [at = winrt::make_weak(all)](Panel& self) {
                const auto where = at.get();
                if (!where)
                {
                    return;
                }
                WUXC::MenuFlyout menu;
                const auto what = self._item(RS_(L"OutsideControl_AlsoCloses"), {}, false, [](Panel&) {});
                what.IsEnabled(false);
                menu.Items().Append(what);
                for (const auto& [minutes, name] : std::array<std::pair<uint32_t, hstring>, 4>{ { { 15, RS_(L"OutsideControl_15Minutes") }, { 60, RS_(L"OutsideControl_1Hour") }, { 240, RS_(L"OutsideControl_4Hours") }, { 720, RS_(L"OutsideControl_12Hours") } } })
                {
                    menu.Items().Append(self._item(name, hstring{ RS_fmt(L"OutsideControl_Until", std::wstring_view{ ClockOf(self._now() + minutes * Minute) }) }, true, [minutes](Panel& panel) { panel._control.AllowAll(minutes); }));
                }
                self._openMenu(where, menu);
            });
            At(line, 1, all);
        }
        At(line, 2, _icon(Mark::Settings, RS_(L"OutsideControl_Settings"), L"settings", false, [](Panel& self) {
               self.CloseList();
               self._host.openSettings();
           }));
        const auto more = _icon(Mark::More, RS_(L"OutsideControl_ListOptions"), L"options", false, {});
        _guard(more, L"options", false, [at = winrt::make_weak(more)](Panel& self) {
            const auto where = at.get();
            if (!where)
            {
                return;
            }
            WUXC::MenuFlyout menu;
            const auto add = [&](const hstring& text, bool Panel::*option) {
                WUXC::ToggleMenuFlyoutItem item;
                item.Text(text);
                item.IsChecked(self.*option);
                IgnoreHeldKeys(item);
                item.Click(Guarded([weak = self.weak_from_this(), option](auto&&, auto&&) {
                    if (const auto strong = weak.lock(); strong && !strong->_closed)
                    {
                        (*strong).*option = !((*strong).*option);
                        strong->_openRow.clear();
                        strong->_drawRows();
                    }
                }));
                menu.Items().Append(item);
            };
            add(RS_(L"OutsideControl_GroupRepeated"), &Panel::_group);
            add(RS_(L"OutsideControl_ShowDateTime"), &Panel::_absolute);
            self._openMenu(where, menu);
        });
        At(line, 3, more);
        return line;
    }

    WUX::FrameworkElement Panel::_allAllowed()
    {
        const auto line = Columns({ 16, -1, 0 }, 8);
        line.Background(_kit->Brush(Tone::Warm));
        line.Padding(Sides(14, 8, 14, 8));
        At(line, 0, _kit->Icon(Mark::Clock, Tone::WarmText, 16));
        At(line, 1, _kit->Text(Plain(RS_(L"OutsideControl_AllUntil"), { hstring{}, hstring{}, hstring{}, ClockOf(_control.AllowAllUntil()) }), Tone::WarmText, 14, true));
        At(line, 2, _button(L"OutsideButton", RS_(L"OutsideControl_StopNow"), {}, L"stop", false, [](Panel& self) { self._control.StopAllowAll(); }));
        return line;
    }

    WUX::FrameworkElement Panel::_count(uint32_t count) const
    {
        WUXC::Border pill;
        pill.Background(_kit->Brush(Tone::Accent));
        pill.CornerRadius(CornerRadiusHelper::FromUniformRadius(3));
        pill.Padding(Sides(6, 0, 6, 0));
        pill.HorizontalAlignment(HorizontalAlignment::Right);
        pill.VerticalAlignment(VerticalAlignment::Center);
        const auto text = _kit->Text(hstring{ L"\x00D7" + std::to_wstring(count) }, Tone::OnAccent, 11, true);
        text.TextTrimming(TextTrimming::None);
        pill.Child(text);
        return pill;
    }

    winrt::hstring Panel::_when(int64_t when) const
    {
        return _absolute ? DateTimeOf(when) : AgoOf(when, _now());
    }

    // The saved answer that decides about a program like this one now.
    MTSM::OutsideProgram Panel::_ruleOf(const MTSM::OutsideEntry& entry) const
    {
        const auto client = entry.Client();
        for (const auto& program : _control.Programs())
        {
            const auto tie = program.Tie();
            if (entry.Program() != 0 ? program.Id() == entry.Program() :
                                       (client.IsOwnProgram() && (tie == MTSM::OutsideTie::Publisher || tie == MTSM::OutsideTie::File) && program.Path() == client.Path()) ||
                                           (!client.IsOwnProgram() && tie == MTSM::OutsideTie::Name && program.Name() == entry.Name() && program.Host() == client.Host()))
            {
                return program;
            }
        }
        return nullptr;
    }

    void Panel::_drawRows()
    {
        if (!_rowsPanel)
        {
            return;
        }
        _entries.clear();
        std::unordered_map<std::wstring, size_t> found;
        for (const auto& entry : _control.Activity())
        {
            auto key = _group ? _sameKey(entry, true) : std::to_wstring(entry.Id());
            if (const auto [at, isNew] = found.emplace(key, _entries.size()); !isNew)
            {
                auto& row = _entries[at->second];
                ++row.count;
                row.first = entry.When();
            }
            else
            {
                _entries.push_back({ entry, std::move(key), 1, entry.When() });
            }
        }

        const auto focused = _focusedKey();
        const auto inRows = focused && focused->starts_with(L"row:");
        if (inRows)
        {
            _frame.Focus(FocusState::Programmatic);
        }
        std::erase_if(_keys, [](const auto& one) { return one.first.starts_with(L"row:"); });
        std::erase_if(_resting, [](const auto& one) { return one.first.starts_with(L"row:"); });
        std::erase_if(_scrolls, [](const auto& one) { return one.first.starts_with(L"row:"); });
        const auto before = std::max(_drawn, RowsAtOnce);
        _drawn = 0;
        _rowsPanel.Children().Clear();
        if (_entries.empty())
        {
            const auto nothing = _kit->Text(RS_(L"OutsideControl_NothingYet"), Tone::Quiet);
            nothing.Margin(Sides(8, 10, 8, 10));
            _rowsPanel.Children().Append(nothing);
        }
        while (_drawn < before && _drawn < _entries.size())
        {
            _addRows();
        }
        _scrollBack(L"row:");
        if (inRows)
        {
            const auto at = _keys.find(*focused);
            const auto control = at == _keys.end() ? WUXC::Control{ nullptr } : at->second.get();
            (control ? control : _frame.as<WUXC::Control>()).Focus(FocusState::Keyboard);
        }
    }

    void Panel::_addRows()
    {
        const auto to = std::min(_drawn + RowsAtOnce, _entries.size());
        for (; _drawn < to; ++_drawn)
        {
            _rowsPanel.Children().Append(_row(_entries[_drawn]));
        }
    }

    WUX::FrameworkElement Panel::_row(const Listed& row)
    {
        const auto entry = row.entry;
        const auto request = entry.Request();
        const auto client = entry.Client();
        const auto isOpen = row.key == _openRow;
        const auto name = NameOf(entry.Name(), client.Host());
        const auto failed = !ResultOf(entry).empty();
        const auto answer = failed ? OutsideParts::Answer{ Mark::Warn, Tone::Need, RS_(L"OutsideParts_NotDone") } : AnswerOf(entry.Outcome(), request.Kind(), entry.At());

        const auto line = Columns({ 20, 144, -1, 40, 134, _absolute ? 116.0 : 66.0 }, 10);
        At(line, 0, ProgramIcon(*_kit, client.Host(), client.Path(), 20));
        TipWhenCut(At(line, 1, _kit->Text(name, Tone::Text, 14, true)), name);
        const auto what = At(line, 2, _kit->Text({}, Tone::Text));
        const auto add = [&](const hstring& text, bool mono) {
            if (!text.empty())
            {
                const auto run = RunOf(hstring{ L" " + std::wstring{ text } });
                run.Foreground(_kit->Brush(Tone::Quiet));
                if (mono)
                {
                    run.FontFamily(Media::FontFamily{ hstring{ MonoFamily } });
                    run.FontSize(12);
                }
                what.Inlines().Append(run);
            }
        };
        what.Inlines().Append(RunOf(Did(request)));
        add(Where(request), false);
        if (!request.Text().empty())
        {
            add(_typedText(request), true);
        }
        TipWhenCut(what, what.Text());
        if (row.count > 1)
        {
            At(line, 3, _count(row.count));
        }
        const auto how = Columns({ 14, -1 }, 6);
        At(how, 0, _kit->Icon(answer.mark, answer.tone, 14));
        TipWhenCut(At(how, 1, _kit->Text(answer.text, answer.tone, 13)), answer.text);
        At(line, 4, how);
        const auto when = At(line, 5, _kit->Text(_when(entry.When()), Tone::Quiet, 12));
        when.HorizontalAlignment(HorizontalAlignment::Right);
        Tip(when, DateTimeOf(entry.When()));

        const auto button = Pressable(*_kit, L"OutsideRow", line, hstring{ std::wstring{ name } + L", " + what.Text() + L", " + answer.text + L", " + when.Text() }, {}, {});
        _guard(button, L"row:" + row.key, false, [key = row.key](Panel& self) {
            self._openRow = self._openRow == key ? std::wstring{} : key;
            self._rowReasonOpen = false;
            self._rowUnhidden = false;
            self._offsets.erase(L"row:reason");
            self._drawRows();
        });
        if (!isOpen || !_rowUnhidden)
        {
            HiddenText::Apply(button);
        }
        if (!isOpen)
        {
            return button;
        }
        const auto column = Column();
        column.Children().Append(button);
        column.Children().Append(_opened(row));
        WUXC::Border box;
        box.Background(_kit->Brush(Tone::Hover));
        box.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        // No margin: the row that was pressed would move by it.
        box.Child(column);
        return box;
    }

    WUX::FrameworkElement Panel::_opened(const Listed& row)
    {
        const auto entry = row.entry;
        const auto request = entry.Request();
        const auto client = entry.Client();
        const auto id = entry.Id();
        const auto column = Column(10);
        column.Padding(Sides(38, 4, 12, 12));

        ReasonLook look;
        look.open = _rowReasonOpen;
        look.wire = [this](const WUXC::Button& button, bool open) {
            _guard(button, L"row:fold", false, [open](Panel& self) {
                self._rowReasonOpen = !open;
                self._drawRows();
            });
        };
        look.scrolls = [this](const WUXC::ScrollViewer& scroll) { _holdScroll(L"row:reason", scroll); };
        column.Children().Append(ReasonCallout(*_kit, NameOf(entry.Name(), client.Host()), { Reason{ {}, false, request.Reason() } }, look));

        std::vector<Fact> facts;
        if (!request.Text().empty())
        {
            facts.push_back({ RS_(L"OutsideControl_Text"), _typedText(request), true });
        }
        if (request.Kind() == Kind::Act)
        {
            facts.push_back({ RS_(L"OutsideControl_Action"), Did(request) });
        }
        if (const auto result = ResultOf(entry); !result.empty())
        {
            facts.push_back({ RS_(L"OutsideControl_Result"), result });
        }
        if (client.IsOwnProgram())
        {
            facts.push_back({ RS_(L"OutsideControl_Program"), client.Path() });
        }
        else
        {
            facts.push_back({ RS_(L"OutsideControl_LooksLike"), client.LooksLike().empty() ? client.Ancestry() : client.LooksLike() });
        }
        if (row.count > 1)
        {
            facts.push_back({ RS_(L"OutsideControl_First"), DayOf(row.first, _now()) });
        }
        column.Children().Append(Facts(*_kit, facts, 104, 4, false));

        const auto buttons = Row(8);
        const auto add = [&](const hstring& text, std::wstring_view key, std::function<void(Panel&)> action, bool allows = false) {
            buttons.Children().Append(_button(L"OutsideButton", text, {}, std::wstring{ L"row:" }.append(key), allows, std::move(action)));
        };
        if (const auto rule = _ruleOf(entry))
        {
            add(rule.IsBlocked()                          ? RS_(L"OutsideControl_Unblock") :
                rule.Tie() == MTSM::OutsideTie::Key       ? RS_(L"OutsideControl_TakeKeyBack") :
                                                            RS_(L"OutsideControl_StopAllowing"),
                L"forget",
                [program = rule.Id()](Panel& self) { self._control.Forget(program); },
                rule.IsBlocked());
        }
        else
        {
            if (client.IsOwnProgram())
            {
                add(RS_(L"OutsideControl_Always"), L"allow", [id](Panel& self) { self._control.AllowLike(id); }, true);
            }
            if (client.IsOwnProgram() || !entry.Name().empty())
            {
                add(RS_(L"OutsideControl_Block"), L"block", [id](Panel& self) { self._control.BlockLike(id); });
            }
        }
        add(RS_(L"OutsideControl_ShowInActivity"), L"activity", [name = SearchFor(client.Host(), client.Path(), entry.Name())](Panel& self) {
            self.CloseList();
            self._host.openActivity(name);
        });
        _hideSecrets(column, column, _rowUnhidden, false, L"row:unhide", [](Panel& self) {
            self._rowUnhidden = !self._rowUnhidden;
            self._drawRows();
        });
        column.Children().Append(buttons);
        return column;
    }

#pragma endregion
}
