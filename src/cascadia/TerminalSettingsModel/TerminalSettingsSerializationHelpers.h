/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- TerminalSettingsSerializationHelpers.h

Abstract:
- Specializations of the JsonUtils helpers for things that might end up in a
  settings document.

--*/

#pragma once

#include "pch.h"

#include "JsonUtils.h"
#include "SettingsTypes.h"
#include "ModelSerializationHelpers.h"
#include "MediaResourceSupport.h"

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Core::CursorStyle)
{
    static constexpr std::array<pair_type, 6> mappings = {
        pair_type{ "bar", ValueType::Bar },
        pair_type{ "vintage", ValueType::Vintage },
        pair_type{ "underscore", ValueType::Underscore },
        pair_type{ "doubleUnderscore", ValueType::DoubleUnderscore },
        pair_type{ "filledBox", ValueType::FilledBox },
        pair_type{ "emptyBox", ValueType::EmptyBox }
    };
};

// Type Description:
// - Helper for converting a user-specified adjustTextMode value to its corresponding enum
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Core::AdjustTextMode)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "never", ValueType::Never },
        pair_type{ "indexed", ValueType::Indexed },
        pair_type{ "always", ValueType::Always },
        pair_type{ "automatic", ValueType::Automatic },
    };

    // Override mapping parser to add boolean parsing
    ::winrt::Microsoft::Terminal::Core::AdjustTextMode FromJson(const Json::Value& json)
    {
        if (json.isBool())
        {
            return json.asBool() ? ValueType::Indexed : ValueType::Never;
        }
        return EnumMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return EnumMapper::CanConvert(json) || json.isBool();
    }

    using EnumMapper::TypeDescription;
};

JSON_ENUM_MAPPER(::winrt::Windows::UI::Xaml::Media::Stretch)
{
    static constexpr std::array<pair_type, 4> mappings = {
        pair_type{ "uniformToFill", ValueType::UniformToFill },
        pair_type{ "none", ValueType::None },
        pair_type{ "fill", ValueType::Fill },
        pair_type{ "uniform", ValueType::Uniform }
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::ShaderAnimation)
{
    static constexpr std::array<pair_type, 3> mappings = {
        pair_type{ "always", ValueType::Always },
        pair_type{ "focused", ValueType::Focused },
        pair_type{ "never", ValueType::Never }
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::GradientMotion)
{
    static constexpr std::array<pair_type, 4> mappings = {
        pair_type{ "none", ValueType::None },
        pair_type{ "drift", ValueType::Drift },
        pair_type{ "breathe", ValueType::Breathe },
        pair_type{ "orbit", ValueType::Orbit }
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::ScrollbarState)
{
    static constexpr std::array<pair_type, 3> mappings = {
        pair_type{ "visible", ValueType::Visible },
        pair_type{ "hidden", ValueType::Hidden },
        pair_type{ "always", ValueType::Always }
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Core::MatchMode)
{
    static constexpr std::array<pair_type, 2> mappings = {
        pair_type{ "none", ValueType::None },
        pair_type{ "all", ValueType::All }
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::ConfirmOnClose)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "never", ValueType::Never },
        pair_type{ "automatic", ValueType::Automatic },
        pair_type{ "always", ValueType::Always },
        pair_type{ "moreThanTabs", ValueType::MoreThanTabs },
    };

    auto FromJson(const Json::Value& json)
    {
        return BaseEnumMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return BaseEnumMapper::CanConvert(json);
    }
};

JSON_FLAG_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::BellStyle)
{
    static constexpr std::array<pair_type, 7> mappings = {
        pair_type{ "none", AllClear },
        pair_type{ "audible", ValueType::Audible },
        pair_type{ "visual", ValueType::Window | ValueType::Taskbar },
        pair_type{ "window", ValueType::Window },
        pair_type{ "taskbar", ValueType::Taskbar },
        pair_type{ "notification", ValueType::Notification },
        pair_type{ "all", AllSet },
    };

    auto FromJson(const Json::Value& json)
    {
        if (json.isBool())
        {
            return json.asBool() ? AllSet : AllClear;
        }
        return BaseFlagMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return BaseFlagMapper::CanConvert(json) || json.isBool();
    }

    Json::Value ToJson(const ::winrt::Microsoft::Terminal::Settings::Model::BellStyle& bellStyle)
    {
        return BaseFlagMapper::ToJson(bellStyle);
    }
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::CommandFinishNotification)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "never", ValueType::Never },
        pair_type{ "unfocused", ValueType::Unfocused },
        pair_type{ "always", ValueType::Always },
    };
};

