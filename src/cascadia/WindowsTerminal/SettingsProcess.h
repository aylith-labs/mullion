// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The Settings run in a process of their own, which is this program with another argument. It's
// started ahead of time and waits with a hidden window, because nobody should have to wait for it.
// All of this is for the main thread.

#pragma once

#include "../inc/SettingsMessage.h"

// As seen from the process with the terminals.
class SettingsProcess
{
public:
    // "window" is ours, and "className" that of theirs. "ended" is posted for OnEnded.
    SettingsProcess(HWND window, std::wstring className, UINT ended);
    ~SettingsProcess();
    SettingsProcess(const SettingsProcess&) = delete;
    SettingsProcess& operator=(const SettingsProcess&) = delete;

    // Whether to have one ready that nobody has asked for yet.
    void KeepReady(bool wanted);
    // Returns false if it can't be started.
    bool Show(::Mullion::SettingsProcess::Message request);
    void Receive(HWND sender, const ::Mullion::SettingsProcess::Message& message);
    void Tell(const ::Mullion::SettingsProcess::Message& message) const;
    bool IsVisible() const noexcept;

    struct Ended
    {
        uint32_t processId = 0;
        uint32_t exitCode = 0;
        bool crashed = false;
        uint64_t askedFrom = 0; // The window, if the user has seen it crash
    };
    std::optional<Ended> OnEnded();

    // For both sides. Waits until the other one has it, but not if that one hangs.
    static bool Send(HWND to, HWND from, const ::Mullion::SettingsProcess::Message& message) noexcept;
    static safe_void_coroutine SendSoon(HWND to, HWND from, ::Mullion::SettingsProcess::Message message, bool endIfItHangs = false);
    // Nothing if it isn't one of these messages, or if it comes from another program.
    static std::optional<::Mullion::SettingsProcess::Message> Read(HWND sender, const COPYDATASTRUCT& data) noexcept;
    // Posts "message" to "window" when the process ends. "wait" has to go before "process", also
    // when another one is assigned.
    struct Watch
    {
        wil::unique_handle process;
        wil::unique_threadpool_wait wait;
        uint32_t processId = 0;
    };
    static Watch WatchProcess(wil::unique_handle process, HWND window, UINT message);
    static wil::unique_handle OpenProcessOf(HWND window);

private:
    void _start(bool somebodyWaits);
    void _startSoon();
    void _follow(wil::unique_handle process);

    HWND _own;
    std::wstring _className;
    UINT _endedMessage;
    Watch _watch;
    HWND _window = nullptr; // Once it's ready
    bool _visible = false;
    bool _wanted = false;
    bool _triedAgain = false;
    uint64_t _askedFrom = 0;
    uint64_t _since = 0;
    std::optional<::Mullion::SettingsProcess::Message> _request; // Until it has been answered
    SafeDispatcherTimer _timer;
};
