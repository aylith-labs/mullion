// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The rows of fields under the title of a link card, being edited on the card itself,
// and the lists with a filter that fields and long choices are picked from.

#include "pch.h"
#include "LinkCard.h"
#include <LibraryResources.h>
#include <winrt/Windows.UI.Xaml.Automation.h>

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::System;
using namespace ::Microsoft::Terminal::LinkCard;
namespace WF = winrt::Windows::Foundation;
namespace WUXI = winrt::Windows::UI::Xaml::Input;
namespace Previews = winrt::Microsoft::Terminal::Control;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    static constexpr WF::Size NoLimit{ std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity() };
    static constexpr double FieldGap = 6;

    static Controls::StackPanel _across()
    {
        Controls::StackPanel panel;
        panel.Orientation(Controls::Orientation::Horizontal);
        return panel;
    }

    static void _addColumn(const Controls::Grid& grid, const double value, const GridUnitType unit)
    {
        Controls::ColumnDefinition column;
        column.Width({ value, unit });
        grid.ColumnDefinitions().Append(column);
    }

    static std::wstring _fieldKey(const size_t row, const size_t column)
    {
        return L"field:" + std::to_wstring(row) + L":" + std::to_wstring(column);
    }

    // "Under the title of pull requests".
    winrt::hstring LinkCard::_kinds() const
    {
        std::wstring label{ _sample ? _sample->kindLabel : _host.provider.GetFieldKindLabel(_link.preview.LinkService(), _link.preview.LinkKind()) };
        if (label.empty())
        {
            return RS_(L"LinkCard_LinksLikeThis");
        }
        label.front() = til::tolower_ascii(label.front());
        return winrt::hstring{ label };
    }

    // Every field this kind of link can have. A sample has a value for each of them.
    WF::Collections::IVector<Previews::HyperlinkPreviewField> LinkCard::_catalog() const
    {
        if (!_sample)
        {
            return _host.provider.GetFieldCatalog(_link.preview.LinkService(), _link.preview.LinkKind());
        }
        const auto fields = _link.preview.AllFields();
        return fields ? fields : winrt::single_threaded_vector<Previews::HyperlinkPreviewField>();
    }

    winrt::hstring LinkCard::_fieldLabel(const std::wstring_view key) const
    {
        for (const auto& field : _catalog())
        {
            if (std::wstring_view{ field.Key() } == key)
            {
                return field.Label();
            }
        }
        const auto field = _field(key);
        return field && !field.Label().empty() ? field.Label() : winrt::hstring{ key };
    }

    // Wide enough for a few fields side by side, whatever the line is.
    double LinkCard::_editorWidth() const
    {
        if (_sample)
        {
            return _sampleWidth();
        }
        if (_inPane)
        {
            return _textWidth(_width);
        }
        const auto most = _at.pane.width - 2 * PanePadding;
        const auto own = _moved ? WidthFor(_live ? _live->width : _savedSize(_shape(), true).width, true, _at.pane.width) : 0.0;
        return std::min(std::max(own, 600.0), most);
    }

    void LinkCard::_startEditing()
    {
        if (_editor || _closed || _mode != Mode::Ready || _isLink() || !_host.provider)
        {
            return;
        }
        if (_open)
        {
            _toggle(true);
            _endAnimation();
        }
        if (!_moved)
        {
            _live.reset();
        }
        const auto rows = _savedRows();
        _editor = RowEditor{ rows };
        _askDiscard = false;
        _saveFailed = false;
        _redrawEditor();
        _say(RS_(L"LinkCard_EditHelp"));
    }

    void LinkCard::_endEditing(const bool save)
    {
        if (!_editor)
        {
            return;
        }
        auto said = RS_(L"LinkCard_NothingChanged");
        if (save)
        {
            const auto rows = RowEditor::Filled(_editor->rows);
            auto saved = false;
            try
            {
                saved = _host.provider.SaveFieldRows(_link.preview.LinkService(), _link.preview.LinkKind(), _rowList(rows));
            }
            CATCH_LOG();
            _saveFailed = !saved;
            if (_saveFailed)
            {
                // The rows stay on screen, for another try.
                _redrawEditor();
                _say(RS_(L"LinkCard_NotSaved"));
                return;
            }
            said = winrt::hstring{ rows.empty() ? RS_fmt(L"LinkCard_SavedNoRows", std::wstring_view{ _kinds() }) : RS_fmt(L"LinkCard_SavedRows", std::wstring_view{ _kinds() }) };
        }
        const auto byPointer = _pointerOver;
        _editor.reset();
        _fieldDrag.reset();
        _askDiscard = false;
        _draw();
        if (!byPointer && _stay == Stay::No)
        {
            _stay = Stay::UntilBack;
        }
        _focusLine(byPointer ? FocusState::Pointer : FocusState::Keyboard);
        _say(said);
    }

    WF::Collections::IVector<WF::Collections::IVector<winrt::hstring>> LinkCard::_rowList(const RowEditor::Rows& rows)
    {
        const auto list = winrt::single_threaded_vector<WF::Collections::IVector<winrt::hstring>>();
        for (const auto& row : rows)
        {
            const auto keys = winrt::single_threaded_vector<winrt::hstring>();
            for (const auto& key : row)
            {
                keys.Append(winrt::hstring{ key });
            }
            list.Append(keys);
        }
        return list;
    }

    // Not while a field is on its way: Esc still puts that one back.
    void LinkCard::_tellRows()
    {
        if (!_sample || !_editor || (_fieldDrag && _fieldDrag->on))
        {
            return;
        }
        if (auto rows = RowEditor::Filled(_editor->rows); rows != _sample->told)
        {
            _sample->told = std::move(rows);
            SampleRowsChanged.raise(*this, nullptr);
        }
    }

    void LinkCard::_redrawEditor(const bool focus)
    {
        if (!_editor)
        {
            return;
        }
        _draw();
        if (focus)
        {
            _focusField();
        }
        _tellRows();
    }

    void LinkCard::_focusField()
    {
        for (const auto& key : { _fieldKey(_editor->row, _editor->column), L"addField:" + std::to_wstring(_editor->row), std::wstring{ L"addRow" } })
        {
            const auto found = _parts.find(key);
            if (const auto control = found == _parts.end() ? nullptr : found->second.get(); control && control.Focus(FocusState::Keyboard))
            {
                return;
            }
        }
    }

    FrameworkElement LinkCard::_buildEditor()
    {
        const auto below = _side == Side::Below;
        _editorView = {};

        Controls::StackPanel list;
        Controls::Grid head;
        head.Padding(ThicknessHelper::FromLengths(14, 10, 14, 6));
        head.ColumnSpacing(12);
        _addColumn(head, 1, GridUnitType::Star);
        _addColumn(head, 0, GridUnitType::Auto);
        head.Children().Append(_text(winrt::hstring{ RS_fmt(L"LinkCard_UnderTheTitle", std::wstring_view{ _kinds() }) }, Tone::Text, 13, true));
        // A stop for Tab, so that its tooltip can be read without a mouse.
        const auto words = _text(RS_(L"LinkCard_Keys"), Tone::Quiet, 13);
        words.TextDecorations(Windows::UI::Text::TextDecorations::Underline);
        Controls::ContentControl hint;
        hint.Content(words);
        hint.IsTabStop(true);
        hint.UseSystemFocusVisuals(true);
        hint.FocusVisualPrimaryBrush(_brush(Tone::Text));
        hint.FocusVisualSecondaryThickness({});
        _name(hint, RS_(L"LinkCard_Keys"));
        Automation::AutomationProperties::SetHelpText(hint, RS_(L"LinkCard_KeysTip"));
        _tip(hint, RS_(L"LinkCard_KeysTip"));
        _remember(hint, L"keys");
        Controls::Grid::SetColumn(hint, 1);
        head.Children().Append(hint);
        list.Children().Append(head);

        for (size_t row = 0; row < _editor->rows.size(); ++row)
        {
            list.Children().Append(_editorRow(row));
        }

        Controls::Border last;
        last.Padding(ThicknessHelper::FromLengths(8, 2, 8, 8));
        last.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        last.BorderThickness(ThicknessHelper::FromUniformLength(2));
        last.BorderBrush(_fieldDrag && _fieldDrag->newRow ? _brush(Tone::Accent) : Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        // The edge is always there, so lighting it up moves nothing.
        last.Margin(ThicknessHelper::FromUniformLength(-2));
        const auto addRow = _button(L"LinkCardSubtle", L"addRow", Glyph::Plus, RS_(L"LinkCard_AddRow"), {}, [](LinkCard& self) {
            self._editor->AddRow();
            self._redrawEditor();
        });
        addRow.button.Height(28);
        addRow.button.Padding(ThicknessHelper::FromLengths(6, 0, 6, 0));
        addRow.button.HorizontalAlignment(HorizontalAlignment::Left);
        addRow.label.FontSize(13);
        last.Child(addRow.button);
        _editorView.newRow = last;
        list.Children().Append(last);

        if (_saveFailed)
        {
            const auto failed = _text(RS_(L"LinkCard_NotSaved"), Tone::Need, 13);
            failed.TextWrapping(TextWrapping::Wrap);
            failed.Margin(ThicknessHelper::FromLengths(14, 0, 14, 8));
            list.Children().Append(failed);
        }

        Controls::Grid foot;
        foot.Padding(ThicknessHelper::FromLengths(_askDiscard ? 14 : 6, 8, 14, 8));
        foot.ColumnSpacing(8);
        foot.Background(_brush(Tone::Band));
        foot.BorderBrush(_brush(Tone::Divider));
        foot.BorderThickness(ThicknessHelper::FromLengths(0, 1, 0, 0));
        _addColumn(foot, 1, GridUnitType::Star);
        _addColumn(foot, 0, GridUnitType::Auto);
        _addColumn(foot, 0, GridUnitType::Auto);
        const auto put = [&](const Labelled& button, const int32_t column) {
            button.button.Height(28);
            button.label.FontSize(13);
            Controls::Grid::SetColumn(button.button, column);
            foot.Children().Append(button.button);
        };
        if (_askDiscard)
        {
            const auto question = _text(RS_(L"LinkCard_DiscardQuestion"), Tone::Text, 13);
            question.VerticalAlignment(VerticalAlignment::Center);
            foot.Children().Append(question);
            put(_button(L"LinkCardButton", L"keep", std::nullopt, RS_(L"LinkCard_KeepEditing"), {}, [](LinkCard& self) {
                    self._askDiscard = false;
                    self._redrawEditor();
                }),
                1);
            put(_button(L"LinkCardButton", L"discard", std::nullopt, RS_(L"LinkCard_Discard"), {}, [](LinkCard& self) { self._endEditing(false); }), 2);
        }
        else
        {
            const auto reset = _button(L"LinkCardSubtle", L"default", std::nullopt, RS_(L"LinkCard_ResetToDefault"), RS_(L"LinkCard_DefaultNoRows"), [](LinkCard& self) {
                self._editor->rows.clear();
                self._editor->Select(0, 0);
                self._redrawEditor();
                self._say(self._sample ? RS_(L"LinkCard_DefaultNoRows") : RS_(L"LinkCard_BackToDefault"));
            });
            reset.button.HorizontalAlignment(HorizontalAlignment::Left);
            reset.button.IsEnabled(!_editor->rows.empty());
            put(reset, 0);
        }
        if (!_askDiscard && !_sample)
        {
            put(_button(L"LinkCardButton", L"cancelRows", std::nullopt, RS_(L"LinkCard_Cancel"), {}, [](LinkCard& self) { self._endEditing(false); }), 1);
            const auto changed = _editor->Changed();
            const auto save = _button(changed ? L"LinkCardAccentButton" : L"LinkCardButton", L"saveRows", std::nullopt, RS_(L"LinkCard_Save"), {}, [](LinkCard& self) { self._endEditing(true); });
            save.button.IsEnabled(changed);
            put(save, 2);
        }
        list.Children().Append(foot);

        Controls::ScrollViewer scroll;
        scroll.HorizontalScrollMode(Controls::ScrollMode::Disabled);
        scroll.HorizontalScrollBarVisibility(Controls::ScrollBarVisibility::Disabled);
        scroll.VerticalScrollBarVisibility(_sample ? Controls::ScrollBarVisibility::Disabled : Controls::ScrollBarVisibility::Auto);
        if (_sample)
        {
            // It is as tall as its rows, and the wheel is the page's.
            scroll.VerticalScrollMode(Controls::ScrollMode::Disabled);
        }
        scroll.IsTabStop(false);
        scroll.Content(list);
        Controls::Border root;
        root.BorderBrush(_brush(Tone::Divider));
        root.BorderThickness(below ? ThicknessHelper::FromLengths(0, 1, 0, 0) : ThicknessHelper::FromLengths(0, 0, 0, 1));
        root.Child(scroll);
        return root;
    }

    // One row: its fields, a button for one more, and a button to take the row away. It
    // breaks into several lines when it is longer than the card.
    FrameworkElement LinkCard::_editorRow(const size_t row)
    {
        const auto& keys = _editor->rows[row];
        Controls::Grid grid;
        grid.MinHeight(36);
        grid.Padding(ThicknessHelper::FromLengths(14, 3, 8, 3));
        grid.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        _addColumn(grid, 1, GridUnitType::Star);
        _addColumn(grid, 0, GridUnitType::Auto);
        grid.PointerEntered(Guarded([brush = _brush(Tone::Hover)](const WF::IInspectable& sender, auto&&) { sender.as<Controls::Grid>().Background(brush); }));
        grid.PointerExited(Guarded([](const WF::IInspectable& sender, auto&&) {
            sender.as<Controls::Grid>().Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        }));

        Controls::StackPanel lines;
        lines.VerticalAlignment(VerticalAlignment::Center);
        lines.Spacing(FieldGap);
        const auto room = _editorWidth() - 14 - 8 - 28 - FieldGap;
        auto line = _across();
        lines.Children().Append(line);
        auto used = 0.0;
        const auto add = [&](const FrameworkElement& element) {
            element.Measure(NoLimit);
            const auto width = std::ceil(static_cast<double>(element.DesiredSize().Width));
            if (used > 0 && used + FieldGap + width > room)
            {
                line = _across();
                lines.Children().Append(line);
                used = 0;
            }
            element.Margin(ThicknessHelper::FromLengths(used > 0 ? FieldGap : 0, 0, 0, 0));
            used += width + (used > 0 ? FieldGap : 0);
            line.Children().Append(element);
        };

        auto& views = _editorView.fields.emplace_back();
        for (size_t column = 0; column < keys.size(); ++column)
        {
            const auto selected = _editor->row == row && _editor->column == column;
            const auto label = _fieldLabel(keys[column]);
            const auto value = _fieldValue(keys[column]);

            Controls::Grid words;
            words.ColumnSpacing(6);
            _addColumn(words, 0, GridUnitType::Auto);
            _addColumn(words, 1, GridUnitType::Star);
            words.Children().Append(_text(label, Tone::Quiet, 13));
            const auto text = value.empty() ? _text(RS_(L"LinkCard_NoValue"), Tone::Quiet, 13) : _valueText(label, value, Tone::Text);
            if (value.empty())
            {
                text.FontStyle(Windows::UI::Text::FontStyle::Italic);
            }
            Controls::Grid::SetColumn(text, 1);
            words.Children().Append(text);

            Controls::Button field;
            field.Style(_style(L"LinkCardFieldButton"));
            field.Content(words);
            field.IsTabStop(selected);
            if (selected)
            {
                field.BorderBrush(_brush(Tone::Accent));
                field.BorderThickness(ThicknessHelper::FromUniformLength(2));
                field.Padding(ThicknessHelper::FromLengths(8, 0, 8, 0));
            }
            auto name = std::wstring{ RS_fmt(L"LinkCard_FieldPlace", std::wstring_view{ label }, row + 1, column + 1) };
            if (value.empty())
            {
                name += L", " + std::wstring{ RS_(L"LinkCard_NoValueHere") };
                _tip(field, RS_(L"LinkCard_NoValueTip"));
            }
            _name(field, winrt::hstring{ name });
            _onClick(field, _fieldKey(row, column), [row, column](LinkCard& self) {
                self._fieldDrag.reset();
                self._editor->Select(row, column);
                self._redrawEditor();
                self.UpdateLayout();
                if (const auto at = self._parts[_fieldKey(row, column)].get())
                {
                    self._showFieldMenu(at);
                }
            });
            // The button keeps the press to itself, and a drag starts with one.
            field.AddHandler(UIElement::PointerPressedEvent(),
                             winrt::box_value(WUXI::PointerEventHandler{ Guarded([weakThis = get_weak(), row, column](const WF::IInspectable& sender, const PointerArgs& e) {
                                 if (const auto self = weakThis.get(); self && !self->_closed)
                                 {
                                     self->_fieldPressed(sender.as<FrameworkElement>(), row, column, e);
                                 }
                             }) }),
                             true);
            add(field);
            views.push_back(field);
        }

        const auto more = _button(L"LinkCardSubtle", L"addField:" + std::to_wstring(row), Glyph::Plus, keys.empty() ? RS_(L"LinkCard_AddField") : winrt::hstring{}, RS_(L"LinkCard_AddField"), [row, count = keys.size()](LinkCard& self) {
            if (const auto at = self._parts[L"addField:" + std::to_wstring(row)].get())
            {
                self._pickField(at, row, count, false);
            }
        });
        more.button.Height(28);
        more.button.MinWidth(28);
        more.button.Padding(ThicknessHelper::FromLengths(6, 0, 6, 0));
        if (more.label)
        {
            more.label.FontSize(13);
        }
        _name(more.button, winrt::hstring{ RS_fmt(L"LinkCard_AddFieldToRow", row + 1) });
        add(more.button);
        grid.Children().Append(lines);

        const auto remove = _iconButton(L"removeRow:" + std::to_wstring(row), Glyph::Close, winrt::hstring{ RS_fmt(L"LinkCard_RemoveRow", row + 1) }, RS_(L"LinkCard_RemoveThisRow"), [row](LinkCard& self) {
            self._editor->RemoveRow(row);
            self._redrawEditor();
        });
        remove.Height(28);
        remove.MinWidth(28);
        remove.Opacity(0.75);
        remove.VerticalAlignment(VerticalAlignment::Top);
        Controls::Grid::SetColumn(remove, 1);
        grid.Children().Append(remove);
        _editorView.rows.push_back(grid);
        return grid;
    }

    bool LinkCard::_editorKey(const VirtualKey key, const bool shift, const KeyArgs& e)
    {
        if (key == VirtualKey::Escape)
        {
            if (_sample)
            {
                return false;
            }
            if (_askDiscard || !_editor->Changed())
            {
                _endEditing(false);
                return true;
            }
            _askDiscard = true;
            _draw();
            if (const auto keep = _parts[L"keep"].get())
            {
                keep.Focus(FocusState::Keyboard);
            }
            _say(RS_(L"LinkCard_DiscardQuestion"));
            return true;
        }

        const auto focused = e.OriginalSource().try_as<Controls::Control>();
        const auto name = focused ? winrt::unbox_value_or<winrt::hstring>(focused.Tag(), L"") : winrt::hstring{};
        if (!til::starts_with(std::wstring_view{ name }, L"field:"))
        {
            return false;
        }
        const auto step = [&](const int down, const int right) {
            shift ? _editor->Move(down, right) : _editor->Step(down, right);
            _redrawEditor();
            return true;
        };
        // The key with the plus on it, on any keyboard. VirtualKey has no name for it.
        const auto plus = static_cast<int32_t>(key) == VK_OEM_PLUS || key == VirtualKey::Add;
        if (plus || key == VirtualKey::Insert)
        {
            _pickField(focused, _editor->row, _editor->column + 1, false);
            return true;
        }
        switch (key)
        {
        case VirtualKey::Left:
            return step(0, -1);
        case VirtualKey::Right:
            return step(0, 1);
        case VirtualKey::Up:
            return step(-1, 0);
        case VirtualKey::Down:
            return step(1, 0);
        case VirtualKey::Delete:
        case VirtualKey::Back:
            _editor->Remove();
            _redrawEditor();
            return true;
        default:
            return false;
        }
    }

    void LinkCard::_showFieldMenu(const FrameworkElement& at)
    {
        const auto row = _editor->row;
        const auto first = row == 0;
        const auto last = row + 1 == _editor->rows.size();
        Controls::MenuFlyout menu;
        _addItem(menu, L'\uE8AB', RS_(L"LinkCard_ReplaceWith"), [](LinkCard& self) {
            if (self._editor)
            {
                if (const auto field = self._parts[_fieldKey(self._editor->row, self._editor->column)].get())
                {
                    self._pickField(field, self._editor->row, self._editor->column, true);
                }
            }
        });
        const auto move = [](const int down) {
            return [down](LinkCard& self) {
                if (self._editor)
                {
                    self._editor->Move(down, 0);
                    self._redrawEditor();
                }
            };
        };
        _addItem(menu, L'\uE74A', first ? RS_(L"LinkCard_MoveNewRowAbove") : RS_(L"LinkCard_MoveRowAbove"), move(-1), {}, _editor->CanMoveRow(-1));
        _addItem(menu, L'\uE74B', last ? RS_(L"LinkCard_MoveNewRowBelow") : RS_(L"LinkCard_MoveRowBelow"), move(1), {}, _editor->CanMoveRow(1));
        menu.Items().Append(Controls::MenuFlyoutSeparator{});
        _addItem(menu, L'\uE711', RS_(L"LinkCard_Remove"), [](LinkCard& self) {
            if (self._editor)
            {
                self._editor->Remove();
                self._redrawEditor();
            } }, RS_(L"LinkCard_KeyDel"));
        _openMenu(at, menu);
    }

    void LinkCard::_pickField(const FrameworkElement& at, const size_t row, const size_t column, const bool replace)
    {
        std::vector<PickItem> items;
        for (const auto& field : _catalog())
        {
            PickItem item{ field.Key(), field.Label(), {}, field.GroupLabel() };
            const auto used = _editor->RowOf(field.Key());
            item.used = field.OnFirstLine() || used;
            const auto value = _fieldValue(field.Key());
            item.right = field.OnFirstLine() ? RS_(L"LinkCard_OnTheFirstLine") :
                         used                ? winrt::hstring{ RS_fmt(L"LinkCard_InRow", *used + 1) } :
                         value.empty()       ? RS_(L"LinkCard_NoValueShort") :
                                               value;
            items.push_back(std::move(item));
        }
        _pick(at, std::move(items), true, [row, column, replace](LinkCard& self, const winrt::hstring& id) {
            if (!self._editor)
            {
                return;
            }
            if (replace)
            {
                self._editor->Select(row, column);
                self._editor->Replace(id);
            }
            else
            {
                self._editor->Insert(row, column, id);
            }
            self._redrawEditor();
        });
    }

    // A list to choose from with a box to filter it: every field of a kind, or the
    // options of an action that has many.
    void LinkCard::_pick(const FrameworkElement& at, std::vector<PickItem> items, const bool fields, std::function<void(LinkCard&, const winrt::hstring&)> chosen)
    {
        struct Entry
        {
            PickItem item;
            Controls::Button button{ nullptr };
        };
        struct State
        {
            std::vector<Entry> entries;
            std::vector<std::pair<winrt::hstring, Controls::TextBlock>> headings;
            Controls::TextBlock nothing{ nullptr };
            bool hideUsed{ false };
        };
        const auto state = std::make_shared<State>();
        state->hideUsed = fields && _hideUsed;

        Controls::Flyout flyout;
        const auto weakFlyout = winrt::make_weak(flyout);
        // The flyout is not in the card's tree, so its colours are handed to it.
        Windows::UI::Xaml::Style style{ winrt::xaml_typename<Controls::FlyoutPresenter>() };
        style.BasedOn(_style(L"LinkCardFlyout"));
        style.Setters().Append(Setter{ Controls::Control::BackgroundProperty(), _brush(Tone::Surface) });
        style.Setters().Append(Setter{ Controls::Control::BorderBrushProperty(), _brush(Tone::Edge) });
        flyout.FlyoutPresenterStyle(style);
        flyout.Placement(Controls::Primitives::FlyoutPlacementMode::BottomEdgeAlignedLeft);

        Controls::Grid root;
        root.MaxHeight(298);
        root.Width(318);
        Controls::RowDefinition fixed;
        fixed.Height({ 0, GridUnitType::Auto });
        Controls::RowDefinition rest;
        rest.Height({ 1, GridUnitType::Star });
        root.RowDefinitions().Append(fixed);
        root.RowDefinitions().Append(rest);

        Controls::Grid head;
        head.BorderBrush(_brush(Tone::Divider));
        head.BorderThickness(ThicknessHelper::FromLengths(0, 0, 0, 1));
        _addColumn(head, 1, GridUnitType::Star);
        _addColumn(head, 0, GridUnitType::Auto);
        Controls::TextBox box;
        const auto prompt = fields ? RS_(L"LinkCard_FilterFields") : RS_(L"LinkCard_Filter");
        box.PlaceholderText(prompt);
        box.Height(36);
        box.Padding(ThicknessHelper::FromLengths(12, 8, 12, 0));
        box.BorderThickness({});
        box.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        box.IsSpellCheckEnabled(false);
        _name(box, prompt);
        head.Children().Append(box);
        root.Children().Append(head);

        Controls::StackPanel list;
        list.Padding(ThicknessHelper::FromUniformLength(4));
        const auto pick = [weakThis = get_weak(), weakFlyout, chosen = std::move(chosen)](const winrt::hstring& id) {
            if (const auto open = weakFlyout.get())
            {
                open.Hide();
            }
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_later([chosen, id](LinkCard& card) { chosen(card, id); });
            }
        };
        const auto groups = std::any_of(items.begin(), items.end(), [&](const auto& item) { return item.group != items.front().group; });
        for (auto& item : items)
        {
            if (groups && (state->headings.empty() || state->headings.back().first != item.group))
            {
                const auto heading = _text(item.group, Tone::Quiet, 12, true);
                heading.Margin(ThicknessHelper::FromLengths(11, 8, 11, 2));
                list.Children().Append(heading);
                state->headings.emplace_back(item.group, heading);
            }
            Controls::Grid words;
            words.ColumnSpacing(12);
            _addColumn(words, 1, GridUnitType::Star);
            _addColumn(words, 0, GridUnitType::Auto);
            words.Children().Append(_text(item.label, item.used ? Tone::Quiet : Tone::Text));
            const auto right = _valueText(item.label, item.right, Tone::Quiet);
            right.MaxWidth(140);
            right.VerticalAlignment(VerticalAlignment::Center);
            Controls::Grid::SetColumn(right, 1);
            words.Children().Append(right);

            Controls::Button button;
            button.Style(_style(L"LinkCardListItem"));
            button.Content(words);
            button.IsEnabled(!item.used);
            _name(button, item.right.empty() ? item.label : item.label + L", " + right.Text());
            button.Click(Guarded([pick, id = item.id](auto&&, auto&&) { pick(id); }));
            list.Children().Append(button);
            state->entries.push_back({ std::move(item), button });
        }
        state->nothing = _text({}, Tone::Quiet, 13);
        state->nothing.Margin(ThicknessHelper::FromLengths(11, 8, 11, 8));
        Automation::AutomationProperties::SetLiveSetting(state->nothing, Automation::Peers::AutomationLiveSetting::Polite);
        list.Children().Append(state->nothing);

        Controls::ScrollViewer scroll;
        scroll.HorizontalScrollMode(Controls::ScrollMode::Disabled);
        scroll.HorizontalScrollBarVisibility(Controls::ScrollBarVisibility::Disabled);
        scroll.VerticalScrollBarVisibility(Controls::ScrollBarVisibility::Auto);
        scroll.IsTabStop(false);
        scroll.Content(list);
        Controls::Grid::SetRow(scroll, 1);
        root.Children().Append(scroll);

        const auto weakBox = winrt::make_weak(box);
        const auto filter = [state, weakBox, fields]() {
            const auto input = weakBox.get();
            std::wstring text{ input ? input.Text() : winrt::hstring{} };
            const auto start = text.find_first_not_of(L' ');
            text = start == std::wstring::npos ? std::wstring{} : text.substr(start, text.find_last_not_of(L' ') - start + 1);

            auto named = false;
            auto any = false;
            std::set<std::wstring_view> shown;
            for (const auto& [item, button] : state->entries)
            {
                const auto hit = text.empty() || til::contains_linguistic_insensitive(item.label, text);
                const auto visible = hit && !(state->hideUsed && item.used);
                named = named || hit;
                any = any || visible;
                button.Visibility(visible ? Visibility::Visible : Visibility::Collapsed);
                if (visible)
                {
                    shown.emplace(item.group);
                }
            }
            for (const auto& [group, heading] : state->headings)
            {
                heading.Visibility(shown.contains(group) ? Visibility::Visible : Visibility::Collapsed);
            }
            state->nothing.Visibility(any ? Visibility::Collapsed : Visibility::Visible);
            state->nothing.Text(any          ? winrt::hstring{} :
                                !fields      ? RS_(L"LinkCard_NothingNamed") :
                                !named       ? RS_(L"LinkCard_NoFieldNamed") :
                                text.empty() ? RS_(L"LinkCard_AllFieldsUsed") :
                                               RS_(L"LinkCard_NamedFieldUsed"));
        };
        box.TextChanged(Guarded([filter](auto&&, auto&&) { filter(); }));

        // The nearest item that can be picked. From the box, that is the first or last.
        const auto step = [state](const Controls::Button& from, const int by) {
            std::vector<Controls::Button> able;
            for (const auto& entry : state->entries)
            {
                if (entry.button.IsEnabled() && entry.button.Visibility() == Visibility::Visible)
                {
                    able.push_back(entry.button);
                }
            }
            if (able.empty())
            {
                return;
            }
            const auto count = static_cast<ptrdiff_t>(able.size());
            const auto at = std::find(able.begin(), able.end(), from);
            const auto next = at == able.end() ? (by > 0 ? 0 : count - 1) : (std::distance(able.begin(), at) + by + count) % count;
            able[static_cast<size_t>(next)].Focus(FocusState::Keyboard);
        };
        root.PreviewKeyDown(Guarded([state, step, pick](auto&&, const KeyArgs& e) {
            const auto button = e.OriginalSource().try_as<Controls::Button>();
            switch (e.Key())
            {
            case VirtualKey::Down:
                step(button, 1);
                e.Handled(true);
                break;
            case VirtualKey::Up:
                step(button, -1);
                e.Handled(true);
                break;
            case VirtualKey::Enter:
                if (e.OriginalSource().try_as<Controls::TextBox>())
                {
                    e.Handled(true);
                    const auto first = std::find_if(state->entries.begin(), state->entries.end(), [](const auto& entry) {
                        return entry.button.IsEnabled() && entry.button.Visibility() == Visibility::Visible;
                    });
                    if (first != state->entries.end())
                    {
                        pick(winrt::hstring{ first->item.id });
                    }
                }
                break;
            default:
                break;
            }
        }));

        if (fields)
        {
            Controls::Primitives::ToggleButton hide;
            hide.Style(_style(L"LinkCardSwitch"));
            hide.Content(_text(RS_(L"LinkCard_HideUsed"), Tone::Text, 13));
            hide.IsChecked(_hideUsed);
            _name(hide, RS_(L"LinkCard_HideUsed"));
            hide.Click(Guarded([state, filter, scroll = winrt::make_weak(scroll)](const WF::IInspectable& sender, auto&&) {
                // Kept until Mullion closes, for the next field.
                _hideUsed = winrt::unbox_value_or<bool>(sender.as<Controls::Primitives::ToggleButton>().IsChecked(), false);
                state->hideUsed = _hideUsed;
                filter();
                if (const auto view = scroll.get())
                {
                    view.ChangeView(nullptr, 0.0, nullptr, true);
                }
            }));
            Controls::Grid::SetColumn(hide, 1);
            head.Children().Append(hide);
        }
        filter();
        flyout.Content(root);
        flyout.Opened(Guarded([weakBox](auto&&, auto&&) {
            if (const auto input = weakBox.get())
            {
                input.Focus(FocusState::Programmatic);
            }
        }));
        _watchFlyout(flyout);
        flyout.ShowAt(at);
    }

