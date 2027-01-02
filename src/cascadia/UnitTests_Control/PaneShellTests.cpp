// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/PaneShell.h"

using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class PaneShellTests
    {
        BEGIN_TEST_CLASS(PaneShellTests)
        END_TEST_CLASS()

        struct Process
        {
            long Pid{};
            long ParentPid{};
            long SessionLeader{};
        };

        static long _shellOf(const std::vector<Process>& processes)
        {
            std::vector<const Process*> records;
            for (const auto& process : processes)
            {
                records.push_back(&process);
            }
            const auto shell = Mullion::FindPaneShell(records);
            return shell ? shell->Pid : 0;
        }

        TEST_METHOD(ShellAndWhatItRuns)
        {
            VERIFY_ARE_EQUAL(0L, _shellOf({}));
            VERIFY_ARE_EQUAL(100L, _shellOf({ { 100, 90, 100 } }));
            VERIFY_ARE_EQUAL(100L, _shellOf({ { 120, 100, 100 }, { 100, 90, 100 } }));
        }

        // The processes of a pane with shefrd in it, as they were. The numbers had started again from
        // the bottom after the shell was started.
        TEST_METHOD(OrphanWithALowerNumberIsNotTheShell)
        {
            VERIFY_ARE_EQUAL(4122622L, _shellOf({
                                           { 277458, 4122622, 4122622 }, // shefrd
                                           { 278131, 4122617, 4122622 }, // nc, whose ssh has ended
                                           { 278667, 277458, 4122622 }, // ssh
                                           { 4122622, 4122617, 4122622 }, // bash
                                       }));
        }

        // A program with a terminal of its own leads a session too, below the shell.
        TEST_METHOD(TerminalInsideThePaneIsNotTheShell)
        {
            VERIFY_ARE_EQUAL(500L, _shellOf({ { 40, 30, 40 }, { 30, 500, 500 }, { 500, 90, 500 } }));
        }

        TEST_METHOD(WithoutALeaderTheLowestNumberIsTheShell)
        {
            VERIFY_ARE_EQUAL(100L, _shellOf({ { 110, 90, 0 }, { 100, 90, 0 } }));
        }
    };
}
