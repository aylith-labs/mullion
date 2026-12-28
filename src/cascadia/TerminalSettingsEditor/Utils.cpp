// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "pch.h"
#include "Utils.h"
#include <til/string.h>
#include <winrt/Microsoft.Terminal.Settings.Editor.h>
#include <unordered_set>

using namespace winrt;
using namespace winrt::Windows::System;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Xaml;

namespace winrt::Microsoft::Terminal::Settings
{
    // Method Description:
    // - Depth-first search of the logical+visual tree under "node" for "target". We must walk
    //   both because logical properties (i.e. SettingsExpander.Items) may hold the target before its
    //   template/visual tree is realized, so VisualTreeHelper alone can miss it. On the way
    //   back up, any SettingsExpander on the path to the target is expanded, so a target
    //   nested inside collapsed expanders becomes visible. Short-circuits as soon as the
    //   target is found.
    // - "visited" dedupes nodes reachable through both the logical tree (i.e. SettingsExpander/
    //   ContentPresenter/Border/Panel children) and the visual tree (VisualTreeHelper)
    //   so we don't re-scan the same subtree more than once.
    // Arguments:
    // - node - the root of the subtree to search
    // - target - the control we're looking for
    // - visited - set of visited nodes, shared across the whole recursive search
    // - insideExpander - set to true if the target sits in a SettingsExpander, whether or not it
    //                    had to be expanded here, so callers know to wait for its animation
    // Return Value:
    // - true if "target" was found in node's subtree, false otherwise
    static bool _expandAncestorsToReveal(const DependencyObject& node, const DependencyObject& target, std::unordered_set<::IInspectable*>& visited, bool& insideExpander)
    {
        if (node == target)
        {
            return true;
        }

        // Use winrt::get_abi() over `.as<IInspectable>()` cast to avoid addref/release
        const auto identity = static_cast<::IInspectable*>(winrt::get_abi(node));
        if (!visited.insert(identity).second)
        {
            // Already processed via another path
            return false;
        }

        const auto recurse = [&](const auto& obj) {
            if (const auto child = obj.try_as<DependencyObject>())
            {
                return _expandAncestorsToReveal(child, target, visited, insideExpander);
            }
            return false;
        };

        auto found = false;
        if (const auto expander = node.try_as<Editor::SettingsExpander>())
        {
            found = recurse(expander.Content()) || recurse(expander.ItemsHeader()) || recurse(expander.ItemsFooter());
            if (!found)
            {
                if (const auto items = expander.Items())
                {
                    for (const auto& item : items)
                    {
                        if (recurse(item))
                        {
                            found = true;
                            break;
                        }
                    }
                }
            }
        }
        else if (const auto presenter = node.try_as<Controls::ContentPresenter>())
        {
            found = recurse(presenter.Content());
        }
        else if (const auto border = node.try_as<Controls::Border>())
        {
            found = recurse(border.Child());
        }
        else if (const auto panel = node.try_as<Controls::Panel>())
        {
            for (const auto& child : panel.Children())
            {
                if (recurse(child))
                {
                    found = true;
                    break;
                }
            }
        }

        if (!found)
        {
            const auto visualCount = Media::VisualTreeHelper::GetChildrenCount(node);
            for (int32_t i = 0; i < visualCount; ++i)
            {
                if (recurse(Media::VisualTreeHelper::GetChild(node, i)))
                {
                    found = true;
                    break;
                }
            }
        }

        if (found)
        {
            if (const auto expander = node.try_as<Editor::SettingsExpander>())
            {
                insideExpander = true;
                if (!expander.IsExpanded())
                {
                    expander.IsExpanded(true);
                }
            }
        }
        return found;
    }

    hstring GetSelectedItemTag(const winrt::Windows::Foundation::IInspectable& comboBoxAsInspectable)
    {
        auto comboBox = comboBoxAsInspectable.as<Controls::ComboBox>();
        auto selectedOption = comboBox.SelectedItem().as<Controls::ComboBoxItem>();

        return unbox_value<hstring>(selectedOption.Tag());
    }

    hstring LocalizedNameForEnumName(const std::wstring_view sectionAndEnumType, const std::wstring_view enumValue, const std::wstring_view propertyType)
    {
        // Uppercase the first letter to conform to our current Resource keys
        auto fmtKey = fmt::format(FMT_COMPILE(L"{}{}{}/{}"), sectionAndEnumType, static_cast<wchar_t>(std::towupper(enumValue[0])), enumValue.substr(1), propertyType);

        // Degrade to the enum's own name rather than taking the window with us.
        //
        // Adding a value to an enum that the Settings UI builds a dropdown from
        // means adding a string for it too, and forgetting is not a blank row -
        // the lookup is fatal, so the whole Settings UI dies the moment it is
        // opened, in a build that compiled, packaged and passed its tests. That
        // happened here on 2026-09-09 with SettingsTarget::SettingsUITab, in the
        // Dev slot, where the crash lands on the app I actually work in.
        //
        // A missing label is a cosmetic defect and should read as one. The
        // dropdown shows "SettingsUITab" instead of "Settings UI, as a tab",
        // which is ugly, obvious, and reported by
        // tools\Check-SettingsModelConsistency.ps1 before it can ship.
        if (!HasLibraryResourceWithName(fmtKey))
        {
            return hstring{ enumValue };
        }

        return GetLibraryResourceString(fmtKey);
    }

    winrt::hstring JoinList(const winrt::Windows::Foundation::Collections::IVector<winrt::hstring>& list)
    {
        if (!list)
        {
            return {};
        }
        std::wstring joined;
        for (const auto& entry : list)
        {
            if (!joined.empty())
            {
                joined.append(L", ");
            }
            joined.append(entry);
        }
        return winrt::hstring{ joined };
    }

