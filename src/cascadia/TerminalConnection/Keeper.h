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
    };

    struct Description
    {
        winrt::guid id;
        std::wstring text;
        int64_t since = 0;
        bool running = false;
    };

    // Where the programs are copied to that outlive Mullion. Without it, nothing is kept.
    void SetDirectory(std::filesystem::path directory);

    // The console host to run a session with that may be kept later. Empty if there is none.
    std::wstring ConsoleHost();

    // The handles stay ours, the keeper gets copies.
    bool Put(const winrt::guid& id, HANDLE pipe, HANDLE signal, HANDLE host, HANDLE client, std::wstring_view text, std::string_view output) noexcept;
    // The same for the case that we crash. Until then the session is ours, and has to be ended or
    // put there like any other: closing our handles isn't enough anymore.
    bool Hold(const winrt::guid& id, HANDLE pipe, HANDLE signal, HANDLE host, HANDLE client, std::wstring_view text) noexcept;
    // Starts the program again if we crash. See ../inc/RunRecord.h.
    bool Watch(const std::wstring& record, const std::wstring& program) noexcept;
    std::optional<Session> Take(const winrt::guid& id) noexcept;
    std::vector<Description> List() noexcept;
    void End(const winrt::guid& id) noexcept;
}
