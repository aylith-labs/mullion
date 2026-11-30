// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// ActivityRecord.h
//
// The pane, tab and window lifecycle rows of the activity log, written from
// TerminalApp. ActivityCause.h says why something is happening; this turns a
// pane or a tab into the fields a reader needs to find it again: its session
// (the WT_SESSION its shell saw, and the sessionId on its profileLaunch row),
// its process, its title.

#pragma once

#include <ActivityLog.h>

#include "winrt/TerminalApp.h"
#include "ActivityCause.h"

class Pane;

namespace TerminalApp::ActivityRecord
{
    // The current cause, copied onto the entry: cause, action, detail, and on a
    // control-pipe cause the client's caller and reason.
    void ApplyCause(::Microsoft::Terminal::ActivityLog::Entry& entry, const ActivityCause::Cause& cause);

    // What a pane holds: "terminal" with its session, process, command line,
    // profile and connection state; otherwise the kind of pane ("settings").
    void DescribeContent(::Microsoft::Terminal::ActivityLog::Entry& entry, const winrt::TerminalApp::IPaneContent& content);

    // A pane's content is about to be closed. Writes paneClose with the current
    // cause, or nothing while the content is only moving to another window.
    void PaneClosing(const winrt::TerminalApp::IPaneContent& content, std::optional<uint32_t> paneId) noexcept;

    // Every terminal session in a pane tree, comma-separated, and how many
    // panes the tree holds.
    std::wstring SessionsOf(const std::shared_ptr<Pane>& root, uint32_t& paneCount);

    // The settings.json name of an action ("closePane"), for `action`. Asks the
    // settings model's own serializer, so it can never disagree with what a
    // settings file or a control-pipe run-action calls it.
    std::wstring ActionName(winrt::Microsoft::Terminal::Settings::Model::ShortcutAction action);

    // A cause naming an action, for ShortcutActionDispatch.
    ActivityCause::Cause ForAction(winrt::Microsoft::Terminal::Settings::Model::ShortcutAction action) noexcept;
}