JSON_FLAG_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::CommandFinishAction)
{
    JSON_MAPPINGS(5) = {
        pair_type{ "none", AllClear },
        pair_type{ "tab", ValueType::Tab },
        pair_type{ "taskbar", ValueType::Taskbar },
        pair_type{ "notification", ValueType::Notification },
        pair_type{ "all", AllSet },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::ConvergedAlignment)
{
    // reduce repetition
    static constexpr std::array<pair_type, 9> mappings = {
        pair_type{ "center", ValueType::Horizontal_Center | ValueType::Vertical_Center },
        pair_type{ "topLeft", ValueType::Horizontal_Left | ValueType::Vertical_Top },
        pair_type{ "bottomLeft", ValueType::Horizontal_Left | ValueType::Vertical_Bottom },
        pair_type{ "left", ValueType::Horizontal_Left | ValueType::Vertical_Center },
        pair_type{ "topRight", ValueType::Horizontal_Right | ValueType::Vertical_Top },
        pair_type{ "bottomRight", ValueType::Horizontal_Right | ValueType::Vertical_Bottom },
        pair_type{ "right", ValueType::Horizontal_Right | ValueType::Vertical_Center },
        pair_type{ "top", ValueType::Horizontal_Center | ValueType::Vertical_Top },
        pair_type{ "bottom", ValueType::Horizontal_Center | ValueType::Vertical_Bottom }
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::TextAntialiasingMode)
{
    static constexpr std::array<pair_type, 3> mappings = {
        pair_type{ "grayscale", ValueType::Grayscale },
        pair_type{ "cleartype", ValueType::Cleartype },
        pair_type{ "aliased", ValueType::Aliased }
    };
};

// Type Description:
// - Helper for converting a user-specified closeOnExit value to its corresponding enum
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::CloseOnExitMode)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "always", ValueType::Always },
        pair_type{ "graceful", ValueType::Graceful },
        pair_type{ "never", ValueType::Never },
        pair_type{ "automatic", ValueType::Automatic },
    };

    // Override mapping parser to add boolean parsing
    ::winrt::Microsoft::Terminal::Settings::Model::CloseOnExitMode FromJson(const Json::Value& json)
    {
        if (json.isBool())
        {
            return json.asBool() ? ValueType::Graceful : ValueType::Never;
        }
        return EnumMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return EnumMapper::CanConvert(json) || json.isBool();
    }

    using EnumMapper::TypeDescription;
};

// This specialization isn't using JSON_ENUM_MAPPER because we need to have a different
// value type (unsigned int) and return type (FontWeight struct). JSON_ENUM_MAPPER
// expects that the value type _is_ the return type.
template<>
struct ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<::winrt::Windows::UI::Text::FontWeight> :
    public ::Microsoft::Terminal::Settings::Model::JsonUtils::EnumMapper<
        uint16_t,
        ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<::winrt::Windows::UI::Text::FontWeight>>
{
    // The original parser used the font weight getters Bold(), Normal(), etc.
    // They were both cumbersome and *not constant expressions*
    JSON_MAPPINGS(11) = {
        pair_type{ "thin", static_cast<uint16_t>(100u) },
        pair_type{ "extra-light", static_cast<uint16_t>(200u) },
        pair_type{ "light", static_cast<uint16_t>(300u) },
        pair_type{ "semi-light", static_cast<uint16_t>(350u) },
        pair_type{ "normal", static_cast<uint16_t>(400u) },
        pair_type{ "medium", static_cast<uint16_t>(500u) },
        pair_type{ "semi-bold", static_cast<uint16_t>(600u) },
        pair_type{ "bold", static_cast<uint16_t>(700u) },
        pair_type{ "extra-bold", static_cast<uint16_t>(800u) },
        pair_type{ "black", static_cast<uint16_t>(900u) },
        pair_type{ "extra-black", static_cast<uint16_t>(950u) },
    };

    // Override mapping parser to add unsigned int parsing
    auto FromJson(const Json::Value& json)
    {
        unsigned int value{ 400 };
        if (json.isUInt())
        {
            value = json.asUInt();
        }
        else
        {
            value = BaseEnumMapper::FromJson(json);
        }

        ::winrt::Windows::UI::Text::FontWeight weight{
            static_cast<uint16_t>(std::clamp(value, 100u, 990u))
        };
        return weight;
    }

    Json::Value ToJson(const ::winrt::Windows::UI::Text::FontWeight& val)
    {
        const auto weight{ val.Weight };
        try
        {
            return BaseEnumMapper::ToJson(weight);
        }
        catch (SerializationError&)
        {
            return weight;
        }
    }

    bool CanConvert(const Json::Value& json)
    {
        return BaseEnumMapper::CanConvert(json) || json.isUInt();
    }

    std::string TypeDescription() const
    {
        return EnumMapper::TypeDescription() + " or number";
    }
};

