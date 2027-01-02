// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which actions a program outside may ask for, and with which arguments
// (doc/control-pipe.md, "Asking first"). What isn't in here is refused, an
// action and an argument alike. OutsideControlActionsTests reads the settings
// model's sources and fails for anything this table doesn't know, so whoever
// adds one decides here.

#pragma once

#include <algorithm>
#include <iterator>
#include <string_view>

namespace OutsideGate
{
    struct KnownAction
    {
        // ShortcutAction's name, and the one in settings.json.
        std::string_view name;
        std::string_view key;
        // The arguments it may be sent with. '!' in front: known, and refused.
        std::string_view arguments;
        bool refused{ false };
        // For a key that says little.
        std::wstring_view label{};
    };

    // newTab, splitPane and newWindow. `resumeCommand` is typed into the new
    // shell, and no name of any action has ever said so. `sessionId` and
    // `__content` bring something back that only Mullion knows. Only a person opens
    // a web page, which may be one where they are signed in, or a file in a viewer.
#define OUTSIDE_NEW_TERMINAL "type commandline startingDirectory tabTitle tabColor index profile suppressApplicationTitle colorScheme elevate reloadEnvironmentVariables !appendCommandLine !resumeCommand !sessionId !__content !url !path"

    inline constexpr KnownAction KnownActions[] = {
        { "CopyText", "copy", "dismissSelection singleLine withControlSequences copyFormatting", false, L"Copy the selected text" },
        // Types what is on the clipboard, which any program can fill between
        // the question and the answer.
        { "PasteText", "paste", "", true },
        { "OpenNewTabDropdown", "openNewTabDropdown", "" },
        { "DuplicateTab", "duplicateTab", "" },
        { "NewTab", "newTab", OUTSIDE_NEW_TERMINAL },
        { "CloseWindow", "closeWindow", "" },
        { "CloseTab", "closeTab", "index" },
        { "ClosePane", "closePane", "" },
        { "NextTab", "nextTab", "tabSwitcherMode" },
        { "PrevTab", "prevTab", "tabSwitcherMode" },
        { "SendInput", "sendInput", "input" },
        { "SplitPane", "splitPane", "split splitMode size " OUTSIDE_NEW_TERMINAL },
        { "ToggleSplitOrientation", "toggleSplitOrientation", "" },
        { "TogglePaneZoom", "togglePaneZoom", "" },
        { "SwitchToTab", "switchToTab", "index" },
        { "AdjustFontSize", "adjustFontSize", "delta" },
        { "ResetFontSize", "resetFontSize", "" },
        { "ScrollUp", "scrollUp", "rowsToScroll" },
        { "ScrollDown", "scrollDown", "rowsToScroll" },
        { "ScrollUpPage", "scrollUpPage", "" },
        { "ScrollDownPage", "scrollDownPage", "" },
        { "ScrollToTop", "scrollToTop", "" },
        { "ScrollToBottom", "scrollToBottom", "" },
        { "ScrollToMark", "scrollToMark", "direction" },
        { "AddMark", "addMark", "color" },
        { "ClearMark", "clearMark", "" },
        { "ClearAllMarks", "clearAllMarks", "" },
        { "ResizePane", "resizePane", "direction amount" },
        { "MoveFocus", "moveFocus", "direction" },
        // Another window would be opened, or brought to the front.
        { "MovePane", "movePane", "index !window" },
        { "SwapPane", "swapPane", "direction" },
        { "Find", "find", "" },
        { "ToggleShaderEffects", "toggleShaderEffects", "" },
        { "ToggleFocusMode", "toggleFocusMode", "" },
        { "ToggleFullscreen", "toggleFullscreen", "" },
        { "ToggleAlwaysOnTop", "toggleAlwaysOnTop", "" },
        { "ToggleVerticalTabs", "toggleVerticalTabs", "" },
        // Files open in an editor; TerminalPage refuses those targets.
        { "OpenSettings", "openSettings", "target" },
        { "SetFocusMode", "setFocusMode", "isFocusMode" },
        { "SetFullScreen", "setFullScreen", "isFullScreen" },
        { "SetMaximized", "setMaximized", "isMaximized" },
        { "SetColorScheme", "setColorScheme", "colorScheme" },
        { "SetTabColor", "setTabColor", "color" },
        { "OpenTabColorPicker", "openTabColorPicker", "" },
        { "RenameTab", "renameTab", "title" },
        { "OpenTabRenamer", "openTabRenamer", "" },
        { "ExecuteCommandline", "wt", "commandline", false, L"Run a wt command line in this window" },
        { "ToggleCommandPalette", "commandPalette", "launchMode", false, L"Open the command palette" },
        { "CloseOtherTabs", "closeOtherTabs", "index" },
        { "CloseTabsAfter", "closeTabsAfter", "index" },
        { "TabSearch", "tabSearch", "" },
        { "MoveTab", "moveTab", "direction !window" },
        { "BreakIntoDebugger", "breakIntoDebugger", "", true },
        { "TogglePaneReadOnly", "toggleReadOnlyMode", "" },
        { "EnablePaneReadOnly", "enableReadOnlyMode", "" },
        { "DisablePaneReadOnly", "disableReadOnlyMode", "" },
        { "FindMatch", "findMatch", "direction" },
        { "NewWindow", "newWindow", OUTSIDE_NEW_TERMINAL, true },
        { "IdentifyWindow", "identifyWindow", "" },
        { "IdentifyWindows", "identifyWindows", "" },
        { "RenameWindow", "renameWindow", "name" },
        { "OpenWindowRenamer", "openWindowRenamer", "" },
        { "DisplayWorkingDirectory", "debugTerminalCwd", "", false, L"Show Mullion's own working directory" },
        { "SearchForText", "searchWeb", "queryUrl", true },
        { "WatchText", "watchText", "text" },
        { "StopWatchingText", "stopWatchingText", "" },
        // A new window.
        { "PopOutPane", "popOutPane", "", true },
        { "ReadAloud", "readAloud", "" },
        { "ToggleStreamerMode", "toggleStreamerMode", "", false, L"Turn streamer mode, which hides secrets, on or off" },
        // These two bring a window to the front, or hide it.
        { "GlobalSummon", "globalSummon", "name desktop monitor toggleVisibility dropdownDuration", true },
        { "QuakeMode", "quakeMode", "name desktop monitor toggleVisibility dropdownDuration", true },
        { "FocusPane", "focusPane", "id" },
        { "OpenSystemMenu", "openSystemMenu", "", true },
        { "ExportBuffer", "exportBuffer", "path", false, L"Write this pane's text to a file" },
        { "ClearBuffer", "clearBuffer", "clear" },
        // Each of them is looked at and shown.
        { "MultipleActions", "multipleActions", "actions" },
        // Ends what runs in every window, and the pipe is about one pane.
        { "Quit", "quit", "", true },
        { "AdjustOpacity", "adjustOpacity", "opacity relative" },
        { "RestoreLastClosed", "restoreLastClosed", "", false, L"Open what was closed last again" },
        { "SelectAll", "selectAll", "" },
        { "SelectCommand", "selectCommand", "direction" },
        { "SelectOutput", "selectOutput", "direction" },
        { "MarkMode", "markMode", "" },
        { "ToggleBlockSelection", "toggleBlockSelection", "" },
        { "SwitchSelectionEndpoint", "switchSelectionEndpoint", "" },
        { "Suggestions", "showSuggestions", "source useCommandline" },
        { "ColorSelection", "experimental.colorSelection", "foreground background matchMode", false, L"Color the selection" },
        { "ShowContextMenu", "showContextMenu", "" },
        { "ExpandSelectionToWord", "expandSelectionToWord", "" },
        { "LabelLinks", "labelLinks", "linkAction" },
        { "FocusLinkCard", "focusLinkCard", "" },
        { "CloseOtherPanes", "closeOtherPanes", "" },
        { "RestartConnection", "restartConnection", "" },
        { "MoveTabToShefrd", "moveTabToShefrd", "" },
        { "MoveAllTabsToShefrd", "moveAllTabsToShefrd", "" },
        { "ToggleBroadcastInput", "toggleBroadcastInput", "", false, L"Turn typing into every pane of this tab on or off" },
        { "OpenScratchpad", "experimental.openScratchpad", "", false, L"Open a scratchpad" },
        { "OpenAbout", "openAbout", "" },
        // It puts the keyboard on the question, which only a person may do.
        { "OpenOutsideControl", "openOutsideControl", "", true },
        { "QuickFix", "quickFix", "" },
        { "OpenCWD", "openCWD", "", true },
        { "OpenWorkspace", "openWorkspace", "name", true },
        { "Workspaces", "workspaces", "", false, L"Open the workspaces page" },
        { "FocusBellTab", "focusBellTab", "" },
        { "EqualizePanes", "equalizePanes", "" },
        { "ToggleTabPinned", "toggleTabPinned", "" },
        { "GroupTab", "groupTab", "name color collapsed" },
        { "UngroupTab", "ungroupTab", "" },
        { "ToggleTabGroup", "toggleTabGroup", "" },
        { "FocusTabGroup", "focusTabGroup", "name index" },
        { "MoveTabGroup", "moveTabGroup", "direction !window" },
        { "CloseTabGroup", "closeTabGroup", "" },
        // Never read from JSON; a wt command line can hold it. Writes settings.
        { "SaveSnippet", "", "name commandline keyChord", true },
    };

#undef OUTSIDE_NEW_TERMINAL

