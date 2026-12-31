// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "OutsidePrograms.h"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <LibraryResources.h>

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;
using namespace OutsideParts;

namespace OutsideSettings
{
    // After this long without a request a program is marked. Nothing is taken
    // away from it.
    static constexpr int64_t UnusedFor = 60ll * 24 * 60 * 60 * 1000;

    static constexpr std::array Kinds{ MTSM::OutsideKind::See, MTSM::OutsideKind::Type, MTSM::OutsideKind::Act, MTSM::OutsideKind::Front };
    // In the order of the choices.
    static constexpr std::array Rules{ MTSM::OutsideRule::Allow, MTSM::OutsideRule::Ask, MTSM::OutsideRule::Block };

    static hstring _nameOf(const MTSM::OutsideProgram& program)
    {
        return NameOf(program.Name(), program.Host());
    }

    static hstring _kindName(MTSM::OutsideKind kind)
    {
        switch (kind)
        {
        case MTSM::OutsideKind::Type:
            return RS_(L"OutsideControlPage_KindType");
        case MTSM::OutsideKind::Act:
            return RS_(L"OutsideControlPage_KindAct");
        case MTSM::OutsideKind::Front:
            return RS_(L"OutsideControlPage_KindFront");
        case MTSM::OutsideKind::See:
        default:
            return RS_(L"OutsideControlPage_KindSee");
        }
    }

    static hstring _runsIn(MTSM::OutsideHost host)
    {
        switch (host)
        {
        case MTSM::OutsideHost::PowerShell:
            return L"PowerShell";
        case MTSM::OutsideHost::CommandPrompt:
            return RS_(L"OutsideControlPage_CommandPrompt");
        case MTSM::OutsideHost::Python:
            return L"Python";
        case MTSM::OutsideHost::Node:
            return L"Node";
        case MTSM::OutsideHost::WindowsScript:
            return L"Windows Script Host";
        case MTSM::OutsideHost::VSCode:
            return L"VS Code";
        case MTSM::OutsideHost::Wsl:
            return L"WSL";
        default:
            // A key somebody made here is not tied to any of them.
            return RS_(L"OutsideControlPage_RunsAnywhere");
        }
    }

    static hstring _knownBy(const MTSM::OutsideProgram& program)
    {
        switch (program.Tie())
        {
        case MTSM::OutsideTie::Key:
            return RS_(L"OutsideControlPage_KnownByKey");
        case MTSM::OutsideTie::Publisher:
            return RS_(L"OutsideControlPage_KnownByPublisher");
        case MTSM::OutsideTie::File:
            return RS_(L"OutsideControlPage_KnownByFile");
        case MTSM::OutsideTie::HostInTab:
            return Plain(RS_(L"OutsideControlPage_KnownByHost"), { AllOf(program.Host()) });
        case MTSM::OutsideTie::Name:
        default:
            return RS_(L"OutsideControlPage_KnownByName");
        }
    }

    // "Type, run actions": what it may do without asking. Reading is only
    // named where it is not what the setting allows anyway.
    static hstring _may(const MTSM::OutsideProgram& program)
    {
        std::wstring out;
        for (const auto kind : Kinds)
        {
            auto may = program.RuleFor(kind) == MTSM::OutsideRule::Allow;
            for (const auto& grant : program.Grants())
            {
                may = may || grant.Kind == kind;
            }
            if (may)
            {
                out.append(out.empty() ? L"" : L", ");
                out.append(kind == MTSM::OutsideKind::See  ? RS_(L"OutsideControlPage_MaySee") :
                           kind == MTSM::OutsideKind::Type ? RS_(L"OutsideControlPage_MayType") :
                           kind == MTSM::OutsideKind::Act  ? RS_(L"OutsideControlPage_MayAct") :
                                                             RS_(L"OutsideControlPage_MayFront"));
            }
        }
        if (out.empty())
        {
            return RS_(L"OutsideControlPage_AsksEachTime");
        }
        CharUpperBuffW(out.data(), 1);
        return hstring{ out };
    }

    static bool _isUnused(const MTSM::OutsideProgram& program, int64_t now)
    {
        const auto last = std::max(program.LastRequest(), program.Since());
        return !program.IsBlocked() && last > 0 && now - last >= UnusedFor;
    }

    // Within an island there is none without saying where.
    static winrt::Windows::Foundation::IInspectable _focused(const UIElement& on)
    {
        const auto root = on.XamlRoot();
        return root ? Input::FocusManager::GetFocusedElement(root) : nullptr;
    }

    static bool _isInside(const winrt::Windows::Foundation::IInspectable& focused, const DependencyObject& outer)
    {
        for (auto at = focused.try_as<DependencyObject>(); at; at = Media::VisualTreeHelper::GetParent(at))
        {
            if (at == outer)
            {
                return true;
            }
        }
        return false;
    }

    static WUXC::RowDefinition _rowOf(double height)
    {
        WUXC::RowDefinition row;
        row.Height(height < 0 ? GridLengthHelper::FromValueAndType(1, GridUnitType::Star) :
                   height == 0 ? GridLengthHelper::Auto() :
                                 GridLengthHelper::FromPixels(height));
        return row;
    }

