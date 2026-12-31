// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "OutsideActivity.h"

#include "../inc/OutsideControlIdentity.h"
#include "../inc/OutsideControlRecord.h"

#include <LibraryResources.h>

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;
using namespace OutsideParts;

namespace OutsideSettings
{
    using ReadEntry = ::Microsoft::Terminal::ActivityLog::ReadEntry;
    namespace Gate = ::OutsideGate;

    static constexpr size_t LinesAtOnce = 40;
    static constexpr double RowHeight = 38;

    static int64_t _numberOf(const std::wstring& text) noexcept
    {
        return text.empty() ? 0 : _wcstoi64(text.c_str(), nullptr, 10);
    }

    static std::wstring _keyOf(const Line& line)
    {
        return line.newest.timestamp + L" " + line.newest.pid + L" " + line.newest.commandLine;
    }

    // `before`: from before Mullion asked. That changes what is said, not whether it
    // was refused.
    static Gate::End _endOf(const ReadEntry& entry, bool before) noexcept
    {
        const auto at = _numberOf(entry.answerSince);
        const auto outcome = Gate::OutcomeOf(entry.answer, entry.answeredBy, at, Gate::MomentOf(entry.timestamp));
        return Gate::EndOf(outcome, Gate::KindOfOp(entry.op), at, entry.op, entry.result, before);
    }

    Answers AnswersOf(const ReadEntry& entry) noexcept
    {
        return Gate::IsRefused(_endOf(entry, false).ending) ? Answers::Refused : Answers::Allowed;
    }

    bool SaysResult(const ReadEntry& entry, const std::wstring& needle, std::unordered_map<std::wstring, std::wstring>& known)
    {
        std::wstring key;
        for (const auto* part : { &entry.answer, &entry.answeredBy, &entry.answerSince, &entry.op, &entry.result })
        {
            key.append(*part).push_back(L'\n');
        }
        const auto [found, isNew] = known.try_emplace(std::move(key));
        if (isNew)
        {
            std::wstring words{ VerdictOfRow(entry, false, Gate::MomentOf(entry.timestamp)).Text() };
            std::transform(words.begin(), words.end(), words.begin(), [](wchar_t c) { return til::tolower_ascii(c); });
            found->second = std::move(words);
        }
        return found->second.find(needle) != std::wstring::npos;
    }

    std::shared_ptr<Requests> Requests::Make(const MTSM::OutsideControl& control, RequestsHost host)
    {
        std::shared_ptr<Requests> out{ new Requests(control, std::move(host)) };
        out->_wire();
        return out;
    }

    Requests::Requests(const MTSM::OutsideControl& control, RequestsHost host) :
        _control{ control }, _host{ std::move(host) }
    {
    }

    template<typename F>
    auto Requests::_with(F&& action)
    {
        return [weak = weak_from_this(), action = std::forward<F>(action)](auto&&... args) {
            if (const auto self = weak.lock())
            {
                action(*self, std::forward<decltype(args)>(args)...);
            }
        };
    }