#pragma region Dragging a field

    void LinkCard::_fieldPressed(const FrameworkElement& field, const size_t row, const size_t column, const PointerArgs& e)
    {
        const auto point = e.GetCurrentPoint(field);
        if (!_editor || !point.Properties().IsLeftButtonPressed())
        {
            return;
        }
        FieldDrag drag;
        drag.from = e.GetCurrentPoint(nullptr).Position();
        drag.pointer = point.PointerId();
        drag.row = row;
        drag.column = column;
        drag.was = _editor->rows;
        _fieldDrag = std::move(drag);
    }

    // The rows close up while a field moves, so what is seen is what dropping it does.
    void LinkCard::_fieldMoved(const PointerArgs& e)
    {
        if (!_fieldDrag || !_editor || e.Pointer().PointerId() != _fieldDrag->pointer)
        {
            return;
        }
        const auto at = e.GetCurrentPoint(nullptr).Position();
        if (!_fieldDrag->on)
        {
            if (!e.Pointer().IsInContact())
            {
                // Let go somewhere that did not say so.
                _fieldDrag.reset();
                return;
            }
            if (std::abs(at.X - _fieldDrag->from.X) + std::abs(at.Y - _fieldDrag->from.Y) < MoveThreshold)
            {
                return;
            }
            // Away from the button, whose press is then no longer a click. The host stays
            // when the rows are drawn anew; the button does not.
            _fieldDrag->on = true;
            RestHost().CapturePointer(e.Pointer());
            _editor->Select(_fieldDrag->row, _fieldDrag->column);
            _redrawEditor(false);
        }
        e.Handled(true);
        UpdateLayout();

        const auto point = e.GetCurrentPoint(RestHost()).Position();
        const auto bounds = [&](const FrameworkElement& element) {
            return element.TransformToVisual(RestHost()).TransformBounds({ 0, 0, gsl::narrow_cast<float>(element.ActualWidth()), gsl::narrow_cast<float>(element.ActualHeight()) });
        };
        const auto last = bounds(_editorView.newRow);
        const auto newRow = point.Y > last.Y && point.Y < last.Y + last.Height + 6 && _editor->rows[_editor->row].size() > 1;
        if (newRow != _fieldDrag->newRow)
        {
            _fieldDrag->newRow = newRow;
            _editorView.newRow.as<Controls::Border>().BorderBrush(newRow ? _brush(Tone::Accent) : Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        }
        if (newRow)
        {
            return;
        }

        for (size_t row = 0; row < _editorView.rows.size(); ++row)
        {
            const auto area = bounds(_editorView.rows[row]);
            if (point.Y < area.Y || point.Y >= area.Y + area.Height)
            {
                continue;
            }
            size_t before = 0;
            const auto& fields = _editorView.fields[row];
            for (size_t column = 0; column < fields.size(); ++column)
            {
                if (row == _editor->row && column == _editor->column)
                {
                    continue;
                }
                const auto box = bounds(fields[column]);
                if (point.Y > box.Y + box.Height || (point.Y >= box.Y && point.X > box.X + box.Width / 2))
                {
                    ++before;
                }
            }
            if (row != _editor->row || before != _editor->column)
            {
                _editor->MoveTo(row, before);
                _redrawEditor(false);
            }
            return;
        }
    }

    void LinkCard::_fieldDropped(const bool back)
    {
        auto drag = std::exchange(_fieldDrag, std::nullopt);
        if (!drag || !drag->on)
        {
            return;
        }
        RestHost().ReleasePointerCaptures();
        if (!_editor)
        {
            return;
        }
        if (back)
        {
            _editor->rows = std::move(drag->was);
            _editor->Select(drag->row, drag->column);
        }
        else if (drag->newRow)
        {
            _editor->MoveToNewRow();
        }
        _redrawEditor();
    }

#pragma endregion
}
