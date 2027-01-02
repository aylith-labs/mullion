// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Starts and talks to the keeper, which holds on to sessions while no window shows them, and
// after a crash. See ../SessionKeeper.

#pragma once

namespace Mullion::Keeper
{
    struct Session
    {
        wil::unique_hfile pipe;
        wil::unique_handle signal;
        wil::unique_handle host;
        wil::unique_handle client;
        std::string output;
        bool running = false;
        bool held = false; // The keeper has kept copies, like after Hold
    };

    struct Description
    {
        winrt::guid id;
        std::wstring text;
        int64_t since = 0;
        bool running = false;
        bool claimed = false; // There is a pane for it
        bool stays = true;
    };

    // Copies of the handles of a session, so that it can be closed in the meantime.
    struct Copies
    {
        Copies() = default;
        Copies(HANDLE pipe, HANDLE signal, HANDLE host, HANDLE client);

        wil::unique_hfile pipe;
        wil::unique_handle signal;
        wil::unique_handle host;
        wil::unique_handle client;
    };

    // Runs this in the background, one after the other. For everything that the user must not have
    // to wait for, and that has to happen in this order.
    void Queue(std::function<void()> work);

    // Where the programs are copied to that outlive Mullion. Without it, nothing is kept.
    void SetDirectory(std::filesystem::path directory);

    // The console host to run a session with that may be kept later. Empty if there is none.
    std::wstring ConsoleHost();

    // The handles stay ours, the keeper gets copies.
    bool Put(const winrt::guid& id, HANDLE pipe, HANDLE signal, HANDLE host, HANDLE client, std::wstring_view text, std::string_view output) noexcept;
    // The same for the case that we crash. Until then the session is ours, and has to be ended or
    // put there like any other: closing our handles isn't enough anymore. "stays" says whether
    // there is no limit for it then, see ../inc/KeeperRules.h.
    bool Hold(const winrt::guid& id, const Copies& copies, std::wstring_view text, bool stays) noexcept;
    // Starts the program again if we crash. See ../inc/RunRecord.h. If it's the keeper that
    // crashes, a new one is started, and "again" is called so that it gets everything to hold.
    // That's on the queue, like this has to be.
    void Watch(const std::wstring& record, const std::wstring& program, std::function<void()> again) noexcept;
    // There is a pane for it now, which takes it once somebody looks at it. Returns whether it
    // stays, or nothing if there is no such session.
    std::optional<bool> Claim(const winrt::guid& id) noexcept;
    // ...and now there is none anymore, but it goes on.
    void Release(const winrt::guid& id) noexcept;
    std::optional<Session> Take(const winrt::guid& id) noexcept;
    std::vector<Description> List() noexcept;
    void End(const winrt::guid& id) noexcept;
}