    std::shared_ptr<Programs> Programs::Make(const MTSM::OutsideControl& control, Host host)
    {
        std::shared_ptr<Programs> out{ new Programs(control, std::move(host)) };
        out->_wire();
        return out;
    }

    Programs::Programs(const MTSM::OutsideControl& control, Host host) :
        _control{ control }, _host{ std::move(host) }
    {
    }

    // Hands on what somebody pressed, as long as this is still there.
    template<typename F>
    auto Programs::_with(F&& action)
    {
        return [weak = weak_from_this(), action = std::forward<F>(action)](auto&&... args) {
            if (const auto self = weak.lock())
            {
                action(*self, std::forward<decltype(args)>(args)...);
            }
        };
    }

    void Programs::_wire()
    {
        for (const auto height : { 0.0, 0.0, 0.0, 0.0 })
        {
            _root.RowDefinitions().Append(_rowOf(height));
        }

        _head.Orientation(WUXC::Orientation::Horizontal);
        _head.Spacing(8);
        _head.Children().Append(_heading);
        _head.Children().Append(_findFrame);
        _head.Children().Append(_shows);
        const auto top = Columns({ -1, 0 }, 8);
        top.Margin(Sides(0, 14, 0, 8));
        At(top, 0, _head);
        At(top, 1, _adds);
        _root.Children().Append(top);

        WUXC::Grid::SetRow(_problem, 1);
        _root.Children().Append(_problem);

        // It stays while the counts beside it change, so that nobody loses
        // what they type.
        _find.Width(150);
        _find.Height(28);
        _find.MinHeight(28);
        _find.FontSize(13);
        _find.Padding(Sides(10, 4, 6, 3));
        _find.PlaceholderText(RS_(L"OutsideControlPage_Find"));
        Name(_find, RS_(L"OutsideControlPage_FindName"));
        _find.TextChanged(Guarded(_with([](Programs& self, auto&&, auto&&) { self.Refresh(); })));
        // The style is made for a higher one.
        _find.Resources().Insert(winrt::box_value(L"TextControlThemeMinHeight"), winrt::box_value(28.0));
        const auto field = WUXC::Grid{};
        field.Children().Append(_find);
        _findSign.HorizontalAlignment(HorizontalAlignment::Right);
        _findSign.VerticalAlignment(VerticalAlignment::Center);
        _findSign.Margin(Sides(0, 0, 8, 0));
        _findSign.IsHitTestVisible(false);
        field.Children().Append(_findSign);
        _findFrame.Child(field);

        _box.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        _box.BorderThickness(ThicknessHelper::FromUniformLength(1));
        WUXC::Grid::SetRow(_box, 2);
        _root.Children().Append(_box);

        // The names of the columns stay above the list that scrolls.
        const auto left = WUXC::Grid{};
        left.RowDefinitions().Append(_rowOf(32));
        left.RowDefinitions().Append(_rowOf(-1));
        left.Children().Append(_columns);
        WUXC::Grid::SetRow(_scroll, 1);
        _scroll.VerticalScrollBarVisibility(WUXC::ScrollBarVisibility::Auto);
        _scroll.HorizontalScrollMode(WUXC::ScrollMode::Disabled);
        _scroll.Content(_list);
        _list.Margin(Sides(4, 0, 4, 4));
        Name(_list, RS_(L"OutsideControlPage_Programs/Text"));
        // Up and down go through the list, and Tab out of it.
        _list.TabFocusNavigation(Input::KeyboardNavigationMode::Once);
        _list.KeyDown(Guarded(_with([](Programs& self, auto&&, const Input::KeyRoutedEventArgs& e) {
            using winrt::Windows::System::VirtualKey;
            const auto by = e.Key() == VirtualKey::Down ? 1 :
                            e.Key() == VirtualKey::Up   ? -1 :
                            e.Key() == VirtualKey::End  ? INT16_MAX :
                            e.Key() == VirtualKey::Home ? -INT16_MAX :
                                                          0;
            if (by != 0)
            {
                e.Handled(true);
                self._step(by);
            }
        })));
        left.Children().Append(_scroll);
        _split.Children().Append(left);

        _details.VerticalScrollBarVisibility(WUXC::ScrollBarVisibility::Auto);
        _details.HorizontalScrollMode(WUXC::ScrollMode::Disabled);
        _detailsFrame.Child(_details);
        _split.Children().Append(_detailsFrame);

        WUXC::Grid::SetRow(_limits, 3);
        _root.Children().Append(_limits);

        _root.SizeChanged(Guarded(_with([](Programs& self, auto&&, const SizeChangedEventArgs& e) { self._resize(e.NewSize().Width); })));
        _root.ActualThemeChanged(Guarded(_with([](Programs& self, auto&&, auto&&) {
            self._kit.reset();
            self._adds.Child(nullptr);
            self._headDrawn.clear();
            self._listDrawn.clear();
            self._detailsDrawn.clear();
            self.Refresh();
        })));
        _resize(1000);
    }

