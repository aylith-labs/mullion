// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Groups of tabs: a name and a color for tabs that belong together.
//
// A group is nothing but what its tabs share (TabGroup in Tab.h), and its tabs
// always sit next to each other. That is the one rule everything here keeps:
//
// - _JoinTabGroup moves a tab to its group, _LeaveTabGroup moves it out.
// - _SettleTabGroup runs after a tab was moved or dropped. Between two tabs of a
//   group it joins the group, and away from its own group it leaves it.
//
// The first tab of a group carries the group's name. In a collapsed group it
// shows only that, and the other tabs are hidden, except for the selected one.

#include "pch.h"
#include "TerminalPage.h"
#include "Tab.h"
#include "ActivityCause.h"
#include "../../types/inc/utils.hpp"

#include <LibraryResources.h>

using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt
{
    namespace MUX = Microsoft::UI::Xaml;
    namespace WUX = Windows::UI::Xaml;
    namespace WUXC = Windows::UI::Xaml::Controls;
}

namespace
{
    // Told apart easily, in a light window as well as in a dark one.
    constexpr std::array<til::color, 8> GroupColors{
        til::color{ 0x3B, 0x82, 0xF6 },
        til::color{ 0x16, 0xA3, 0x4A },
        til::color{ 0xEA, 0xB3, 0x08 },
        til::color{ 0xF9, 0x73, 0x16 },
        til::color{ 0xDC, 0x26, 0x26 },
        til::color{ 0xDB, 0x27, 0x77 },
        til::color{ 0x93, 0x33, 0xEA },
        til::color{ 0x64, 0x74, 0x8B },
    };

    // What the TabView goes by when its resources don't say otherwise.
    constexpr double DefaultMinTabWidth{ 100 };
    constexpr double DefaultMaxTabWidth{ 240 };

    winrt::WUXC::FontIcon MakeIcon(const wchar_t* glyph)
    {
        winrt::WUXC::FontIcon icon;
        icon.FontFamily(winrt::WUX::Media::FontFamily{ L"Segoe Fluent Icons, Segoe MDL2 Assets" });
        icon.Glyph(glyph);
        return icon;
    }

    winrt::WUX::FrameworkElement FindByName(const winrt::WUX::DependencyObject& root, const std::wstring_view name)
    {
        const auto count = winrt::WUX::Media::VisualTreeHelper::GetChildrenCount(root);
        for (auto i = 0; i < count; ++i)
        {
            const auto child = winrt::WUX::Media::VisualTreeHelper::GetChild(root, i);
            if (const auto element = child.try_as<winrt::WUX::FrameworkElement>(); element && element.Name() == name)
            {
                return element;
            }
            if (const auto found = FindByName(child, name))
            {
                return found;
            }
        }
        return nullptr;
    }

    double WidthResource(const std::wstring_view key, const double fallback)
    {
        const auto value = winrt::WUX::Application::Current().Resources().TryLookup(winrt::box_value(winrt::hstring{ key }));
        return value ? winrt::unbox_value_or<double>(value, fallback) : fallback;
    }

    // A folder in a form that can be compared, whether Windows or WSL names it.
    // Nothing for a home folder: tabs start there when nobody chose a folder, so
    // it says nothing about what they are for.
    std::wstring ComparableFolder(const std::wstring_view path)
    {
        std::wstring folder{ path };
        std::replace(folder.begin(), folder.end(), L'\\', L'/');
        std::transform(folder.begin(), folder.end(), folder.begin(), [](const auto ch) { return til::tolower_ascii(ch); });
        for (const std::wstring_view prefix : { L"//wsl.localhost/", L"//wsl$/" })
        {
            if (til::starts_with(folder, prefix))
            {
                const auto end = folder.find(L'/', prefix.size());
                folder = end == std::wstring::npos ? std::wstring{} : folder.substr(end);
                break;
            }
        }
        while (folder.size() > 1 && folder.back() == L'/')
        {
            folder.pop_back();
        }

        std::wstring home{ wil::TryGetEnvironmentVariableW<std::wstring>(L"USERPROFILE") };
        std::replace(home.begin(), home.end(), L'\\', L'/');
        std::transform(home.begin(), home.end(), home.begin(), [](const auto ch) { return til::tolower_ascii(ch); });

        static constexpr std::wstring_view linuxHomes{ L"/home/" };
        const auto isLinuxHome = folder == L"/root" ||
                                 (til::starts_with(folder, linuxHomes) && folder.find(L'/', linuxHomes.size()) == std::wstring::npos);
        if (folder == L"/" || folder == L"~" || folder == home || isLinuxHome)
        {
            folder.clear();
        }
        return folder;
    }

