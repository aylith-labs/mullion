// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The link card unfolded: where the thing is and who made it, its tabs, its text, and
// the buttons at the foot. Also the menus, and what they do.

#include "pch.h"
#include "LinkCard.h"
#include "HyperlinkPreview.h"
#include "../../types/inc/utils.hpp"
#include "../inc/WebAddress.h"
#include <LibraryResources.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Documents.h>

using namespace winrt::Windows::UI::Xaml;
using namespace ::Microsoft::Terminal::LinkCard;
namespace WF = winrt::Windows::Foundation;
namespace Previews = winrt::Microsoft::Terminal::Control;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    static constexpr WF::Size NoLimit{ std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity() };

    static void _addColumn(const Controls::Grid& grid, const double value, const GridUnitType unit)
    {
        Controls::ColumnDefinition column;
        column.Width({ value, unit });
        grid.ColumnDefinitions().Append(column);
    }

    static void _addRow(const Controls::Grid& grid, const double value, const GridUnitType unit)
    {
        Controls::RowDefinition row;
        row.Height({ value, unit });
        grid.RowDefinitions().Append(row);
    }

    static void _put(const Controls::Grid& grid, const FrameworkElement& element, const int32_t row, const int32_t column)
    {
        Controls::Grid::SetRow(element, row);
        Controls::Grid::SetColumn(element, column);
        grid.Children().Append(element);
    }

    static Controls::StackPanel _across()
    {
        Controls::StackPanel panel;
        panel.Orientation(Controls::Orientation::Horizontal);
        return panel;
    }

    // An element that is kept from one drawing to the next still hangs in the last one,
    // and XAML refuses it a second parent. See _emptyArea for when Parent() is no help.
    static void _detach(const FrameworkElement& element)
    {
        if (const auto parent = element ? element.Parent() : nullptr)
        {
            if (const auto border = parent.try_as<Controls::Border>())
            {
                border.Child(nullptr);
            }
            else if (const auto panel = parent.try_as<Controls::Panel>())
            {
                uint32_t index = 0;
                if (panel.Children().IndexOf(element, index))
                {
                    panel.Children().RemoveAt(index);
                }
            }
            else if (const auto content = parent.try_as<Controls::ContentControl>())
            {
                content.Content(nullptr);
            }
        }
    }

    static winrt::hstring _labelOf(const Previews::HyperlinkPreviewAction& action)
    {
        return action.Label().empty() ? action.Key() : action.Label();
    }

    // The status a change leads to says more than what the change is called, and it is
    // the word the card shows afterwards.
    static winrt::hstring _labelOf(const Previews::HyperlinkPreviewActionOption& option)
    {
        const auto label = option.Badge().empty() ? option.Label() : option.Badge();
        return option.NeedsFields() ? label + L"\u2026" : label;
    }