    void Requests::_wire()
    {
        for (auto i = 0; i < 2; ++i)
        {
            WUXC::RowDefinition row;
            row.Height(GridLengthHelper::Auto());
            _head.RowDefinitions().Append(row);
        }
        for (const auto width : { 180.0, 148.0, 0.0, 0.0 })
        {
            WUXC::ColumnDefinition column;
            column.Width(width == 0 ? GridLengthHelper::Auto() : GridLengthHelper::FromPixels(width));
            _head.ColumnDefinitions().Append(column);
        }
        _head.ColumnSpacing(8);
        _head.RowSpacing(8);
        _head.Margin(Sides(0, 0, 0, 12));

        _find.Height(28);
        _find.MinHeight(28);
        _find.Resources().Insert(box_value(L"TextControlThemeMinHeight"), box_value(28.0));
        _find.FontSize(13);
        _find.Padding(Sides(10, 4, 6, 3));
        _find.PlaceholderText(RS_(L"OutsideActivity_Find"));
        Name(_find, RS_(L"OutsideActivity_Find"));
        _find.TextChanged(Guarded(_with([](Requests& self, auto&&, auto&&) {
            self._findSign.Visibility(self._find.Text().empty() ? Visibility::Visible : Visibility::Collapsed);
            if (!self._setting)
            {
                self._host.find(self._find.Text());
            }
        })));
        At(_head, 0, _find);
        _findSign.HorizontalAlignment(HorizontalAlignment::Right);
        _findSign.VerticalAlignment(VerticalAlignment::Center);
        _findSign.Margin(Sides(0, 0, 8, 0));
        _findSign.IsHitTestVisible(false);
        At(_head, 0, _findSign);

        _kinds.Height(28);
        _kinds.MinHeight(28);
        _kinds.FontSize(13);
        _kinds.Padding(Sides(10, 3, 0, 3));
        _kinds.HorizontalAlignment(HorizontalAlignment::Stretch);
        Name(_kinds, RS_(L"OutsideActivity_Kinds"));
        _kinds.SelectionChanged(Guarded(_with([](Requests& self, auto&&, auto&&) {
            if (!self._setting && self._kinds.SelectedIndex() >= 0)
            {
                self._host.kind(self._kinds.SelectedIndex());
            }
        })));
        At(_head, 1, _kinds);
        At(_head, 2, _answers);

        _filters.Width(32);
        _filters.Height(28);
        _filters.MinWidth(0);
        _filters.MinHeight(0);
        _filters.Padding(ThicknessHelper::FromUniformLength(0));
        _filters.BorderThickness(ThicknessHelper::FromUniformLength(0));
        _filters.Background(Media::SolidColorBrush{ winrt::Windows::UI::Colors::Transparent() });
        Name(_filters, RS_(L"OutsideActivity_Filters"));
        Tip(_filters, RS_(L"OutsideActivity_Filters"));
        _filters.Click(Guarded(_with([](Requests& self, auto&&, auto&&) {
            const auto on = self._filters.IsChecked();
            self._host.filters(on && on.Value());
        })));
        At(_head, 3, _filters);
        // The list is as wide; the row itself says it is wider once it is too full.
        _box.SizeChanged(Guarded(_with([](Requests& self, auto&&, const SizeChangedEventArgs& e) { self._arrange(e.NewSize().Width); })));

        _box.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        _box.BorderThickness(ThicknessHelper::FromUniformLength(1));
        const auto rows = WUXC::Grid{};
        for (auto i = 0; i < 2; ++i)
        {
            WUXC::RowDefinition row;
            row.Height(GridLengthHelper::Auto());
            rows.RowDefinitions().Append(row);
        }
        _columns.Height(32);
        rows.Children().Append(_columns);
        WUXC::Grid::SetRow(_scroll, 1);
        rows.Children().Append(_scroll);
        _box.Child(rows);
        _columns.BorderThickness(Sides(0, 0, 0, 1));

        _scroll.VerticalScrollBarVisibility(WUXC::ScrollBarVisibility::Auto);
        _scroll.HorizontalScrollMode(WUXC::ScrollMode::Disabled);
        _scroll.MaxHeight(420);
        _scroll.Content(_list);
        _scroll.ViewChanged(Guarded(_with([](Requests& self, auto&&, auto&&) {
            if (self._scroll.VerticalOffset() + self._scroll.ViewportHeight() * 2 > self._scroll.ExtentHeight())
            {
                self._addLines();
            }
        })));
        Name(_list, RS_(L"OutsideActivity_List"));
        _list.TabFocusNavigation(Input::KeyboardNavigationMode::Once);
        _list.XYFocusKeyboardNavigation(Input::XYFocusKeyboardNavigationMode::Enabled);

        // As high as the page has room for, so that the filters and the names of
        // the columns stay where they are.
        _box.Loaded(Guarded(_with([](Requests& self, auto&&, auto&&) {
            for (auto at = Media::VisualTreeHelper::GetParent(self._box); at; at = Media::VisualTreeHelper::GetParent(at))
            {
                if (const auto page = at.try_as<WUXC::ScrollViewer>(); page && page.VerticalScrollMode() != WUXC::ScrollMode::Disabled && page.VerticalScrollBarVisibility() != WUXC::ScrollBarVisibility::Disabled)
                {
                    self._page = page;
                    self._pageSized = page.SizeChanged(auto_revoke, Guarded(self._with([](Requests& self, auto&&, auto&&) { self._fit(); })));
                    break;
                }
            }
            self._fit();
        })));
        _box.Unloaded(Guarded(_with([](Requests& self, auto&&, auto&&) {
            self._pageSized.revoke();
            self._page = nullptr;
        })));
        _box.ActualThemeChanged(Guarded(_with([](Requests& self, auto&&, auto&&) {
            self._kit.reset();
            self._headDrawn.clear();
            self._draw();
        })));
    }