    // The list beside the details, and below them where there is no room.
    void Programs::_resize(const double width)
    {
        const auto fit = width >= 700 ? Fit::Wide :
                         width >= 520 ? Fit::Middle :
                                        Fit::Narrow;
        if (std::exchange(_fit, fit) == fit)
        {
            return;
        }
        _split.ColumnDefinitions().Clear();
        _split.RowDefinitions().Clear();
        const auto narrow = fit == Fit::Narrow;
        if (narrow)
        {
            _split.RowDefinitions().Append(_rowOf(210));
            _split.RowDefinitions().Append(_rowOf(0));
        }
        else
        {
            WUXC::ColumnDefinition list;
            list.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            WUXC::ColumnDefinition details;
            details.Width(GridLengthHelper::FromPixels(312));
            _split.ColumnDefinitions().Append(list);
            _split.ColumnDefinitions().Append(details);
        }
        WUXC::Grid::SetColumn(_detailsFrame, narrow ? 0 : 1);
        WUXC::Grid::SetRow(_detailsFrame, narrow ? 1 : 0);
        _detailsFrame.BorderThickness(narrow ? Sides(0, 1, 0, 0) : Sides(1, 0, 0, 0));
        _split.Height(narrow ? std::numeric_limits<double>::quiet_NaN() : 306);
        // There is no room for it beside the filter.
        _heading.Visibility(narrow ? Visibility::Collapsed : Visibility::Visible);
        _find.Width(narrow ? 110 : 150);
        _listDrawn.clear();
        if (_kit)
        {
            Refresh();
        }
    }

    void Programs::CanAsk(const bool can)
    {
        if (std::exchange(_canAsk, can) != can && _none)
        {
            _headDrawn.clear();
            Refresh();
        }
    }

    bool Programs::_matches(const MTSM::OutsideProgram& program) const
    {
        if ((_show == Show::Allowed && program.IsBlocked()) || (_show == Show::Blocked && !program.IsBlocked()))
        {
            return false;
        }
        const auto wanted = _find.Text();
        const auto has = [&](const hstring& text) {
            return FindStringOrdinal(FIND_FROMSTART, text.c_str(), static_cast<int>(text.size()), wanted.c_str(), static_cast<int>(wanted.size()), TRUE) >= 0;
        };
        return wanted.empty() || has(program.Name()) || has(program.Path()) || has(program.Publisher());
    }

    std::optional<MTSM::OutsideProgram> Programs::_selected() const
    {
        const auto found = std::find_if(_programs.begin(), _programs.end(), [&](const auto& program) { return program.Id() == _chosen; });
        return found != _programs.end() ? std::optional{ *found } : std::nullopt;
    }

    void Programs::Refresh()
    {
        if (!_kit)
        {
            _kit.emplace(_root.ActualTheme());
            _root.Resources(_kit->Resources());
            _box.Background(_kit->Brush(Tone::Card));
            _box.BorderBrush(_kit->Brush(Tone::Divider));
            _detailsFrame.BorderBrush(_kit->Brush(Tone::Divider));
            _heading.Child(_kit->Text(RS_(L"OutsideControlPage_Programs/Text"), Tone::Text, 14, true));
            _heading.Margin(Sides(0, 0, 4, 0));

            const auto line = Columns({ 16, -1 }, 8);
            const auto sign = At(line, 0, _kit->Icon(Mark::Shield, Tone::Quiet, 16));
            sign.VerticalAlignment(VerticalAlignment::Top);
            sign.Margin(Sides(0, 1, 0, 0));
            At(line, 1, _kit->Wrapped(_kit->Text(RS_(L"OutsideControlPage_Limits"), Tone::Quiet, 13)));
            _limits.Child(line);
            _findSign.Child(_kit->Icon(Mark::Search, Tone::Quiet, 14));
            _limits.Margin(Sides(2, 8, 0, 0));
        }

        // Where the button to clear it is once there is text.
        _findSign.Visibility(_find.Text().empty() ? Visibility::Visible : Visibility::Collapsed);

        _programs.clear();
        for (const auto& program : _control.Programs())
        {
            _programs.push_back(program);
        }
        const auto lastOf = [](const auto& program) { return program.LastRequest() != 0 ? program.LastRequest() : program.Since(); };
        std::stable_sort(_programs.begin(), _programs.end(), [&](const auto& a, const auto& b) { return lastOf(a) > lastOf(b); });

        // The details are about what the list shows.
        const auto chosen = _selected();
        if (!chosen || !_matches(*chosen))
        {
            const auto first = std::find_if(_programs.begin(), _programs.end(), [&](const auto& program) { return _matches(program); });
            _chosen = first != _programs.end() ? first->Id() : 0;
        }

        _none = _programs.empty();
        _drawHead(_none);
        if (_none)
        {
            _drawEmpty();
        }
        else
        {
            if (_box.Child() != _split)
            {
                _box.Child(_split);
                _listDrawn.clear();
                _detailsDrawn.clear();
            }
            _drawList();
            _drawDetails();
        }
    }