    winrt::Windows::Foundation::Collections::IVector<winrt::hstring> SplitList(const std::wstring_view text)
    {
        std::vector<winrt::hstring> entries;
        for (const auto& part : til::split_iterator{ text, L',' })
        {
            const auto trimmed = til::trim(part, L' ');
            if (!trimmed.empty())
            {
                entries.emplace_back(trimmed);
            }
        }
        // An empty list is stored as nothing at all, so the key drops out of
        // settings.json instead of persisting as a confusing empty array.
        if (entries.empty())
        {
            return nullptr;
        }
        return winrt::single_threaded_vector<winrt::hstring>(std::move(entries));
    }

    hstring ColorToHexString(const winrt::Windows::UI::Color& color)
    {
        return hstring{ fmt::format(FMT_COMPILE(L"#{:02X}{:02X}{:02X}"), color.R, color.G, color.B) };
    }

    hstring FormatAccessibleName(const std::wstring_view headerResourceKey, const std::wstring_view value)
    {
        return til::hstring_format(FMT_COMPILE(L"{}: {}"), GetLibraryResourceString(headerResourceKey), value);
    }

    // Returns the control that should actually receive focus for a resolved
    // search-navigation target.
    Controls::Control ResolveFocusTarget(const Controls::Control& element)
    {
        if (!element)
        {
            return element;
        }

        winrt::Windows::Foundation::IInspectable content{ nullptr };
        if (const auto expander = element.try_as<Editor::SettingsExpander>())
        {
            content = expander.Content();
        }
        else if (const auto card = element.try_as<Editor::SettingsCard>())
        {
            content = card.Content();
        }

        if (content)
        {
            if (const auto contentControl = content.try_as<Controls::Control>())
            {
                return contentControl;
            }
        }
        return element;
    }

    safe_void_coroutine ExpandAncestorsAndBringIntoView(FrameworkElement root, Controls::Control control)
    {
        if (!control)
        {
            co_return;
        }

        if (root)
        {
            std::unordered_set<::IInspectable*> visited;
            auto insideExpander = false;
            _expandAncestorsToReveal(root, control, visited, insideExpander);

            // Force a layout pass so the now-visible content is realized/measured
            // before we bring it into view.
            root.UpdateLayout();

            // A group that is open from the start, because its markup says so or
            // because it was left open, plays its expand animation as the page
            // loads. That is why this asks whether the target is in a group, not
            // whether the group had to be opened. Reduced motion doesn't skip the
            // wait either: the animation moves a RenderTransform, which makes it
            // independent, and AllowDependentAnimations doesn't stop those.
            if (insideExpander)
            {
                // SettingsExpander's expand animation slides its content in via a RenderTransform
                // over 0:0:0.333 (see SettingsControlsStyle.xaml). UpdateLayout()
                // above already reflects the final layout size, but StartBringIntoView() below
                // measures the current (still-animating) visual position, so calling it too early
                // undershoots the scroll target. Wait out the animation first.
                const auto dispatcher = control.Dispatcher();
                co_await winrt::resume_after(std::chrono::milliseconds{ 333 });
                co_await wil::resume_foreground(dispatcher);
            }
        }

        control.StartBringIntoView();
        if (!control.Focus(FocusState::Programmatic))
        {
            // A number box, for one, can't take the focus itself, only the text box in it can.
            // Without this the focus stays in the search box, with its list of results open.
            if (const auto inner = Input::FocusManager::FindFirstFocusableElement(control).try_as<Controls::Control>())
            {
                inner.Focus(FocusState::Programmatic);
            }
        }
    }

    // Sends the editor to one topic on the Documentation page. The window root a page is
    // handed in NavigateToPageArgs *is* the MainPage, so the cast is the whole of it --
    // but it is a weak reference on the caller's side, so a null one is expected rather
    // than exceptional and must not be passed to try_as.
    void OpenDocumentationTopic(const Editor::IHostedInWindow& windowRoot, const winrt::hstring& topicElementName)
    {
        if (!windowRoot)
        {
            return;
        }
        if (const auto mainPage = windowRoot.try_as<Editor::MainPage>())
        {
            mainPage.NavigateToDocumentationTopic(topicElementName);
        }
    }

    // Depth-first search of the visual tree under 'root' for the first KeyChordListener.
    Editor::KeyChordListener FindKeyChordListener(const DependencyObject& root)
    {
        if (!root)
        {
            return nullptr;
        }
        if (const auto listener = root.try_as<Editor::KeyChordListener>())
        {
            return listener;
        }
        const auto count = Media::VisualTreeHelper::GetChildrenCount(root);
        for (int32_t i = 0; i < count; ++i)
        {
            const auto child = Media::VisualTreeHelper::GetChild(root, i);
            if (const auto found = FindKeyChordListener(child))
            {
                return found;
            }
        }
        return nullptr;
    }

    // Depth-first search of the visual tree under 'root' for the first focusable, visible
    // control (e.g. a key chord row's edit pencil), used to restore focus to a row after it
    // leaves edit mode.
    Controls::Control FindFirstFocusable(const DependencyObject& root)
    {
        if (!root)
        {
            return nullptr;
        }
        if (const auto control = root.try_as<Controls::Control>())
        {
            if (control.IsTabStop() && control.IsEnabled() && control.Visibility() == Visibility::Visible)
            {
                return control;
            }
        }
        const auto count = Media::VisualTreeHelper::GetChildrenCount(root);
        for (int32_t i = 0; i < count; ++i)
        {
            const auto child = Media::VisualTreeHelper::GetChild(root, i);
            if (const auto found = FindFirstFocusable(child))
            {
                return found;
            }
        }
        return nullptr;
    }
}