    // The answers in a row of their own where there is no room beside the rest.
    void Requests::_arrange(const double width)
    {
        const auto wrapped = width < 180 + 148 + 32 + 24 + _answers.DesiredSize().Width;
        if (std::exchange(_wrapped, wrapped) != wrapped)
        {
            WUXC::Grid::SetRow(_answers, wrapped ? 1 : 0);
            WUXC::Grid::SetColumn(_answers, wrapped ? 0 : 2);
            WUXC::Grid::SetColumnSpan(_answers, wrapped ? 4 : 1);
            WUXC::Grid::SetColumn(_filters, wrapped ? 2 : 3);
            _answers.HorizontalAlignment(HorizontalAlignment::Left);
        }
        const auto narrow = width < 640;
        if (std::exchange(_narrow, narrow) != narrow)
        {
            _draw();
        }
    }

    double Requests::_timeWidth() const
    {
        return _shown.absoluteTime ? 128 :
               _narrow             ? 68 :
                                     78;
    }

    WUXC::Grid Requests::_columnsOf() const
    {
        // Where there is no room beside each other, the rest stands below the program.
        const auto columns = _narrow ? Columns({ _timeWidth(), -1 }, 12) : Columns({ _timeWidth(), 176, -1, 188 }, 12);
        columns.Margin(Sides(14, 0, 14, 0));
        return columns;
    }

    void Requests::_fit()
    {
        if (!_page)
        {
            return;
        }
        const auto content = _page.Content().try_as<UIElement>();
        if (!content || _page.ActualHeight() <= 0)
        {
            return;
        }
        const auto top = _box.TransformToVisual(content).TransformPoint({ 0, 0 }).Y;
        _scroll.MaxHeight(std::max(260.0, _page.ActualHeight() - top - 32 - 24));
    }

    void Requests::Show(Shown shown)
    {
        _shown = std::move(shown);
        _draw();
        _fit();
    }

    void Requests::_draw()
    {
        if (!_kit)
        {
            _kit.emplace(_box.ActualTheme());
            _box.Resources(_kit->Resources());
            _box.Background(_kit->Brush(Tone::Card));
            _box.BorderBrush(_kit->Brush(Tone::Divider));
            _columns.BorderBrush(_kit->Brush(Tone::Divider));
        }

        _products.clear();
        for (const auto& program : _control.Programs())
        {
            if (program.Host() == MTSM::OutsideHost::None && !program.Path().empty())
            {
                _products.insert_or_assign(std::wstring{ program.Path() }, program.Name());
            }
        }
        for (const auto& entry : _control.Activity())
        {
            if (const auto client = entry.Client(); client.IsOwnProgram() && !client.Path().empty())
            {
                _products.insert_or_assign(std::wstring{ client.Path() }, entry.Name());
            }
        }

        _drawHead();

        _columns.Visibility(_narrow ? Visibility::Collapsed : Visibility::Visible);
        if (!_narrow)
        {
            const auto columns = _columnsOf();
            auto at = 0;
            for (const auto& text : { RS_(L"OutsideActivity_ColumnTime"), RS_(L"OutsideActivity_ColumnProgram"), RS_(L"OutsideActivity_ColumnRequest"), RS_(L"OutsideActivity_Result") })
            {
                At(columns, at++, _kit->Text(text, Tone::Quiet, 12));
            }
            _columns.Child(columns);
        }

        _list.Children().Clear();
        _drawn = 0;
        if (_shown.lines.empty())
        {
            const auto line = Row(10);
            line.Margin(Sides(14, 12, 14, 12));
            line.Children().Append(_kit->Text(RS_(L"OutsideActivity_NothingFound"), Tone::Quiet));
            if (!_shown.find.empty() || _shown.answers != Answers::All)
            {
                line.Children().Append(TextButton(*_kit, L"OutsideButton", RS_(L"OutsideActivity_Clear"), {}, _with([](Requests& self) {
                                                      self._host.answers(Answers::All);
                                                      self._host.find({});
                                                      self._find.Focus(FocusState::Programmatic);
                                                  })));
            }
            _list.Children().Append(line);
            return;
        }
        _addLines();
        _scroll.ChangeView(nullptr, 0.0, nullptr, true);
    }