    void Programs::_drawHead(const bool none)
    {
        const auto blocked = std::count_if(_programs.begin(), _programs.end(), [](const auto& program) { return program.IsBlocked(); });
        auto now = none ? std::wstring{ L"none" } : fmt::format(FMT_COMPILE(L"{} {} {}"), _programs.size(), blocked, static_cast<int>(_show));
        if (_headDrawn == now)
        {
            return;
        }
        _headDrawn = std::move(now);
        if (!_adds.Child() || none)
        {
            const auto label = Row(8);
            label.Children().Append(_kit->Icon(Mark::Plus, Tone::Text, 16));
            label.Children().Append(_kit->Text(RS_(L"OutsideControlPage_Add"), Tone::Text, 13));
            const auto add = Pressable(*_kit, L"OutsideButton", label, RS_(L"OutsideControlPage_AddName"), {}, {});
            add.Height(28);
            add.Click(Guarded(_with([](Programs& self, const winrt::Windows::Foundation::IInspectable& sender, auto&&) { self._openAdd(sender.as<WUXC::Button>()); })));
            _adds.Child(add);
        }
        _findFrame.Visibility(none ? Visibility::Collapsed : Visibility::Visible);
        _shows.Visibility(_findFrame.Visibility());
        if (none)
        {
            return;
        }
        const auto held = _isInside(_focused(_root), _shows);
        const auto counts = std::vector{
            hstring{ RS_fmt(L"OutsideControlPage_ShowAll", _programs.size()) },
            hstring{ RS_fmt(L"OutsideControlPage_ShowAllowed", _programs.size() - blocked) },
            hstring{ RS_fmt(L"OutsideControlPage_ShowBlocked", blocked) },
        };
        const auto choices = Choices(*_kit, RS_(L"OutsideControlPage_ShowName"), counts, static_cast<int32_t>(_show), 28, _with([](Programs& self, int32_t which) {
                                         self._show = static_cast<Show>(which);
                                         // The buttons already say so.
                                         self._headDrawn.clear();
                                         self.Refresh();
                                     }));
        _shows.Child(choices);
        if (held)
        {
            _root.UpdateLayout();
            choices.Child().as<WUXC::StackPanel>().Children().GetAt(static_cast<uint32_t>(_show) * 2).as<WUXC::Control>().Focus(FocusState::Programmatic);
        }
    }

    void Programs::_drawEmpty()
    {
        const auto column = Column(6);
        column.Padding(Sides(24, 40, 24, 40));
        column.HorizontalAlignment(HorizontalAlignment::Center);
        const auto add = [&](const FrameworkElement& element) {
            element.HorizontalAlignment(HorizontalAlignment::Center);
            column.Children().Append(element);
        };
        const auto sign = _kit->Icon(Mark::Shield, Tone::Quiet, 28);
        sign.Margin(Sides(0, 0, 0, 4));
        add(sign);
        add(_kit->Text(RS_(L"OutsideControlPage_Nobody"), Tone::Text, 14, true));
        const auto more = _kit->Wrapped(_kit->Text(RS_(L"OutsideControlPage_NobodyMore"), Tone::Quiet));
        more.MaxWidth(360);
        more.TextAlignment(TextAlignment::Center);
        add(more);
        const auto test = TextButton(*_kit, L"OutsideButton", RS_(L"OutsideControlPage_Test"), {}, _with([](Programs& self) { self._host.askTest(); }));
        test.Margin(Sides(0, 10, 0, 0));
        test.IsEnabled(_canAsk);
        add(test);
        _box.Child(column);
    }