JSON_ENUM_MAPPER(::winrt::Windows::UI::Xaml::ElementTheme)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "system", ValueType::Default },
        pair_type{ "light", ValueType::Light },
        pair_type{ "dark", ValueType::Dark },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::NewTabPosition)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "afterLastTab", ValueType::AfterLastTab },
        pair_type{ "afterCurrentTab", ValueType::AfterCurrentTab },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::NewTabGroup)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "none", ValueType::None },
        pair_type{ "currentTab", ValueType::CurrentTab },
        pair_type{ "folder", ValueType::Folder },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::FirstWindowPreference)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "defaultProfile", ValueType::DefaultProfile },
        pair_type{ "persistedLayoutAndContent", ValueType::PersistedLayoutAndContent },
        pair_type{ "persistedLayout", ValueType::PersistedLayout },

        // Keep deprecated keys last, so when they get serialized again they aren't written out
        pair_type{ "persistedWindowLayout", ValueType::PersistedLayoutAndContent },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::ResumeSessionNotification)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "silent", ValueType::Silent },
        pair_type{ "toast", ValueType::Toast },
        pair_type{ "confirm", ValueType::Confirm },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::LaunchMode)
{
    JSON_MAPPINGS(8) = {
        pair_type{ "default", ValueType::DefaultMode },
        pair_type{ "maximized", ValueType::MaximizedMode },
        pair_type{ "fullscreen", ValueType::FullscreenMode },
        pair_type{ "maximizedFullscreen", ValueType::MaximizedMode | ValueType::FullscreenMode },
        pair_type{ "focus", ValueType::FocusMode },
        pair_type{ "maximizedFocus", ValueType::MaximizedFocusMode },
        pair_type{ "fullscreenFocus", ValueType::FullscreenMode | ValueType::FocusMode },
        pair_type{ "maximizedFullscreenFocus", ValueType::MaximizedMode | ValueType::FullscreenMode | ValueType::FocusMode },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "equal", ValueType::Equal },
        pair_type{ "titleLength", ValueType::SizeToContent },
        pair_type{ "compact", ValueType::Compact },
    };
};

JSON_ENUM_MAPPER(winrt::Microsoft::Terminal::Settings::Model::ExpandCommandType)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "profiles", ValueType::Profiles },
        pair_type{ "schemes", ValueType::ColorSchemes },
    };
};

JSON_FLAG_MAPPER(::winrt::Microsoft::Terminal::Control::CopyFormat)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "none", AllClear },
        pair_type{ "html", ValueType::HTML },
        pair_type{ "rtf", ValueType::RTF },
        pair_type{ "all", AllSet },
    };

    auto FromJson(const Json::Value& json)
    {
        if (json.isBool())
        {
            return json.asBool() ? AllSet : AllClear;
        }
        return BaseFlagMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return BaseFlagMapper::CanConvert(json) || json.isBool();
    }
};

template<>
struct ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<::winrt::Microsoft::Terminal::Settings::Model::LaunchPosition>
{
    ::winrt::Microsoft::Terminal::Settings::Model::LaunchPosition FromJson(const Json::Value& json)
    {
        return LaunchPositionFromString(json.asString());
    }

    bool CanConvert(const Json::Value& json)
    {
        return json.isString();
    }

    Json::Value ToJson(const ::winrt::Microsoft::Terminal::Settings::Model::LaunchPosition& val)
    {
        std::stringstream ss;
        if (val.X)
        {
            ss << val.X.Value();
        }
        ss << ",";
        if (val.Y)
        {
            ss << val.Y.Value();
        }
        return ss.str();
    }

    std::string TypeDescription() const
    {
        return "x, y";
    }
};

