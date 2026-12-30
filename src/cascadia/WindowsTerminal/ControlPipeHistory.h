/*++
Copyright (c) Microsoft Corporation Licensed under the MIT license.

Class Name:
- ControlPipeHistory.h

Abstract:
- Which programs used the control pipe before it asked, read from the activity
  log, for the one question about all of them at the first start after the
  update. Nobody is allowed anything by this.

--*/

#pragma once

#include "ControlPipeProtocol.h"
#include "../inc/OutsideControlActions.h"
#include "../inc/ActivityLogReader.h"

#include <winrt/Microsoft.Terminal.Settings.Model.h>

namespace ControlPipe
{
    // "2026-11-01T00:00:00.000Z" in milliseconds since 1970, or 0.
    inline int64_t MillisecondsOf(const std::wstring& timestamp) noexcept
    {
        SYSTEMTIME parts{};
        FILETIME time{};
        if (swscanf_s(timestamp.c_str(), L"%4hu-%2hu-%2huT%2hu:%2hu:%2hu.%3huZ", &parts.wYear, &parts.wMonth, &parts.wDay, &parts.wHour, &parts.wMinute, &parts.wSecond, &parts.wMilliseconds) != 7 ||
            !SystemTimeToFileTime(&parts, &time))
        {
            return 0;
        }
        static constexpr uint64_t unixEpoch = 116444736000000000;
        const auto ticks = (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
        return ticks < unixEpoch ? 0 : static_cast<int64_t>((ticks - unixEpoch) / 10000);
    }

    // Reads the whole log and the file of every program in it, so not on the UI
    // thread.
    inline void OfferFirstStart(const winrt::Microsoft::Terminal::Settings::Model::OutsideControl& control)
    {
        namespace MTSM = winrt::Microsoft::Terminal::Settings::Model;
        namespace AL = ::Microsoft::Terminal::ActivityLog;

        auto before = winrt::single_threaded_vector<MTSM::OutsideUsedBefore>();
        for (const auto& entry : AL::ReadRecent(20000))
        {
            // What was refused or went wrong is no habit to keep up, and for a tab
            // that was in front already nothing was done.
            if (entry.kind != AL::Kind::ControlPipe || entry.result != L"ok" || entry.exe.empty() || entry.answeredBy == L"inFront")
            {
                continue;
            }
            MTSM::OutsideUsedBefore used{};
            used.When = MillisecondsOf(entry.timestamp);
            used.Path = entry.exe;
            used.Caller = entry.caller;
            used.Ancestry = entry.ancestry;
            if (entry.op == L"send-input")
            {
                used.Kind = MTSM::OutsideKind::Type;
            }
            else if (entry.op == L"focus-pane")
            {
                used.Kind = MTSM::OutsideKind::Front;
            }
            else if (entry.op == L"run-action")
            {
                const auto action = RecordedAction(entry.commandLine);
                if (!action)
                {
                    continue;
                }
                // What can't be asked for any more, or can't be shown whole, is
                // nothing to keep. One that also types would have needed a yes
                // to the text, and one that ends programs is never kept.
                const auto read = OutsideGate::ReadAction(*action);
                if (read.status != OutsideGate::ReadActionResult::Status::Ok || (!read.onlyTypes && !read.types.empty()) || read.closes || read.comesToFront)
                {
                    continue;
                }
                used.Kind = read.onlyTypes ? MTSM::OutsideKind::Type : MTSM::OutsideKind::Act;
                if (used.Kind == MTSM::OutsideKind::Act)
                {
                    used.Action = *action;
                    used.ActionName = read.name;
                }
            }
            else
            {
                // Reading is allowed anyway, and installing the skill is done once.
                continue;
            }
            before.Append(used);
        }
        control.OfferFirstStart(before.GetView());
    }
}