    void Programs::_drawList()
    {
        const auto now = _control.Now();
        const auto wide = _fit != Fit::Middle && _fit != Fit::Narrow;
        const auto columns = [&]() {
            const auto grid = wide ? Columns({ 20, -1, -1.15, 84 }, 10) : Columns({ 20, -1, 84 }, 10);
            grid.Margin(Sides(10, 0, 10, 0));
            return grid;
        };

        std::wstring drawn = fmt::format(FMT_COMPILE(L"{} {}|"), wide, _chosen);
        std::vector<MTSM::OutsideProgram> shown;
        for (const auto& program : _programs)
        {
            if (_matches(program))
            {
                shown.push_back(program);
                drawn.append(fmt::format(FMT_COMPILE(L"{} {} {} {} {}|"), program.Id(), std::wstring_view{ _nameOf(program) }, program.IsBlocked(), std::wstring_view{ _may(program) }, std::wstring_view{ AgoOf(program.LastRequest(), now) }));
            }
        }
        if (_listDrawn == drawn)
        {
            return;
        }
        _listDrawn = std::move(drawn);

        const auto heads = columns();
        heads.Margin(Sides(14, 0, 14, 0));
        At(heads, 1, _kit->Text(RS_(L"OutsideControlPage_ColumnName"), Tone::Quiet, 12));
        if (wide)
        {
            At(heads, 2, _kit->Text(RS_(L"OutsideControlPage_ColumnMay"), Tone::Quiet, 12));
        }
        At(heads, wide ? 3 : 2, _kit->Text(RS_(L"OutsideControlPage_ColumnLast"), Tone::Quiet, 12)).HorizontalAlignment(HorizontalAlignment::Right);
        _columns.Child(heads);

        const auto held = _isInside(_focused(_root), _list);
        _list.Children().Clear();
        if (shown.empty())
        {
            const auto line = Row(10);
            line.Margin(Sides(12, 12, 12, 12));
            line.Children().Append(_kit->Text(RS_(L"OutsideControlPage_NothingFound"), Tone::Quiet));
            line.Children().Append(TextButton(*_kit, L"OutsideButton", RS_(L"OutsideControlPage_Clear"), {}, _with([](Programs& self) {
                                                  self._show = Show::All;
                                                  self._headDrawn.clear();
                                                  self._find.Text({});
                                                  self.Refresh();
                                                  self._find.Focus(FocusState::Programmatic);
                                              })));
            _list.Children().Append(line);
            return;
        }

        WUXC::Button selected{ nullptr };
        int32_t position = 0;
        for (const auto& program : shown)
        {
            const auto blocked = program.IsBlocked();
            const auto unused = _isUnused(program, now);
            const auto may = blocked ? RS_(L"OutsideParts_Blocked") : _may(program);
            const auto ago = AgoOf(program.LastRequest(), now);
            const auto name = _nameOf(program);

            const auto line = columns();
            At(line, 0, ProgramIcon(*_kit, program.Name(), program.Host(), program.Path(), 20));
            const auto title = At(line, 1, _kit->Text(name, Tone::Text, 14, true));
            TipWhenCut(title, name);
            const auto what = _kit->Text(may, blocked ? Tone::Bad : Tone::Text, 13);
            TipWhenCut(what, may);
            if (blocked)
            {
                const auto sign = Columns({ 14, -1 }, 6);
                At(sign, 0, _kit->Icon(Mark::No, Tone::Bad, 14));
                At(sign, 1, what);
                if (wide)
                {
                    At(line, 2, sign);
                }
            }
            else if (wide)
            {
                At(line, 2, what);
            }
            const auto last = At(line, wide ? 3 : 2, _kit->Text(ago, unused ? Tone::Need : Tone::Quiet, 12));
            last.HorizontalAlignment(HorizontalAlignment::Right);

            const auto id = program.Id();
            const auto row = Pressable(*_kit, L"OutsideRow", line, Plain(RS_(L"OutsideControlPage_RowName"), { name, may, ago }), {}, _with([id](Programs& self) { self._select(id, true); }));
            row.Height(34);
            row.Padding(ThicknessHelper::FromUniformLength(0));
            row.Tag(box_value(id));
            Automation::AutomationProperties::SetPositionInSet(row, ++position);
            Automation::AutomationProperties::SetSizeOfSet(row, static_cast<int32_t>(shown.size()));
            const auto on = id == _chosen;
            row.IsTabStop(on);
            if (on)
            {
                row.Background(_kit->Brush(Tone::Selected));
                Automation::AutomationProperties::SetItemStatus(row, RS_(L"OutsideControlPage_Selected"));
                selected = row;
            }
            _list.Children().Append(row);
        }
        if (held && selected)
        {
            _root.UpdateLayout();
            selected.Focus(FocusState::Keyboard);
        }
    }

    void Programs::_step(const int32_t by)
    {
        std::vector<uint64_t> shown;
        for (const auto& program : _programs)
        {
            if (_matches(program))
            {
                shown.push_back(program.Id());
            }
        }
        if (shown.empty())
        {
            return;
        }
        const auto at = std::find(shown.begin(), shown.end(), _chosen) - shown.begin();
        const auto to = std::clamp<ptrdiff_t>(at + by, 0, static_cast<ptrdiff_t>(shown.size()) - 1);
        _select(shown[static_cast<size_t>(to)], true);
    }

    void Programs::_select(const uint64_t id, const bool focus)
    {
        _chosen = id;
        _say({});
        Refresh();
        if (focus)
        {
            _root.UpdateLayout();
            for (const auto& row : _list.Children())
            {
                if (const auto button = row.try_as<WUXC::Button>(); button && button.IsTabStop())
                {
                    button.Focus(FocusState::Programmatic);
                    button.StartBringIntoView();
                }
            }
        }
    }