struct IntAsFloatPercentConversionTrait : ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<float>
{
    float FromJson(const Json::Value& json)
    {
        return static_cast<float>(json.asUInt()) / 100.0f;
    }

    bool CanConvert(const Json::Value& json)
    {
        if (!json.isUInt())
        {
            return false;
        }
        const auto value = json.asUInt();
        return value >= 0 && value <= 100;
    }

    Json::Value ToJson(const float val)
    {
        return std::clamp(::base::saturated_cast<uint32_t>(std::round(val * 100.0f)), 0u, 100u);
    }

    std::string TypeDescription() const
    {
        return "number (>= 0, <=100)";
    }
};

// Possible FocusDirection values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::FocusDirection)
{
    JSON_MAPPINGS(10) = {
        pair_type{ "left", ValueType::Left },
        pair_type{ "right", ValueType::Right },
        pair_type{ "up", ValueType::Up },
        pair_type{ "down", ValueType::Down },
        pair_type{ "previous", ValueType::Previous },
        pair_type{ "previousInOrder", ValueType::PreviousInOrder },
        pair_type{ "nextInOrder", ValueType::NextInOrder },
        pair_type{ "first", ValueType::First },
        pair_type{ "parent", ValueType::Parent },
        pair_type{ "child", ValueType::Child },
    };
};

// Possible ResizeDirection values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::ResizeDirection)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "left", ValueType::Left },
        pair_type{ "right", ValueType::Right },
        pair_type{ "up", ValueType::Up },
        pair_type{ "down", ValueType::Down }
    };
};

// Possible SplitState values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::SplitDirection)
{
    JSON_MAPPINGS(7) = {
        pair_type{ "auto", ValueType::Automatic },
        pair_type{ "up", ValueType::Up },
        pair_type{ "right", ValueType::Right },
        pair_type{ "down", ValueType::Down },
        pair_type{ "left", ValueType::Left },
        pair_type{ "vertical", ValueType::Right },
        pair_type{ "horizontal", ValueType::Down },
    };
};

// Possible SplitType values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::SplitType)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "manual", ValueType::Manual },
        pair_type{ "duplicate", ValueType::Duplicate },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::SettingsTarget)
{
    JSON_MAPPINGS(6) = {
        pair_type{ "settingsFile", ValueType::SettingsFile },
        pair_type{ "defaultsFile", ValueType::DefaultsFile },
        pair_type{ "allFiles", ValueType::AllFiles },
        pair_type{ "settingsUI", ValueType::SettingsUI },
        pair_type{ "directory", ValueType::Directory },
        pair_type{ "settingsUITab", ValueType::SettingsUITab }
    };
};

JSON_ENUM_MAPPER(::winrt::Windows::System::VirtualKey)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "ctrl", ValueType::Control },
        pair_type{ "alt", ValueType::Menu },
        pair_type{ "shift", ValueType::Shift },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::TabSwitcherMode)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "mru", ValueType::MostRecentlyUsed },
        pair_type{ "inOrder", ValueType::InOrder },
        pair_type{ "disabled", ValueType::Disabled },
    };

    auto FromJson(const Json::Value& json)
    {
        if (json.isBool())
        {
            return json.asBool() ? ValueType::MostRecentlyUsed : ValueType::Disabled;
        }
        return BaseEnumMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return BaseEnumMapper::CanConvert(json) || json.isBool();
    }
};

// Possible Direction values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::MoveTabDirection)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "forward", ValueType::Forward },
        pair_type{ "backward", ValueType::Backward },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::CommandPaletteLaunchMode)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "action", ValueType::Action },
        pair_type{ "commandLine", ValueType::CommandLine },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::FindMatchDirection)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "next", ValueType::Next },
        pair_type{ "prev", ValueType::Previous },
    };
};