    // By ShortcutAction's name, for an action the settings model has read.
    // One nobody has put in the table is refused.
    inline bool IsActionRefused(std::string_view name) noexcept
    {
        for (const auto& one : KnownActions)
        {
            if (one.name == name)
            {
                return one.refused;
            }
        }
        return true;
    }

    inline const KnownAction* FindAction(std::string_view key) noexcept
    {
        for (const auto& one : KnownActions)
        {
            if (!key.empty() && one.key == key)
            {
                return &one;
            }
        }
        return nullptr;
    }

    namespace details
    {
        template<size_t N>
        constexpr bool IsOneOf(std::string_view name, const std::string_view (&names)[N]) noexcept
        {
            return std::find(std::begin(names), std::end(names), name) != std::end(names);
        }
    }

    // It ends what runs somewhere. Nobody can say beforehand what that will be
    // the next time, so a yes to one of these is for once.
    inline bool EndsPrograms(std::string_view name) noexcept
    {
        static constexpr std::string_view names[] = {
            "ClosePane",
            "CloseOtherPanes",
            "CloseTab",
            "CloseOtherTabs",
            "CloseTabsAfter",
            "CloseTabGroup",
            "CloseWindow",
            "Quit",
            "RestartConnection",
            "MoveTabToShefrd",
            "MoveAllTabsToShefrd",
        };
        return details::IsOneOf(name, names);
    }

