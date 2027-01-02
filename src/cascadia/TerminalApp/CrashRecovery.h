// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What happens after a crash of Mullion: the next start says so, leaves out what was to blame, and
// writes down what is known. Starting again is up to the keeper. See ../inc/RunRecord.h.

#pragma once

namespace TerminalApp::CrashRecovery
{
    // Once, before the first window is restored.
    void Start(bool elevated);
    // The user has closed Mullion. Whatever happens from here on, it doesn't start again.
    void Leave() noexcept;
    // ...and this was all of it.
    void End() noexcept;

    // Whether to restore the windows even if the settings say not to. Their programs still run.
    bool RestoresWindows() noexcept;
    // When it ended, in Unix seconds.
    int64_t EndedAt() noexcept;
    // Whether to leave out the Settings when a window is restored.
    bool WithoutSettings() noexcept;
    void LeaveOutSettings(std::vector<winrt::Microsoft::Terminal::Settings::Model::ActionAndArgs>& actions);
    // What there is to tell the user, once.
    std::optional<winrt::hstring> TakeNote() noexcept;

    // The Settings are being opened or what the user looks at, for as long as this lives. If Mullion
    // crashes then, they are to blame.
    std::shared_ptr<void> SettingsInFront() noexcept;

    // They have ended this build before. From then on they open in a process of their own, which
    // takes nothing with it, even if the user wants them in a tab.
    bool SettingsApart() noexcept;
    // ...and now that one has crashed.
    safe_void_coroutine SettingsCrashed(uint32_t processId, uint32_t exitCode);
    // This is that process.
    bool IsSettingsOnly() noexcept;
    void SettingsOnly() noexcept;
}
