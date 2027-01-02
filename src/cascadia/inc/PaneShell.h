// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// Which of the processes of a WSL pane is its shell. Everything started in a pane inherits its
// WT_SESSION, so a pane is a set of processes (PaneSessionCapture.cpp).

#pragma once

#include <algorithm>
#include <vector>

namespace Mullion
{
    // Record has Pid, ParentPid and SessionLeader.
    //
    // The shell leads the session of its terminal, and nothing above it belongs to the pane. Without
    // the first part, a helper whose own parent has ended looks the same: ssh leaves its proxy
    // command behind when it goes to the background. Its number can be the lowest one too, because
    // Linux starts again from low numbers once they run out. Taken for the shell, it made a pane with
    // shefrd in it look like one where nothing runs, and shefrd didn't come back after a restart.
    template<typename Record>
    const Record* FindPaneShell(const std::vector<const Record*>& records)
    {
        const Record* shell = nullptr;
        for (const auto* record : records)
        {
            const auto parentInSet = std::any_of(records.begin(), records.end(), [&](const auto* other) { return other->Pid == record->ParentPid; });
            if (parentInSet)
            {
                continue;
            }
            const auto leads = record->Pid == record->SessionLeader;
            const auto shellLeads = shell && shell->Pid == shell->SessionLeader;
            if (!shell || (leads && !shellLeads) || (leads == shellLeads && record->Pid < shell->Pid))
            {
                shell = record;
            }
        }
        return shell;
    }
}
