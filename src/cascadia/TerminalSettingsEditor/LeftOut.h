// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// What the Settings had to leave out, because making it threw. See ../inc/LeaveOut.h. MainPage
// shows a note with the names, and the activity log has the errors.

#pragma once

#include "../inc/LeaveOut.h"
#include <ActivityLog.h>

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation::LeftOut
{
    // Only for the UI thread.
    inline ::Mullion::LeaveOut::Names& Names()
    {
        static ::Mullion::LeaveOut::Names names;
        return names;
    }

    inline void Report(std::wstring name, const winrt::hresult code, const std::wstring_view message) noexcept
    try
    {
        namespace AL = ::Microsoft::Terminal::ActivityLog;
        AL::Record({
            .kind = AL::Kind::SettingsLeftOut,
            .pid = GetCurrentProcessId(),
            .reason = fmt::format(FMT_COMPILE(L"The Settings had to leave out \"{}\": {:#010x} {}"), name, static_cast<uint32_t>(code.value), message),
        });
        Names().Add(std::move(name));
    }
    CATCH_LOG()

    template<typename Make, typename Name>
    bool Try(Make&& make, Name&& name)
    {
        return ::Mullion::LeaveOut::Try(std::forward<Make>(make), std::forward<Name>(name), [](std::wstring text) {
            LOG_CAUGHT_EXCEPTION();
            Report(std::move(text), winrt::to_hresult(), winrt::to_message());
        });
    }
}
