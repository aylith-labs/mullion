// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// What the keeper does with the programs it knows of. Every pane has one here from its start, so
// that a crash of Mullion ends none of them. What the user ends on purpose still ends: the keeper
// only takes over what was left behind. See ../SessionKeeper/mullion-keeper.cpp.

#pragma once

#include <cstdint>
#include <optional>

namespace Mullion::KeeperRules
{
    enum class State
    {
        Held, // A window shows it. The keeper has copies of its handles, and nothing else to do.
        Claimed, // A window has a pane for it that nobody has looked at yet.
        Free, // No window has it.
    };

    enum class After
    {
        End,
        TakeOver, // Read what it prints, which its window did until now.
        Free, // That was the case already. Now another window may have it.
    };

    // How the Mullion it belongs to has ended.
    enum class Exit
    {
        Cleanly,
        Leaving, // The user has closed it, but it didn't get to the end of that.
        Crashed, // ...or somebody has killed it.
    };

    // "stays" is the setting of its profile, keepRunning.
    inline constexpr After OwnerEnded(const State state, const bool stays, const bool running, const Exit exit) noexcept
    {
        if (state != State::Held)
        {
            return exit != Exit::Crashed && !stays ? After::End : After::Free;
        }
        // Those that should go on after a clean end were handed over before.
        if (!running || exit == Exit::Cleanly || (exit == Exit::Leaving && !stays))
        {
            return After::End;
        }
        return After::TakeOver;
    }

    // Mullion normally starts again at once and takes everything back. If it doesn't, because it
    // would only crash again, then this is how long the programs wait for somebody to start it.
    // It's in seconds during which the PC was on.
    inline constexpr uint64_t SecondsWithoutWindow{ 24 * 60 * 60 };

    // When a program has to end, if no window takes it until then.
    inline constexpr std::optional<uint64_t> EndsAt(const State state, const bool stays, const uint64_t freeSince) noexcept
    {
        if (state != State::Free || stays)
        {
            return std::nullopt;
        }
        return freeSince + SecondsWithoutWindow;
    }

    // Whether a process may have it. Nobody can take it from a window that's still there.
    inline constexpr bool MayTake(const State state, const uint32_t owner, const uint32_t process) noexcept
    {
        return state == State::Free || (state == State::Claimed && owner == process);
    }
}