    winrt::hstring FolderName(std::wstring_view path)
    {
        while (!path.empty() && (path.back() == L'\\' || path.back() == L'/'))
        {
            path.remove_suffix(1);
        }
        const auto slash = path.find_last_of(L"\\/");
        return winrt::hstring{ slash == std::wstring_view::npos ? path : path.substr(slash + 1) };
    }
}

namespace winrt::TerminalApp::implementation
{
    std::vector<winrt::com_ptr<Tab>> TerminalPage::_TabsOfGroup(const std::shared_ptr<TabGroup>& group) const
    {
        std::vector<winrt::com_ptr<Tab>> tabs;
        for (const auto& tab : _tabs)
        {
            if (auto tabImpl = _GetTabImpl(tab); tabImpl && group && tabImpl->Group() == group)
            {
                tabs.push_back(std::move(tabImpl));
            }
        }
        return tabs;
    }

    // Every group in the window, in the order of the row.
    std::vector<std::shared_ptr<TabGroup>> TerminalPage::_AllTabGroups() const
    {
        std::vector<std::shared_ptr<TabGroup>> groups;
        for (const auto& tab : _tabs)
        {
            const auto group = _GetTabImpl(tab)->Group();
            if (group && (groups.empty() || groups.back() != group))
            {
                groups.push_back(group);
            }
        }
        return groups;
    }

    std::shared_ptr<TabGroup> TerminalPage::_FindTabGroup(const std::wstring_view name) const
    {
        for (const auto& group : _AllTabGroups())
        {
            if (group->Name == name)
            {
                return group;
            }
        }
        return nullptr;
    }

    // Method Description:
    // - Makes a group with the first free name and color, if none is given. It is
    //   nowhere to be seen until a tab joins it.
    std::shared_ptr<TabGroup> TerminalPage::_MakeTabGroup(winrt::hstring name)
    {
        const auto groups = _AllTabGroups();
        for (auto number = 1; name.empty(); ++number)
        {
            const winrt::hstring candidate{ RS_fmt(L"TabGroupDefaultName", number) };
            if (!_FindTabGroup(candidate))
            {
                name = candidate;
            }
        }

        const auto group = std::make_shared<TabGroup>();
        group->Name = std::move(name);
        group->Color = GroupColors.at(groups.size() % GroupColors.size());
        for (const winrt::Windows::UI::Color color : GroupColors)
        {
            if (std::none_of(groups.begin(), groups.end(), [&](const auto& other) { return other->Color == color; }))
            {
                group->Color = color;
                break;
            }
        }
        group->StatusChanged = [weakThis = get_weak()]() {
            if (const auto page = weakThis.get())
            {
                page->_UpdateTabGroups();
            }
        };
        return group;
    }

    // Method Description:
    // - Moves a tab in the row without selecting it, or anything else a user
    //   would notice.
    void TerminalPage::_PlaceTab(const uint32_t from, const uint32_t to)
    {
        if (from == to)
        {
            return;
        }

        const auto tab = _tabs.GetAt(from);
        const auto item = tab.TabViewItem();
        const auto items = _tabView.TabItems();
        const auto selected = _tabView.SelectedItem();

        // The TabView selects a neighbor while the selected tab is out of the row.
        const auto wasRemoving = std::exchange(_removing, true);
        const auto restore = wil::scope_exit([&]() noexcept { _removing = wasRemoving; });

        _tabs.RemoveAt(from);
        _tabs.InsertAt(to, tab);
        items.RemoveAt(from);
        items.InsertAt(to, item);
        if (_tabView.SelectedItem() != selected)
        {
            _tabView.SelectedItem(selected);
        }
    }

    // Method Description:
    // - Puts a tab in a group, as its last one. The first tab of a new group stays
    //   where it is.
    void TerminalPage::_JoinTabGroup(const winrt::com_ptr<Tab>& tab, const std::shared_ptr<TabGroup>& group)
    {
        if (!tab || !group || tab->Group() == group)
        {
            return;
        }

        if (tab->IsPinned())
        {
            // Pinned tabs come first, and a group is somewhere after them.
            const auto index = _GetTabIndex(*tab);
            tab->SetPinned(false);
            if (index)
            {
                _PlaceTab(*index, _PinnedTabCount());
            }
        }
        _LeaveTabGroup(tab);

        const auto members = _TabsOfGroup(group);
        const auto from = _GetTabIndex(*tab);
        const auto last = members.empty() ? std::nullopt : _GetTabIndex(*members.back());
        tab->Group(group);
        if (from && last)
        {
            _PlaceTab(*from, *from < *last ? *last : *last + 1);
        }
        _UpdateTabIndices();
    }

