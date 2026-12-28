// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "KeyChordListener.h"
#include "KeyChordListener.g.cpp"

using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Data;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::System;
using namespace winrt::Windows::UI::Xaml::Input;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    DependencyProperty KeyChordListener::_KeysProperty{ nullptr };

    // The ModifierKeys have been sorted by value.
    // Not just binary search, but also your CPU likes sorted data.
    static constexpr std::array ModifierKeys{
        VirtualKey::Shift,
        VirtualKey::Control,
        VirtualKey::Menu,
        VirtualKey::LeftWindows,
        VirtualKey::RightWindows,
        VirtualKey::LeftShift,
        VirtualKey::LeftControl,
        VirtualKey::RightControl,
        VirtualKey::LeftMenu,
        VirtualKey::RightMenu
    };

    static VirtualKeyModifiers _GetModifiers()
    {
        const auto window{ CoreWindow::GetForCurrentThread() };

        auto flags = VirtualKeyModifiers::None;
        for (const auto mod : ModifierKeys)
        {
            const auto state = window.GetKeyState(mod);
            const auto isDown = WI_IsFlagSet(state, CoreVirtualKeyStates::Down);

            if (isDown)
            {
                switch (mod)
                {
                case VirtualKey::Control:
                case VirtualKey::LeftControl:
                case VirtualKey::RightControl:
                    flags |= VirtualKeyModifiers::Control;
                    break;
                case VirtualKey::Menu:
                case VirtualKey::LeftMenu:
                case VirtualKey::RightMenu:
                    flags |= VirtualKeyModifiers::Menu;
                    break;
                case VirtualKey::Shift:
                case VirtualKey::LeftShift:
                    flags |= VirtualKeyModifiers::Shift;
                    break;
                case VirtualKey::LeftWindows:
                case VirtualKey::RightWindows:
                    flags |= VirtualKeyModifiers::Windows;
                    break;
                }
            }
        }
        return flags;
    }

    KeyChordListener::KeyChordListener()
    {
        InitializeComponent();
        _InitializeProperties();
    }

    // Moves keyboard focus into the inner text box so the control immediately begins
    // capturing the next key chord the user presses.
    void KeyChordListener::FocusInput()
    {
        if (auto tb{ FindName(L"KeyChordTextBox").try_as<TextBox>() })
        {
            tb.Focus(FocusState::Programmatic);
        }
    }

    void KeyChordListener::_InitializeProperties()
    {
        // Initialize any KeyChordListener dependency properties here.
        // This performs a lazy load on these properties, instead of
        // initializing them when the DLL loads.
        if (!_KeysProperty)
        {
            _KeysProperty =
                DependencyProperty::Register(
                    L"Keys",
                    xaml_typename<Control::KeyChord>(),
                    xaml_typename<Editor::KeyChordListener>(),
                    PropertyMetadata{ nullptr, PropertyChangedCallback{ &KeyChordListener::_OnKeysChanged } });
        }
    }

    void KeyChordListener::_OnKeysChanged(const DependencyObject& d, const DependencyPropertyChangedEventArgs& e)
    {
        if (auto control{ d.try_as<Editor::KeyChordListener>() })
        {
            auto controlImpl{ get_self<KeyChordListener>(control) };
            auto tb{ controlImpl->FindName(L"KeyChordTextBox").as<TextBox>() };
            const auto keys{ unbox_value<Control::KeyChord>(e.NewValue()) };
            tb.Text(Model::KeyChordSerialization::ToString(keys));
            controlImpl->_addNextKey = false;
            controlImpl->AddKeyButton().IsEnabled(static_cast<bool>(keys));
            if (auto automationPeer{ Automation::Peers::FrameworkElementAutomationPeer::FromElement(tb) })
            {
                automationPeer.RaiseNotificationEvent(
                    Automation::Peers::AutomationNotificationKind::ActionCompleted,
                    Automation::Peers::AutomationNotificationProcessing::MostRecent,
                    tb.Text(),
                    L"KeyChordListenerText");
            }
        }
    }

    void KeyChordListener::KeyChordTextBox_KeyDown(const IInspectable& /*sender*/, const KeyRoutedEventArgs& e)
    {
        const auto key{ e.OriginalKey() };
        for (const auto mod : ModifierKeys)
        {
            if (key == mod)
            {
                // Ignore modifier keys
                return;
            }
        }

        const auto modifiers{ _GetModifiers() };
        if (key == VirtualKey::Tab && (modifiers == VirtualKeyModifiers::None || modifiers == VirtualKeyModifiers::Shift))
        {
            // [Shift]+[Tab] && [Tab] are needed for keyboard navigation
            return;
        }

        // Permitted key events are used to update _Keys
        Control::KeyChord keys{ modifiers, static_cast<int32_t>(key), 0 };
        if (_addNextKey)
        {
            keys.Previous(Keys());
        }
        Keys(keys);
        e.Handled(true);
    }

    // Walking away means there is no next key after all.
    void KeyChordListener::KeyChordTextBox_LostFocus(const IInspectable& sender, const RoutedEventArgs& /*e*/)
    {
        if (_addNextKey)
        {
            _addNextKey = false;
            sender.as<TextBox>().Text(Model::KeyChordSerialization::ToString(Keys()));
        }
    }

    void KeyChordListener::AddKey_Click(const IInspectable& /*sender*/, const RoutedEventArgs& /*e*/)
    {
        const auto keys{ Keys() };
        if (!keys)
        {
            return;
        }
        _addNextKey = true;
        if (const auto tb{ FindName(L"KeyChordTextBox").try_as<TextBox>() })
        {
            tb.Text(Model::KeyChordSerialization::ToString(keys) + L" \x2026");
        }
        FocusInput();
    }
}