    void Programs::_drawDetails()
    {
        const auto found = _selected();
        const auto now = _control.Now();
        std::wstring drawn;
        std::array<MTSM::OutsideRule, 4> rules{};
        if (found)
        {
            drawn = fmt::format(FMT_COMPILE(L"{} {} {} {} {} {}"), found->Id(), std::wstring_view{ found->Name() }, found->IsBlocked(), found->Requests(), _isUnused(*found, now), found->Until());
            for (size_t i = 0; i < Kinds.size(); ++i)
            {
                const auto own = found->RuleFor(Kinds[i]);
                rules[i] = own == MTSM::OutsideRule::Unset ? _control.RuleFor(Kinds[i]) : own;
                drawn.append(fmt::format(FMT_COMPILE(L" {}"), static_cast<int>(rules[i])));
            }
            for (const auto& grant : found->Grants())
            {
                drawn.append(fmt::format(FMT_COMPILE(L" {}/{}"), std::wstring_view{ grant.ActionName }, grant.Tab));
            }
        }
        else
        {
            drawn = L"nothing";
        }
        if (_detailsDrawn == drawn)
        {
            return;
        }
        _detailsDrawn = std::move(drawn);

        // Which one had the keyboard, to give it back.
        hstring held;
        if (const auto focused = _focused(_root); _isInside(focused, _details))
        {
            if (const auto element = focused.try_as<FrameworkElement>())
            {
                held = Automation::AutomationProperties::GetName(element);
            }
        }

        const auto column = Column(6);
        column.Padding(Sides(14, 10, 14, 12));
        _details.Content(column);
        if (!found)
        {
            column.Children().Append(_kit->Wrapped(_kit->Text(RS_(L"OutsideControlPage_Choose"), Tone::Quiet)));
            return;
        }
        const auto& program = *found;
        const auto id = program.Id();
        const auto name = _nameOf(program);
        const auto blocked = program.IsBlocked();

        const auto head = Columns({ 20, -1, 0 }, 8);
        At(head, 0, ProgramIcon(*_kit, program.Name(), program.Host(), program.Path(), 20));
        const auto title = At(head, 1, _kit->Text(name, Tone::Text, 14, true));
        TipWhenCut(title, name);
        const auto forget = blocked                                  ? RS_(L"OutsideControlPage_Unblock") :
                            program.Tie() == MTSM::OutsideTie::Key ? RS_(L"OutsideControlPage_TakeKeyBack") :
                                                                       RS_(L"OutsideControlPage_StopAllowing");
        const auto end = Pressable(*_kit, L"OutsideButton", _kit->Text(forget, Tone::Text, 12), forget, RS_(L"OutsideControlPage_ForgetTip"), _with([id](Programs& self) { self._control.Forget(id); self.Refresh(); }));
        end.Height(26);
        end.Padding(Sides(10, 0, 10, 0));
        At(head, 2, end);
        column.Children().Append(head);

        // One that is only known by its name can't be allowed anything: whoever
        // uses the name would be.
        const auto onlyName = program.Tie() == MTSM::OutsideTie::Name;
        const std::vector words{ RS_(L"OutsideControlPage_Allow"), RS_(L"OutsideControlPage_AskWord"), RS_(L"OutsideControlPage_Block") };
        for (size_t i = 0; i < Kinds.size(); ++i)
        {
            const auto kind = Kinds[i];
            const auto line = Columns({ -1, 0 }, 8);
            // Allowed for good, it asks for none of them. A question about one that
            // closes something doesn't offer that, so it is said here.
            const auto what = kind == MTSM::OutsideKind::Act ? RS_(L"OutsideControlPage_KindActCloses") : _kindName(kind);
            const auto label = At(line, 0, _kit->Text(what, Tone::Text, 13));
            TipWhenCut(label, what);
            const auto rule = static_cast<int32_t>(std::find(Rules.begin(), Rules.end(), rules[i]) - Rules.begin());
            const auto choices = Choices(*_kit, hstring{ std::wstring{ what } + L", " + name }, words, rule, 24, _with([id, kind](Programs& self, int32_t which) {
                                             if (!self._control.SetProgramRule(id, kind, Rules[static_cast<size_t>(which)]))
                                             {
                                                 // Back to what holds.
                                                 self._detailsDrawn.clear();
                                             }
                                             self.Refresh();
                                         }));
            if (onlyName)
            {
                choices.Child().as<WUXC::StackPanel>().Children().GetAt(0).as<WUXC::Control>().IsEnabled(false);
            }
            At(line, 1, choices);
            column.Children().Append(line);
        }

        std::vector<Fact> facts;
        // What it may do only in part: one action, or one tab.
        for (const auto& grant : program.Grants())
        {
            auto only = !grant.ActionName.empty() ? grant.ActionName : _kindName(grant.Kind);
            if (grant.Tab != 0)
            {
                only = Plain(RS_(L"OutsideControlPage_OnlyInTab"), { only, grant.TabTitle });
            }
            facts.push_back({ RS_(L"OutsideControlPage_MayAlways"), only });
        }
        facts.push_back({ RS_(L"OutsideControlPage_KnownBy"), _knownBy(program) });
        if (program.Host() == MTSM::OutsideHost::None)
        {
            facts.push_back({ RS_(L"OutsideControlPage_Program"), program.Path() });
            facts.push_back({ RS_(L"OutsideControlPage_Publisher"), program.Publisher().empty() ? RS_(L"OutsideControlPage_NoPublisher") : program.Publisher() });
        }
        else
        {
            facts.push_back({ RS_(L"OutsideControlPage_RunsIn"), _runsIn(program.Host()) });
        }
        facts.push_back({ blocked ? RS_(L"OutsideParts_Blocked") : RS_(L"OutsideControlPage_Added"), DayOf(program.Since(), now) });
        if (program.IsTemporary())
        {
            facts.push_back({ RS_(L"OutsideControlPage_Ends"), program.Until() != 0 ? ClockOf(program.Until()) : RS_(L"OutsideControlPage_EndsWithMullion") });
        }
        auto requests = hstring{ std::to_wstring(program.Requests()) };
        if (_isUnused(program, now))
        {
            const auto days = (now - std::max(program.LastRequest(), program.Since())) / (24ll * 60 * 60 * 1000);
            requests = hstring{ RS_fmt(L"OutsideControlPage_RequestsNone", program.Requests(), days) };
        }
        const auto show = Pressable(*_kit, L"OutsideSubtle", _kit->Text(RS_(L"OutsideControlPage_Show"), Tone::Accent, 13), RS_(L"OutsideControlPage_ShowRequests"), {}, _with([search = SearchFor(program.Host(), program.Path(), program.Name())](Programs& self) { self._host.showActivity(search); }));
        const auto label = show.Content().as<WUXC::TextBlock>();
        label.TextDecorations(winrt::Windows::UI::Text::TextDecorations::Underline);
        show.Height(20);
        show.MinWidth(0);
        show.Padding(Sides(4, 0, 4, 0));
        facts.push_back({ RS_(L"OutsideControlPage_Requests"), requests, false, show });

        const auto list = Facts(*_kit, facts, 84, 4, true);
        list.Margin(Sides(0, 6, 0, 0));
        column.Children().Append(list);

        if (!held.empty())
        {
            _root.UpdateLayout();
            std::function<bool(const DependencyObject&)> give = [&](const DependencyObject& at) {
                if (const auto control = at.try_as<WUXC::Control>(); control && Automation::AutomationProperties::GetName(control) == held)
                {
                    return control.Focus(FocusState::Programmatic);
                }
                for (int32_t i = 0, count = Media::VisualTreeHelper::GetChildrenCount(at); i < count; ++i)
                {
                    if (give(Media::VisualTreeHelper::GetChild(at, i)))
                    {
                        return true;
                    }
                }
                return false;
            };
            if (!give(column))
            {
                end.Focus(FocusState::Programmatic);
            }
        }
    }