    // Method Description:
    // - Takes a tab out of its group, and puts it after the group if it would be
    //   in the middle of it.
    void TerminalPage::_LeaveTabGroup(const winrt::com_ptr<Tab>& tab)
    {
        const auto group = tab ? tab->Group() : nullptr;
        if (!group)
        {
            return;
        }

        tab->Group(nullptr);
        const auto members = _TabsOfGroup(group);
        const auto from = _GetTabIndex(*tab);
        const auto first = members.empty() ? std::nullopt : _GetTabIndex(*members.front());
        const auto last = members.empty() ? std::nullopt : _GetTabIndex(*members.back());
        if (from && first && last && *from > *first && *from < *last)
        {
            _PlaceTab(*from, *last);
        }
        _UpdateTabIndices();
    }

    // Method Description:
    // - A tab was just put at this place in the row by the user, or by a setting.
    //   Decides which group it is in from the tabs next to it.
    void TerminalPage::_SettleTabGroup(const uint32_t index)
    {
        if (index >= _tabs.Size())
        {
            return;
        }

        const auto groupAt = [&](const int64_t at) {
            return at >= 0 && at < gsl::narrow_cast<int64_t>(_tabs.Size()) ? _GetTabImpl(_tabs.GetAt(gsl::narrow_cast<uint32_t>(at)))->Group() : nullptr;
        };
        const auto tab = _GetTabImpl(_tabs.GetAt(index));
        const auto own = tab->Group();
        const auto before = groupAt(gsl::narrow_cast<int64_t>(index) - 1);
        const auto after = groupAt(gsl::narrow_cast<int64_t>(index) + 1);

        if (own && own->Collapsed && before != own && after != own)
        {
            // This was the only one of them to be seen, so it stands for them all.
            _GatherTabGroup(tab);
        }
        else if (before && before == after)
        {
            tab->Group(before);
        }
        else if (own && before != own && after != own && _TabsOfGroup(own).size() > 1)
        {
            tab->Group(nullptr);
        }
        _UpdateTabGroups();
    }

    // Method Description:
    // - Brings the other tabs of a group to this one, which was moved away from them.
    void TerminalPage::_GatherTabGroup(const winrt::com_ptr<Tab>& tab)
    {
        const auto group = tab->Group();
        const auto members = _TabsOfGroup(group);

        // Not into the middle of another group: go on to the end of that one.
        if (const auto index = _GetTabIndex(*tab); index && *index > 0 && *index + 1 < _tabs.Size())
        {
            const auto before = _GetTabImpl(_tabs.GetAt(*index - 1))->Group();
            if (before && before == _GetTabImpl(_tabs.GetAt(*index + 1))->Group())
            {
                _PlaceTab(*index, _GetTabIndex(*_TabsOfGroup(before).back()).value_or(*index));
            }
        }

        // The one that was moved may not be the first, and the order is to stay.
        const auto moved = std::find(members.begin(), members.end(), tab);
        for (auto it = members.begin(); it != moved; ++it)
        {
            const auto from = _GetTabIndex(**it);
            const auto to = _GetTabIndex(*tab);
            if (from && to)
            {
                _PlaceTab(*from, *from < *to ? *to - 1 : *to);
            }
        }
        auto previous = tab;
        for (auto it = moved + 1; it < members.end(); ++it)
        {
            const auto from = _GetTabIndex(**it);
            const auto to = _GetTabIndex(*previous);
            if (from && to)
            {
                _PlaceTab(*from, *from < *to ? *to : *to + 1);
            }
            previous = *it;
        }
        _UpdateTabIndices();
    }