#pragma region The full card

    FrameworkElement LinkCard::_buildFull()
    {
        const auto below = _side == Side::Below;
        Controls::Grid root;
        for (auto row = 0; row < 6; ++row)
        {
            // The text takes what the rest leaves.
            _addRow(root, 1, row == (below ? 4 : 1) ? GridUnitType::Star : GridUnitType::Auto);
        }
        _full.root = root;

        const auto tabs = _tabs();
        // In a pane the page stays for the next link, which has to arrive first.
        const auto waits = _inPane && _mode == Mode::Loading;
        // The pane remembers that a page was wanted. That was the page of something else.
        const auto notYet = _tabKey == L"page" && !_pageAsked && _shape() == Shape::Page && !_startsWithPage();
        if (!waits && (notYet || std::none_of(tabs.begin(), tabs.end(), [&](const auto& tab) { return tab.key == _tabKey; })))
        {
            if (_tabKey == L"page")
            {
                _hidePage();
            }
            _tabKey = tabs.empty() ? winrt::hstring{} : tabs.front().key;
        }

        // An address on its own already is the one a browser goes by.
        if (const auto warning = _warning.empty() || (_isLink() && !_isKnownPage()) ? nullptr : _buildWarning())
        {
            _put(root, warning, below ? 0 : 4, 0);
        }
        if (const auto head = _buildHead())
        {
            _put(root, head, below ? 1 : 3, 0);
        }
        if (const auto rows = _inPane ? _buildRows() : nullptr)
        {
            // Those of the one line, which a pane never is.
            _full.readable.push_back(rows);
            _put(root, rows, 2, 0);
        }
        if (_mode == Mode::Ready && tabs.size() > 1)
        {
            _put(root, _buildTabs(), below ? 3 : 0, 0);
        }
        _full.area = Controls::Border{};
        _put(root, _full.area, below ? 4 : 1, 0);
        // A pane without a link has nothing to do with it: its own buttons are in the first line.
        if (!_inPane || !_link.uri.empty())
        {
            _put(root, _buildFoot(), below ? 5 : 2, 0);
        }
        _fillArea();
        return root;
    }

    // The address in the letters a browser goes by, above everything a page or a service
    // says about itself.
    FrameworkElement LinkCard::_buildWarning()
    {
        Controls::Grid row;
        row.Padding(ThicknessHelper::FromLengths(14, 0, 14, 8));
        row.ColumnSpacing(8);
        _addColumn(row, 0, GridUnitType::Auto);
        _addColumn(row, 1, GridUnitType::Star);
        const auto icon = _icon(Glyph::Warn, Tone::Need);
        icon.VerticalAlignment(VerticalAlignment::Top);
        icon.Margin(ThicknessHelper::FromLengths(0, 1, 0, 0));
        _put(row, icon, 0, 0);
        const auto text = _text(_warning, Tone::Text, 13);
        text.TextWrapping(TextWrapping::Wrap);
        text.IsTextSelectionEnabled(true);
        _put(row, text, 0, 1);
        return row;
    }

    // One row: where it is, who, when, its checks, and what is asked of the user.
    FrameworkElement LinkCard::_buildHead()
    {
        const auto& preview = _link.preview;
        const auto shape = _shape();
        const auto below = _side == Side::Below;

        Controls::StackPanel head;
        head.Padding(below ? ThicknessHelper::FromLengths(14, _pinned ? 6 : 0, 14, 6) : ThicknessHelper::FromLengths(14, 10, 14, 2));
        head.Spacing(6);
        if (_inPane)
        {
            _full.readable.push_back(head);
        }
        if (IsFollowing())
        {
            head.Children().Append(_followingLine());
        }

        if (_inPane && _isFile())
        {
            if (const auto file = preview.File())
            {
                Controls::Grid row;
                _addColumn(row, 0, GridUnitType::Auto);
                _addColumn(row, 1, GridUnitType::Star);
                if (const auto facts = _fileFacts())
                {
                    row.ColumnSpacing(12);
                    _put(row, facts, 0, 0);
                }
                if (!file.Folder().empty())
                {
                    const auto folder = _text(file.Folder(), Tone::Quiet, 13);
                    _tipWhenCut(folder, file.Path().empty() ? file.Folder() : file.Path());
                    _put(row, folder, 0, 1);
                }
                head.Children().Append(row);
            }
        }
        else if (_inPane && (_mode == Mode::Failed || _mode == Mode::SignedOut))
        {
            // There is no link next to a pane that says which one this is about.
            const auto text = _crumb() == _address() ? _addressText(_address()) : _text(_crumb(), Tone::Quiet, 13);
            _tipWhenCut(text, _crumb());
            head.Children().Append(_addressLink(L"number", text, _address(), _openTip()));
        }
        else if (_mode == Mode::Ready && !_isFile() && (!_isLink() || _isKnownPage()))
        {
            Controls::Grid row;
            row.Height(20);
            _full.crumbColumn = Controls::ColumnDefinition{};
            _full.crumbColumn.Width({ 1000, GridUnitType::Star });
            row.ColumnDefinitions().Append(_full.crumbColumn);
            for (auto i = 0; i < 3; ++i)
            {
                _addColumn(row, 0, GridUnitType::Auto);
            }
            _addColumn(row, 1, GridUnitType::Star);
            _addColumn(row, 0, GridUnitType::Auto);

            // "aylith-labs/" goes first, then the repository gets shorter. Never the number.
            Controls::Grid crumb;
            _addColumn(crumb, 0, GridUnitType::Auto);
            _addColumn(crumb, 1, GridUnitType::Star);
            _addColumn(crumb, 0, GridUnitType::Auto);
            crumb.VerticalAlignment(VerticalAlignment::Center);
            _full.crumb = crumb;

            const auto page = preview.WebPage();
            // A ticket is under its parent, and its number says the project already.
            const auto parent = preview.ParentNumber();
            const std::wstring project{ page ? (IsHostName(page.SiteName(), page.Host()) ? winrt::hstring{} : page.SiteName()) : parent.empty() ? preview.Project() : parent + L" /" };
            const auto slash = parent.empty() ? project.rfind(L'/') : std::wstring::npos;
            const auto place = slash == std::wstring::npos ? project : project.substr(slash + 1);
            if (slash != std::wstring::npos)
            {
                const auto owner = _text(winrt::hstring{ project.substr(0, slash + 1) }, Tone::Quiet, 13);
                _full.owner = owner;
                _put(crumb, owner, 0, 0);
            }
            const auto number = page ? winrt::hstring{ HostEnd(page.Host(), 40) } : preview.Number();
            if (!place.empty())
            {
                const auto text = _text(winrt::hstring{ place }, Tone::Quiet, 13);
                const auto element = _addressLink(L"project", text, parent.empty() ? preview.ProjectUri() : preview.ParentUri(), parent.empty() ? winrt::hstring{ project } : parent);
                _put(crumb, element, 0, 1);
                if (_inPane && !number.empty())
                {
                    _full.place = element;
                }
            }
            if (!number.empty())
            {
                const auto text = _text(number, Tone::Text, 13, true);
                if (page)
                {
                    _tip(text, _address());
                }
                const auto element = page ? FrameworkElement{ text } :
                                            _addressLink(L"number", text, preview.NumberUri().empty() ? _address() : preview.NumberUri(), _numberTip());
                element.Margin(ThicknessHelper::FromLengths(place.empty() ? 0 : 5, 0, 0, 0));
                _put(crumb, element, 0, 2);
            }
            if (!project.empty() || !number.empty())
            {
                _put(row, crumb, 0, 0);
            }

            if (shape == Shape::Message)
            {
                if (const auto count = _commentCount(); count > 0)
                {
                    const auto replies = _text(count == 1 ? RS_(L"LinkCard_OneReply") : winrt::hstring{ RS_fmt(L"LinkCard_Replies", count) }, Tone::Quiet, 13);
                    replies.Margin(ThicknessHelper::FromLengths(10, 1, 0, 0));
                    _put(row, replies, 0, 1);
                }
            }
            else if (!page)
            {
                if (!preview.Author().empty())
                {
                    const auto who = _across();
                    who.Margin(ThicknessHelper::FromLengths(10, 0, 0, 0));
                    who.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
                    who.Children().Append(_avatar(preview.Author(), preview.AuthorAvatarUri(), 16));
                    const auto name = _text(preview.Author(), Tone::Quiet, 13);
                    name.Margin(ThicknessHelper::FromLengths(5, 1, 0, 0));
                    name.MaxWidth(150);
                    who.Children().Append(name);
                    _full.roomy.push_back(name);
                    const auto role = preview.AuthorRole().empty() ? RS_(L"LinkCard_Author") : preview.AuthorRole();
                    _tip(who, role + L": " + preview.Author());
                    _put(row, who, 0, 1);
                    _full.yielding.push_back(who);
                }
                if (const auto when = preview.ChangedAt())
                {
                    const auto ago = _agoText(when.Value(), preview.ChangedKind(), Tone::Quiet);
                    ago.Margin(ThicknessHelper::FromLengths(10, 1, 0, 0));
                    _line.time = ago;
                    _put(row, ago, 0, 2);
                    _full.yielding.push_back(ago);
                }
                if (const auto checks = preview.Checks(); checks && checks.State() != Previews::HyperlinkChecksState::None)
                {
                    const auto state = checks.State();
                    const auto icon = _icon(state == Previews::HyperlinkChecksState::Passed ? Glyph::Check :
                                            state == Previews::HyperlinkChecksState::Failed ? Glyph::Close :
                                                                                              Glyph::Ticket,
                                            state == Previews::HyperlinkChecksState::Passed ? Tone::GreenText :
                                            state == Previews::HyperlinkChecksState::Failed ? Tone::RedText :
                                                                                              Tone::YellowText);
                    FrameworkElement element{ nullptr };
                    if (_isWeb(checks.LinkUri()))
                    {
                        element = _linkButton(L"checks", icon, checks.Label(), checks.Label(), [address = checks.LinkUri()](LinkCard& self) { self._host.open(address); });
                    }
                    else
                    {
                        Controls::Grid box;
                        box.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
                        box.Children().Append(icon);
                        _name(box, checks.Label());
                        _tip(box, checks.Label());
                        element = box;
                    }
                    element.Margin(ThicknessHelper::FromLengths(10, 0, 0, 0));
                    element.VerticalAlignment(VerticalAlignment::Center);
                    _put(row, element, 0, 3);
                }
            }

            if (_undo)
            {
                const auto undo = _across();
                if (!_undo->choice.empty() && !_undo->was.empty())
                {
                    const auto was = _text(winrt::hstring{ RS_fmt(L"LinkCard_Was", std::wstring_view{ _undo->was }) }, Tone::Quiet, 13);
                    was.VerticalAlignment(VerticalAlignment::Center);
                    was.Margin(ThicknessHelper::FromLengths(0, 0, 8, 0));
                    undo.Children().Append(was);
                }
                undo.Children().Append(_undoButton(false));
                // Taller than the row; its height must not push the text down.
                undo.Margin(ThicknessHelper::FromLengths(10, -2, 0, -2));
                _put(row, undo, 0, 5);
            }
            else if (!preview.Ask().empty())
            {
                const auto need = _across();
                need.Margin(ThicknessHelper::FromLengths(10, 0, 0, 0));
                need.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
                need.Children().Append(_icon(Glyph::Person, Tone::Need));
                const auto words = _text(preview.AskShort().empty() ? preview.Ask() : preview.AskShort(), Tone::Need, 13, true);
                words.Margin(ThicknessHelper::FromLengths(5, 1, 0, 0));
                _name(words, preview.Ask());
                need.Children().Append(words);
                _full.roomy.push_back(words);
                const auto fewer = _text(RS_(L"LinkCard_ForYou"), Tone::Need, 13, true);
                fewer.Margin(words.Margin());
                _name(fewer, preview.Ask());
                need.Children().Append(fewer);
                _full.tight.push_back(fewer);
                _tip(need, preview.Ask());
                _put(row, need, 0, 5);
            }
            if (const auto state = _inPane ? _state() : nullptr)
            {
                // Next to what it is the state of, however wide the pane is.
                Controls::Grid both;
                both.ColumnSpacing(10);
                _addColumn(both, 0, GridUnitType::Auto);
                _addColumn(both, 1, GridUnitType::Star);
                row.VerticalAlignment(VerticalAlignment::Center);
                _put(both, state, 0, 0);
                _put(both, row, 0, 1);
                _full.facts = both;
                head.Children().Append(both);
            }
            else if (row.Children().Size() > 0 || !_inPane || preview.IsPartial())
            {
                // Not in a pane when there is nothing to say: that was an empty line. What
                // is still on its way keeps its place.
                head.Children().Append(row);
            }
        }

        if (!_notice.empty())
        {
            const auto notice = _text(_notice, Tone::Need, 13);
            notice.TextWrapping(TextWrapping::Wrap);
            head.Children().Append(notice);
        }
        if (_form)
        {
            head.Children().Append(_buildForm());
        }
        return head.Children().Size() > 0 ? head : FrameworkElement{ nullptr };
    }

    int32_t LinkCard::_commentCount() const
    {
        const auto& preview = _link.preview;
        if (const auto tabs = preview ? preview.Tabs() : nullptr)
        {
            for (const auto& tab : tabs)
            {
                if (tab && tab.Kind() == Previews::HyperlinkPreviewTabKind::Comments && !tab.Pending() && tab.Comments())
                {
                    return gsl::narrow_cast<int32_t>(tab.Comments().Size());
                }
            }
        }
        for (const auto& key : { L"commentCount", L"comments", L"replyCount", L"replies" })
        {
            if (const auto value = _fieldValue(key); !value.empty())
            {
                return static_cast<int32_t>(wcstol(value.c_str(), nullptr, 10));
            }
        }
        return 0;
    }

    bool LinkCard::_isPicture() const
    {
        const auto& preview = _link.preview;
        if (_shape() != Shape::Image)
        {
            return false;
        }
        return preview.FileKind() == L"image" || (preview.FileKind().empty() && preview.File() && preview.File().TypeId() == L"image");
    }

    // The parts of what the link leads to, what it says itself first.
    std::vector<LinkCard::TabInfo> LinkCard::_tabs() const
    {
        std::vector<TabInfo> result;
        const auto& preview = _link.preview;
        if (!preview || _mode != Mode::Ready)
        {
            return result;
        }
        if (_shape() == Shape::File && preview.FileKind() == L"markdown")
        {
            result.push_back({ L"formatted", RS_(L"LinkCard_Formatted") });
            result.push_back({ L"raw", RS_(L"LinkCard_RawText") });
            return result;
        }
        if (_shape() == Shape::Page && !preview.EmbedUrl().empty() && Previews::WebEmbedHost::IsAvailable())
        {
            result.push_back({ L"details", RS_(L"LinkCard_Details") });
            result.insert(_startsWithPage() ? result.begin() : result.end(), TabInfo{ L"page", RS_(L"LinkCard_Page") });
            return result;
        }
        if (_shape() != Shape::Item)
        {
            return result;
        }

        const auto tabs = preview.Tabs();
        const auto add = [&](const Previews::HyperlinkPreviewTabKind kind) {
            if (tabs)
            {
                for (const auto& tab : tabs)
                {
                    if (tab && tab.Kind() == kind)
                    {
                        const auto count = kind == Previews::HyperlinkPreviewTabKind::Comments ? _commentCount() : 0;
                        result.push_back({ tab.Key(), tab.Label(), count });
                    }
                }
            }
        };
        add(Previews::HyperlinkPreviewTabKind::Body);
        if (!preview.EmbedUrl().empty() && Previews::WebEmbedHost::IsAvailable())
        {
            result.push_back({ L"page", RS_(L"LinkCard_Page") });
        }
        add(Previews::HyperlinkPreviewTabKind::Comments);
        result.push_back({ L"details", RS_(L"LinkCard_Details") });
        return result;
    }

    // On the user's own network, where they said yes to this very address. A page on the
    // internet comes with everything it brings along, so that takes a click on its tab.
    bool LinkCard::_startsWithPage() const
    {
        const auto page = _link.preview ? _link.preview.WebPage() : nullptr;
        return page && page.IsLocal() && _shape() == Shape::Page && !_link.preview.EmbedUrl().empty();
    }

    Previews::HyperlinkPreviewTab LinkCard::_tab(const winrt::hstring& key) const
    {
        if (const auto tabs = _link.preview ? _link.preview.Tabs() : nullptr)
        {
            for (const auto& tab : tabs)
            {
                if (tab && tab.Key() == key)
                {
                    return tab;
                }
            }
        }
        return nullptr;
    }

    FrameworkElement LinkCard::_buildTabs()
    {
        const auto below = _side == Side::Below;
        Controls::Border edge;
        edge.Height(36);
        edge.BorderBrush(_brush(Tone::Divider));
        edge.BorderThickness(ThicknessHelper::FromLengths(0, 0, 0, 1));
        // Room for the size grip, when this end of the card is the free one.
        edge.Padding(ThicknessHelper::FromLengths(6, 0, below ? 6 : 28, 0));
        const auto strip = _across();
        _name(strip, RS_(L"LinkCard_Parts"));
        edge.Child(strip);

        for (const auto& tab : _tabs())
        {
            Controls::Grid words;
            // The bold one is what takes the room, so choosing a tab moves none of them.
            const auto bold = _text(tab.label, Tone::Text, 14, true);
            bold.Opacity(0);
            Automation::AutomationProperties::SetAccessibilityView(bold, Automation::Peers::AccessibilityView::Raw);
            const auto shown = _text(tab.label, Tone::Quiet);
            shown.HorizontalAlignment(HorizontalAlignment::Center);
            words.Children().Append(bold);
            words.Children().Append(shown);
            const auto content = _across();
            content.Children().Append(words);
            if (tab.count > 0)
            {
                const auto count = _text(winrt::to_hstring(tab.count), Tone::Quiet, 12);
                count.Margin(ThicknessHelper::FromLengths(5, 3, 0, 0));
                content.Children().Append(count);
            }

            Controls::RadioButton button;
            button.Style(_style(L"LinkCardTab"));
            button.Margin(ThicknessHelper::FromLengths(strip.Children().Size() ? 2 : 0, 0, 0, 0));
            button.Content(content);
            button.IsChecked(tab.key == _tabKey);
            button.IsTabStop(tab.key == _tabKey);
            _name(button, tab.count > 0 ? tab.label + L" " + winrt::to_hstring(tab.count) : tab.label);
            _onClick(button, L"tab:" + tab.key, [key = tab.key](LinkCard& self) { self._showTab(key, false); });
            strip.Children().Append(button);
            _full.tabLabels.emplace_back(tab.key, shown);
        }
        return edge;
    }

    void LinkCard::_showTab(const winrt::hstring& key, const bool focus)
    {
        if (key != _tabKey)
        {
            if (const std::wstring asked{ key }; _tabsFailed.erase(asked))
            {
                // Coming back to it is asking again.
                _tabsAsked.erase(asked);
                _tabViews.erase(asked);
            }
            const auto text = _holdText();
            _tabKey = key;
            _pageAsked = key == L"page";
            if (_inPane)
            {
                _inPane->page = _pageAsked;
            }
            if (_pageAsked && std::exchange(_pageFailed, false))
            {
                _pageAddress = {};
                _tabViews.erase(L"page");
            }
            if (key != L"page")
            {
                _hidePage();
            }
            _fillArea();
            _layout();
            _returnToText(text);
            _waitForPointer();
        }
        if (focus)
        {
            const auto found = _parts.find(L"tab:" + std::wstring{ key });
            if (const auto control = found == _parts.end() ? nullptr : found->second.get())
            {
                control.Focus(FocusState::Keyboard);
            }
        }
    }

    // Takes out the text or the page, which are kept for the next drawing. What is in a
    // ScrollViewer has no Parent() until that was measured, and in a pane too small for a
    // card nothing is.
    void LinkCard::_emptyArea()
    {
        for (const auto& view : { std::exchange(_folding, {}), _full })
        {
            if (view.body)
            {
                view.body.Child(nullptr);
            }
            if (view.area)
            {
                view.area.Child(nullptr);
            }
        }
    }

    // The text, the picture or the page of the current tab.
    void LinkCard::_fillArea()
    {
        for (const auto& [key, label] : _full.tabLabels)
        {
            const auto current = key == _tabKey;
            label.Foreground(_brush(current ? Tone::Text : Tone::Quiet));
            label.FontWeight(current ? Windows::UI::Text::FontWeights::SemiBold() : Windows::UI::Text::FontWeights::Normal());
            const auto found = _parts.find(L"tab:" + std::wstring{ key });
            if (const auto button = found == _parts.end() ? nullptr : found->second.get().try_as<Controls::RadioButton>())
            {
                button.IsChecked(current);
                button.IsTabStop(current);
            }
        }

        _emptyArea();
        _full.body = nullptr;
        _full.picture = nullptr;
        const auto problem = _mode == Mode::Failed || _mode == Mode::SignedOut;
        if (const auto view = _inPane && !problem ? _fileView() : nullptr)
        {
            _full.area.Child(view);
            return;
        }
        if (_isPicture() && !problem && !_inPane)
        {
            _full.picture = _buildPictureBox().as<Controls::Border>();
            _full.area.Child(_full.picture);
            return;
        }
        if (_mode == Mode::Ready && _tabKey == L"page" && !_pageFailed)
        {
            if (!_pageElement)
            {
                _pageElement = Controls::Grid{};
            }
            _detach(_pageElement);
            _full.area.Child(_pageElement);
            return;
        }

        FrameworkElement view{ nullptr };
        if (_mode != Mode::Ready)
        {
            view = _buildSay();
        }
        else
        {
            const std::wstring key{ _tabKey };
            const auto kept = _tabViews.find(key);
            view = kept == _tabViews.end() ? nullptr : kept->second;
            if (!view)
            {
                view = _bodyFor(_tabKey);
                UI::HiddenText::Apply(view);
                if (!_isLink())
                {
                    _tabViews.insert_or_assign(key, view);
                }
            }
            _detach(view);
        }

        Controls::Border body;
        // Its text takes the keyboard when words are selected, unlike what is around it. Without
        // that, the Ctrl+C that should copy them stops what runs in the shell.
        body.AllowFocusOnInteraction(true);
        body.Child(view);
        _full.body = body;
        // Lines as they were written. In a pane they can be read to their end.
        const auto wide = _inPane && _tabKey == L"raw";
        if (_inPane)
        {
            body.HorizontalAlignment(HorizontalAlignment::Left);
            if (!wide)
            {
                _full.readable.push_back(body);
            }
        }
        Controls::ScrollViewer scroll;
        scroll.HorizontalScrollMode(wide ? Controls::ScrollMode::Auto : Controls::ScrollMode::Disabled);
        scroll.HorizontalScrollBarVisibility(wide ? Controls::ScrollBarVisibility::Auto : Controls::ScrollBarVisibility::Disabled);
        scroll.VerticalScrollBarVisibility(Controls::ScrollBarVisibility::Auto);
        scroll.AllowFocusOnInteraction(static_cast<bool>(_inPane));
        scroll.IsTabStop(true);
        scroll.UseSystemFocusVisuals(true);
        scroll.FocusVisualPrimaryBrush(_brush(Tone::Text));
        scroll.FocusVisualSecondaryThickness({});
        scroll.FocusVisualMargin(ThicknessHelper::FromUniformLength(1));
        scroll.Content(body);
        _name(scroll, RS_(L"LinkCard_PreviewText"));
        _remember(scroll, L"text");
        Controls::Grid layers;
        layers.Children().Append(scroll);
        layers.Children().Append(_fade(scroll, body));
        _full.area.Child(layers);
    }

    // The last line fades where there is more of the text under it, and is not cut in two.
    FrameworkElement LinkCard::_fade(const Controls::ScrollViewer& scroll, const FrameworkElement& body)
    {
        static constexpr auto Tall = 24.0;
        Controls::Border fade;
        fade.Height(Tall);
        // The scroll bar stays whole.
        fade.Margin(ThicknessHelper::FromLengths(0, 0, 12, 0));
        fade.VerticalAlignment(VerticalAlignment::Bottom);
        fade.IsHitTestVisible(false);
        fade.Opacity(0);
        const auto surface = _brush(Tone::Surface).try_as<Media::SolidColorBrush>();
        if (!surface || Windows::UI::ViewManagement::AccessibilitySettings{}.HighContrast())
        {
            return fade;
        }
        auto color = surface.Color();
        Media::LinearGradientBrush brush;
        brush.StartPoint({ 0, 0 });
        brush.EndPoint({ 0, 1 });
        for (const auto& [at, alpha] : std::array<std::pair<double, uint8_t>, 2>{ { { 0.0, uint8_t{ 0 } }, { 1.0, uint8_t{ 255 } } } })
        {
            Media::GradientStop stop;
            color.A = alpha;
            stop.Color(color);
            stop.Offset(at);
            brush.GradientStops().Append(stop);
        }
        fade.Background(brush);

        // The fade itself is not held weakly: XAML lets go of the outer half of an element that
        // nobody else keeps, and a weak reference to that is empty with the element on screen.
        const auto update = [weakScroll = winrt::make_weak(scroll), weakBody = winrt::make_weak(body), fade]() {
            const auto from = weakScroll.get();
            const auto text = weakBody.get();
            if (from && text)
            {
                fade.Opacity(std::clamp((text.ActualHeight() - from.ActualHeight() - from.VerticalOffset()) / Tall, 0.0, 1.0));
            }
        };
        scroll.ViewChanged(Guarded([update](auto&&, auto&&) { update(); }));
        // ScrollableHeight tells nobody when it changes.
        scroll.SizeChanged(Guarded([update](auto&&, auto&&) { update(); }));
        body.SizeChanged(Guarded([update](auto&&, auto&&) { update(); }));
        return fade;
    }

    FrameworkElement LinkCard::_wait(const winrt::hstring& text, const bool bars)
    {
        Controls::StackPanel panel;
        const auto line = _across();
        line.Children().Append(_ring(text));
        const auto words = _text(text, Tone::Text, 14, true);
        words.Margin(ThicknessHelper::FromLengths(8, 0, 0, 0));
        line.Children().Append(words);
        panel.Children().Append(line);
        if (bars)
        {
            auto gap = 16.0;
            for (const auto percent : { 92.0, 84.0, 60.0 })
            {
                const auto bar = _bar(percent);
                bar.Margin(ThicknessHelper::FromLengths(0, std::exchange(gap, 10.0), 0, 0));
                panel.Children().Append(bar);
            }
        }
        return panel;
    }

    FrameworkElement LinkCard::_sayText(const winrt::hstring& text)
    {
        const auto block = _text(text, Tone::Quiet);
        block.TextWrapping(TextWrapping::Wrap);
        block.MaxWidth(440);
        block.HorizontalAlignment(HorizontalAlignment::Left);
        return block;
    }

    // What is said instead of the text. The first line already has the news itself.
    FrameworkElement LinkCard::_buildSay()
    {
        const auto& preview = _link.preview;
        const auto service = _service();
        if (_mode == Mode::Loading)
        {
            return _wait(service.empty() || _isFile() ? RS_(L"LinkCard_GettingDetails") : winrt::hstring{ RS_fmt(L"LinkCard_GettingDetailsFrom", std::wstring_view{ service }) }, true);
        }

        Controls::StackPanel panel;
        panel.Spacing(12);
        const auto kind = preview.ErrorKind();
        if (_mode == Mode::SignedOut)
        {
            panel.Children().Append(_sayText(kind == Previews::HyperlinkErrorKind::SignedOut ? RS_(L"LinkCard_SignedOutText") :
                                              kind == Previews::HyperlinkErrorKind::NoAccess  ? RS_(L"LinkCard_NoAccessText") :
                                                                                                RS_(L"LinkCard_NotConfiguredText")));
            const auto settings = _button(L"LinkCardButton", L"settings", Glyph::Settings, winrt::hstring{ RS_fmt(L"LinkCard_OpenServiceSettings", std::wstring_view{ service }) }, {}, [](LinkCard& self) {
                self._host.provider.OpenSettingsPage(self._link.preview.IntegrationId());
                self._requestClose(false);
            });
            panel.Children().Append(settings.button);
            return panel;
        }

        if (_isFile())
        {
            // Its first line still has the name of the file.
            // A grid, not a row: a row gives the words all the width they ask for, and the
            // card then cuts them off.
            Controls::Grid line;
            _addColumn(line, 0, GridUnitType::Auto);
            _addColumn(line, 1, GridUnitType::Star);
            const auto sign = _icon(Glyph::Warn, Tone::Need);
            sign.VerticalAlignment(VerticalAlignment::Top);
            sign.Margin(ThicknessHelper::FromLengths(0, 2, 0, 0));
            _put(line, sign, 0, 0);
            const auto words = _text(_problem(), Tone::Text, 14, true);
            words.TextWrapping(TextWrapping::Wrap);
            words.MaxLines(0);
            words.Margin(ThicknessHelper::FromLengths(8, 0, 0, 0));
            _put(line, words, 0, 1);
            panel.Children().Append(line);
        }
        else
        {
            panel.Children().Append(_sayText(kind == Previews::HyperlinkErrorKind::NotFound    ? RS_(L"LinkCard_NotFoundText") :
                                              kind == Previews::HyperlinkErrorKind::RateLimited ? RS_(L"LinkCard_LimitText") :
                                                                                                  RS_(L"LinkCard_FailedText")));
        }
        if (kind != Previews::HyperlinkErrorKind::NotFound && !_refused())
        {
            panel.Children().Append(_button(L"LinkCardButton", L"retry", Glyph::Retry, RS_(L"LinkCard_TryAgain"), {}, [](LinkCard& self) { self._fetchPreview(true); }).button);
        }
        return panel;
    }

    FrameworkElement LinkCard::_buildPictureBox()
    {
        Controls::Border box;
        box.Background(_brush(Tone::Band));
        if (_pictureFailed)
        {
            Controls::StackPanel panel;
            panel.Spacing(8);
            panel.VerticalAlignment(VerticalAlignment::Center);
            panel.HorizontalAlignment(HorizontalAlignment::Center);
            const auto line = _across();
            line.Children().Append(_icon(Glyph::Warn, Tone::Text));
            const auto words = _text(RS_(L"LinkCard_PictureUnreadable"), Tone::Text, 14, true);
            words.Margin(ThicknessHelper::FromLengths(8, 0, 0, 0));
            line.Children().Append(words);
            panel.Children().Append(line);
            panel.Children().Append(_sayText(RS_(L"LinkCard_PictureDamaged")));
            box.Padding(ThicknessHelper::FromUniformLength(16));
            box.Child(panel);
        }
        else if (!_picture)
        {
            const auto wait = _wait(RS_(L"LinkCard_LoadingPicture"), false);
            wait.VerticalAlignment(VerticalAlignment::Center);
            wait.HorizontalAlignment(HorizontalAlignment::Center);
            box.Padding(ThicknessHelper::FromUniformLength(16));
            box.Child(wait);
        }
        else
        {
            Controls::Image image;
            image.Source(_picture);
            image.Stretch(Media::Stretch::Uniform);
            // Not a stop for Tab: the name in the first line does the same.
            const auto link = _linkButton(L"picture", image, _openTip(), _openTip(), [](LinkCard& self) { self._openLink(); });
            link.HorizontalAlignment(HorizontalAlignment::Stretch);
            link.VerticalAlignment(VerticalAlignment::Stretch);
            link.IsTabStop(false);
            box.Child(link);
        }
        return box;
    }

    // Text a service or a person wrote. Its links ask before they open, like any other.
    FrameworkElement LinkCard::_prose(const winrt::hstring& text, const winrt::hstring& format)
    {
        const auto settings = _host.settings();
        if (format == L"markdown" && !text.empty())
        {
            try
            {
                const auto base = _link.preview ? _link.preview.ResolvedUri() : winrt::hstring{};
                const auto view = winrt::Microsoft::Terminal::UI::Markdown::Builder::ConvertFromService(text, base, _link.preview ? _link.preview.IntegrationId() : winrt::hstring{});
                HyperlinkPreviewHelpers::AttachLinkTooltips(view, _host.provider, settings, !_inPane, _host.depth, _host.window);
                view.IsTextSelectionEnabled(!_sample);
                return view;
            }
            CATCH_LOG();
        }
        const auto view = _isSlack() ? HyperlinkPreviewHelpers::CreateSlackView(text, _host.provider, settings, !_inPane, _host.depth, _host.window) :
                                       HyperlinkPreviewHelpers::CreateTextView(text, _host.provider, settings, !_inPane, _host.depth, _host.window);
        view.IsTextSelectionEnabled(true);
        return view;
    }

    FrameworkElement LinkCard::_bodyFor(const winrt::hstring& key)
    {
        const auto& preview = _link.preview;
        const auto shape = _shape();
        if (shape == Shape::Link)
        {
            return _linkBody();
        }
        if (shape == Shape::Message)
        {
            return _message();
        }
        if (key == L"page")
        {
            return _sayText(RS_(L"LinkCard_PageFailed"));
        }
        if (shape == Shape::Page)
        {
            return _webPage();
        }
        if (key == L"formatted" || key == L"raw")
        {
            const auto sections = preview.FileSections();
            if (sections && sections.Size() > 0)
            {
                // The rest is for the pane, and what is too much for that is for its app.
                const size_t most = _inPane ? 262144 : 65536;
                std::wstring source{ sections.GetAt(0).Body() };
                const auto cut = source.size() > most;
                source.resize(std::min(source.size(), most));
                Controls::StackPanel panel;
                panel.Spacing(8);
                if (cut)
                {
                    panel.Children().Append(_sayText(_inPane ? RS_(L"LinkCard_ShortenedInPane") : RS_(L"LinkCard_Shortened")));
                }
                if (preview.WebPage() && key == L"formatted")
                {
                    // Written by whoever has the address: its pictures are not fetched, and
                    // its links lead from there.
                    const auto view = winrt::Microsoft::Terminal::UI::Markdown::Builder::Preview(winrt::hstring{ source }, preview.ResolvedUri(), false);
                    HyperlinkPreviewHelpers::AttachLinkTooltips(view, _host.provider, _host.settings(), !_inPane, _host.depth, _host.window);
                    panel.Children().Append(view);
                    return panel;
                }
                try
                {
                    panel.Children().Append(winrt::Microsoft::Terminal::UI::Markdown::Builder::Preview(winrt::hstring{ source }, preview.FilePath(), key == L"raw"));
                }
                catch (...)
                {
                    panel.Children().Append(winrt::Microsoft::Terminal::UI::Markdown::Builder::Highlight(winrt::hstring{ source }, L"markdown"));
                }
                return panel;
            }
        }
        if (_isFile())
        {
            if (const auto view = Previews::HyperlinkPreviewHelpers::CreateFileView(preview, true))
            {
                // It brings a scroller of its own, for places that have none.
                if (const auto panel = view.try_as<Controls::Panel>(); panel && panel.Children().Size() > 0)
                {
                    if (const auto scroll = panel.Children().GetAt(panel.Children().Size() - 1).try_as<Controls::ScrollViewer>())
                    {
                        scroll.MaxHeight(std::numeric_limits<double>::infinity());
                        scroll.VerticalScrollMode(Controls::ScrollMode::Disabled);
                        scroll.VerticalScrollBarVisibility(Controls::ScrollBarVisibility::Disabled);
                    }
                }
                // A picture, or the page of a PDF, arrives when the card is already there, and
                // the card has to grow for it.
                view.SizeChanged(Guarded([weakThis = get_weak()](auto&&, const SizeChangedEventArgs& e) {
                    if (const auto self = weakThis.get(); self && !self->_inPane && std::abs(e.NewSize().Height - e.PreviousSize().Height) >= 1)
                    {
                        self->_later([](LinkCard& card) { card._layout(); });
                    }
                }));
                return view;
            }
            return _details();
        }
        if (const auto tab = _tab(key))
        {
            if (_tabsFailed.contains(std::wstring{ key }))
            {
                // Not that it is empty: there was no answer.
                return _sayText(RS_(L"LinkCard_TabFailed"));
            }
            if (tab.Pending())
            {
                _fetchTab(key);
                return _wait(RS_(L"LinkCard_GettingDetails"), true);
            }
            return tab.Kind() == Previews::HyperlinkPreviewTabKind::Comments ? _comments(tab, false) : _prose(tab.Body(), tab.Format());
        }
        return _details();
    }

    safe_void_coroutine LinkCard::_fetchTab(winrt::hstring key)
    {
        // The rest of the preview is on its way, and may well have it.
        if (_link.preview.IsPartial() || !_tabsAsked.emplace(key).second)
        {
            co_return;
        }
        const auto weakThis{ get_weak() };
        const auto provider{ _host.provider };
        const auto dispatcher{ Dispatcher() };
        const auto generation = _generation;

        Previews::HyperlinkPreviewTab tab{ nullptr };
        try
        {
            tab = co_await provider.GetTabAsync(_link.uri, _link.settings.integration, key);
        }
        CATCH_LOG();

        co_await winrt::resume_foreground(dispatcher);
        const auto self = weakThis.get();
        if (!self || self->_closed || self->_generation != generation)
        {
            co_return;
        }
        if (!tab)
        {
            self->_tabsFailed.emplace(key);
        }
        else if (const auto tabs = self->_link.preview.Tabs())
        {
            tab.Pending(false);
            for (uint32_t i = 0; i < tabs.Size(); ++i)
            {
                if (tabs.GetAt(i) && tabs.GetAt(i).Key() == key)
                {
                    tab.Label(tab.Label().empty() ? tabs.GetAt(i).Label() : tab.Label());
                    tabs.SetAt(i, tab);
                }
            }
        }
        self->_tabViews.erase(std::wstring{ key });
        if (self->_shape() == Shape::Message)
        {
            self->_tabViews.clear();
        }
        if (self->_open)
        {
            self->_drawArrived();
        }
    }

    // The message, and what was said to it.
    FrameworkElement LinkCard::_message()
    {
        const auto& preview = _link.preview;
        Controls::StackPanel panel;
        const auto tabs = preview.Tabs();

        // The title is without the signs Slack writes bold text with.
        auto text = _isSlack() && !preview.CopyText().empty() ? preview.CopyText() : preview.Title();
        winrt::hstring format;
        if (tabs)
        {
            for (const auto& tab : tabs)
            {
                if (tab && tab.Kind() == Previews::HyperlinkPreviewTabKind::Body && !tab.Body().empty())
                {
                    text = tab.Body();
                    format = tab.Format();
                    break;
                }
            }
        }
        panel.Children().Append(_prose(text, format));

        if (tabs)
        {
            for (const auto& tab : tabs)
            {
                if (!tab || tab.Kind() != Previews::HyperlinkPreviewTabKind::Comments)
                {
                    continue;
                }
                if (_tabsFailed.contains(std::wstring{ tab.Key() }))
                {
                    const auto failed = _sayText(RS_(L"LinkCard_RepliesFailed"));
                    failed.Margin(ThicknessHelper::FromLengths(0, 16, 0, 0));
                    panel.Children().Append(failed);
                }
                else if (tab.Pending())
                {
                    if (_commentCount() == 0)
                    {
                        // Nothing says there are replies. Asked for all the same, and
                        // shown when there are.
                        _fetchTab(tab.Key());
                        continue;
                    }
                    _fetchTab(tab.Key());
                    const auto wait = _wait(RS_(L"LinkCard_GettingReplies"), true);
                    wait.Margin(ThicknessHelper::FromLengths(0, 16, 0, 0));
                    panel.Children().Append(wait);
                }
                else if (tab.Kind() == Previews::HyperlinkPreviewTabKind::Comments && tab.Comments() && tab.Comments().Size() > 0)
                {
                    panel.Children().Append(_comments(tab, true));
                }
            }
        }
        return panel;
    }

    FrameworkElement LinkCard::_comments(const Previews::HyperlinkPreviewTab& tab, const bool heading)
    {
        Controls::StackPanel list;
        const auto comments = tab.Comments();
        const auto count = comments ? comments.Size() : 0;
        if (count == 0)
        {
            list.Children().Append(_sayText(tab.Body().empty() ? RS_(L"LinkCard_NoComments") : tab.Body()));
            return list;
        }

        if (heading)
        {
            Controls::Border edge;
            edge.BorderBrush(_brush(Tone::Divider));
            edge.BorderThickness(ThicknessHelper::FromLengths(0, 1, 0, 0));
            edge.Margin(ThicknessHelper::FromLengths(0, 16, 0, 10));
            edge.Padding(ThicknessHelper::FromLengths(0, 12, 0, 0));
            edge.Child(_text(count == 1 ? RS_(L"LinkCard_OneReply") : winrt::hstring{ RS_fmt(L"LinkCard_Replies", count) }, Tone::Text, 13, true));
            list.Children().Append(edge);
        }

        auto first = true;
        for (const auto& comment : comments)
        {
            if (!comment)
            {
                continue;
            }
            Controls::Grid entry;
            entry.ColumnSpacing(10);
            entry.Margin(ThicknessHelper::FromLengths(0, std::exchange(first, false) ? 0 : 14, 0, 0));
            _addColumn(entry, 24, GridUnitType::Pixel);
            _addColumn(entry, 1, GridUnitType::Star);
            const auto avatar = _avatar(comment.Author(), comment.AvatarUri(), 24);
            avatar.VerticalAlignment(VerticalAlignment::Top);
            _put(entry, avatar, 0, 0);

            Controls::StackPanel text;
            Controls::Grid by;
            by.ColumnSpacing(8);
            _addColumn(by, 0, GridUnitType::Auto);
            _addColumn(by, 1, GridUnitType::Star);
            const auto author = _text(comment.Author(), Tone::Text, 13, true);
            author.MaxWidth(260);
            _put(by, author, 0, 0);
            const auto when = comment.When();
            if (const auto time = when ? _ago(when.Value()) : comment.Time(); !time.empty())
            {
                const auto block = _text(time, Tone::Quiet, 13);
                auto tip = when ? _exact(when.Value()) : winrt::hstring{};
                if (_isWeb(comment.LinkUri()))
                {
                    tip = tip.empty() ? _openTip() : tip + L"\n" + _openTip();
                }
                _put(by, _addressLink(L"comment:" + comment.LinkUri(), block, comment.LinkUri(), tip), 0, 1);
            }
            text.Children().Append(by);
            text.Children().Append(_prose(comment.Body(), tab.Format()));
            _put(entry, text, 0, 1);
            list.Children().Append(entry);
        }
        return list;
    }

    // What the page says about itself. Its picture was fetched under the same rules as
    // the page, and arrives as bytes: XAML never gets an address that a page wrote.
    FrameworkElement LinkCard::_webPage()
    {
        const auto page = _link.preview.WebPage();
        Controls::StackPanel panel;
        _webBody = panel;
        _webPicture = nullptr;
        if (page && page.Picture() && page.Picture().Length() > 0)
        {
            Controls::Border frame;
            frame.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
            Controls::Image image;
            image.Stretch(Media::Stretch::UniformToFill);
            image.HorizontalAlignment(HorizontalAlignment::Center);
            image.VerticalAlignment(VerticalAlignment::Center);
            image.Source(_imageFromBytes(page.Picture(), 720));
            frame.Child(image);
            _webPicture = frame;
            panel.Children().Append(frame);
        }
        if (page && !page.Description().empty())
        {
            const auto text = _text(page.Description(), Tone::Text);
            text.TextWrapping(TextWrapping::Wrap);
            text.IsTextSelectionEnabled(true);
            text.Margin(ThicknessHelper::FromLengths(0, 0, 0, 14));
            panel.Children().Append(text);
        }
        panel.Children().Append(_fields({}, true));
        return panel;
    }

    // In a low card the words come first, and the picture waits under them.
    void LinkCard::_arrangeWebPage()
    {
        if (_shape() != Shape::Page || !_webBody || !_webPicture)
        {
            return;
        }
        const auto low = _height < 296;
        const auto children = _webBody.Children();
        uint32_t index = 0;
        if (children.IndexOf(_webPicture, index))
        {
            const auto wanted = low ? children.Size() - 1 : 0u;
            if (index != wanted)
            {
                children.Move(index, wanted);
            }
        }
        _webPicture.Margin(low ? ThicknessHelper::FromLengths(0, 12, 0, 0) : ThicknessHelper::FromLengths(0, 0, 0, 12));
    }

    FrameworkElement LinkCard::_value(const Previews::HyperlinkPreviewField& field)
    {
        const auto value = field.When() ? _ago(field.When().Value()) : field.Value();
        const auto text = _valueText(field.Label(), value, Tone::Text);
        text.TextWrapping(TextWrapping::Wrap);
        FrameworkElement element = text;
        if (_isWeb(field.LinkUri()) && _inPane && !field.When())
        {
            // Where it leads can be looked at from here, as with a link in the text.
            const auto name = UI::HiddenText::Real(text);
            const auto link = _linkButton(L"detail:" + field.Key() + value, text, {}, {}, [](LinkCard&) {});
            UI::HiddenText::Label(link, field.Label());
            _name(link, name);
            link.NavigateUri(WF::Uri{ field.LinkUri() });
            // This also opens it when it is clicked.
            HyperlinkPreviewHelpers::AttachLinkTooltips(link, _host.provider, _host.settings(), false, _host.depth, _host.window);
            element = link;
        }
        else if (_isWeb(field.LinkUri()))
        {
            element = _addressLink(L"detail:" + field.Key() + value, text, field.LinkUri(), field.When() ? _exact(field.When().Value()) : winrt::hstring{}, field.Label());
        }
        else
        {
            text.IsTextSelectionEnabled(true);
            if (field.When())
            {
                _tip(text, _exact(field.When().Value()));
            }
        }

        // The colour or picture a service gives a value: a priority, a build.
        FrameworkElement mark{ nullptr };
        if (!field.IconUri().empty())
        {
            if (const auto source = _imageFromUri(field.IconUri()))
            {
                mark = _bitmap(source, 14, 14);
            }
        }
        else if (field.Kind() == Previews::HyperlinkPreviewFieldKind::Badge && !field.Color().empty())
        {
            Shapes::Ellipse dot;
            dot.Width(8);
            dot.Height(8);
            dot.Fill(Previews::HyperlinkPreviewHelpers::BadgeBrush(field.Color()));
            mark = dot;
        }
        if (!mark)
        {
            return element;
        }
        Controls::Grid both;
        both.ColumnSpacing(6);
        _addColumn(both, 0, GridUnitType::Auto);
        _addColumn(both, 1, GridUnitType::Star);
        // Beside the first line, also when there are more.
        mark.VerticalAlignment(VerticalAlignment::Top);
        mark.Margin(ThicknessHelper::FromLengths(0, (18 - mark.Height()) / 2, 0, 0));
        _put(both, mark, 0, 0);
        _put(both, element, 0, 1);
        return both;
    }

    // Labels in one column and values in the other.
    FrameworkElement LinkCard::_fields(const std::vector<Previews::HyperlinkPreviewField>& fields, const bool address)
    {
        Controls::Grid grid;
        grid.ColumnSpacing(14);
        grid.RowSpacing(4);
        _addColumn(grid, 0, GridUnitType::Auto);
        _addColumn(grid, 1, GridUnitType::Star);
        grid.ColumnDefinitions().GetAt(0).MinWidth(76);
        auto row = 0;
        const auto add = [&](const winrt::hstring& label, const FrameworkElement& value) {
            _addRow(grid, 0, GridUnitType::Auto);
            _put(grid, _text(label, Tone::Quiet, 13), row, 0);
            _put(grid, value, row, 1);
            ++row;
        };
        for (const auto& field : fields)
        {
            add(field.Label(), _value(field));
        }
        if (address)
        {
            const auto text = _addressText(_isPath() && _link.preview.File() ? _link.preview.File().Path() : _address());
            text.FontSize(13);
            text.LineHeight(18);
            text.MaxLines(0);
            text.IsTextSelectionEnabled(true);
            add(_isPath() ? RS_(L"LinkCard_Path") : RS_(L"LinkCard_Address"), text);
        }
        return grid;
    }

    // Everything else that is known, in the groups the service puts it in. A group of one
    // is no group: it joins the rest at the bottom, with the address.
    FrameworkElement LinkCard::_details()
    {
        struct Group
        {
            winrt::hstring key;
            winrt::hstring label;
            std::vector<Previews::HyperlinkPreviewField> fields;
        };
        std::vector<Group> groups;
        const auto& preview = _link.preview;
        const auto source = preview.Fields() && preview.Fields().Size() > 0 ? preview.Fields() : preview.AllFields();
        if (source)
        {
            for (const auto& field : source)
            {
                if (!field || field.Value().empty() || field.IsTitle() || field.OnFirstLine() || field.Key() == L"address")
                {
                    continue;
                }
                if (const auto known = _field(field.Key()); known && known.OnFirstLine() && field.Value() == preview.State())
                {
                    // It is above the tabs already, in its colour.
                    continue;
                }
                auto group = std::find_if(groups.begin(), groups.end(), [&](const auto& g) { return g.key == field.Group(); });
                if (group == groups.end())
                {
                    group = groups.insert(groups.end(), Group{ field.Group(), field.GroupLabel(), {} });
                }
                group->fields.push_back(field);
            }
        }

        Controls::Grid grid;
        grid.ColumnSpacing(24);
        grid.RowSpacing(14);
        _groups = grid;
        _sections.clear();
        _lists.clear();
        const auto list = [&](const std::vector<Previews::HyperlinkPreviewField>& fields, const bool address) {
            const auto made = _fields(fields, address);
            _lists.push_back(made.as<Controls::Grid>());
            return made;
        };
        std::vector<Previews::HyperlinkPreviewField> loose;
        for (const auto& group : groups)
        {
            if (group.label.empty() || group.fields.size() < 2)
            {
                loose.insert(loose.end(), group.fields.begin(), group.fields.end());
                continue;
            }
            Controls::StackPanel section;
            section.Spacing(6);
            const auto heading = _text(group.label, Tone::Text, 13, true);
            Automation::AutomationProperties::SetHeadingLevel(heading, Automation::Peers::AutomationHeadingLevel::Level3);
            section.Children().Append(heading);
            section.Children().Append(list(group.fields, false));
            _sections.push_back(section);
            grid.Children().Append(section);
        }

        Controls::Border rest;
        if (!_sections.empty())
        {
            rest.BorderBrush(_brush(Tone::Divider));
            rest.BorderThickness(ThicknessHelper::FromLengths(0, 1, 0, 0));
            rest.Padding(ThicknessHelper::FromLengths(0, 12, 0, 0));
        }
        rest.Child(list(loose, true));
        _loose = rest;
        grid.Children().Append(rest);
        return grid;
    }

    // The part of the layout that depends on how wide the full card is.
    void LinkCard::_layoutFull(const double width)
    {
        const auto look = FullLookFor(width);
        const auto show = [](const FrameworkElement& element, const bool visible) {
            element.Visibility(visible ? Visibility::Visible : Visibility::Collapsed);
        };
        if (_full.owner)
        {
            show(_full.owner, look.owner);
        }
        for (const auto& element : _full.roomy)
        {
            show(element, look.roomy);
        }
        for (const auto& element : _full.tight)
        {
            show(element, !look.roomy);
        }
        if (_full.facts)
        {
            // Its number stays, however little room there is. Before that goes where it
            // belongs, then who wrote it, then when, then the words next to a sign
            // and the sign.
            for (const auto& element : _full.yielding)
            {
                show(element, true);
            }
            for (const auto& element : _full.tight)
            {
                show(element.Parent().as<FrameworkElement>(), true);
            }
            _full.crumbColumn.MaxWidth(std::numeric_limits<double>::infinity());
            _full.crumb.InvalidateMeasure();
            if (_full.place)
            {
                show(_full.place, true);
                _full.place.InvalidateMeasure();
                _full.place.Measure(NoLimit);
            }
            _full.facts.Measure(NoLimit);
            auto missing = _full.facts.DesiredSize().Width - (_textWidth(width) - 28);
            if (_full.place)
            {
                // Whole or not at all: the start of a parent's number reads like the number.
                const auto room = _full.place.DesiredSize().Width;
                const auto fits = missing <= 0;
                show(_full.place, fits);
                missing -= fits ? 0 : room;
            }
            for (const auto& element : _full.yielding)
            {
                if (missing > 0)
                {
                    missing -= element.DesiredSize().Width;
                    show(element, false);
                }
            }
            for (const auto& element : _full.tight)
            {
                if (missing > 0 && !look.roomy)
                {
                    missing -= element.DesiredSize().Width;
                    show(element, false);
                    show(element.Parent().as<FrameworkElement>(), missing <= 0);
                }
            }
            _full.facts.InvalidateMeasure();
        }
        if (_full.crumb)
        {
            // As wide as its words, and the first to give way when that is too much.
            _full.crumb.InvalidateMeasure();
            _full.crumb.Measure(NoLimit);
            _full.crumbColumn.MaxWidth(std::ceil(_full.crumb.DesiredSize().Width) + 1);
            _full.crumb.InvalidateMeasure();
        }

        const auto text = _textWidth(width);
        if (_groups && _tabViews.contains(std::wstring{ _tabKey }) && _loose)
        {
            // The values of one group start where those of the next do.
            auto labels = 76.0;
            for (const auto& list : _lists)
            {
                for (const auto& child : list.Children())
                {
                    if (Controls::Grid::GetColumn(child.as<FrameworkElement>()) == 0)
                    {
                        child.Measure(NoLimit);
                        labels = std::max(labels, std::ceil(static_cast<double>(child.DesiredSize().Width)));
                        child.InvalidateMeasure();
                    }
                }
            }
            for (const auto& list : _lists)
            {
                list.ColumnDefinitions().GetAt(0).MinWidth(labels);
            }
            std::vector<double> widths;
            for (const auto& section : _sections)
            {
                section.InvalidateMeasure();
                section.Measure(NoLimit);
                widths.push_back(section.DesiredSize().Width);
                section.InvalidateMeasure();
            }
            const auto columns = GroupColumns(widths, text - 28, _groups.ColumnSpacing());
            _groups.ColumnDefinitions().Clear();
            _groups.RowDefinitions().Clear();
            for (auto i = 0; i < columns; ++i)
            {
                _addColumn(_groups, 1, GridUnitType::Star);
            }
            const auto rows = (gsl::narrow_cast<int32_t>(_sections.size()) + columns - 1) / columns;
            for (auto i = 0; i <= rows; ++i)
            {
                _addRow(_groups, 0, GridUnitType::Auto);
            }
            for (size_t i = 0; i < _sections.size(); ++i)
            {
                Controls::Grid::SetRow(_sections[i], static_cast<int32_t>(i) / columns);
                Controls::Grid::SetColumn(_sections[i], static_cast<int32_t>(i) % columns);
            }
            Controls::Grid::SetRow(_loose, rows);
            Controls::Grid::SetColumnSpan(_loose, columns);
        }
        if (_webPicture)
        {
            _webPicture.Height(Length(std::round((text - 28) * 17 / 40)));
        }

        // The actions of a rule that do not fit wait under More.
        if (_full.foot)
        {
            auto room = width - 12 - 32 - 20 - 2;
            for (const auto& child : _full.foot.Children())
            {
                child.Visibility(Visibility::Visible);
                child.Measure(NoLimit);
                const auto needed = child.DesiredSize().Width + 2;
                const auto custom = std::any_of(_full.custom.begin(), _full.custom.end(), [&](const auto& action) { return action.second == child; });
                if (custom && needed > room)
                {
                    child.Visibility(Visibility::Collapsed);
                    room = 0;
                    continue;
                }
                room -= needed;
            }
        }
    }

    void LinkCard::_showPage()
    {
        const auto url = _link.preview ? _link.preview.EmbedUrl() : winrt::hstring{};
        if (url.empty() || !_pageElement)
        {
            return;
        }
        _pageShown = true;
        UpdateLayout();
        // The page takes its theme from its address as well as from the colour scheme
        // the host reports. Both say the same.
        const auto isWeb = static_cast<bool>(_link.preview.WebPage());
        std::wstring address{ url };
        if (!isWeb)
        {
            address += address.find(L'?') == std::wstring::npos ? L'?' : L'&';
            address += _isDark() ? L"theme=dark" : L"theme=light";
        }
        if (_pageHost && _pageIsWeb != isWeb)
        {
            // What an integration may do, a web page may not.
            _pageHost.Close();
            _pageHost = nullptr;
        }
        if (!_pageHost || _pageAddress != address)
        {
            // Until there is something to be seen: the browser takes a moment to start.
            const auto wait = _wait(RS_(L"LinkCard_LoadingPage"), false);
            wait.HorizontalAlignment(HorizontalAlignment::Center);
            wait.VerticalAlignment(VerticalAlignment::Center);
            _pageElement.Children().Clear();
            _pageElement.Children().Append(wait);
            _pageAddress = address;
        }
        if (!_pageHost)
        {
            _pageIsWeb = isWeb;
            _pageHost = Previews::WebEmbedHost{ _pageElement, _host.window };
            _pageHost.IsWebPage(isWeb);
            _pageHost.PageShown(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get(); self && self->_pageElement)
                {
                    self->_pageElement.Children().Clear();
                }
            }));
            _pageHost.PageFailed(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get(); self && !self->_closed)
                {
                    self->_hidePage();
                    self->_pageFailed = true;
                    self->_pageAddress = {};
                    if (self->_open && self->_tabKey == L"page")
                    {
                        self->_drawArrived();
                    }
                }
            }));
            _pageHost.OpenLinkRequested(Guarded([weakThis = get_weak()](auto&&, const winrt::hstring& target) {
                if (const auto self = weakThis.get(); self && !self->_closed)
                {
                    self->_host.open(target);
                    if (!self->_pinned)
                    {
                        self->_requestClose(false);
                    }
                }
            }));
            _pageHost.EscapePressed(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get(); self && !self->_closed)
                {
                    self->_inPane ? self->_leavePage() : self->_requestClose(true);
                }
            }));
        }
        _pageHost.Show(winrt::hstring{ address }, _isDark());
    }

    void LinkCard::_hidePage()
    {
        if (_pageHost && _pageShown)
        {
            _pageHost.Hide();
        }
        _pageShown = false;
    }

    FrameworkElement LinkCard::_buildFoot()
    {
        const auto below = _side == Side::Below;
        const auto isFile = _isPath();
        const auto& settings = _link.settings;

        Controls::Grid foot;
        foot.Height(44);
        foot.Background(_brush(Tone::Band));
        foot.BorderBrush(_brush(Tone::Divider));
        foot.BorderThickness(ThicknessHelper::FromLengths(0, 1, 0, below ? 0 : 1));
        const auto growsLeft = _sample || _inPane ? false : _anchored ? _anchored->anchor.growsLeft : StartOf(_at.link, _at.pointer) > _at.pane.width * 0.62;
        // The size grip is in the corner next to it.
        foot.Padding(_inPane ? ThicknessHelper::FromLengths(6, 5, 6, 0) : ThicknessHelper::FromLengths(below && growsLeft ? 26 : 6, 5, below && !growsLeft ? 26 : 6, 0));
        _addColumn(foot, 1, GridUnitType::Star);
        _addColumn(foot, 0, GridUnitType::Auto);

        const auto left = _across();
        _full.foot = left;
        const auto add = [&](const Controls::Button& button) {
            button.Margin(ThicknessHelper::FromLengths(left.Children().Size() ? 2 : 0, 0, 0, 0));
            left.Children().Append(button);
        };
        if (settings.actionsEnabled)
        {
            if (_canOpen())
            {
                const auto runs = isFile && _link.preview.File() && _link.preview.File().Runs();
                add(_button(L"LinkCardSubtle", L"openFoot", runs ? Glyph::Folder : Glyph::Open, _openName(), isFile || _inPane ? _openTip() : RS_(L"LinkCard_CtrlClick"), [](LinkCard& self) { self._openLink(); }).button);
            }
            if (settings.showCopyLink || settings.showCopyPath)
            {
                const auto copy = _copyButton(L"copyFoot", isFile ? RS_(L"LinkCard_CopyPath") : RS_(L"LinkCard_CopyLink"), false);
                add(copy.button);
                // Under 400 only its icon is left.
                for (const auto& face : copy.button.Content().as<Controls::Grid>().Children())
                {
                    _full.roomy.push_back(face.as<Controls::StackPanel>().Children().GetAt(1).as<FrameworkElement>());
                }
            }

            // A choice that is not the state is what such a card is for: which of several
            // repositories was meant, say.
            if (const auto actions = _mode == Mode::Ready && _link.preview ? _link.preview.Actions() : nullptr)
            {
                for (const auto& action : actions)
                {
                    if (action && action.Key() != _link.preview.StateActionKey() && action.Options() && action.Options().Size() > 0)
                    {
                        const auto key = L"choice:" + action.Key();
                        const auto choice = _button(L"LinkCardSubtle", key, std::nullopt, _labelOf(action), {}, [key, id = action.Key()](LinkCard& self) {
                            if (const auto at = self._parts[std::wstring{ key }].get())
                            {
                                self._showChoices(id, at);
                            }
                        });
                        const auto chevron = _icon(Glyph::Down, Tone::Text, 14);
                        chevron.Margin(ThicknessHelper::FromLengths(5, 0, 0, 0));
                        choice.button.Content().as<Controls::StackPanel>().Children().Append(chevron);
                        choice.button.IsEnabled(!_acting);
                        add(choice.button);
                    }
                }
            }
            for (const auto& action : settings.customActions)
            {
                const auto id = action.ActionId();
                const auto name = action.Name().empty() ? id : action.Name();
                const auto button = _button(L"LinkCardSubtle", L"custom:" + id, std::nullopt, name, {}, [id](LinkCard& self) {
                    self._host.act(self._link, id);
                    if (!self._pinned)
                    {
                        self._requestClose(false);
                    }
                }).button;
                if (!action.Icon().empty())
                {
                    if (const auto icon = _serviceIcon(action.Icon()))
                    {
                        icon.Margin(ThicknessHelper::FromLengths(0, 0, 7, 0));
                        button.Content().as<Controls::StackPanel>().Children().InsertAt(0, icon);
                    }
                }
                add(button);
                _full.custom.emplace_back(id, button);
            }
        }
        _put(foot, left, 0, 0);
        const auto more = _iconButton(L"more", Glyph::More, RS_(L"LinkCard_More"), RS_(L"LinkCard_More"), [](LinkCard& self) {
            if (const auto at = self._parts[L"more"].get())
            {
                self._showMore(at);
            }
        });
        _put(foot, more, 0, 1);
        return foot;
    }