    // Below the heading, until something else is done here.
    void Programs::_say(const hstring& text)
    {
        if (text.empty())
        {
            _problem.Child(nullptr);
            return;
        }
        const auto line = Columns({ 16, -1 }, 8);
        At(line, 0, _kit->Icon(Mark::Warn, Tone::Need, 16));
        const auto block = At(line, 1, _kit->Wrapped(_kit->Text(text, Tone::Need, 13)));
        Automation::AutomationProperties::SetLiveSetting(block, Automation::Peers::AutomationLiveSetting::Polite);
        _problem.Child(line);
        _problem.Margin(Sides(2, 0, 0, 8));
        if (const auto peer = Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(block))
        {
            peer.RaiseAutomationEvent(Automation::Peers::AutomationEvents::LiveRegionChanged);
        }
    }

    // Programs that asked lately and that Windows can tell apart, and the two
    // ways to add any other.
    void Programs::_openAdd(const WUXC::Button& at)
    {
        _say({});
        WUXC::MenuFlyout menu;
        menu.Placement(WUXC::Primitives::FlyoutPlacementMode::BottomEdgeAlignedRight);
        const auto now = _control.Now();
        std::vector<hstring> seen;
        static constexpr size_t MaxAsked = 5;
        for (const auto& entry : _control.Activity())
        {
            const auto client = entry.Client();
            const auto path = client.Path();
            if (!client.IsOwnProgram() || path.empty() || std::find(seen.begin(), seen.end(), path) != seen.end() ||
                std::any_of(_programs.begin(), _programs.end(), [&](const auto& program) { return program.Path() == path; }))
            {
                continue;
            }
            seen.push_back(path);
            WUXC::MenuFlyoutItem item;
            item.Text(entry.Name());
            item.KeyboardAcceleratorTextOverride(Plain(RS_(L"OutsideControlPage_Asked"), { AgoOf(entry.When(), now) }));
            item.Click(Guarded(_with([path](Programs& self, auto&&, auto&&) { self.Add(path); })));
            menu.Items().Append(item);
            if (seen.size() == MaxAsked)
            {
                break;
            }
        }
        if (!seen.empty())
        {
            menu.Items().Append(WUXC::MenuFlyoutSeparator{});
        }
        const auto add = [&](const hstring& text, auto action) {
            WUXC::MenuFlyoutItem item;
            item.Text(text);
            item.Click(Guarded(_with([action](Programs& self, auto&&, auto&&) { action(self); })));
            menu.Items().Append(item);
        };
        add(RS_(L"OutsideControlPage_ChooseProgram"), [](Programs& self) { self._host.chooseFile(); });
        add(RS_(L"OutsideControlPage_MakeKey"), [](Programs& self) { self._makeKey(); });
        menu.ShowAt(at);
    }