    // Method Description:
    // - Makes every tab show the group it is in, and hides those of collapsed
    //   groups. To be called when a tab moves, joins, leaves or is selected.
    void TerminalPage::_UpdateTabGroups()
    {
        const auto selected = _tabView.SelectedItem();
        const auto size = _tabs.Size();
        for (uint32_t first = 0; first < size;)
        {
            const auto group = _GetTabImpl(_tabs.GetAt(first))->Group();
            auto end = first + 1;
            while (group && end < size && _GetTabImpl(_tabs.GetAt(end))->Group() == group)
            {
                ++end;
            }

            const auto collapsed = group && group->Collapsed;
            auto attention = false;
            for (auto i = first; collapsed && i < end; ++i)
            {
                const auto tab = _GetTabImpl(_tabs.GetAt(i));
                attention |= tab->TabViewItem() != selected && tab->WantsAttention();
            }

            for (auto i = first; i < end; ++i)
            {
                const auto tab = _GetTabImpl(_tabs.GetAt(i));
                const auto isFirst = group && i == first;
                const auto away = collapsed && tab->TabViewItem() != selected;
                tab->UpdateGroupLook({
                    .First = isFirst,
                    .NameOnly = isFirst && away,
                    .Attention = isFirst && attention,
                    .Count = end - first,
                });
                tab->TabViewItem().Visibility(away && !isFirst ? winrt::WUX::Visibility::Collapsed : winrt::WUX::Visibility::Visible);
            }
            first = end;
        }
        _QueueTabWidths();
    }

    void TerminalPage::_ToggleTabGroup(const std::shared_ptr<TabGroup>& group)
    {
        if (group)
        {
            group->Collapsed = !group->Collapsed;
            _UpdateTabGroups();
        }
    }

    // Method Description:
    // - Puts a new tab in the group the newTabGroup setting says.
    // Arguments:
    // - tab: the new tab
    // - current: the tab that was selected before it, if any
    void TerminalPage::_ApplyNewTabGroup(const winrt::com_ptr<Tab>& tab, const winrt::com_ptr<Tab>& current)
    {
        const auto control = tab->GetActiveTerminalControl();
        // Tabs that come back, or come from another window, say it themselves.
        if (!control || tab->Group() || _attachingContent || _startupState != StartupState::Initialized)
        {
            return;
        }

        switch (_currentWindowSettings().NewTabGroup())
        {
        case NewTabGroup::CurrentTab:
            if (current)
            {
                _JoinTabGroup(tab, current->Group());
            }
            break;
        case NewTabGroup::Folder:
        {
            const auto directory = control.WorkingDirectory();
            const auto folder = ComparableFolder(directory);
            if (folder.empty())
            {
                break;
            }
            winrt::com_ptr<Tab> match;
            for (const auto& other : _tabs)
            {
                const auto otherImpl = _GetTabImpl(other);
                const auto otherControl = otherImpl->GetActiveTerminalControl();
                if (otherImpl == tab || otherImpl->IsPinned() || !otherControl || ComparableFolder(otherControl.WorkingDirectory()) != folder)
                {
                    continue;
                }
                match = otherImpl;
                if (match->Group())
                {
                    break;
                }
            }
            if (match)
            {
                if (!match->Group())
                {
                    const auto name = FolderName(directory);
                    const auto existing = _FindTabGroup(name);
                    _JoinTabGroup(match, existing ? existing : _MakeTabGroup(name));
                }
                _JoinTabGroup(tab, match->Group());
            }
            break;
        }
        default:
            break;
        }
    }

    // Method Description:
    // - The "Tab group" part of a tab's menu. Filled in each time it opens,
    //   because the groups come and go.
    void TerminalPage::_FillTabGroupMenu(const winrt::com_ptr<Tab>& tab)
    {
        const auto items = tab->GroupMenu().Items();
        items.Clear();

        const auto add = [&](const winrt::hstring& text, const winrt::WUXC::IconElement& icon, std::function<void(TerminalPage&, const winrt::com_ptr<Tab>&)> invoke) {
            winrt::WUXC::MenuFlyoutItem item;
            item.Text(text);
            item.Icon(icon);
            item.Click([weakThis = get_weak(), weakTab = tab->get_weak(), invoke = std::move(invoke)](auto&&, auto&&) {
                const auto page = weakThis.get();
                const auto strongTab = weakTab.get();
                if (page && strongTab)
                {
                    invoke(*page, strongTab);
                }
            });
            items.Append(item);
        };

        const auto own = tab->Group();
        if (own)
        {
            add(RS_(L"TabGroupMenuEdit"), MakeIcon(L"\xE70F"), [](auto& page, const auto& strongTab) { page._EditTabGroup(strongTab->Group()); });
            add(own->Collapsed ? RS_(L"TabGroupExpand") : RS_(L"TabGroupCollapse"),
                MakeIcon(own->Collapsed ? L"\xE76C" : L"\xE76B"),
                [](auto& page, const auto& strongTab) { page._ToggleTabGroup(strongTab->Group()); });
            add(RS_(L"TabGroupMenuLeave"), MakeIcon(L"\xE711"), [](auto& page, const auto& strongTab) { page._LeaveTabGroup(strongTab); });
            items.Append(winrt::WUXC::MenuFlyoutSeparator{});
        }

        add(RS_(L"TabGroupMenuNew"), MakeIcon(L"\xE710"), [](auto& page, const auto& strongTab) {
            const auto group = page._MakeTabGroup({});
            page._JoinTabGroup(strongTab, group);
            page._EditTabGroup(group);
        });
        for (const auto& group : _AllTabGroups())
        {
            if (group == own)
            {
                continue;
            }
            // A dot in the color of the group
            const auto icon = MakeIcon(L"\xF136");
            icon.Foreground(winrt::WUX::Media::SolidColorBrush{ group->Color });
            add(group->Name, icon, [weakGroup = std::weak_ptr{ group }](auto& page, const auto& strongTab) {
                page._JoinTabGroup(strongTab, weakGroup.lock());
            });
        }
    }

