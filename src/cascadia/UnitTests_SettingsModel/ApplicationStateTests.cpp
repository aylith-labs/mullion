// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalSettingsModel/ApplicationState.h"
#include "../../types/inc/utils.hpp"

#include <fstream>

using namespace Microsoft::Console;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace SettingsModelUnitTests
{
    // All tests operate on a throw-away ApplicationState instance pointed at
    // a temp directory, so they don't touch the real user state.
    class ApplicationStateTests
    {
        TEST_CLASS(ApplicationStateTests);

        TEST_METHOD(SaveAndLookupWorkspace);
        TEST_METHOD(RemoveWorkspaceReturnsFalseWhenMissing);
        TEST_METHOD(RenameWorkspaceMigratesEntry);
        TEST_METHOD(RenameWorkspaceNoOpForEmptyOrEqualNames);
        TEST_METHOD(RenameWorkspaceNoOpForMissingEntry);
        TEST_METHOD(TakeWorkspaceRemovesAndReturns);
        TEST_METHOD(TakeWorkspaceReturnsNullWhenMissing);
        TEST_METHOD(IgnoreUnknownDismissedMessages);
        TEST_METHOD(NonObjectValueRootDoesntTerminate);
        TEST_METHOD(FieldOfTheWrongKindDoesntTerminate);

        TEST_METHOD(RecentlyClosedWindowsAreNewestFirst);
        TEST_METHOD(RecentlyClosedWindowsAreCapped);
        TEST_METHOD(RecentlyClosedWindowIsRemovedOnce);
        TEST_METHOD(RecentlyClosedWindowsPersistAcrossInstances);
        TEST_METHOD(UncheckedDirectoriesAreDroppedOnce);

        TEST_METHOD(SaveAndLookupWindowGeometry);
        TEST_METHOD(LookupWindowGeometryReturnsNullWhenMissing);
        TEST_METHOD(WindowGeometryIsKeyedByWindowName);
        TEST_METHOD(WindowGeometryPersistsAcrossInstances);

        TEST_METHOD(LinkCardSizesAreKeptPerKind);
        TEST_METHOD(LinkCardsOpenTheWayTheyWereLeft);

    private:
        static std::filesystem::path _tempRoot()
        {
            auto root = std::filesystem::temp_directory_path() / L"WT_ApplicationStateTests";
            std::error_code ec;
            std::filesystem::create_directories(root, ec);
            // Best-effort clean of any leftover state.json from a prior run so
            // tests see an empty starting point.
            std::filesystem::remove(root / L"state.json", ec);
            std::filesystem::remove(root / L"elevated-state.json", ec);
            return root;
        }

        static winrt::com_ptr<implementation::ApplicationState> _make()
        {
            return winrt::make_self<implementation::ApplicationState>(_tempRoot());
        }

        static WindowLayout _makeLayout()
        {
            WindowLayout layout;
            layout.TabLayout(winrt::single_threaded_vector<ActionAndArgs>());
            return layout;
        }

        static WindowGeometry _makeGeometry(int32_t left = 120, int32_t top = 340)
        {
            WindowGeometry geometry;
            geometry.Left(left);
            geometry.Top(top);
            geometry.Width(1280);
            geometry.Height(800);
            geometry.Dpi(144);
            geometry.LaunchMode(LaunchMode::MaximizedMode);
            return geometry;
        }
    };

    void ApplicationStateTests::LinkCardSizesAreKeptPerKind()
    {
        const auto state = _make();
        VERIFY_IS_NULL(state->LinkCardSize(L"item"));

        state->SaveLinkCardSize(L"item", { 520, 400 });
        state->SaveLinkCardSize(L"line", { 700, 0 });
        VERIFY_ARE_EQUAL(520.0f, state->LinkCardSize(L"item").Value().Width);
        VERIFY_ARE_EQUAL(400.0f, state->LinkCardSize(L"item").Value().Height);
        VERIFY_ARE_EQUAL(700.0f, state->LinkCardSize(L"line").Value().Width);
        VERIFY_IS_NULL(state->LinkCardSize(L"message"));

        // Nobody can drag a card to these.
        state->SaveLinkCardSize(L"item", { 0, 400 });
        state->SaveLinkCardSize(L"item", { std::numeric_limits<float>::quiet_NaN(), 400 });
        VERIFY_ARE_EQUAL(520.0f, state->LinkCardSize(L"item").Value().Width);

        state->ResetLinkCardSize(L"item");
        VERIFY_IS_NULL(state->LinkCardSize(L"item"));
        VERIFY_IS_NOT_NULL(state->LinkCardSize(L"line"));
        state->ResetLinkCardSize(L"");
        VERIFY_IS_NULL(state->LinkCardSize(L"line"));
    }

    void ApplicationStateTests::LinkCardsOpenTheWayTheyWereLeft()
    {
        const auto state = _make();
        VERIFY_IS_NULL(state->LinkCardOpen(L"item", false));

        state->SaveLinkCardOpen(L"item", true, false);
        state->SaveLinkCardOpen(L"file", false, false);
        VERIFY_IS_TRUE(state->LinkCardOpen(L"item", false).Value());
        VERIFY_IS_FALSE(state->LinkCardOpen(L"file", false).Value());
        VERIFY_IS_NULL(state->LinkCardOpen(L"message", false));

        // The setting was changed, and changed back: what it says counts again.
        VERIFY_IS_NULL(state->LinkCardOpen(L"item", true));
        VERIFY_IS_NULL(state->LinkCardOpen(L"item", false));

        state->SaveLinkCardOpen(L"item", false, true);
        VERIFY_IS_FALSE(state->LinkCardOpen(L"item", true).Value());
        state->SaveLinkCardOpen(L"page", true, false);
        VERIFY_IS_NULL(state->LinkCardOpen(L"item", false));
        VERIFY_IS_TRUE(state->LinkCardOpen(L"page", false).Value());
    }

    void ApplicationStateTests::IgnoreUnknownDismissedMessages()
    {
        Log::Comment(L"GH #16874 - Unknown dismissed message names must not terminate state loading");

        Json::Value json{ Json::objectValue };
        json["dismissedMessages"].append("unknownMessage");
        json["dismissedMessages"].append("closeOnExitInfo");

        auto state = _make();
        state->FromJson(json, implementation::FileSource::Shared);

        const auto serialized = state->ToJson(implementation::FileSource::Shared);
        VERIFY_ARE_EQUAL(1u, serialized["dismissedMessages"].size());
        VERIFY_ARE_EQUAL("closeOnExitInfo", serialized["dismissedMessages"][0].asString());
    }

    void ApplicationStateTests::SaveAndLookupWorkspace()
    {
        auto state = _make();
        const auto layout = _makeLayout();
        state->SaveWorkspace(L"win1", layout);

        const auto all = state->AllPersistedWorkspaces();
        VERIFY_IS_NOT_NULL(all);
        VERIFY_IS_TRUE(all.HasKey(L"win1"));
    }

    void ApplicationStateTests::RemoveWorkspaceReturnsFalseWhenMissing()
    {
        auto state = _make();
        VERIFY_IS_FALSE(state->RemoveWorkspace(L"does-not-exist"));

        state->SaveWorkspace(L"win1", _makeLayout());
        VERIFY_IS_TRUE(state->RemoveWorkspace(L"win1"));
        VERIFY_IS_FALSE(state->RemoveWorkspace(L"win1"));
    }

    void ApplicationStateTests::RenameWorkspaceMigratesEntry()
    {
        auto state = _make();
        state->SaveWorkspace(L"oldName", _makeLayout());

        VERIFY_IS_TRUE(state->RenameWorkspace(L"oldName", L"newName"));

        const auto all = state->AllPersistedWorkspaces();
        VERIFY_IS_NOT_NULL(all);
        VERIFY_IS_FALSE(all.HasKey(L"oldName"));
        VERIFY_IS_TRUE(all.HasKey(L"newName"));
    }

    void ApplicationStateTests::RenameWorkspaceNoOpForEmptyOrEqualNames()
    {
        auto state = _make();
        state->SaveWorkspace(L"win1", _makeLayout());

        VERIFY_IS_FALSE(state->RenameWorkspace(L"win1", L"win1"));
        VERIFY_IS_FALSE(state->RenameWorkspace(L"", L"win2"));

        // Renaming to an empty name removes the stale entry under the old name.
        VERIFY_IS_TRUE(state->RenameWorkspace(L"win1", L""));
        const auto all = state->AllPersistedWorkspaces();
        if (all)
        {
            VERIFY_IS_FALSE(all.HasKey(L"win1"));
            VERIFY_IS_FALSE(all.HasKey(L""));
        }

        // Calling again is now a no-op because the entry is gone.
        VERIFY_IS_FALSE(state->RenameWorkspace(L"win1", L""));
    }

    void ApplicationStateTests::RenameWorkspaceNoOpForMissingEntry()
    {
        auto state = _make();
        VERIFY_IS_FALSE(state->RenameWorkspace(L"missing", L"newName"));
    }

    void ApplicationStateTests::TakeWorkspaceRemovesAndReturns()
    {
        auto state = _make();
        state->SaveWorkspace(L"win1", _makeLayout());

        const auto taken = state->TakeWorkspace(L"win1");
        VERIFY_IS_NOT_NULL(taken);

        // Subsequent Take for the same name must return null.
        // This is the atomicity guarantee the startup path relies on.
        VERIFY_IS_NULL(state->TakeWorkspace(L"win1"));
    }

    void ApplicationStateTests::TakeWorkspaceReturnsNullWhenMissing()
    {
        auto state = _make();
        VERIFY_IS_NULL(state->TakeWorkspace(L"missing"));
    }

    // GH#12633: remembered window geometry.

    void ApplicationStateTests::RecentlyClosedWindowsAreNewestFirst()
    {
        auto state = _make();
        const auto older = _makeLayout();
        const auto newer = _makeLayout();
        state->AddRecentlyClosedWindow(older);
        state->AddRecentlyClosedWindow(newer);
        state->AddRecentlyClosedWindow(nullptr);

        const auto windows = state->RecentlyClosedWindows();
        VERIFY_ARE_EQUAL(2u, windows.Size());
        VERIFY_IS_TRUE(windows.GetAt(0) == newer);
        VERIFY_IS_TRUE(windows.GetAt(1) == older);
    }

    void ApplicationStateTests::RecentlyClosedWindowsAreCapped()
    {
        auto state = _make();
        const auto oldest = _makeLayout();
        state->AddRecentlyClosedWindow(oldest);
        for (auto i = 0; i < 10; ++i)
        {
            state->AddRecentlyClosedWindow(_makeLayout());
        }

        VERIFY_ARE_EQUAL(10u, state->RecentlyClosedWindows().Size());
        VERIFY_IS_FALSE(state->RemoveRecentlyClosedWindow(oldest));
    }

    void ApplicationStateTests::RecentlyClosedWindowIsRemovedOnce()
    {
        auto state = _make();
        const auto layout = _makeLayout();
        VERIFY_IS_FALSE(state->RemoveRecentlyClosedWindow(layout));

        state->AddRecentlyClosedWindow(layout);
        VERIFY_IS_TRUE(state->RemoveRecentlyClosedWindow(layout));
        VERIFY_IS_FALSE(state->RemoveRecentlyClosedWindow(layout));
        VERIFY_ARE_EQUAL(0u, state->RecentlyClosedWindows().Size());
    }

    void ApplicationStateTests::RecentlyClosedWindowsPersistAcrossInstances()
    {
        const auto root = _tempRoot();
        {
            auto state = winrt::make_self<implementation::ApplicationState>(root);
            const auto layout = _makeLayout();
            layout.Title(L"build");
            state->AddRecentlyClosedWindow(layout);
            state->Flush();
        }

        auto reopened = winrt::make_self<implementation::ApplicationState>(root);
        const auto windows = reopened->RecentlyClosedWindows();
        VERIFY_IS_NOT_NULL(windows);
        VERIFY_ARE_EQUAL(1u, windows.Size());
        VERIFY_ARE_EQUAL(winrt::hstring{ L"build" }, windows.GetAt(0).Title());
    }

    // A remote directory in a file from before printed ones were checked goes. One that is
    // saved now stays.
    void ApplicationStateTests::UncheckedDirectoriesAreDroppedOnce()
    {
        const auto root = _tempRoot();
        const auto directory = [](const winrt::com_ptr<implementation::ApplicationState>& state) {
            const auto action = state->RecentlyClosedWindows().GetAt(0).TabLayout().GetAt(0);
            return action.Args().as<NewTabArgs>().ContentArgs().as<NewTerminalArgs>().StartingDirectory();
        };
        {
            std::ofstream file{ root / (Utils::IsRunningElevated() ? L"elevated-state.json" : L"state.json"), std::ios::binary };
            file << R"({ "recentlyClosedWindows": [ { "tabLayout": [ { "action": "newTab", "startingDirectory": "//server.example/share" } ] } ] })";
        }
        if (Utils::IsRunningElevated())
        {
            // Without this one nothing is read at all.
            std::ofstream{ root / L"state.json", std::ios::binary } << "{}";
        }

        {
            auto state = winrt::make_self<implementation::ApplicationState>(root);
            VERIFY_ARE_EQUAL(winrt::hstring{}, directory(state));

            NewTerminalArgs args;
            args.StartingDirectory(L"//server.example/typed");
            const auto layout = _makeLayout();
            layout.TabLayout().Append(ActionAndArgs{ ShortcutAction::NewTab, NewTabArgs{ args } });
            state->AddRecentlyClosedWindow(layout);
            state->Flush();
        }

        const auto reopened = winrt::make_self<implementation::ApplicationState>(root);
        VERIFY_ARE_EQUAL(winrt::hstring{ L"//server.example/typed" }, directory(reopened));
    }

    void ApplicationStateTests::SaveAndLookupWindowGeometry()
    {
        auto state = _make();
        state->SaveWindowGeometry(L"", _makeGeometry());

        const auto geometry = state->LookupWindowGeometry(L"");
        VERIFY_IS_NOT_NULL(geometry);
        VERIFY_ARE_EQUAL(120, geometry.Left());
        VERIFY_ARE_EQUAL(340, geometry.Top());
        VERIFY_ARE_EQUAL(1280, geometry.Width());
        VERIFY_ARE_EQUAL(800, geometry.Height());
        VERIFY_ARE_EQUAL(144u, geometry.Dpi());
        VERIFY_ARE_EQUAL(LaunchMode::MaximizedMode, geometry.LaunchMode());

        // Unlike TakeWorkspace, a lookup must not consume the entry — the same
        // geometry is reused every time a window opens under that name.
        VERIFY_IS_NOT_NULL(state->LookupWindowGeometry(L""));
    }

    void ApplicationStateTests::NonObjectValueRootDoesntTerminate()
    {
        Log::Comment(L"GH #21137 - State that parses to a non-object must not terminate startup");

        auto state = _make();
        const Json::Value root{ 123 };

        // Must not terminate, should be ignored
        state->FromJson(root, implementation::FileSource::Shared | implementation::FileSource::Local);
        VERIFY_IS_TRUE(state->GeneratedProfiles().empty());
    }

    void ApplicationStateTests::FieldOfTheWrongKindDoesntTerminate()
    {
        auto state = _make();
        Json::Value root{ Json::objectValue };
        root["persistedWindowLayouts"] = 5;
        root["generatedProfiles"] = "x";
        root["settingsDialogWidth"] = 640;

        // Only what can't be read is left out.
        state->FromJson(root, implementation::FileSource::Shared | implementation::FileSource::Local);
        VERIFY_IS_TRUE(state->GeneratedProfiles().empty());
        VERIFY_ARE_EQUAL(640, state->SettingsDialogWidth());
    }

    void ApplicationStateTests::LookupWindowGeometryReturnsNullWhenMissing()
    {
        auto state = _make();
        VERIFY_IS_NULL(state->LookupWindowGeometry(L"never-seen"));
    }

    void ApplicationStateTests::WindowGeometryIsKeyedByWindowName()
    {
        auto state = _make();
        state->SaveWindowGeometry(L"", _makeGeometry(10, 20));
        state->SaveWindowGeometry(L"named", _makeGeometry(900, 500));

        VERIFY_ARE_EQUAL(10, state->LookupWindowGeometry(L"").Left());
        VERIFY_ARE_EQUAL(900, state->LookupWindowGeometry(L"named").Left());
    }

    void ApplicationStateTests::WindowGeometryPersistsAcrossInstances()
    {
        const auto root = _tempRoot();
        {
            auto state = winrt::make_self<implementation::ApplicationState>(root);
            state->SaveWindowGeometry(L"named", _makeGeometry(64, 96));
            state->Flush();
        }

        // A second instance over the same directory has to read the geometry
        // back out of state.json, which exercises the JSON conversion trait.
        auto reloaded = winrt::make_self<implementation::ApplicationState>(root);
        const auto geometry = reloaded->LookupWindowGeometry(L"named");
        VERIFY_IS_NOT_NULL(geometry);
        VERIFY_ARE_EQUAL(64, geometry.Left());
        VERIFY_ARE_EQUAL(96, geometry.Top());
        VERIFY_ARE_EQUAL(1280, geometry.Width());
        VERIFY_ARE_EQUAL(800, geometry.Height());
        VERIFY_ARE_EQUAL(144u, geometry.Dpi());
        VERIFY_ARE_EQUAL(LaunchMode::MaximizedMode, geometry.LaunchMode());
    }
}