JSON_FLAG_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::SuggestionsSource)
{
    static constexpr std::array<pair_type, 7> mappings = {
        pair_type{ "none", AllClear },
        pair_type{ "tasks", ValueType::Tasks },
        pair_type{ "snippets", ValueType::Tasks },
        pair_type{ "commandHistory", ValueType::CommandHistory },
        pair_type{ "directoryHistory", ValueType::DirectoryHistory },
        pair_type{ "quickFix", ValueType::QuickFixes },
        pair_type{ "all", AllSet },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::WindowingMode)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "useNew", ValueType::UseNew },
        pair_type{ "useAnyExisting", ValueType::UseAnyExisting },
        pair_type{ "useExisting", ValueType::UseExisting },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::DesktopBehavior)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "any", ValueType::Any },
        pair_type{ "toCurrent", ValueType::ToCurrent },
        pair_type{ "onCurrent", ValueType::OnCurrent },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::MonitorBehavior)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "any", ValueType::Any },
        pair_type{ "toCurrent", ValueType::ToCurrent },
        pair_type{ "toMouse", ValueType::ToMouse },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::LinkLabelAction)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "open", ValueType::Open },
        pair_type{ "copy", ValueType::Copy },
        pair_type{ "showCard", ValueType::ShowCard },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::ClearBufferType)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "all", ValueType::All },
        pair_type{ "screen", ValueType::Screen },
        pair_type{ "scrollback", ValueType::Scrollback },
    };
};

JSON_FLAG_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IntenseStyle)
{
    static constexpr std::array<pair_type, 4> mappings = {
        pair_type{ "none", AllClear },
        pair_type{ "bold", ValueType::Bold },
        pair_type{ "bright", ValueType::Bright },
        pair_type{ "all", AllSet },

    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage)
{
    ValueType FromJson(const Json::Value& json)
    {
        const auto name{ Detail::GetStringView(json) };
        for (const auto& pair : mappings)
        {
            if (pair.first == name)
            {
                return pair.second;
            }
        }

        // Unknown names may come from another version of Terminal. They must not prevent startup.
        return ValueType::IgnoredDeprecatedEntry;
    }

    JSON_MAPPINGS(1) = {
        pair_type{ "closeOnExitInfo", ValueType::CloseOnExitInfo },
    };
};

template<>
struct ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<winrt::Windows::Foundation::Collections::IVector<winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage>> :
    ConversionTrait<std::vector<winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage>>
{
    using ValueType = winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage;
    using Base = ConversionTrait<std::vector<ValueType>>;

    winrt::Windows::Foundation::Collections::IVector<ValueType> FromJson(const Json::Value& json)
    {
        return winrt::single_threaded_vector<ValueType>(Base::FromJson(json));
    }

    Json::Value ToJson(const winrt::Windows::Foundation::Collections::IVector<ValueType>& val)
    {
        Json::Value json{ Json::arrayValue };
        if (val)
        {
            ConversionTrait<ValueType> trait;
            for (const auto& message : val)
            {
                // Drop unknown and deprecated dismissals instead of writing the sentinel back to state.json.
                if (message != ValueType::IgnoredDeprecatedEntry)
                {
                    json.append(trait.ToJson(message));
                }
            }
        }
        return json;
    }
};

template<>
struct ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<winrt::Microsoft::Terminal::Settings::Model::ThemeColor>
{
    static constexpr std::string_view accentString{ "accent" };
    static constexpr std::string_view terminalBackgroundString{ "terminalBackground" };

    winrt::Microsoft::Terminal::Settings::Model::ThemeColor FromJson(const Json::Value& json)
    {
        if (json == Json::Value::null)
        {
            return nullptr;
        }
        const auto string{ Detail::GetStringView(json) };
        if (string == accentString)
        {
            return winrt::Microsoft::Terminal::Settings::Model::ThemeColor::FromAccent();
        }
        else if (string == terminalBackgroundString)
        {
            return winrt::Microsoft::Terminal::Settings::Model::ThemeColor::FromTerminalBackground();
        }
        else
        {
            return winrt::Microsoft::Terminal::Settings::Model::ThemeColor::FromColor(::Microsoft::Console::Utils::ColorFromHexString(string));
        }
    }

    bool CanConvert(const Json::Value& json)
    {
        if (json == Json::Value::null)
        {
            return true;
        }
        if (!json.isString())
        {
            return false;
        }

        const auto string{ Detail::GetStringView(json) };
        const auto isColorSpec = (string.length() == 9 || string.length() == 7 || string.length() == 4) && string.front() == '#';
        const auto isAccent = string == accentString;
        const auto isTerminalBackground = string == terminalBackgroundString;
        return isColorSpec || isAccent || isTerminalBackground;
    }

    Json::Value ToJson(const winrt::Microsoft::Terminal::Settings::Model::ThemeColor& val)
    {
        if (val == nullptr)
        {
            return Json::Value::null;
        }

        switch (val.ColorType())
        {
        case winrt::Microsoft::Terminal::Settings::Model::ThemeColorType::Accent:
        {
            return "accent";
        }
        case winrt::Microsoft::Terminal::Settings::Model::ThemeColorType::Color:
        {
            return til::u16u8(til::color{ val.Color() }.ToHexString(false));
        }
        case winrt::Microsoft::Terminal::Settings::Model::ThemeColorType::TerminalBackground:
        {
            return "terminalBackground";
        }
        }
        return til::u16u8(til::color{ val.Color() }.ToHexString(false));
    }

    std::string TypeDescription() const
    {
        return "ThemeColor (#rrggbb, #rgb, #rrggbbaa, accent, terminalBackground)";
    }
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "always", ValueType::Always },
        pair_type{ "hover", ValueType::Hover },
        pair_type{ "never", ValueType::Never },
        pair_type{ "activeOnly", ValueType::ActiveOnly },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IconStyle)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "default", ValueType::Default },
        pair_type{ "hidden", ValueType::Hidden },
        pair_type{ "monochrome", ValueType::Monochrome },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::TabPosition)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "top", ValueType::Top },
        pair_type{ "bottom", ValueType::Bottom },
        pair_type{ "left", ValueType::Left },
        pair_type{ "right", ValueType::Right },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::NewTabButtonPosition)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "bottom", ValueType::Bottom },
        pair_type{ "afterTabs", ValueType::AfterTabs },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::SettingsUIHost)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "tab", ValueType::Tab },
        pair_type{ "dialog", ValueType::Dialog },
        pair_type{ "window", ValueType::Window },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::MotionPreference)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "system", ValueType::System },
        pair_type{ "full", ValueType::Full },
        pair_type{ "reduced", ValueType::Reduced },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::AgentIconStyle)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "color", ValueType::Color },
        pair_type{ "monochrome", ValueType::Monochrome },
        pair_type{ "off", ValueType::Off },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::WorkingIndicatorStyle)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "animated", ValueType::Animated },
        pair_type{ "static", ValueType::Static },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::WorkingAnimation)
{
    JSON_MAPPINGS(6) = {
        pair_type{ "ring", ValueType::Ring },
        pair_type{ "dots", ValueType::Dots },
        pair_type{ "bars", ValueType::Bars },
        pair_type{ "pulse", ValueType::Pulse },
        pair_type{ "orbit", ValueType::Orbit },
        pair_type{ "braille", ValueType::Braille },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::WindowDock)
{
    JSON_MAPPINGS(5) = {
        pair_type{ "off", ValueType::Off },
        pair_type{ "top", ValueType::Top },
        pair_type{ "bottom", ValueType::Bottom },
        pair_type{ "left", ValueType::Left },
        pair_type{ "right", ValueType::Right },
    };
};

// Possible ScrollToMarkDirection values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::ScrollToMarkDirection)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "previous", ValueType::Previous },
        pair_type{ "next", ValueType::Next },
        pair_type{ "first", ValueType::First },
        pair_type{ "last", ValueType::Last },
    };
};