    // Method Description:
    // - Opens a small panel at the group with its name, its color, and what can be
    //   done with it.
    void TerminalPage::_EditTabGroup(const std::shared_ptr<TabGroup>& group)
    {
        const auto tabs = _TabsOfGroup(group);
        if (tabs.empty())
        {
            return;
        }

        winrt::WUXC::Flyout flyout;
        winrt::WUXC::StackPanel panel;
        panel.Width(264);
        panel.Spacing(4);

        winrt::WUXC::TextBox name;
        name.Header(winrt::box_value(RS_(L"TabGroupName")));
        name.Text(group->Name);
        name.SelectAll();
        name.TextChanged([weakThis = get_weak(), group, name = winrt::make_weak(name)](auto&&, auto&&) {
            const auto page = weakThis.get();
            const auto box = name.get();
            if (page && box && !box.Text().empty())
            {
                group->Name = box.Text();
                page->_UpdateTabGroups();
            }
        });
        name.KeyDown([flyout = winrt::make_weak(flyout)](auto&&, const winrt::WUX::Input::KeyRoutedEventArgs& args) {
            if (args.Key() == winrt::Windows::System::VirtualKey::Enter)
            {
                args.Handled(true);
                if (const auto strongFlyout = flyout.get())
                {
                    strongFlyout.Hide();
                }
            }
        });
        panel.Children().Append(name);

        winrt::WUXC::StackPanel colors;
        colors.Orientation(winrt::WUXC::Orientation::Horizontal);
        colors.Margin({ 0, 6, 0, 6 });
        colors.Spacing(1);
        for (size_t i = 0; i < GroupColors.size(); ++i)
        {
            const winrt::Windows::UI::Color color = GroupColors.at(i);
            winrt::WUX::Shapes::Ellipse dot;
            dot.Width(18);
            dot.Height(18);
            dot.Fill(winrt::WUX::Media::SolidColorBrush{ color });

            // The chosen one has a ring around it.
            winrt::WUXC::Button swatch;
            swatch.Width(32);
            swatch.Height(32);
            swatch.Padding({ 0, 0, 0, 0 });
            swatch.CornerRadius({ 16, 16, 16, 16 });
            swatch.Background(winrt::WUX::Media::SolidColorBrush{ winrt::Windows::UI::Colors::Transparent() });
            swatch.BorderBrush(winrt::WUX::Media::SolidColorBrush{ color });
            swatch.Content(dot);
            swatch.BorderThickness(group->Color == color ? winrt::WUX::Thickness{ 2, 2, 2, 2 } : winrt::WUX::Thickness{});
            winrt::WUX::Automation::AutomationProperties::SetName(swatch, winrt::hstring{ RS_fmt(L"TabGroupColor", i + 1) });
            swatch.Click([weakThis = get_weak(), group, color, colors = winrt::make_weak(colors)](const auto& sender, auto&&) {
                const auto page = weakThis.get();
                const auto row = colors.get();
                if (!page || !row)
                {
                    return;
                }
                group->Color = color;
                for (const auto& other : row.Children())
                {
                    other.as<winrt::WUXC::Button>().BorderThickness(other == sender ? winrt::WUX::Thickness{ 2, 2, 2, 2 } : winrt::WUX::Thickness{});
                }
                page->_UpdateTabGroups();
            });
            colors.Children().Append(swatch);
        }
        panel.Children().Append(colors);

        const auto add = [&](const winrt::hstring& text, const wchar_t* glyph, std::function<void(TerminalPage&)> invoke) {
            winrt::WUXC::StackPanel content;
            content.Orientation(winrt::WUXC::Orientation::Horizontal);
            content.Spacing(12);
            const auto icon = MakeIcon(glyph);
            icon.FontSize(14);
            content.Children().Append(icon);
            winrt::WUXC::TextBlock label;
            label.Text(text);
            content.Children().Append(label);

            winrt::WUXC::Button button;
            button.Content(content);
            button.HorizontalAlignment(winrt::WUX::HorizontalAlignment::Stretch);
            button.HorizontalContentAlignment(winrt::WUX::HorizontalAlignment::Left);
            button.Background(winrt::WUX::Media::SolidColorBrush{ winrt::Windows::UI::Colors::Transparent() });
            button.BorderThickness({ 0, 0, 0, 0 });
            winrt::WUX::Automation::AutomationProperties::SetName(button, text);
            button.Click([weakThis = get_weak(), flyout = winrt::make_weak(flyout), invoke = std::move(invoke)](auto&&, auto&&) {
                const auto page = weakThis.get();
                if (const auto strongFlyout = flyout.get())
                {
                    strongFlyout.Hide();
                }
                if (page)
                {
                    invoke(*page);
                }
            });
            panel.Children().Append(button);
        };
        add(RS_(L"TabGroupNewTab"), L"\xE710", [group](auto& page) {
            if (SUCCEEDED(LOG_IF_FAILED(page._OpenNewTab(nullptr))))
            {
                page._JoinTabGroup(page._GetFocusedTabImpl(), group);
            }
        });
        add(group->Collapsed ? RS_(L"TabGroupExpand") : RS_(L"TabGroupCollapse"), group->Collapsed ? L"\xE76C" : L"\xE76B", [group](auto& page) { page._ToggleTabGroup(group); });
        add(RS_(L"TabGroupMoveBack"), L"\xE72B", [group](auto& page) { page._MoveTabGroup(group, false); });
        add(RS_(L"TabGroupMoveForward"), L"\xE72A", [group](auto& page) { page._MoveTabGroup(group, true); });
        add(RS_(L"TabGroupUngroup"), L"\xE8E6", [group](auto& page) {
            for (const auto& tab : page._TabsOfGroup(group))
            {
                tab->Group(nullptr);
            }
            page._UpdateTabIndices();
        });
        add(RS_(L"TabGroupClose"), L"\xE711", [group](auto& page) { page._CloseTabGroup(group); });

        flyout.Content(panel);
        flyout.Closed([weakThis = get_weak(), group](auto&&, auto&&) {
            const auto page = weakThis.get();
            if (!page)
            {
                return;
            }
            // Two groups of one name would come back as one after a restart, so
            // they are one from here on.
            for (const auto& other : page->_AllTabGroups())
            {
                if (other != group && other->Name == group->Name)
                {
                    for (const auto& tab : page->_TabsOfGroup(group))
                    {
                        page->_JoinTabGroup(tab, other);
                    }
                    break;
                }
            }
            page->_FocusCurrentTab(false);
        });
        flyout.ShowAt(tabs.front()->TabViewItem());
    }