#pragma endregion

#pragma region Menus

    void LinkCard::_watchFlyout(const Controls::Primitives::FlyoutBase& flyout)
    {
        _flyout = winrt::make_weak(flyout);
        // Its popup is not part of the card, so a pointer on it has left the card.
        ++_menus;
        flyout.Closed(Guarded([weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_menuClosed();
                if (!self->_pointerOver)
                {
                    self->_host.hover(false);
                }
            }
        }));
    }

    void LinkCard::_openMenu(const FrameworkElement& at, const Controls::MenuFlyout& menu, const std::optional<WF::Point> point)
    {
        if (menu.Items().Size() == 0)
        {
            return;
        }
        _watchFlyout(menu);
        if (point)
        {
            menu.ShowAt(at, *point);
        }
        else
        {
            menu.Placement(Controls::Primitives::FlyoutPlacementMode::BottomEdgeAlignedLeft);
            menu.ShowAt(at);
        }
    }

    void LinkCard::_addItem(const Controls::MenuFlyout& menu, const wchar_t icon, const winrt::hstring& text, ClickHandler click, const winrt::hstring& right, const bool enabled)
    {
        Controls::MenuFlyoutItem item;
        item.Text(UI::HiddenText::Of(text));
        item.IsEnabled(enabled);
        if (icon)
        {
            Controls::FontIcon glyph;
            glyph.FontFamily(Media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
            glyph.Glyph(winrt::hstring{ std::wstring_view{ &icon, 1 } });
            item.Icon(glyph);
        }
        if (!right.empty())
        {
            item.KeyboardAcceleratorTextOverride(right);
        }
        item.Click(Guarded([weakThis = get_weak(), click = std::move(click)](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_later(click);
            }
        }));
        menu.Items().Append(item);
    }

    void LinkCard::_showMore(const FrameworkElement& at, const std::optional<WF::Point> point)
    {
        if (_link.uri.empty() && _inPane)
        {
            // Nothing to do with a link that is not there yet.
            return;
        }
        const auto& preview = _link.preview;
        const auto& settings = _link.settings;
        const auto isFile = _isPath();
        const auto ready = _mode == Mode::Ready;
        const auto path = _host.file(_link);
        const auto remote = ::Microsoft::Console::Utils::SplitRemoteFileUri(path).has_value();
        const auto refused = _refused();
        Controls::MenuFlyout menu;

        if (ready && preview && !preview.CopyText().empty())
        {
            _addItem(menu, L'\uE8C8', preview.CopyLabel(), [text = preview.CopyText()](LinkCard& self) { self._copyText(text); });
        }
        if (settings.actionsEnabled)
        {
            const auto link = _host.copyLink(_link);
            const auto file = _host.copyPath(_link);
            if (!settings.showCopyLink && !settings.showCopyPath)
            {
                const auto text = isFile && !file.empty() ? file : link;
                if (!text.empty())
                {
                    _addItem(menu, L'\uE8C8', isFile ? RS_(L"LinkCard_CopyPath") : RS_(L"LinkCard_CopyLink"), [text](LinkCard& self) { self._copyText(text); });
                }
            }
            if (!path.empty() && !remote && !refused && !(preview && preview.File() && preview.File().Runs()))
            {
                _addItem(menu, L'\uE8B7', RS_(L"LinkCard_ShowInExplorer"), [path](LinkCard& self) {
                    self._host.provider ? self._host.provider.ShowFileInExplorer(path) : self._host.act(self._link, L"reveal");
                });
            }
            if (!path.empty())
            {
                if (const auto address = _host.target(_link); !address.empty())
                {
                    _addItem(menu, L'\uE71B', RS_(L"LinkCard_CopyAsLink"), [address](LinkCard& self) { self._copyText(address); });
                }
                if (!link.empty() && link != file)
                {
                    _addItem(menu, L'\uE8C8', RS_(L"LinkCard_CopyAsShown"), [link](LinkCard& self) { self._copyText(link); });
                }
            }
            const auto viewer = _hasViewer();
            if (viewer && (_inPane || !_open))
            {
                _addItem(menu, L'\uE7B3', RS_(L"LinkCard_OpenInViewer"), [](LinkCard& self) {
                    self._host.act(self._link, L"browserPane");
                    if (!self._inPane)
                    {
                        self._requestClose(false);
                    }
                });
            }
            if (!_inPane && !refused && (viewer || !settings.showInPane || !_open))
            {
                _addItem(menu, L'\uE90D', RS_(L"LinkCard_ShowInPane"), [](LinkCard& self) {
                    self._host.act(self._link, L"showInPane");
                    self._requestClose(false);
                });
            }
            if (const auto address = _host.target(_link); path.empty() && !refused && ::Microsoft::Terminal::WebLinks::Parse(address))
            {
                _addItem(menu, L'\uE774', RS_(L"LinkCard_OpenInBrowserPane"), [](LinkCard& self) {
                    self._host.act(self._link, L"browserPane");
                    if (!self._inPane)
                    {
                        self._requestClose(false);
                    }
                });
            }
        }

        if (const auto page = preview ? preview.WebPage() : nullptr; page && page.CanAllowSite() && page.State() != Previews::HyperlinkWebState::HoldsKey && page.State() != Previews::HyperlinkWebState::TurnedOff)
        {
            const auto site = page.IsLocal() ? winrt::hstring{ ::Microsoft::Terminal::WebLinks::NetworkSite(page.Host()) } : page.Host();
            const auto allowed = _host.provider.IsWebSiteAllowed(site);
            _addItem(menu, allowed ? L'\uE73E' : L'\uE774', winrt::hstring{ RS_fmt(L"LinkCard_AlwaysShowFor", std::wstring_view{ page.Host() }) }, [allowed, site](LinkCard& self) {
                const auto now = self._link.preview.WebPage();
                if (!allowed && now && (now.State() == Previews::HyperlinkWebState::NotAsked || now.State() == Previews::HyperlinkWebState::OnYourNetwork))
                {
                    self._fetchWebPage(Previews::HyperlinkWebAllow::Site);
                }
                else
                {
                    self._host.provider.SetWebSiteAllowed(site, !allowed);
                }
            });
        }

        if (const auto actions = ready && preview ? preview.Actions() : nullptr)
        {
            for (const auto& action : actions)
            {
                if (!action || action.Key().empty() || (action.Key() == preview.StateActionKey() && action.Options() && action.Options().Size() > 0))
                {
                    continue;
                }
                const auto choice = action.Options() && action.Options().Size() > 0;
                if (choice && _open)
                {
                    // At the foot of the full card.
                    continue;
                }
                _addItem(menu, L'\uE8A7', choice ? _labelOf(action) + L"\u2026" : _labelOf(action), [choice, key = action.Key()](LinkCard& self) {
                    if (choice)
                    {
                        self._showChoices(key, self.LineHost());
                    }
                    else
                    {
                        self._runAction(key, {}, winrt::single_threaded_map<winrt::hstring, winrt::hstring>(), std::nullopt);
                    } }, {}, !_acting);
            }
        }
        if (settings.actionsEnabled)
        {
            for (const auto& action : settings.customActions)
            {
                const auto id = action.ActionId();
                const auto shown = _open && std::any_of(_full.custom.begin(), _full.custom.end(), [&](const auto& c) { return c.first == id && c.second.Visibility() == Visibility::Visible; });
                if (!shown)
                {
                    _addItem(menu, L'\uE756', action.Name().empty() ? id : action.Name(), [id](LinkCard& self) {
                        self._host.act(self._link, id);
                        if (!self._pinned)
                        {
                            self._requestClose(false);
                        }
                    });
                }
            }
        }

        if (_inPane)
        {
            if (_canRefresh())
            {
                _addItem(menu, L'\uE72C', RS_(L"LinkCard_Refresh"), [](LinkCard& self) { self._refresh(); }, L"F5");
            }
        }
        else
        {
            auto resized = _live.has_value();
            if (!resized && _host.provider)
            {
                resized = _host.provider.GetCardSize(static_cast<Previews::HyperlinkCardKind>(_shape()), _isLine()) != nullptr;
            }
            _addItem(menu, L'\uE740', RS_(L"LinkCard_ResetSize"), [](LinkCard& self) { self._resetSize(); }, {}, resized);
        }
        if (_pinned)
        {
            _addItem(menu, L'\uE7C2', RS_(L"LinkCard_MoveWithArrows"), [](LinkCard& self) {
                self._moving = Moving{ self._moved, self._live };
                self._focusLine();
                self._say(RS_(L"LinkCard_MoveHelp"));
            });
        }
        if (ready && preview && !preview.LinkKind().empty() && !_isLink())
        {
            _addItem(menu, L'\uE8FD', RS_(L"LinkCard_EditFields"), [](LinkCard& self) { self._startEditing(); });
        }

        if (!_host.editRule)
        {
            _openMenu(at, menu, point);
            return;
        }
        menu.Items().Append(Controls::MenuFlyoutSeparator{});
        winrt::hstring rule;
        if (settings.showRule)
        {
            rule = settings.ruleIndex < 0 ? RS_(L"HyperlinkRuleNoMatch") : settings.ruleName.empty() ? RS_(L"HyperlinkRuleUnnamed") : settings.ruleName;
        }
        _addItem(menu, L'\uE713', RS_(L"LinkCard_EditRule"), [](LinkCard& self) {
            self._host.editRule(self._link);
            if (!self._pinned)
            {
                self._requestClose(false);
            } }, rule);
        _openMenu(at, menu, point);
    }

    void LinkCard::_showWhen(const FrameworkElement& at)
    {
        const auto page = _link.preview ? _link.preview.WebPage() : nullptr;
        if (!page)
        {
            return;
        }
        Controls::MenuFlyout menu;
        _addItem(menu, L'\uE774', RS_(L"LinkCard_ThisTimeOnly"), [](LinkCard& self) { self._fetchWebPage(Previews::HyperlinkWebAllow::Once); });
        if (page.CanAllowSite())
        {
            _addItem(menu, 0, winrt::hstring{ RS_fmt(L"LinkCard_AlwaysFor", std::wstring_view{ page.Host() }) }, [](LinkCard& self) { self._fetchWebPage(Previews::HyperlinkWebAllow::Site); });
        }
        menu.Items().Append(Controls::MenuFlyoutSeparator{});
        _addItem(menu, L'\uE713', RS_(L"LinkCard_WebSettings"), [](LinkCard& self) {
            self._host.provider.OpenSettingsPage(L"links");
            self._requestClose(false);
        });
        _openMenu(at, menu);
    }