    void Requests::_drawHead()
    {
        const auto was = std::exchange(_setting, true);
        const auto done = wil::scope_exit([&]() { _setting = was; });
        _findSign.Child(_kit->Icon(Mark::Search, Tone::Quiet, 14));
        _filters.Content(_kit->Icon(Mark::Settings, _shown.filters ? Tone::OnAccent : Tone::Text, 16));
        _filters.IsChecked(_shown.filters);
        if (_find.Text() != _shown.find)
        {
            _find.Text(_shown.find);
        }
        if (_kinds.Items().Size() != _shown.kinds.size())
        {
            _kinds.Items().Clear();
            for (const auto& kind : _shown.kinds)
            {
                _kinds.Items().Append(box_value(kind));
            }
        }
        _kinds.SelectedIndex(_shown.kind);

        const auto& counts = _shown.counts;
        auto now = fmt::format(FMT_COMPILE(L"{} {} {} {}"), counts[0], counts[1], counts[2], static_cast<int>(_shown.answers));
        if (_headDrawn == now)
        {
            return;
        }
        _headDrawn = std::move(now);

        // Pressed with the keyboard, they are drawn anew under it.
        const auto root = _answers.XamlRoot();
        auto held = false;
        for (auto at = root ? Input::FocusManager::GetFocusedElement(root).try_as<DependencyObject>() : nullptr; at && !held; at = Media::VisualTreeHelper::GetParent(at))
        {
            held = at == _answers.try_as<DependencyObject>();
        }
        const std::vector texts{
            hstring{ RS_fmt(L"OutsideActivity_All", counts[0]) },
            hstring{ RS_fmt(L"OutsideActivity_Allowed", counts[1]) },
            hstring{ RS_fmt(L"OutsideActivity_Refused", counts[2]) },
        };
        // One of its own: these resources can belong to one element only.
        const Kit kit{ _head.ActualTheme() };
        _answers.Resources(kit.Resources());
        const auto choices = Choices(kit, RS_(L"OutsideActivity_Answers"), texts, static_cast<int32_t>(_shown.answers), 28, _with([](Requests& self, int32_t which) { self._host.answers(static_cast<Answers>(which)); }));
        _answers.Child(choices);
        if (held)
        {
            _head.UpdateLayout();
            choices.Child().as<WUXC::StackPanel>().Children().GetAt(static_cast<uint32_t>(_shown.answers) * 2).as<WUXC::Control>().Focus(FocusState::Programmatic);
        }
    }

    void Requests::_addLines()
    {
        const auto to = std::min(_drawn + LinesAtOnce, _shown.lines.size());
        for (; _drawn < to; ++_drawn)
        {
            _list.Children().Append(_line(_drawn));
        }
    }

    MTSM::OutsideHost Requests::_hostOf(const Line& line) const
    {
        return static_cast<MTSM::OutsideHost>(Gate::IsUnderWsl(line.newest.ancestry) ? Gate::Host::Wsl : Gate::HostFromName(line.newest.exe));
    }

    // What the question called it: the name it gave, or for a program that
    // Windows knows the one in its file.
    hstring Requests::_nameOf(const Line& line) const
    {
        const auto host = _hostOf(line);
        if (line.newest.caller.empty() && !line.newest.exeName.empty())
        {
            // From before a program had to say.
            return hstring{ line.newest.exeName };
        }
        if (host != MTSM::OutsideHost::None)
        {
            return NameOf(NameInLog(line.newest), host);
        }
        const auto known = _products.find(line.newest.exe);
        return known != _products.end()     ? known->second :
               !line.newest.exeName.empty() ? hstring{ line.newest.exeName } :
                                              NameOf(NameInLog(line.newest), host);
    }