    // It can put the window above others, so it needs that permission as well.
    inline bool ComesToFront(std::string_view name) noexcept
    {
        static constexpr std::string_view names[] = {
            "ToggleAlwaysOnTop",
            "ToggleFullscreen",
            "SetFullScreen",
            // Windows activates a window it maximizes or restores.
            "SetMaximized",
            // The frame is drawn anew, and the window put above the others.
            "ToggleFocusMode",
            "SetFocusMode",
        };
        return details::IsOneOf(name, names);
    }

    // A window with this name drops down over the others, whatever it was
    // before. TerminalWindow compares it just like this.
    inline bool IsDropDownName(std::wstring_view name) noexcept
    {
        return name == L"_quake";
    }

    // Where an action may stand in a multipleActions.
    enum class InList
    {
        // It leaves the pane and the tab as they are, so what comes after it
        // still acts there. The search box or a name box may take the keyboard.
        Anywhere,
        // What comes after it could act somewhere else than the question says.
        // This is also for an action nobody has thought about.
        Last,
        Never,
    };

    inline InList PlaceInList(std::string_view name) noexcept
    {
        static constexpr std::string_view never[] = {
            // A question shows one text, for one pane.
            "SendInput",
            // Writes a file.
            "ExportBuffer",
            // With nothing left to open in this window, it opens another.
            "RestoreLastClosed",
        };
        static constexpr std::string_view anywhere[] = {
            "CopyText",
            "ToggleSplitOrientation",
            "TogglePaneZoom",
            "AdjustFontSize",
            "ResetFontSize",
            "ScrollUp",
            "ScrollDown",
            "ScrollUpPage",
            "ScrollDownPage",
            "ScrollToTop",
            "ScrollToBottom",
            "ScrollToMark",
            "AddMark",
            "ClearMark",
            "ClearAllMarks",
            "ResizePane",
            "ToggleShaderEffects",
            "ToggleFocusMode",
            "ToggleFullscreen",
            "ToggleAlwaysOnTop",
            "ToggleVerticalTabs",
            "SetFocusMode",
            "SetFullScreen",
            "SetMaximized",
            "SetColorScheme",
            "SetTabColor",
            "RenameTab",
            "TogglePaneReadOnly",
            "EnablePaneReadOnly",
            "DisablePaneReadOnly",
            "FindMatch",
            "IdentifyWindow",
            "IdentifyWindows",
            "RenameWindow",
            "WatchText",
            "StopWatchingText",
            "ReadAloud",
            "ToggleStreamerMode",
            "ClearBuffer",
            "AdjustOpacity",
            "SelectAll",
            "SelectCommand",
            "SelectOutput",
            "MarkMode",
            "ToggleBlockSelection",
            "SwitchSelectionEndpoint",
            "ColorSelection",
            "ExpandSelectionToWord",
            "ToggleBroadcastInput",
            "EqualizePanes",
            "ToggleTabPinned",
            "GroupTab",
            "UngroupTab",
        };
        return EndsPrograms(name) || details::IsOneOf(name, never) ? InList::Never :
               details::IsOneOf(name, anywhere)                    ? InList::Anywhere :
                                                                     InList::Last;
    }

    // Whether the action may be sent with this argument.
    inline bool TakesArgument(const KnownAction& action, std::string_view argument) noexcept
    {
        auto rest = action.arguments;
        while (!rest.empty())
        {
            const auto end = std::min(rest.find(' '), rest.size());
            if (rest.substr(0, end) == argument)
            {
                return !argument.empty() && argument.front() != '!';
            }
            rest.remove_prefix(std::min(end + 1, rest.size()));
        }
        return false;
    }
}