    // Method Description:
    // - Moves a whole group past the tab or the group next to it.
    // Return Value:
    // - false if there is nothing to move past
    bool TerminalPage::_MoveTabGroup(const std::shared_ptr<TabGroup>& group, const bool forward)
    {
        const auto members = _TabsOfGroup(group);
        const auto first = members.empty() ? std::nullopt : _GetTabIndex(*members.front());
        const auto last = members.empty() ? std::nullopt : _GetTabIndex(*members.back());
        if (!first || !last || (forward ? *last + 1 >= _tabs.Size() : *first <= _PinnedTabCount()))
        {
            return false;
        }

        // It's the neighbor that moves, to the other side of the group.
        const auto neighbor = _GetTabImpl(_tabs.GetAt(forward ? *last + 1 : *first - 1))->Group();
        const auto count = neighbor ? gsl::narrow_cast<uint32_t>(_TabsOfGroup(neighbor).size()) : 1u;
        for (uint32_t i = 0; i < count; ++i)
        {
            if (forward)
            {
                _PlaceTab(*last + 1 + i, *first + i);
            }
            else
            {
                _PlaceTab(*first - count, *last);
            }
        }
        _UpdateTabIndices();
        return true;
    }

    void TerminalPage::_CloseTabGroup(const std::shared_ptr<TabGroup>& group)
    {
        std::vector<winrt::TerminalApp::Tab> tabs;
        for (const auto& tab : _TabsOfGroup(group))
        {
            tabs.push_back(*tab);
        }
        _RemoveTabs(tabs);
    }