    MTSM::OutsideRequest Requests::_requestOf(const Line& line) const
    {
        const auto& entry = line.newest;
        MTSM::OutsideRequest request;
        request.Kind(static_cast<MTSM::OutsideKind>(Gate::KindOfOp(entry.op)));
        request.Op(entry.op);
        request.Target(entry.target);
        request.Text(Gate::TextOf(entry.commandLine));
        request.ActionName(entry.detail);
        request.TabTitle(entry.title);
        request.ReasonText(entry.reason);
        request.Caller(entry.caller);
        request.Origin(OriginOf(entry));
        return request;
    }

    // From before Mullion asked, not from a time when it was told not to.
    bool Requests::_isBefore(const Line& line) const
    {
        return line.newest.answer.empty() && (_shown.firstAnswered.empty() || line.newest.timestamp < _shown.firstAnswered);
    }

    Verdict Requests::_verdictOf(const Line& line) const
    {
        return VerdictOfRow(line.newest, _isBefore(line), _control.Now());
    }

    hstring Requests::_when(const std::wstring& timestamp) const
    {
        const auto when = Gate::MomentOf(timestamp);
        return when == 0 ? hstring{ timestamp } : _shown.absoluteTime ? DateTimeOf(when) : AgoOf(when, _control.Now());
    }

    // The text on one line. What has no picture is in there by its name.
    static hstring _typed(const MTSM::OutsideRequest& request)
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

