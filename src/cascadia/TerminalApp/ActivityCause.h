// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// ActivityCause.h
//
// Why a pane, tab or window is opening or closing, for the activity log.
//
// The code that closes a pane is a long way from the code that decided to.
// Pane::Close is reached from a key binding, the tab's close button, a middle
// click, the tab's context menu, the command palette, a control-pipe
// run-action, closeOnExit after the process ended, Ctrl+D on an exited pane,
// a window closing, a tab moving to another window... and by the time it runs
// nothing on the stack says which. Threading a "why" argument through every
// one of those signatures would touch most of TerminalApp and still miss the
// ones that arrive as events.
//
// So the initiating path pushes a Scope, and the place that records reads
// Current(). Everything from an initiator to the actual close is synchronous on
// the UI thread (tab.Close() -> Closed -> _RemoveTab -> Shutdown -> content
// Close), which is what makes a thread-local stack correct. Every window in
// this process shares that one thread.
//
// The one rule: A SCOPE MUST NEVER LIVE ACROSS A co_await. Another event would
// run inside it and inherit a cause that is not its own. A coroutine that
// shows a confirmation dialog first takes `Current()` into a local before its
// first co_await, and re-establishes it with a fresh Scope around the final
// synchronous call. TabManagement.cpp's close paths are the pattern.
//
// Header-only and without WinRT: Control.Unit.Tests includes it directly.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <ActivityLog.h>

namespace TerminalApp::ActivityCause
{
    struct Cause
    {
        // What started it, one stable word; see Entry::cause in ActivityLog.h.
        std::wstring cause;
        // The action that ran, as settings.json names it. Dispatch sets
        // actionId instead (the ShortcutAction value) and the recorder names
        // it, so the name is only worked out for the rare action that closes
        // something, not for every scroll and copy.
        std::wstring action;
        int32_t actionId{ -1 };
        // Whatever the cause needs to be understood: the key chord, the
        // closeOnExit mode, "last tab".
        std::wstring detail;
        // A control-pipe request's own caller and reason.
        std::wstring caller;
        std::wstring reason;
        // And who started it, if the request said so.
        ::Microsoft::Terminal::ActivityLog::Origin origin;
        // Content is leaving for another window rather than closing. The
        // panes are not closed, their controls carry on elsewhere, so the
        // recorder writes a move instead of a close.
        bool moving{ false };
    };

    namespace details
    {
        inline std::vector<Cause>& Stack() noexcept
        {
            thread_local std::vector<Cause> stack;
            return stack;
        }
    }

    // Every field from the innermost scope that set it. So a control-pipe
    // request (cause, caller, reason) running closeOtherTabs (action) through
    // the tab-close path (nothing new) reads as all three at once.
    //
    // A cause nothing named is "action" when an action ran -- one dispatched
    // by something this file has not been taught about -- and "unknown"
    // otherwise. Never empty: an empty cause would read as "nothing caused
    // this", which is the one answer that is certainly wrong.
    inline Cause Current()
    {
        Cause out;
        const auto& stack = details::Stack();
        for (auto it = stack.rbegin(); it != stack.rend(); ++it)
        {
            const auto take = [](std::wstring& field, const std::wstring& value) {
                if (field.empty())
                {
                    field = value;
                }
            };
            take(out.cause, it->cause);
            // action and actionId are one field in two spellings: whichever
            // the innermost scope that named an action used.
            if (out.action.empty() && out.actionId < 0)
            {
                out.action = it->action;
                out.actionId = it->actionId;
            }
            take(out.detail, it->detail);
            take(out.caller, it->caller);
            take(out.reason, it->reason);
            if (out.origin.by.empty())
            {
                out.origin = it->origin;
            }
            out.moving = out.moving || it->moving;
        }
        if (out.cause.empty())
        {
            out.cause = (out.action.empty() && out.actionId < 0) ? L"unknown" : L"action";
        }
        return out;
    }

    // Whether anything at all is in scope. A path that would otherwise call
    // itself the cause (the window's own close) checks this first, so an
    // outer, more specific cause wins.
    inline bool Any() noexcept
    {
        return !details::Stack().empty();
    }

    class Scope
    {
    public:
        explicit Scope(Cause cause)
        {
            details::Stack().push_back(std::move(cause));
        }
        ~Scope()
        {
            auto& stack = details::Stack();
            if (!stack.empty())
            {
                stack.pop_back();
            }
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
        Scope(Scope&&) = delete;
        Scope& operator=(Scope&&) = delete;
    };
}