    void TerminalPage::_HandleGroupTab(const IInspectable& sender, const ActionEventArgs& args)
    {
        const auto tab = _senderOrFocusedTab(sender);
        if (!tab)
        {
            return;
        }

        const auto realArgs = args.ActionArgs().try_as<GroupTabArgs>();
        const auto name = realArgs ? realArgs.Name() : winrt::hstring{};
        auto group = name.empty() ? nullptr : _FindTabGroup(name);
        if (!group)
        {
            group = _MakeTabGroup(name);
        }
        if (realArgs)
        {
            if (const auto color = realArgs.Color())
            {
                group->Color = color.Value();
            }
            if (const auto collapsed = realArgs.Collapsed())
            {
                group->Collapsed = collapsed.Value();
            }
        }
        _JoinTabGroup(tab, group);
        _UpdateTabGroups();
        if (name.empty())
        {
            _EditTabGroup(group);
        }
        args.Handled(true);
    }

    void TerminalPage::_HandleUngroupTab(const IInspectable& sender, const ActionEventArgs& args)
    {
        const auto tab = _senderOrFocusedTab(sender);
        if (tab && tab->Group())
        {
            _LeaveTabGroup(tab);
            args.Handled(true);
        }
    }

    void TerminalPage::_HandleToggleTabGroup(const IInspectable& sender, const ActionEventArgs& args)
    {
        const auto tab = _senderOrFocusedTab(sender);
        if (tab && tab->Group())
        {
            _ToggleTabGroup(tab->Group());
            args.Handled(true);
        }
    }

    void TerminalPage::_HandleFocusTabGroup(const IInspectable& /*sender*/, const ActionEventArgs& args)
    {
        const auto groups = _AllTabGroups();
        const auto realArgs = args.ActionArgs().try_as<FocusTabGroupArgs>();
        std::shared_ptr<TabGroup> group;
        if (realArgs && !realArgs.Name().empty())
        {
            group = _FindTabGroup(realArgs.Name());
        }
        else if (realArgs && realArgs.Index())
        {
            const auto index = realArgs.Index().Value();
            group = index < groups.size() ? groups.at(index) : nullptr;
        }
        else if (!groups.empty())
        {
            // The first group after the current tab that isn't its own, and from
            // the last one back to the first.
            const auto current = _GetFocusedTabImpl();
            const auto own = current ? current->Group() : nullptr;
            const auto index = _GetFocusedTabIndex().value_or(0);
            group = groups.front();
            for (const auto& candidate : groups)
            {
                if (candidate != own && _GetTabIndex(*_TabsOfGroup(candidate).front()).value_or(0) > index)
                {
                    group = candidate;
                    break;
                }
            }
        }
        if (!group)
        {
            return;
        }

        // Where the user was last in it.
        for (const auto& tab : _mruTabs)
        {
            if (_GetTabImpl(tab)->Group() == group)
            {
                group->Collapsed = false;
                _UpdateTabGroups();
                _SetFocusedTab(tab);
                args.Handled(true);
                return;
            }
        }
    }