    FrameworkElement Requests::_line(const size_t at)
    {
        const auto& line = _shown.lines[at];
        const auto request = _requestOf(line);
        const auto name = line.sameProgram ? _nameOf(line) : hstring{ RS_(L"OutsideActivity_Several") };

        const auto columns = _columnsOf();
        const auto when = At(columns, 0, _kit->Text(_when(line.newest.timestamp), Tone::Quiet, 12));
        if (const auto moment = Gate::MomentOf(line.newest.timestamp))
        {
            Tip(when, DateTimeOf(moment));
        }

        WUXC::StackPanel below{ nullptr };
        if (_narrow)
        {
            below = At(columns, 1, Column(2));
            below.Margin(Sides(0, 8, 0, 8));
            when.VerticalAlignment(VerticalAlignment::Top);
            when.Margin(Sides(0, 10, 0, 0));
        }
        const auto put = [&](int32_t column, const WUXC::Grid& part) {
            if (below)
            {
                below.Children().Append(part);
            }
            else
            {
                At(columns, column, part);
            }
        };

        const auto who = Columns({ 20, -1 }, 8);
        put(1, who);
        if (line.sameProgram)
        {
            At(who, 0, ProgramIcon(*_kit, NameInLog(line.newest), _hostOf(line), hstring{ line.newest.exe }, 20));
        }
        TipWhenCut(At(who, 1, _kit->Text(name, line.sameProgram ? Tone::Text : Tone::Quiet, 14)), name);

        const auto what = _kit->Text({}, Tone::Text);
        if (line.sameRequest)
        {
            const auto isFree = line.newest.op == L"ping" || line.newest.op == L"skill" || line.newest.op == L"unparsed" || line.newest.op.empty();
            what.Inlines().Append(RunOf(isFree ? hstring{ line.newest.op.empty() ? line.newest.commandLine : line.newest.op } : Did(request)));
            // "Type in mullion", but "Close tab, logs".
            const auto isIn = request.Kind() == MTSM::OutsideKind::Type || request.Kind() == MTSM::OutsideKind::See;
            const auto title = request.Title().Name;
            if (const auto where = isIn ? Where(request) : title.empty() ? request.TabTitle() : title; !where.empty())
            {
                what.Inlines().Append(RunOf(hstring{ (isIn ? L" " : L", ") + std::wstring{ where } }));
            }
            if (const auto typed = _typed(request); !typed.empty())
            {
                const auto run = RunOf(hstring{ L"  " + std::wstring{ typed } });
                run.Foreground(_kit->Brush(Tone::Quiet));
                run.FontFamily(Media::FontFamily{ hstring{ MonoFamily } });
                run.FontSize(12.5);
                what.Inlines().Append(run);
            }
            TipWhenCut(what, what.Text());
        }
        else
        {
            what.Text(RS_(L"OutsideActivity_SeveralRequests"));
            what.Foreground(_kit->Brush(Tone::Quiet));
        }
        const auto middle = Columns({ -1, 0 }, 8);
        // Only as wide as the text, so that the number stands right behind it.
        middle.HorizontalAlignment(HorizontalAlignment::Left);
        put(2, middle);
        At(middle, 0, what);
        auto spoken = std::wstring{ when.Text() } + L", " + std::wstring{ name } + L", " + std::wstring{ what.Text() };
        if (line.count > 1)
        {
            const auto count = _kit->Text(hstring{ L"\x00D7" + std::to_wstring(line.count) }, Tone::Quiet, 12);
            At(middle, 1, count);
            spoken += L", " + std::wstring{ count.Text() };
        }

        if (line.sameAnswer)
        {
            const auto verdict = _verdictOf(line);
            const auto how = Columns({ 14, -1 }, 6);
            put(3, how);
            At(how, 0, _kit->Icon(verdict.mark, verdict.tone, 14));
            const auto text = At(how, 1, _kit->Text({}, Tone::Quiet, 13));
            const auto word = RunOf(verdict.word, true);
            word.Foreground(_kit->Brush(verdict.tone == Tone::Quiet ? Tone::Text : verdict.tone));
            text.Inlines().Append(word);
            text.Inlines().Append(RunOf(verdict.why));
            TipWhenCut(text, verdict.Text());
            spoken += L", " + std::wstring{ verdict.Text() };
        }

        const auto holder = Column();
        const auto button = Pressable(*_kit, L"OutsideRow", columns, hstring{ spoken }, {}, {});
        button.Height(_narrow ? std::numeric_limits<double>::quiet_NaN() : RowHeight);
        button.Padding(ThicknessHelper::FromUniformLength(0));
        button.Click(Guarded(_with([at](Requests& self, const auto& sender, auto&&) {
            // A weak reference to a panel that nobody else holds can be empty.
            if (const auto holder = sender.template as<FrameworkElement>().Parent().template try_as<WUXC::StackPanel>())
            {
                self._toggle(at, holder);
            }
        })));
        holder.Children().Append(button);
        holder.BorderBrush(_kit->Brush(Tone::Divider));
        holder.BorderThickness(Sides(0, at == 0 ? 0 : 1, 0, 0));
        if (_open.contains(_keyOf(line)))
        {
            holder.Children().Append(_opened(at));
            holder.Background(_kit->Brush(Tone::Hover));
        }
        return holder;
    }

    // Under its line, which stays where it is and keeps the keyboard. The others
    // stay as they are: what is open above would take this one along.
    void Requests::_toggle(const size_t at, const WUXC::StackPanel& holder)
    {
        const auto key = _keyOf(_shown.lines[at]);
        _reasonsOpen.erase(key);
        if (holder.Children().Size() > 1)
        {
            _open.erase(key);
            holder.Children().RemoveAt(1);
            holder.Background(nullptr);
            return;
        }
        _open.insert(key);
        holder.Children().Append(_opened(at));
        holder.Background(_kit->Brush(Tone::Hover));
    }