    fire_and_forget Programs::Add(hstring path)
    try
    {
        const auto weak = weak_from_this();
        const auto dispatcher = _root.Dispatcher();
        const auto control = _control;
        co_await winrt::resume_background();
        const auto id = control.AddProgram(path);
        co_await wil::resume_foreground(dispatcher);
        if (const auto self = weak.lock())
        {
            if (id == 0)
            {
                self->_say(RS_(L"OutsideControlPage_CantAdd"));
                co_return;
            }
            self->_show = Show::All;
            self->_headDrawn.clear();
            self->_find.Text({});
            self->_select(id, true);
        }
    }
    CATCH_LOG()

    // Asks for a name, then shows the key. A dialog and not a flyout, because
    // the key is shown once and a click beside it must not take it away.
    fire_and_forget Programs::_makeKey()
    try
    {
        const auto self = shared_from_this();
        const auto kit = *_kit;

        WUXC::ContentDialog dialog;
        dialog.XamlRoot(_root.XamlRoot());
        dialog.RequestedTheme(_root.ActualTheme());
        dialog.Title(box_value(RS_(L"OutsideControlPage_KeyTitle")));
        dialog.PrimaryButtonText(RS_(L"OutsideControlPage_KeyMake"));
        dialog.CloseButtonText(RS_(L"OutsideControlPage_Cancel"));
        dialog.DefaultButton(WUXC::ContentDialogButton::Primary);
        dialog.IsPrimaryButtonEnabled(false);

        const auto ask = Column(8);
        ask.Width(380);
        ask.Children().Append(kit.Wrapped(kit.Text(RS_(L"OutsideControlPage_KeyWhat"), Tone::Quiet)));
        WUXC::TextBox name;
        name.MaxLength(60);
        name.Header(box_value(RS_(L"OutsideControlPage_KeyName")));
        name.PlaceholderText(L"nightly-report.py");
        name.TextChanged([dialog = make_weak(dialog)](const winrt::Windows::Foundation::IInspectable& sender, auto&&) {
            if (const auto strong = dialog.get())
            {
                const auto text = sender.as<WUXC::TextBox>().Text();
                strong.IsPrimaryButtonEnabled(std::any_of(text.begin(), text.end(), [](wchar_t ch) { return !iswspace(ch); }));
            }
        });
        ask.Children().Append(name);
        dialog.Content(ask);
        if (co_await dialog.ShowAsync() != WUXC::ContentDialogResult::Primary)
        {
            co_return;
        }

        const auto key = _control.AddKey(name.Text());
        Refresh();
        if (key.empty())
        {
            _say(RS_(L"OutsideControlPage_KeyFailed"));
            co_return;
        }
        const auto made = std::find_if(_programs.begin(), _programs.end(), [&](const auto& program) { return program.Tie() == MTSM::OutsideTie::Key && program.LastRequest() == 0; });
        if (made != _programs.end())
        {
            _show = Show::All;
            _headDrawn.clear();
            _find.Text({});
            _select(made->Id(), false);
        }

        WUXC::ContentDialog shown;
        shown.XamlRoot(_root.XamlRoot());
        shown.RequestedTheme(_root.ActualTheme());
        shown.Title(box_value(RS_(L"OutsideControlPage_KeyReady")));
        shown.PrimaryButtonText(RS_(L"OutsideControlPage_KeyCopy"));
        shown.CloseButtonText(RS_(L"OutsideControlPage_Close"));
        shown.DefaultButton(WUXC::ContentDialogButton::Primary);
        const auto body = Column(8);
        body.Width(380);
        body.Children().Append(kit.Wrapped(kit.Text(RS_(L"OutsideControlPage_KeyOnce"), Tone::Quiet)));
        WUXC::Border field;
        field.Background(kit.Brush(Tone::Code));
        field.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        field.Padding(Sides(10, 8, 10, 8));
        const auto text = kit.Wrapped(kit.Mono(key));
        text.TextWrapping(TextWrapping::Wrap);
        text.IsTextSelectionEnabled(true);
        Name(text, RS_(L"OutsideControlPage_KeyLabel"));
        field.Child(text);
        body.Children().Append(field);
        shown.Content(body);
        // Copying leaves it open: whoever pastes the wrong thing can copy again.
        shown.PrimaryButtonClick([key](const WUXC::ContentDialog& sender, const WUXC::ContentDialogButtonClickEventArgs& e) {
            e.Cancel(true);
            try
            {
                using namespace winrt::Windows::ApplicationModel::DataTransfer;
                DataPackage package;
                package.RequestedOperation(DataPackageOperation::Copy);
                package.SetText(key);
                // Neither into the clipboard history nor onto other PCs.
                ClipboardContentOptions options;
                options.IsAllowedInHistory(false);
                options.IsRoamable(false);
                Clipboard::SetContentWithOptions(package, options);
                Clipboard::Flush();
                sender.PrimaryButtonText(RS_(L"OutsideControlPage_KeyCopied"));
            }
            CATCH_LOG();
        });
        co_await shown.ShowAsync();
    }
    CATCH_LOG()
}