    void TerminalPage::_HandleMoveTabGroup(const IInspectable& sender, const ActionEventArgs& args)
    {
        const auto tab = _senderOrFocusedTab(sender);
        const auto group = tab ? tab->Group() : nullptr;
        const auto realArgs = args.ActionArgs().try_as<MoveTabGroupArgs>();
        if (!group || !realArgs)
        {
            return;
        }

        const auto window = realArgs.Window();
        if (window.empty())
        {
            args.Handled(_MoveTabGroup(group, realArgs.Direction() == MoveTabDirection::Forward));
            return;
        }
        args.Handled(true);
        if (window == WindowProperties().WindowName() || window == winrt::to_hstring(WindowProperties().WindowId()))
        {
            return;
        }
        if (std::ranges::any_of(_tabs, [&](const auto& member) { const auto impl = _GetTabImpl(member); return impl->Group() == group && _HeldByTmux(impl); }))
        {
            return;
        }

        // The same as moving one tab, see _MoveTab.
        ::TerminalApp::ActivityCause::Scope scope{ { .detail = fmt::format(FMT_COMPILE(L"to window {}"), std::wstring_view{ window }), .moving = true } };
        const auto tabs = _TabsOfGroup(group);
        std::vector<ActionAndArgs> actions;
        for (const auto& member : tabs)
        {
            auto tabActions = member->BuildStartupActions(BuildStartupKind::Content);
            actions.insert(actions.end(), std::make_move_iterator(tabActions.begin()), std::make_move_iterator(tabActions.end()));
        }
        for (const auto& member : tabs)
        {
            _DetachTabFromWindow(member);
        }
        // Not to a place in the row: that would pull one tab out of the group.
        _MoveContent(std::move(actions), window, static_cast<uint32_t>(-1));
        for (const auto& member : tabs)
        {
            _RemoveTab(*member);
        }
    }

    void TerminalPage::_HandleCloseTabGroup(const IInspectable& sender, const ActionEventArgs& args)
    {
        const auto tab = _senderOrFocusedTab(sender);
        if (tab && tab->Group())
        {
            _CloseTabGroup(tab->Group());
            args.Handled(true);
        }
    }

    // Method Description:
    // - Sees to the widths of the tabs once the TabView is done with its own.
    void TerminalPage::_QueueTabWidths()
    {
        if (std::exchange(_tabWidthsQueued, true))
        {
            return;
        }
        Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low, [weakThis = get_weak()]() {
            if (const auto page = weakThis.get())
            {
                page->_tabWidthsQueued = false;
                page->_ShareTabWidths();
            }
        });
    }

    // Method Description:
    // - In a row of equal tabs, the TabView gives every tab the same part of the
    //   width, as if a pinned tab or a collapsed group needed as much as any other,
    //   and hidden tabs were there. This gives what they leave over to the rest.
    // - The first tab of a group gets the room for the group's name on top.
    void TerminalPage::_ShareTabWidths()
    try
    {
        auto fixed = 0.0;
        auto needsSharing = false;
        std::vector<std::pair<winrt::com_ptr<Tab>, double>> sharing;
        for (const auto& tab : _tabs)
        {
            const auto tabImpl = _GetTabImpl(tab);
            if (tab.TabViewItem().Visibility() == winrt::WUX::Visibility::Collapsed)
            {
                needsSharing = true;
            }
            else if (const auto own = tabImpl->OwnWidth())
            {
                needsSharing = true;
                fixed += *own;
            }
            else
            {
                const auto name = tabImpl->GroupNameWidth();
                needsSharing |= name > 0;
                fixed += name;
                sharing.emplace_back(tabImpl, name);
            }
        }

        const auto container = FindByName(_tabView, L"TabContainerGrid").try_as<winrt::WUXC::Grid>();
        const auto list = FindByName(_tabView, L"TabListView");
        const auto equal = !_TabStripIsVertical() && _tabView.TabWidthMode() == winrt::MUX::Controls::TabViewWidthMode::Equal;
        // The TabView keeps the width it has for tabs as the limit of their column.
        const auto column = container && container.ColumnDefinitions().Size() > 1 ? container.ColumnDefinitions().GetAt(1) : nullptr;
        const auto available = column ? column.MaxWidth() : 0.0;
        if (!needsSharing || !equal || !list || available <= 0 || !std::isfinite(available))
        {
            for (const auto& [tab, name] : sharing)
            {
                tab->SharedWidth(std::nullopt);
            }
            return;
        }

        const auto padding = _tabView.Padding();
        const auto room = available - padding.Left - padding.Right - fixed;
        const auto width = sharing.empty() ? 0.0 :
                                             std::clamp(std::floor(room / sharing.size()),
                                                        WidthResource(L"TabViewItemMinWidth", DefaultMinTabWidth),
                                                        WidthResource(L"TabViewItemMaxWidth", DefaultMaxTabWidth));
        for (const auto& [tab, name] : sharing)
        {
            tab->SharedWidth(width + name);
        }

        // It also made room for scroll buttons when its own widths didn't fit.
        if (width * sharing.size() <= room)
        {
            column.Width(winrt::WUX::GridLengthHelper::Auto());
            winrt::WUXC::ScrollViewer::SetHorizontalScrollBarVisibility(list, winrt::WUXC::ScrollBarVisibility::Hidden);
        }
    }
    CATCH_LOG()
}
