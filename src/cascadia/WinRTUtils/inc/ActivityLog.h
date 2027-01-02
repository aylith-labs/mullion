// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// ActivityLog.h
//
// An append-only record of every process this Terminal starts, and every console
// client handed to it, so that "where did that window come from?" has an answer
// after the fact.
//
// Why a file and not ETW: the interesting case is a window that has already
// appeared. ETW keeps nothing unless a trace session was running before the
// event, which is exactly the situation you are not in when something surprises
// you. Upstream's defterm logging (microsoft/terminal#11537) is ETW plus a .wprp
// for that reason and answers a different question -- reproducing a known
// problem, not explaining one that already happened.
//
// Why it lives in WinRTUtils: the spawn sites are spread across projects that do
// not reference each other. TerminalConnection owns the profile launch and the
// defterm handoff, TerminalApp owns the background helpers, ShellExtension runs
// inside Explorer. WinRTUtils is the one library all of them already reference.
//
// Two constraints the implementation has to keep, both learned here rather than
// documented anywhere:
//
//   * Nothing on a launch path may block on disk. Record() formats the line on
//     the caller's thread and returns; the append happens on a threadpool timer.
//     See TerminalPage.SlotPromotion.cpp's "nothing on this path should ever
//     block a window from opening".
//   * The log is shared between processes. Each Terminal window can be its own
//     process, and both slots write to their own package's folder but several
//     windows share one. Appends are therefore done with FILE_APPEND_DATA and a
//     single WriteFile per batch, which the OS places at the end of the file
//     atomically -- no cross-process lock, and no read-modify-write.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace Microsoft::Terminal::ActivityLog
{
    // What kind of event this is. Kept as a short stable string in the JSON so
    // the file stays readable and a new kind never renumbers an old one.
    namespace Kind
    {
        // A profile launched: we built the command line and started it.
        inline constexpr std::wstring_view ProfileLaunch{ L"profileLaunch" };
        // A console client was handed to us by console delegation. We did not
        // start it -- this is the case that explains a window appearing on its own.
        inline constexpr std::wstring_view Handoff{ L"handoff" };
        // One of our own background helpers (promotion, CI poll reconcile).
        inline constexpr std::wstring_view Helper{ L"helper" };
        // A short-lived probe, e.g. enumerating WSL distributions.
        inline constexpr std::wstring_view Probe{ L"probe" };
        // Explorer's "Open in Windows Terminal" verb, which runs in Explorer.
        inline constexpr std::wstring_view ShellVerb{ L"shellVerb" };
        // The elevation shim re-launching us as administrator.
        inline constexpr std::wstring_view Elevate{ L"elevate" };
        // A request on the control pipe (doc/control-pipe.md). Not a spawn: the
        // process fields name the CLIENT that asked, and commandLine says what it
        // asked for -- for send-input, the text it typed into a pane.
        inline constexpr std::wstring_view ControlPipe{ L"controlPipe" };

        // The tab and pane lifecycle. A profileLaunch row says a process
        // started; these say what happened to the pane around it, so "where did
        // my tab go" has an answer. Every one carries `cause`: the path that
        // started it (a key, the tab's close button, the control pipe,
        // closeOnExit, a restored layout...), and `action` when an action ran.
        //
        // A terminal pane was created. Joined to its profileLaunch (or handoff)
        // by sessionId; this row is the one that says who asked for it.
        inline constexpr std::wstring_view PaneOpen{ L"paneOpen" };
        // A pane's content was closed: its connection is torn down with it.
        inline constexpr std::wstring_view PaneClose{ L"paneClose" };
        // A tab was removed because it closed. Its panes each get a paneClose.
        inline constexpr std::wstring_view TabClose{ L"tabClose" };
        // A tab or pane left this window for another one. Nothing was closed:
        // the content lives on in the target window.
        inline constexpr std::wstring_view TabMove{ L"tabMove" };
        inline constexpr std::wstring_view PaneMove{ L"paneMove" };
        // A window asked to be closed, and why.
        inline constexpr std::wstring_view WindowClose{ L"windowClose" };
        // The process a pane hosts ended, with its exit code. Written from the
        // connection, so it is there whether or not the pane then closed.
        inline constexpr std::wstring_view ProcessExit{ L"processExit" };
        // A window is starting from a persisted layout. The paneOpen rows that
        // follow it say cause "restore".
        inline constexpr std::wstring_view LayoutRestore{ L"layoutRestore" };
        // The Terminal process started, and is about to exit.
        inline constexpr std::wstring_view AppStart{ L"appStart" };
        inline constexpr std::wstring_view AppExit{ L"appExit" };
        // It crashed. Written by the next start: pid and exitCode are those of
        // the process that crashed, and the reason has what Windows knows of it,
        // its build, and its dump if there is one.
        inline constexpr std::wstring_view AppCrash{ L"appCrash" };
        // The Settings left something out because making it failed. The reason
        // has its name and the error.
        inline constexpr std::wstring_view SettingsLeftOut{ L"settingsLeftOut" };
    }

    // One record. Every field is optional: fill in what the call site actually
    // knows rather than inventing a value, because a wrong cwd is worse than an
    // absent one when you are trying to identify a process.
    // Who started a request, as its sender tells it: the `origin` member in
    // doc/control-pipe.md. Without `by` there is none.
    struct Origin
    {
        std::wstring by;
        std::wstring app;
        std::wstring name;
        std::wstring where;
        std::wstring folder;
        std::wstring session;
        std::wstring url;
    };

    struct Entry
    {
        std::wstring_view kind;

        std::wstring exe; // full image path where we have it, not just a filename
        std::wstring commandLine;
        std::wstring cwd;

        uint32_t pid{ 0 };
        uint32_t parentPid{ 0 };
        std::wstring parentExe;

        std::wstring profileName;
        std::wstring profileGuid;
        std::wstring sessionId;

        // Free-form: why this happened, in the terms of the call site. "split
        // pane", "new tab", "promotion helper", "WSL distro probe".
        std::wstring reason;

        // controlPipe only, so a script reading the file does not have to parse
        // commandLine back apart: the op ("send-input"), the pane it named
        // ("1.0.3"), and how it ended ("ok", or the error code it was answered).
        std::wstring op;
        std::wstring target;
        std::wstring result;
        // controlPipe only. `reason` above is the client's own reason for the
        // request; these are the rest of the trace. `outcome` is the result with
        // what came back ("ok, 2 panes"); `caller` is the program and code path
        // the client named itself as; `ancestry` is the client's parent chain as
        // Windows sees it ("wslhost.exe 20440 < wsl.exe 1234").
        std::wstring outcome;
        std::wstring caller;
        std::wstring ancestry;

        // The lifecycle kinds (paneOpen ... appExit). Declared after every
        // field above so existing designated initializers keep compiling, and
        // written after them in the line so an existing reader sees the same
        // prefix it always did.
        //
        // `cause` is what started it, as a short stable word: "keybinding",
        // "commandPalette", "closeButton", "middleClick", "tabMenu",
        // "controlPipe", "closeOnExit", "exitedPaneKey", "windowClose",
        // "quit", "restore", "commandline", "handoff", "startupActions",
        // "moveContent", "action" (an action nothing more specific claimed),
        // or "unknown". On a controlPipe cause, `caller` and `reason` above
        // are the client's, as on the controlPipe row for the same request.
        std::wstring cause;
        // The action that ran, as settings.json names it: "closePane".
        std::wstring action;
        // Free text the cause needs: the key chord, closeOnExit's mode and the
        // connection's end state, "last tab in the window".
        std::wstring detail;
        // Written as a number even when it is 0: 0 is an answer here.
        std::optional<uint32_t> exitCode;
        std::optional<uint64_t> windowId;
        std::optional<uint32_t> tabIndex;
        std::optional<uint32_t> paneId;
        std::optional<uint32_t> paneCount;
        std::optional<uint32_t> tabCount;
        std::wstring title;
        // For a tab or a window: every terminal session closed with it,
        // comma-separated, so each one's paneClose and profileLaunch can be
        // found.
        std::wstring sessions;
        // paneClose: the connection's state as the pane went ("connected",
        // "closed", "failed"), and what the pane held ("terminal",
        // "settings", ...).
        std::wstring connectionState;
        std::wstring content;

        // controlPipe, when Mullion asks before a program may act: how it was
        // decided ("allowed", "refused", "blocked", "noAnswer"), by whom or
        // what ("person", "saved", "setting", "allowAll", "nextTime",
        // "textBefore", "link", "inFront", "timeout", "away", "hungUp",
        // "limit", "tooLong", "noReason"),
        // after how long, and since when or until when that answer holds, in
        // milliseconds since 1970.
        std::wstring answer;
        std::wstring answeredBy;
        int64_t answerAfterMs{ 0 };
        int64_t answerSince{ 0 };
        // controlPipe: what the program looked like when it asked, with the
        // script it ran. `title` is then its tab, `detail` what the action is
        // called.
        std::wstring looksLike;
        // controlPipe, and whatever a request over it caused.
        Origin origin;
    };

    // FormatLine, the JSON line Record() writes for an entry, is in
    // ActivityLogFormat.h: header-only so a unit test can check the shape the
    // file promises without linking this library, a disk or a clock.

    // Queue a record. Cheap, non-throwing, and safe from any thread. Does no
    // disk I/O on the calling thread. A no-op when logging is disabled.
    void Record(const Entry& entry) noexcept;

    // Turn recording on or off, and bound the file. Called when settings load and
    // whenever they change; until it is called the log is off, so a crash before
    // settings are read cannot write anything.
    //
    // The on/off state CANNOT live in a static here. WinRTUtils is a
    // StaticLibrary, so TerminalApp, TerminalConnection, TerminalControl and
    // WindowsTerminal.exe each link their own copy of this translation unit and
    // therefore their own copy of any static. Settings are read in TerminalApp,
    // while the two records that matter most -- the profile launch and the
    // defterm handoff -- are raised in TerminalConnection, which would never see
    // the flag TerminalApp set. It compiles, links, and records nothing; found by
    // running it, because no build could have told us.
    //
    // So Configure writes a marker file beside the log and Record consults it.
    // That crosses module boundaries and, for free, process boundaries too --
    // several Terminal windows are several processes, and only the one that
    // happened to load settings would otherwise log at all.
    void Configure(bool enabled, uint32_t maxFileKilobytes) noexcept;

    // Whether recording is currently on, according to the marker. Cached briefly,
    // so calling it per record costs nothing.
    bool Enabled() noexcept;

    // Write anything queued, synchronously. For process shutdown -- the throttled
    // flush would otherwise be cancelled with records still pending.
    void Flush() noexcept;

    // Where the log is written. Alongside settings.json, so it is per-package:
    // the Dev and Test slots keep separate logs, which is what you want when
    // comparing them. Empty if the location cannot be determined.
    std::filesystem::path Path() noexcept;
}