// Possible NewTabMenuEntryType values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::NewTabMenuEntryType)
{
    JSON_MAPPINGS(6) = {
        pair_type{ "profile", ValueType::Profile },
        pair_type{ "action", ValueType::Action },
        pair_type{ "separator", ValueType::Separator },
        pair_type{ "folder", ValueType::Folder },
        pair_type{ "remainingProfiles", ValueType::RemainingProfiles },
        pair_type{ "matchProfiles", ValueType::MatchProfiles },
    };
};

// Possible FolderEntryInlining values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::FolderEntryInlining)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "never", ValueType::Never },
        pair_type{ "auto", ValueType::Auto },
    };
};

// Possible HyperlinkFileTypeGroup values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkFileTypeGroup)
{
    JSON_MAPPINGS(9) = {
        pair_type{ "none", ValueType::None },
        pair_type{ "image", ValueType::Image },
        pair_type{ "video", ValueType::Video },
        pair_type{ "audio", ValueType::Audio },
        pair_type{ "media", ValueType::Media },
        pair_type{ "sourceCode", ValueType::SourceCode },
        pair_type{ "document", ValueType::Document },
        pair_type{ "archive", ValueType::Archive },
        pair_type{ "executable", ValueType::Executable },
    };
};

// Possible HyperlinkMatchKind values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkMatchKind)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "link", ValueType::Link },
        pair_type{ "text", ValueType::Text },
    };
};