#pragma endregion

#pragma region What the menus do

    // After this the browser, or the app of the file, is in front. A card that was left
    // open on purpose stays.
    void LinkCard::_openLink()
    {
        const auto path = _host.file(_link);
        if (_isFile() && !path.empty() && !::Microsoft::Console::Utils::SplitRemoteFileUri(path) && _host.provider)
        {
            _host.provider.OpenFile(path);
        }
        else
        {
            _host.act(_link, L"open");
        }
        if (!_pinned)
        {
            _requestClose(false);
        }
    }

    void LinkCard::_copyText(const winrt::hstring& text, const winrt::hstring& flash)
    {
        if (text.empty())
        {
            return;
        }
        const auto ok = _host.copy(text);
        if (!flash.empty())
        {
            _flashCopied(flash, ok);
        }
        _say(ok ? RS_(L"LinkCard_Copied") : RS_(L"LinkCard_NotCopied"));
    }

    Previews::HyperlinkPreviewAction LinkCard::_action(const winrt::hstring& key) const
    {
        if (const auto actions = _link.preview && !key.empty() ? _link.preview.Actions() : nullptr)
        {
            for (const auto& action : actions)
            {
                if (action && action.Key() == key)
                {
                    return action;
                }
            }
        }
        return nullptr;
    }

    void LinkCard::_showChoices(const winrt::hstring& actionKey, const FrameworkElement& at)
    {
        const auto action = _action(actionKey);
        const auto options = action ? action.Options() : nullptr;
        if (!options)
        {
            return;
        }
        const auto state = actionKey == _link.preview.StateActionKey() ? _link.preview.State() : winrt::hstring{};
        if (options.Size() > 6)
        {
            // Long enough to look for something in it.
            std::vector<PickItem> items;
            for (const auto& option : options)
            {
                if (option)
                {
                    const auto label = option.Label().empty() ? _labelOf(option) : option.NeedsFields() ? option.Label() + L"\u2026" : option.Label();
                    items.push_back({ option.Id(), label, option.Badge() });
                }
            }
            _pick(at, std::move(items), false, [actionKey](LinkCard& self, const winrt::hstring& id) { self._choose(actionKey, id); });
            return;
        }

        Controls::MenuFlyout menu;
        auto listed = false;
        for (const auto& option : options)
        {
            if (option)
            {
                const auto current = !state.empty() && (option.Badge().empty() ? option.Label() : option.Badge()) == state;
                listed = listed || current;
                _addItem(menu, current ? L'\uE73E' : 0, _labelOf(option), [actionKey, id = option.Id()](LinkCard& self) { self._choose(actionKey, id); }, {}, !current);
            }
        }
        if (!listed && !state.empty())
        {
            // The service only lists where it can go from here.
            _addItem(menu, L'\uE73E', state, [](LinkCard&) {}, {}, false);
            const auto items = menu.Items();
            const auto last = items.GetAt(items.Size() - 1);
            items.RemoveAtEnd();
            items.InsertAt(0, last);
        }
        _openMenu(at, menu);
    }

    // What "Was ..." says after a change. Only the state has a word for how it was.
    winrt::hstring LinkCard::_stateFor(const winrt::hstring& actionKey) const
    {
        return actionKey == _link.preview.StateActionKey() ? _link.preview.State() : winrt::hstring{};
    }

    void LinkCard::_choose(const winrt::hstring& actionKey, const winrt::hstring& optionId)
    {
        const auto action = _action(actionKey);
        const auto options = action ? action.Options() : nullptr;
        if (!options || _acting)
        {
            return;
        }
        for (const auto& option : options)
        {
            if (!option || option.Id() != optionId)
            {
                continue;
            }
            if (!option.NeedsFields())
            {
                _runAction(actionKey, optionId, winrt::single_threaded_map<winrt::hstring, winrt::hstring>(), _stateFor(actionKey));
                return;
            }
            // The service wants to know more before it takes this one.
            _form = Form{ actionKey, option, {} };
            for (const auto& field : option.Fields())
            {
                if (field && field.Options() && field.Options().Size() > 0)
                {
                    _form->values[std::wstring{ field.Key() }] = field.Options().GetAt(0);
                }
            }
            if (_open)
            {
                _draw();
            }
            else
            {
                _toggle(false);
            }
            const auto first = _parts.find(L"form:0");
            if (const auto control = first == _parts.end() ? nullptr : first->second.get())
            {
                control.Focus(FocusState::Keyboard);
            }
            return;
        }
    }

    FrameworkElement LinkCard::_buildForm()
    {
        Controls::Grid grid;
        grid.ColumnSpacing(8);
        grid.RowSpacing(6);
        grid.Margin(ThicknessHelper::FromLengths(0, 2, 0, 2));
        _addColumn(grid, 0, GridUnitType::Auto);
        _addColumn(grid, 1, GridUnitType::Star);
        _addColumn(grid, 0, GridUnitType::Auto);
        _addColumn(grid, 0, GridUnitType::Auto);

        const auto filled = [](const Form& form) {
            for (const auto& field : form.option.Fields())
            {
                const auto value = form.values.find(std::wstring{ field.Key() });
                if (field.Required() && (value == form.values.end() || value->second.empty()))
                {
                    return false;
                }
            }
            return true;
        };
        const auto apply = _button(L"LinkCardButton", L"apply", std::nullopt, RS_(L"LinkCard_Apply"), {}, [](LinkCard& self) {
            if (!self._form)
            {
                return;
            }
            auto values = winrt::single_threaded_map<winrt::hstring, winrt::hstring>();
            for (const auto& [key, value] : self._form->values)
            {
                values.Insert(winrt::hstring{ key }, value);
            }
            self._runAction(self._form->action, self._form->option.Id(), values, self._stateFor(self._form->action));
        });
        apply.button.IsEnabled(!_acting && filled(*_form));
        const auto update = [weakThis = get_weak(), filled, button = winrt::make_weak(apply.button)](const std::wstring& key, const winrt::hstring& value) {
            if (const auto self = weakThis.get(); self && self->_form)
            {
                self->_form->values[key] = value;
                if (const auto target = button.get())
                {
                    target.IsEnabled(!self->_acting && filled(*self->_form));
                }
            }
        };

        auto row = 0;
        for (const auto& field : _form->option.Fields())
        {
            _addRow(grid, 0, GridUnitType::Auto);
            const auto label = _text(field.Label(), Tone::Quiet, 13);
            label.VerticalAlignment(VerticalAlignment::Center);
            _put(grid, label, row, 0);

            const std::wstring key{ field.Key() };
            const auto value = _form->values.find(key);
            const auto name = L"form:" + std::to_wstring(row);
            if (const auto options = field.Options(); options && options.Size() > 0)
            {
                Controls::ComboBox list;
                list.FontSize(13);
                list.HorizontalAlignment(HorizontalAlignment::Stretch);
                for (const auto& option : options)
                {
                    list.Items().Append(winrt::box_value(option));
                }
                uint32_t index = 0;
                list.SelectedIndex(value != _form->values.end() && options.IndexOf(value->second, index) ? gsl::narrow_cast<int32_t>(index) : -1);
                list.SelectionChanged(Guarded([update, key](const WF::IInspectable& sender, auto&&) {
                    update(key, winrt::unbox_value_or<winrt::hstring>(sender.as<Controls::ComboBox>().SelectedItem(), L""));
                }));
                list.DropDownOpened(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                    if (const auto self = weakThis.get())
                    {
                        ++self->_menus;
                    }
                }));
                list.DropDownClosed(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                    if (const auto self = weakThis.get())
                    {
                        self->_menuClosed();
                    }
                }));
                _name(list, field.Label());
                _remember(list, name);
                _put(grid, list, row, 1);
            }
            else
            {
                Controls::TextBox box;
                box.FontSize(13);
                if (value != _form->values.end())
                {
                    box.Text(value->second);
                }
                box.TextChanged(Guarded([update, key](const WF::IInspectable& sender, auto&&) { update(key, sender.as<Controls::TextBox>().Text()); }));
                _name(box, field.Label());
                _remember(box, name);
                _put(grid, box, row, 1);
            }
            ++row;
        }

        const auto last = std::max(0, row - 1);
        _put(grid, apply.button, last, 2);
        const auto cancel = _button(L"LinkCardSubtle", L"cancel", std::nullopt, RS_(L"LinkCard_Cancel"), {}, [](LinkCard& self) {
            self._form.reset();
            self._draw();
        });
        _put(grid, cancel.button, last, 3);
        return grid;
    }

    // Runs it, then asks for the thing again: what it looks like now is for the service to
    // say. `was` is the state it had, for the way back.
    safe_void_coroutine LinkCard::_runAction(winrt::hstring actionKey, winrt::hstring choiceId, WF::Collections::IMap<winrt::hstring, winrt::hstring> values, std::optional<winrt::hstring> was)
    {
        if (_acting || !_host.provider)
        {
            co_return;
        }
        const auto weakThis{ get_weak() };
        const auto provider{ _host.provider };
        const auto dispatcher{ Dispatcher() };
        const auto link = _inPane ? _inPane->link : 0;
        _acting = true;
        _notice = {};

        Previews::HyperlinkActionResult result{ nullptr };
        try
        {
            _draw();
            result = co_await provider.InvokeActionAsync(_link.uri, _link.settings.integration, actionKey, choiceId, values);
        }
        CATCH_LOG();

        co_await winrt::resume_foreground(dispatcher);
        const auto self = weakThis.get();
        if (!self || self->_closed || (self->_inPane && self->_inPane->link != link))
        {
            co_return;
        }
        self->_acting = false;
        if (!result || !result.Ok())
        {
            self->_notice = result && !result.Error().empty() ? result.Error() : RS_(L"HyperlinkActionFailed");
            self->_draw();
            self->_say(self->_notice);
            co_return;
        }
        self->_form.reset();
        self->_undo.reset();
        if (was)
        {
            self->_undo = Undo{ actionKey, result.UndoChoiceId(), *was, result.UndoLabel() };
        }
        self->_draw();
        self->_fetchPreview(true);
    }

#pragma endregion
}