    FrameworkElement Requests::_opened(const size_t at)
    {
        const auto& line = _shown.lines[at];
        const auto& entry = line.newest;
        const auto request = _requestOf(line);
        const auto host = _hostOf(line);
        const auto key = _keyOf(line);

        const auto column = Column(12);
        column.Padding(Sides(_narrow ? 14 : 14 + _timeWidth() + 12, 2, 16, 14));

        // Nobody had to give one before Mullion asked.
        if (!entry.reason.empty() || !_isBefore(line))
        {
            ReasonLook look;
            look.open = _reasonsOpen.contains(key);
            look.wire = [this, at, key](const WUXC::Button& button, bool open) {
                button.Click(Guarded(_with([at, key, open](Requests& self, const auto& sender, auto&&) {
                    // The line this is under.
                    auto up = sender.template as<DependencyObject>();
                    while (up && up.template as<FrameworkElement>().Parent() != self._list)
                    {
                        up = Media::VisualTreeHelper::GetParent(up);
                    }
                    const auto holder = up ? up.template try_as<WUXC::StackPanel>() : nullptr;
                    if (!holder || holder.Children().Size() < 2)
                    {
                        return;
                    }
                    if (open)
                    {
                        self._reasonsOpen.erase(key);
                    }
                    else
                    {
                        self._reasonsOpen.insert(key);
                    }
                    holder.Children().GetAt(0).as<WUXC::Control>().Focus(FocusState::Programmatic);
                    holder.Children().SetAt(1, self._opened(at));
                })));
            };
            column.Children().Append(ReasonCallout(*_kit, _nameOf(line), { Reason{ {}, false, request.Reason() } }, look));
        }

        std::vector<Fact> facts;
        if (const auto typed = _typed(request); !typed.empty())
        {
            facts.push_back({ RS_(L"OutsideActivity_Text"), typed, true });
        }

        const auto verdict = _verdictOf(line);
        auto sentence = L". " + std::wstring{ verdict.sentence };
        if (_endOf(entry, false).obstacle == Gate::Obstacle::Other)
        {
            // Mullion has no words of its own for it.
            sentence.append(L" (").append(entry.outcome.empty() ? entry.result : entry.outcome).append(L")");
        }
        facts.push_back({ RS_(L"OutsideActivity_Result"), hstring{ sentence }, false, nullptr, verdict.word, verdict.tone == Tone::Quiet ? Tone::Text : verdict.tone });
        if (const auto by = StartedBy(request.Origin()); !by.empty())
        {
            facts.push_back({ RS_(L"OutsideParts_StartedBy"), by });
        }
        if (const auto title = request.Title(); !title.Path.empty() || !title.Mark.empty())
        {
            // The line has only the name.
            facts.push_back({ RS_(L"OutsideActivity_Tab"), request.TabTitle() });
        }

        const auto startedBy = [](const std::wstring& what, const std::wstring& parent) {
            return parent.empty() ? hstring{ what } : Plain(RS_(L"OutsideActivity_StartedBy"), { hstring{ what }, hstring{ parent } });
        };
        const auto leaf = [](const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); };
        auto parent = leaf(entry.parentExe);
        if (!parent.empty() && !entry.parentPid.empty())
        {
            parent.append(L" ").append(entry.parentPid);
        }
        if (host == MTSM::OutsideHost::None)
        {
            const auto file = entry.exe.empty() ? std::wstring{ L"?" } : entry.exe;
            facts.push_back({ RS_(L"OutsideActivity_ColumnProgram"), startedBy(entry.pid.empty() ? file : std::wstring{ Plain(RS_(L"OutsideActivity_ProcessOf"), { hstring{ file }, hstring{ entry.pid } }) }, parent) });
        }
        else if (!entry.exeName.empty())
        {
            // Not its own program, so where it runs is nothing to know it by.
            facts.push_back({ RS_(L"OutsideActivity_Processes"), startedBy(entry.pid.empty() ? entry.exeName : entry.exeName + L" " + entry.pid, parent) });
        }
        if (line.count > 1)
        {
            const auto oldest = Gate::MomentOf(line.oldest);
            facts.push_back({ RS_(L"OutsideActivity_First"), oldest == 0 ? hstring{ line.oldest } : DateTimeOf(oldest) });
        }
        // Last, and quiet: only who writes such a program reads it. An action comes
        // with more than its name.
        facts.push_back({ RS_(L"OutsideActivity_ColumnRequest"), hstring{ request.Kind() == MTSM::OutsideKind::Act || entry.op.empty() ? entry.commandLine : entry.target.empty() ? entry.op : entry.op + L" " + entry.target }, true });
        const auto grid = Facts(*_kit, facts, _narrow ? 76 : 84, 4, true);
        if (const auto last = grid.Children().GetAt(grid.Children().Size() - 1).try_as<WUXC::TextBlock>())
        {
            last.Foreground(_kit->Brush(Tone::Quiet));
        }
        column.Children().Append(grid);
        return column;
    }
}
