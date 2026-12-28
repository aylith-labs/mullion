// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The starting directories in a saved layout.
//
// A program used to be able to print any directory, and it was saved with the window. On
// another machine it is opened, and so connected to, when the window comes back. Printed
// ones are checked now (Terminal::SetWorkingDirectory), so a remote directory that is
// saved from here on was typed by the user. One that was saved before could be either.
//
// Not covered: a folder that was saved as a folder and became a link to another machine
// later. It is opened when the window comes back, because it looks the same as a link that
// the user chose to start a pane on.

#pragma once

#include <json/json.h>
#include <til/u8u16convert.h>
#include "../../types/inc/utils.hpp"

namespace Microsoft::Terminal::SavedDirectories
{
    inline constexpr const char* CheckedKey{ "startingDirectoriesChecked" };

    namespace details
    {
        inline void Drop(Json::Value& value)
        {
            if (value.isObject())
            {
                constexpr const char* directoryKey{ "startingDirectory" };
                if (const auto& directory = std::as_const(value)[directoryKey];
                    directory.isString() && ::Microsoft::Console::Utils::LeadsToRemotePath(til::u8u16(directory.asString())))
                {
                    // The profile's own directory takes its place, which may be the same one.
                    value.removeMember(directoryKey);
                }
            }
            if (value.isObject() || value.isArray())
            {
                for (auto& child : value)
                {
                    Drop(child);
                }
            }
        }
    }

    // Every state file that is written from now on holds only directories that were checked.
    inline void Mark(Json::Value& state)
    {
        state[CheckedKey] = true;
    }

    // Takes the directories on other machines out of a state file without the mark, also
    // those behind a link on this one. Links are read and not followed.
    inline void DropUnchecked(Json::Value& state)
    {
        if (!state.isObject())
        {
            return;
        }
        if (const auto& mark = std::as_const(state)[CheckedKey]; mark.isBool() && mark.asBool())
        {
            return;
        }
        for (const auto key : { "persistedWindowLayouts", "recentlyClosedWindows", "persistedWorkspaces" })
        {
            if (state.isMember(key))
            {
                details::Drop(state[key]);
            }
        }
    }
}
