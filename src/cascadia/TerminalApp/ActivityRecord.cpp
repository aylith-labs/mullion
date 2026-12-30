// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ActivityRecord.h"

#include "Pane.h"
#include "../../types/inc/utils.hpp"

#include <winrt/Windows.Data.Json.h>

namespace AL = ::Microsoft::Terminal::ActivityLog;

using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::TerminalConnection;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace TerminalApp::ActivityRecord
{
    namespace
    {
        std::wstring stateName(const ConnectionState state)
        {
            switch (state)
            {
            case ConnectionState::NotConnected:
                return L"notConnected";
            case ConnectionState::Connecting:
                return L"connecting";
            case ConnectionState::Connected:
                return L"connected";
            case ConnectionState::Closing:
                return L"closing";
            case ConnectionState::Closed:
                return L"closed";
            case ConnectionState::Failed:
                return L"failed";
            default:
                return fmt::format(FMT_COMPILE(L"{}"), static_cast<int32_t>(state));
            }
        }

        // "TerminalApp.SettingsPaneContent" -> "settings". The class name is
        // the one thing every content type has, and a new one shows up named
        // rather than as a blank.
        std::wstring contentName(const winrt::TerminalApp::IPaneContent& content)
        {
            std::wstring name{ winrt::get_class_name(content) };
            if (const auto dot = name.find_last_of(L'.'); dot != std::wstring::npos)
            {
                name.erase(0, dot + 1);
            }
            constexpr std::wstring_view suffix{ L"PaneContent" };
            if (name.size() > suffix.size() && name.ends_with(suffix))
            {
                name.resize(name.size() - suffix.size());
            }
            if (!name.empty())
            {
                name[0] = til::tolower_ascii(name[0]);
            }
            return name;
        }
    }

    std::wstring ActionName(const ShortcutAction action)
    {
        try
        {
            // No args: ToJson then writes the bare key, "closeTab", which is
            // exactly settings.json's name for it.
            const auto list = winrt::single_threaded_vector<ActionAndArgs>({ ActionAndArgs{ action, nullptr } });
            const auto json = ActionAndArgs::Serialize(list);
            winrt::Windows::Data::Json::JsonObject obj{ nullptr };
            if (winrt::Windows::Data::Json::JsonObject::TryParse(json, obj) && obj && obj.HasKey(L"actions"))
            {
                const auto actions = obj.GetNamedArray(L"actions");
                if (actions.Size() > 0)
                {
                    const auto first = actions.GetAt(0);
                    if (first.ValueType() == winrt::Windows::Data::Json::JsonValueType::String)
                    {
                        return std::wstring{ first.GetString() };
                    }
                }
            }
        }
        catch (...)
        {
        }
        // An action with no settings name (an internal one): its number is
        // still something to search the source for.
        return fmt::format(FMT_COMPILE(L"action#{}"), static_cast<int32_t>(action));
    }

    ActivityCause::Cause ForAction(const ShortcutAction action) noexcept
    {
        ActivityCause::Cause cause;
        cause.actionId = static_cast<int32_t>(action);
        return cause;
    }

    void ApplyCause(AL::Entry& entry, const ActivityCause::Cause& cause)
    {
        entry.cause = cause.cause;
        entry.action = !cause.action.empty() ? cause.action :
                       cause.actionId >= 0   ? ActionName(static_cast<ShortcutAction>(cause.actionId)) :
                                               std::wstring{};
        entry.detail = cause.detail;
        if (!cause.caller.empty())
        {
            entry.caller = cause.caller;
        }
        if (!cause.reason.empty())
        {
            entry.reason = cause.reason;
        }
        if (!cause.origin.by.empty())
        {
            entry.origin = cause.origin;
        }
    }

    void DescribeContent(AL::Entry& entry, const winrt::TerminalApp::IPaneContent& content)
    {
        if (!content)
        {
            return;
        }

        try
        {
            entry.title = content.Title();
        }
        catch (...)
        {
        }

        const auto terminal = content.try_as<winrt::TerminalApp::TerminalPaneContent>();
        if (!terminal)
        {
            entry.content = contentName(content);
            return;
        }

        entry.content = L"terminal";
        try
        {
            if (const auto profile = terminal.GetProfile())
            {
                entry.profileName = profile.Name();
                entry.profileGuid = ::Microsoft::Console::Utils::GuidToString(profile.Guid());
            }
        }
        catch (...)
        {
        }

        const auto control = terminal.GetTermControl();
        const auto connection = control ? control.Connection() : nullptr;
        if (!connection)
        {
            return;
        }

        entry.sessionId = ::Microsoft::Console::Utils::GuidToString(connection.SessionId());
        entry.connectionState = stateName(connection.State());

        if (const auto conpty = connection.try_as<ConptyConnection>())
        {
            entry.commandLine = conpty.Commandline();
            // Zero once the process has gone: _LastConPtyClientDisconnected
            // drops the handle, and processExit already said who it was.
            if (const auto handle = reinterpret_cast<HANDLE>(conpty.RootProcessHandle()))
            {
                entry.pid = ::GetProcessId(handle);
                try
                {
                    entry.exe = wil::QueryFullProcessImageNameW<std::wstring>(handle);
                }
                catch (...)
                {
                }
            }
        }
    }

    void PaneClosing(const winrt::TerminalApp::IPaneContent& content, const std::optional<uint32_t> paneId) noexcept
    try
    {
        if (!content || !AL::Enabled())
        {
            return;
        }

        const auto cause = ActivityCause::Current();
        // Leaving for another window, not closing: the move path records the
        // tabMove/paneMove, and the control lives on over there.
        if (cause.moving)
        {
            return;
        }

        AL::Entry entry;
        entry.kind = AL::Kind::PaneClose;
        entry.paneId = paneId;
        DescribeContent(entry, content);
        ApplyCause(entry, cause);
        AL::Record(entry);
    }
    CATCH_LOG()

    std::wstring SessionsOf(const std::shared_ptr<Pane>& root, uint32_t& paneCount)
    {
        std::wstring sessions;
        paneCount = 0;
        if (!root)
        {
            return sessions;
        }
        root->WalkTree([&](const auto& pane) {
            if (!pane->GetContent())
            {
                return;
            }
            paneCount++;
            if (const auto control = pane->GetTerminalControl())
            {
                if (const auto connection = control.Connection())
                {
                    if (!sessions.empty())
                    {
                        sessions += L',';
                    }
                    sessions += ::Microsoft::Console::Utils::GuidToString(connection.SessionId());
                }
            }
        });
        return sessions;
    }
}