// Possible PaneTitlebarVisibility values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::PaneTitlebarVisibility)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "never", ValueType::Never },
        pair_type{ "multiplePanes", ValueType::MultiplePanes },
        pair_type{ "always", ValueType::Always },
    };
};

// Possible HyperlinkIntegrationDisplayMode values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkIntegrationDisplayMode)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "none", ValueType::None },
        pair_type{ "above", ValueType::Above },
        pair_type{ "left", ValueType::Left },
    };
};

// Possible HyperlinkActionPlacement values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkActionPlacement)
{
    JSON_MAPPINGS(4) = {
        pair_type{ "farFromLink", ValueType::FarFromLink },
        pair_type{ "nearLink", ValueType::NearLink },

        // Keep deprecated keys last, so when they get serialized again they aren't written out.
        // These named an edge of the card; the card flips above the link when there is no room
        // below it, so which edge that was depended on where the card happened to land. A
        // settings file written before the rename keeps working and is rewritten to the new
        // spelling on the next save.
        pair_type{ "footer", ValueType::FarFromLink },
        pair_type{ "header", ValueType::NearLink },
    };
};

// Possible HyperlinkOpenAs values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkOpenAs)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "oneLine", ValueType::OneLine },
        pair_type{ "fullCard", ValueType::FullCard },
    };
};

// Possible HyperlinkWebDetails values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkWebDetails)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "always", ValueType::Always },
        pair_type{ "ask", ValueType::Ask },
        pair_type{ "never", ValueType::Never },
    };
};

// Possible HyperlinkClickModifier values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkClickModifier)
{
    JSON_MAPPINGS(9) = {
        pair_type{ "none", ValueType::None },
        pair_type{ "ctrl", ValueType::Ctrl },
        pair_type{ "alt", ValueType::Alt },
        pair_type{ "shift", ValueType::Shift },
        pair_type{ "win", ValueType::Win },
        pair_type{ "ctrlAlt", ValueType::CtrlAlt },
        pair_type{ "ctrlShift", ValueType::CtrlShift },
        pair_type{ "altShift", ValueType::AltShift },
        pair_type{ "ctrlAltShift", ValueType::CtrlAltShift },
    };
};

// Possible HyperlinkClickGesture values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::HyperlinkClickGesture)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "left", ValueType::LeftClick },
        pair_type{ "middle", ValueType::MiddleClick },
        pair_type{ "double", ValueType::DoubleClick },
    };
};

// Possible IntegrationMatcherKind values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IntegrationMatcherKind)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "link", ValueType::Link },
        pair_type{ "text", ValueType::Text },
    };
};

// Possible IntegrationFetchType values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IntegrationFetchType)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "http", ValueType::Http },
        pair_type{ "command", ValueType::Command },
    };
};

// Possible IntegrationFieldKind values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IntegrationFieldKind)
{
    JSON_MAPPINGS(7) = {
        pair_type{ "text", ValueType::Text },
        pair_type{ "title", ValueType::Title },
        pair_type{ "subtitle", ValueType::Subtitle },
        pair_type{ "badge", ValueType::Badge },
        pair_type{ "link", ValueType::Link },
        pair_type{ "image", ValueType::Image },
        pair_type{ "multiline", ValueType::Multiline },
    };
};

// Possible IntegrationTabKind values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IntegrationTabKind)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "body", ValueType::Body },
        pair_type{ "list", ValueType::List },
    };
};

// Possible IntegrationActionKind values
JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::IntegrationActionKind)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "button", ValueType::Button },
        pair_type{ "choice", ValueType::Choice },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Settings::Model::SelectOutputDirection)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "prev", ValueType::Previous },
        pair_type{ "next", ValueType::Next },
    };
};

template<>
struct ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<::winrt::Microsoft::Terminal::Control::SelectionColor>
{
    ::winrt::Microsoft::Terminal::Control::SelectionColor FromJson(const Json::Value& json)
    {
        const auto string = Detail::GetStringView(json);
        const auto isIndexed16 = string.size() == 3 && string.front() == 'i';
        til::color color;

        if (isIndexed16)
        {
            const auto indexStr = string.substr(1);
            const auto idx = til::parse_unsigned<uint8_t>(indexStr, 16);
            color.r = std::min<uint8_t>(idx.value_or(255), 15);
        }
        else
        {
            color = ::Microsoft::Console::Utils::ColorFromHexString(string);
        }

        winrt::Microsoft::Terminal::Control::SelectionColor selection;
        selection.Color(color);
        selection.IsIndex16(isIndexed16);
        return selection;
    }

