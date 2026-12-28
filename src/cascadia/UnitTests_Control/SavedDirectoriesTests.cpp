// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/SavedDirectories.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class SavedDirectoriesTests
    {
        BEGIN_TEST_CLASS(SavedDirectoriesTests)
        END_TEST_CLASS()

        TEST_METHOD(DropsOtherMachinesOnce);
        TEST_METHOD(DropsWhatLeadsToOtherMachines);
        TEST_METHOD(KeepsEverythingElse);
        TEST_METHOD(SurvivesOddFiles);

        static Json::Value _parse(const std::string& text)
        {
            Json::Value root;
            std::string errors;
            const std::unique_ptr<Json::CharReader> reader{ Json::CharReaderBuilder{}.newCharReader() };
            VERIFY_IS_TRUE(reader->parse(text.data(), text.data() + text.size(), &root, &errors));
            return root;
        }

        // One tab with a split in each of the places where a layout is saved.
        static Json::Value _state(const std::string& directory)
        {
            Json::Value tab{ Json::objectValue };
            tab["action"] = "newTab";
            tab["commandline"] = "cmd.exe";
            tab["startingDirectory"] = directory;
            auto split = tab;
            split["action"] = "splitPane";

            Json::Value layout{ Json::objectValue };
            layout["tabLayout"].append(tab);
            layout["tabLayout"].append(split);

            Json::Value root{ Json::objectValue };
            root["persistedWindowLayouts"].append(layout);
            root["recentlyClosedWindows"].append(layout);
            root["persistedWorkspaces"]["work"] = layout;
            return root;
        }

        static std::vector<Json::Value> _tabs(const Json::Value& root)
        {
            std::vector<Json::Value> tabs;
            for (const auto& layout : { root["persistedWindowLayouts"][0], root["recentlyClosedWindows"][0], root["persistedWorkspaces"]["work"] })
            {
                for (const auto& tab : layout["tabLayout"])
                {
                    tabs.push_back(tab);
                }
            }
            VERIFY_ARE_EQUAL(size_t{ 6 }, tabs.size());
            return tabs;
        }
    };

    void SavedDirectoriesTests::DropsOtherMachinesOnce()
    {
        using namespace ::Microsoft::Terminal::SavedDirectories;
        for (const auto directory : { R"(\\server.example\share)", "//server.example/share", R"(\\?\UNC\server.example\share)", R"(//?/C:/../UNC/server.example/share)" })
        {
            auto root = _state(directory);
            DropUnchecked(root);
            for (const auto& tab : _tabs(root))
            {
                VERIFY_IS_FALSE(tab.isMember("startingDirectory"));
                VERIFY_ARE_EQUAL(std::string{ "cmd.exe" }, tab["commandline"].asString());
            }

            // Whoever wrote this one knew where the directory came from.
            auto checked = _state(directory);
            Mark(checked);
            const auto before = checked;
            DropUnchecked(checked);
            VERIFY_IS_TRUE(before == checked);
        }
    }

    void SavedDirectoriesTests::DropsWhatLeadsToOtherMachines()
    {
        const auto link = std::filesystem::temp_directory_path() / (L"mullion saved " + std::to_wstring(GetCurrentProcessId()));
        if (!CreateSymbolicLinkW(link.c_str(), LR"(\\server.example\share)", SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE | SYMBOLIC_LINK_FLAG_DIRECTORY))
        {
            Log::Comment(L"This account may not make symbolic links, so they were not tested.");
            return;
        }
        const auto cleanup = wil::scope_exit([&] { RemoveDirectoryW(link.c_str()); });

        auto root = _state(til::u16u8(link.wstring()));
        ::Microsoft::Terminal::SavedDirectories::DropUnchecked(root);
        for (const auto& tab : _tabs(root))
        {
            VERIFY_IS_FALSE(tab.isMember("startingDirectory"));
        }
    }

    void SavedDirectoriesTests::KeepsEverythingElse()
    {
        using namespace ::Microsoft::Terminal::SavedDirectories;
        for (const auto directory : { R"(C:\proj)", R"(\\wsl.localhost\Ubuntu\home\me)", R"(\\wsl$\Ubuntu\home\me)", "//wsl.localhost/Ubuntu/home/me", "/home/me", "~", "" })
        {
            auto root = _state(directory);
            const auto before = root;
            DropUnchecked(root);
            VERIFY_IS_TRUE(before == root);
        }

        // Only layouts are touched.
        auto root = _parse(R"({ "recentCommands": [ "wt -d //server.example/share" ], "other": { "startingDirectory": "//server.example/share" } })");
        const auto before = root;
        DropUnchecked(root);
        VERIFY_IS_TRUE(before == root);
    }

    void SavedDirectoriesTests::SurvivesOddFiles()
    {
        using namespace ::Microsoft::Terminal::SavedDirectories;
        for (const auto text : { "[]", "{}", R"({ "persistedWindowLayouts": null, "recentlyClosedWindows": 3, "persistedWorkspaces": "x" })", R"({ "persistedWindowLayouts": [ { "tabLayout": [ { "startingDirectory": 5 }, null ] } ] })" })
        {
            auto root = _parse(text);
            const auto before = root;
            DropUnchecked(root);
            VERIFY_IS_TRUE(before == root);
        }

        // A mark that is not one of ours.
        auto root = _state("//server.example/share");
        root[CheckedKey] = "true";
        DropUnchecked(root);
        VERIFY_IS_FALSE(_tabs(root)[0].isMember("startingDirectory"));
    }
}