    bool CanConvert(const Json::Value& json)
    {
        if (!json.isString())
        {
            return false;
        }

        const auto string = Detail::GetStringView(json);
        const auto isColorSpec = (string.length() == 9 || string.length() == 7 || string.length() == 4) && string.front() == '#';
        const auto isIndexedColor = string.size() == 3 && string.front() == 'i';
        return isColorSpec || isIndexedColor;
    }

    Json::Value ToJson(const ::winrt::Microsoft::Terminal::Control::SelectionColor& val)
    {
        const auto color = val.Color();
        if (val.IsIndex16())
        {
            return fmt::format("i{:02x}", color.R);
        }
        else
        {
            return ::Microsoft::Console::Utils::ColorToHexString(color);
        }
    }

    std::string TypeDescription() const
    {
        return "SelectionColor (#rrggbb, #rgb, #rrggbbaa, iNN)";
    }
};

template<>
struct ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<::winrt::Microsoft::Terminal::Settings::Model::IMediaResource>
{
    ::winrt::Microsoft::Terminal::Settings::Model::IMediaResource FromJson(const Json::Value& json)
    {
        if (json.isNull()) [[unlikely]]
        {
            // Do not use Empty here, as Empty is shared across all instances.
            return ::winrt::Microsoft::Terminal::Settings::Model::implementation::MediaResource::FromString(L"");
        }

        winrt::hstring string{ til::u8u16(Detail::GetStringView(json)) };
        return ::winrt::Microsoft::Terminal::Settings::Model::implementation::MediaResource::FromString(string);
    }

    bool CanConvert(const Json::Value& json)
    {
        return json.isString() || json.isNull();
    }

    Json::Value ToJson(const ::winrt::Microsoft::Terminal::Settings::Model::IMediaResource& val)
    {
        if (!val || val.Path() == winrt::hstring{})
        {
            // empty string becomes null (is this correct?)
            return Json::Value::nullSingleton();
        }

        return til::u16u8(val.Path());
    }

    std::string TypeDescription() const
    {
        return "file path";
    }
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::GraphicsAPI)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "automatic", ValueType::Automatic },
        pair_type{ "direct2d", ValueType::Direct2D },
        pair_type{ "direct3d11", ValueType::Direct3D11 },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::TextMeasurement)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "graphemes", ValueType::Graphemes },
        pair_type{ "wcswidth", ValueType::Wcswidth },
        pair_type{ "console", ValueType::Console },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::AmbiguousWidth)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "narrow", ValueType::Narrow },
        pair_type{ "wide", ValueType::Wide },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::DefaultInputScope)
{
    JSON_MAPPINGS(2) = {
        pair_type{ "default", ValueType::Default },
        pair_type{ "alphanumericHalfWidth", ValueType::AlphanumericHalfWidth },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::PathTranslationStyle)
{
    static constexpr std::array<pair_type, 5> mappings = {
        pair_type{ "none", ValueType::None },
        pair_type{ "wsl", ValueType::WSL },
        pair_type{ "cygwin", ValueType::Cygwin },
        pair_type{ "msys2", ValueType::MSYS2 },
        pair_type{ "mingw", ValueType::MinGW },
    };
};

JSON_ENUM_MAPPER(::winrt::Microsoft::Terminal::Control::WarnAboutMultiLinePaste)
{
    JSON_MAPPINGS(3) = {
        pair_type{ "automatic", ValueType::Automatic },
        pair_type{ "always", ValueType::Always },
        pair_type{ "never", ValueType::Never },
    };

    // Override mapping parser to add boolean parsing
    ::winrt::Microsoft::Terminal::Control::WarnAboutMultiLinePaste FromJson(const Json::Value& json)
    {
        if (json.isBool())
        {
            return json.asBool() ? ValueType::Automatic : ValueType::Never;
        }
        return EnumMapper::FromJson(json);
    }

    bool CanConvert(const Json::Value& json)
    {
        return EnumMapper::CanConvert(json) || json.isBool();
    }

    using EnumMapper::TypeDescription;
};
