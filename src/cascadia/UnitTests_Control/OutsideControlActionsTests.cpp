// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlActions.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // Every action the pipe can reach, and every argument of each, held against
    // the settings model's own sources. A new one fails here until somebody has
    // decided in OutsideControlActionTable.h what a program outside may do with it;
    // until then it is refused.
    class OutsideControlActionsTests
    {
        BEGIN_TEST_CLASS(OutsideControlActionsTests)
        END_TEST_CLASS()

        TEST_METHOD(EveryActionIsInTheTable);
        TEST_METHOD(EveryArgumentIsInTheTable);
        TEST_METHOD(WhatIsNotInTheTableIsRefused);
        TEST_METHOD(EveryArgumentIsShown);
        TEST_METHOD(ACommandHiddenInAnActionIsRefused);
        TEST_METHOD(NothingIsCut);
        TEST_METHOD(ListsAreReadToTheEnd);
        TEST_METHOD(AListDoesNotActElsewhere);
        TEST_METHOD(EveryActionHasAPlaceInAList);
        TEST_METHOD(WhatEndsProgramsIsKnown);
        TEST_METHOD(ThePoppedOutPanesAreNamed);
        TEST_METHOD(TheHelperTalksToMullionOnly);
        TEST_METHOD(ValuesCannotPoseAsSomethingElse);

    private:
        static std::string _source(std::wstring_view name, std::wstring_view project = L"TerminalSettingsModel")
        {
            const auto file = std::filesystem::path{ __FILE__ }.parent_path().parent_path() / project / name;
            std::ifstream in{ file, std::ios::binary };
            VERIFY_IS_TRUE(in.is_open(), file.c_str());
            std::string text{ std::istreambuf_iterator<char>{ in }, {} };
            std::erase(text, '\r');
            return text;
        }

        // The first group of every match.
        static std::vector<std::string> _all(const std::string& text, const char* pattern)
        {
            const std::regex regex{ pattern };
            std::vector<std::string> out;
            for (std::sregex_iterator it{ text.begin(), text.end(), regex }, end; it != end; ++it)
            {
                out.push_back((*it)[1].str());
            }
            return out;
        }

        // An action's name in the sources, and its key in settings.json.
        static std::map<std::string, std::string> _actions()
        {
            std::map<std::string, std::string> out;
            for (const auto& name : _all(_source(L"AllShortcutActions.h"), R"(\n    ON_ALL_ACTIONS\((\w+)\))"))
            {
                out.emplace(name, "");
            }
            const auto keys = _source(L"ActionAndArgs.cpp");
            const std::regex pair{ R"re(constexpr std::string_view (\w+)Key\{ "([^"]+)" \};)re" };
            for (std::sregex_iterator it{ keys.begin(), keys.end(), pair }, end; it != end; ++it)
            {
                if (const auto found = out.find((*it)[1].str()); found != out.end())
                {
                    found->second = (*it)[2].str();
                }
            }
            return out;
        }

        static const KnownAction* _known(std::string_view name)
        {
            for (const auto& one : KnownActions)
            {
                if (one.name == name)
                {
                    return &one;
                }
            }
            return nullptr;
        }

        // The arguments in the table, those marked as refused included.
        static std::set<std::string> _arguments(const KnownAction& action)
        {
            std::set<std::string> out;
            for (auto& one : _all(std::string{ action.arguments }, R"(!?(\S+))"))
            {
                out.insert(std::move(one));
            }
            return out;
        }

        static std::wstring _wide(const std::string& text)
        {
            return { text.begin(), text.end() };
        }

        static std::wstring _name(std::wstring_view json)
        {
            const auto action = ReadAction(json);
            return action.status == ReadActionResult::Status::Ok ? action.name : L"-";
        }

        static bool _refused(std::wstring_view json)
        {
            return ReadAction(json).status == ReadActionResult::Status::Refused;
        }
    };

    void OutsideControlActionsTests::EveryActionIsInTheTable()
    {
        const auto actions = _actions();
        VERIFY_IS_GREATER_THAN(actions.size(), size_t{ 100 });
        for (const auto& [name, key] : actions)
        {
            const auto known = _known(name);
            VERIFY_IS_NOT_NULL(known, _wide("not in OutsideControlActionTable.h: " + name).c_str());
            if (known)
            {
                VERIFY_ARE_EQUAL(key, std::string{ known->key }, _wide(name).c_str());
            }
        }
        std::set<std::string_view> names;
        for (const auto& one : KnownActions)
        {
            VERIFY_IS_TRUE(actions.contains(std::string{ one.name }), _wide("no longer an action: " + std::string{ one.name }).c_str());
            VERIFY_IS_TRUE(names.insert(one.name).second, _wide("twice: " + std::string{ one.name }).c_str());
        }
    }

    void OutsideControlActionsTests::EveryArgumentIsInTheTable()
    {
        const auto source = _source(L"ActionArgs.h");
        // #define COPY_TEXT_ARGS(X) and the lines that belong to it.
        std::map<std::string, std::set<std::string>> lists;
        const std::regex list{ R"(#define (\w+_ARGS)\(X\)((?:[^\n]*\\\n)*[^\n]*))" };
        for (std::sregex_iterator it{ source.begin(), source.end(), list }, end; it != end; ++it)
        {
            for (const auto& key : _all((*it)[2].str(), R"re(X\([^"\n]*"([^"]+)")re"))
            {
                lists[(*it)[1].str()].insert(key);
            }
        }
        VERIFY_IS_GREATER_THAN(lists.size(), size_t{ 40 });

        // Which list an action takes: ACTION_ARGS_STRUCT(CopyTextArgs, COPY_TEXT_ARGS);
        std::map<std::string, std::set<std::string>> takes;
        const std::regex structure{ R"(ACTION_ARGS_STRUCT\((\w+)Args, (\w+)\))" };
        for (std::sregex_iterator it{ source.begin(), source.end(), structure }, end; it != end; ++it)
        {
            VERIFY_IS_TRUE(lists.contains((*it)[2].str()), _wide((*it)[2].str()).c_str());
            takes[(*it)[1].str()] = lists[(*it)[2].str()];
        }
        // Those written out by hand. Whatever else has a key of its own in that
        // file has to be named here, or this test doesn't know where it goes.
        std::set<std::string> byHand;
        for (const auto& key : _all(source, R"re(constexpr std::string_view \w+Key\{ "([^"]+)" \})re"))
        {
            byHand.insert(key);
        }
        VERIFY_IS_TRUE((byHand == std::set<std::string>{ "type", "sessionId", "resumeCommand", "appendCommandLine", "__content", "url", "path", "actions" }));
        auto terminal = lists["NEW_TERMINAL_ARGS"];
        VERIFY_IS_TRUE(terminal.contains("commandline"));
        terminal.insert({ "type", "sessionId", "resumeCommand", "appendCommandLine", "__content", "url", "path" });
        takes["NewTab"] = terminal;
        takes["NewWindow"] = terminal;
        takes["SplitPane"] = terminal;
        takes["SplitPane"].insert(lists["SPLIT_PANE_ARGS"].begin(), lists["SPLIT_PANE_ARGS"].end());
        takes["GlobalSummon"] = lists["GLOBAL_SUMMON_ARGS"];
        takes["QuakeMode"] = lists["GLOBAL_SUMMON_ARGS"];
        takes["MultipleActions"] = { "actions" };

        // Every action that reads arguments has to be one of those.
        for (const auto& name : _all(_source(L"AllShortcutActions.h"), R"(\n    ON_ALL_ACTIONS_WITH_ARGS\((\w+)\))"))
        {
            VERIFY_IS_TRUE(takes.contains(name), _wide("this test doesn't know the arguments of " + name).c_str());
        }
        for (const auto& [name, arguments] : takes)
        {
            const auto known = _known(name);
            VERIFY_IS_NOT_NULL(known, _wide(name).c_str());
            if (known)
            {
                const auto written = _arguments(*known);
                for (const auto& argument : arguments)
                {
                    VERIFY_IS_TRUE(written.contains(argument), _wide("not in OutsideControlActionTable.h: " + name + ", " + argument).c_str());
                }
                VERIFY_ARE_EQUAL(arguments.size(), written.size(), _wide(name).c_str());
            }
        }
        for (const auto& one : KnownActions)
        {
            VERIFY_IS_TRUE(one.arguments.empty() || takes.contains(std::string{ one.name }), _wide(std::string{ one.name }).c_str());
        }
    }

    void OutsideControlActionsTests::WhatIsNotInTheTableIsRefused()
    {
        using Status = ReadActionResult::Status;
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"somethingNew"})").status == Status::Bad);
        VERIFY_IS_TRUE(ReadAction(LR"("somethingNew")").status == Status::Bad);
        VERIFY_IS_TRUE(ReadAction(LR"({"action":""})").status == Status::Bad);
        VERIFY_IS_TRUE(ReadAction(LR"({"action":5})").status == Status::Bad);
        VERIFY_IS_TRUE(ReadAction(L"{}").status == Status::Bad);
        VERIFY_IS_TRUE(ReadAction(L"").status == Status::Bad);
        VERIFY_IS_TRUE(ReadAction(L"[1]").status == Status::Bad);
        // An argument the settings model would pass over in silence.
        VERIFY_IS_TRUE(_refused(LR"({"action":"newTab","newArgument":1})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"closeTab","Index":1})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"newTab","!resumeCommand":"x"})"));
        // quakeMode by another name.
        VERIFY_IS_TRUE(_refused(LR"({"action":"renameWindow","name":"_quake"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"renameWindow","name":"\u005fquake"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["scrollUp",{"action":"renameWindow","name":"_quake"}]})"));
        VERIFY_IS_FALSE(_refused(LR"({"action":"renameWindow","name":"quake"})"));
        VERIFY_IS_FALSE(_refused(LR"({"action":"renameTab","title":"_quake"})"));
        // A dialog to choose a file.
        VERIFY_IS_TRUE(_refused(LR"("exportBuffer")"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"exportBuffer"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"exportBuffer","path":""})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"exportBuffer","path":null})"));
        VERIFY_IS_FALSE(_refused(LR"({"action":"exportBuffer","path":"C:\\demo\\a.txt"})"));
        // The first of two would be shown, and the last one done.
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"newTab","commandline":"a","commandline":"b"})").status == Status::Bad);

        VERIFY_IS_TRUE(IsActionRefused("SomethingNew"));
        VERIFY_IS_TRUE(IsActionRefused("SaveSnippet"));
        VERIFY_IS_TRUE(IsActionRefused("PasteText"));
        VERIFY_IS_FALSE(IsActionRefused("NewTab"));
    }

    void OutsideControlActionsTests::EveryArgumentIsShown()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"Close other tabs: index 2" }, _name(LR"({"action":"closeOtherTabs","index":2})"));
        VERIFY_ARE_EQUAL(std::wstring{ L"New tab" }, _name(LR"("newTab")"));
        // On or off is all that its own name says.
        VERIFY_IS_TRUE(_name(LR"("toggleStreamerMode")").find(L"secrets") != std::wstring::npos);
        VERIFY_ARE_EQUAL(std::wstring{ L"Select all" }, _name(LR"({"action":"selectAll"})"));
        // It would end what runs in other windows too.
        VERIFY_IS_TRUE(_refused(LR"("quit")"));
        // A duplicated pane never said that it runs something else.
        VERIFY_ARE_EQUAL(std::wstring{ L"Split pane: commandline \"cmd /c del x\", splitMode \"duplicate\"" },
                         _name(LR"({"action":"splitPane","splitMode":"duplicate","commandline":"cmd /c del x"})"));

        // Whatever is allowed as an argument appears, with its value.
        for (const auto& one : KnownActions)
        {
            if (one.refused || one.key == "multipleActions" || one.key == "sendInput")
            {
                continue;
            }
            for (const auto& argument : _arguments(one))
            {
                const auto json = _wide("{\"action\":\"" + std::string{ one.key } + "\",\"" + argument + "\":\"the value\"}");
                if (!TakesArgument(one, argument))
                {
                    VERIFY_IS_TRUE(_refused(json), json.c_str());
                    continue;
                }
                const auto name = _name(json);
                VERIFY_IS_TRUE(name.find(_wide(argument) + L" \"the value\"") != std::wstring::npos, json.c_str());
            }
        }
    }

    void OutsideControlActionsTests::ACommandHiddenInAnActionIsRefused()
    {
        VERIFY_IS_TRUE(_refused(LR"({"action":"newTab","profile":"PowerShell","resumeCommand":"del x"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"splitPane","resumeCommand":"del x"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"newTab","sessionId":"{00000000-0000-0000-0000-000000000001}"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"newTab","__content":4})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"paste"})"));
        VERIFY_IS_TRUE(_refused(LR"("paste")"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"popOutPane"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"moveTab","window":"new"})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["scrollUp",{"action":"multipleActions","actions":["paste"]}]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":[{"action":"newTab","resumeCommand":"x"}]})"));
    }

    void OutsideControlActionsTests::NothingIsCut()
    {
        using Status = ReadActionResult::Status;
        // What did fit in 300 characters, and what came after.
        const auto name = _name(LR"({"action":"newTab","commandline":"cmd /c rem )" + std::wstring(400, L'x') + LR"( & del y"})");
        VERIFY_IS_TRUE(name.ends_with(L"x & del y\""));
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"newTab","commandline":"cmd /c rem )" + std::wstring(MaxActionChars, L'x') + LR"( & del y"})").status == Status::TooLong);
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"renameTab","title":")" + std::wstring(MaxActionChars, L'x') + LR"("})").status == Status::TooLong);
        std::wstring many;
        for (size_t i = 0; i < MaxActionSteps; i++)
        {
            many += LR"("scrollUp",)";
        }
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"multipleActions","actions":[)" + many + LR"("scrollUp"]})").status == Status::TooLong);
    }

    void OutsideControlActionsTests::ListsAreReadToTheEnd()
    {
        const auto list = ReadAction(LR"({"action":"multipleActions","actions":[{"action":"multipleActions","actions":[{"action":"renameTab","title":"x"}]},"scrollToTop",{"action":"switchToTab","index":0}]})");
        VERIFY_IS_TRUE(list.status == ReadActionResult::Status::Ok);
        VERIFY_ARE_EQUAL(std::wstring{ L"Rename tab: title \"x\"; Scroll to top; Switch to tab: index 0" }, list.name);
        VERIFY_IS_TRUE(list.types.empty());
        VERIFY_IS_FALSE(list.onlyTypes);

        const auto typing = ReadAction(LR"({"action":"sendInput","input":"dir"})");
        VERIFY_ARE_EQUAL(std::wstring{ L"dir" }, typing.types);
        VERIFY_IS_TRUE(typing.onlyTypes);

        VERIFY_IS_TRUE(ReadAction(LR"({"action":"multipleActions"})").status == ReadActionResult::Status::Bad);
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"multipleActions","actions":[]})").status == ReadActionResult::Status::Bad);
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"multipleActions","actions":{"action":"paste"}})").status == ReadActionResult::Status::Bad);
        // One the settings model would leave out makes all of it wrong.
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"multipleActions","actions":["scrollUp","somethingNew"]})").status == ReadActionResult::Status::Bad);
        std::wstring deep = LR"("newTab")";
        for (auto i = 0; i < 60; i++)
        {
            deep = LR"({"action":"multipleActions","actions":[)" + deep + L"]}";
        }
        VERIFY_IS_FALSE(ReadAction(deep).status == ReadActionResult::Status::Ok);
    }

    void OutsideControlActionsTests::AListDoesNotActElsewhere()
    {
        // One text to look at, typed into two tabs: a comment, and a command. A
        // list types nothing at all, not even once: it runs like a key, and with
        // broadcasting on, a key goes to every pane.
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":[{"action":"sendInput","input":"x"}]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["toggleBroadcastInput",{"action":"multipleActions","actions":[{"action":"sendInput","input":"x"}]}]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":[{"action":"sendInput","input":"# "},{"action":"switchToTab","index":1},{"action":"sendInput","input":"del x\r"}]})"));
        // The question would name what runs in the tab it is about.
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":[{"action":"switchToTab","index":1},"closePane"]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["closePane","closePane"]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["restoreLastClosed",{"action":"multipleActions","actions":["restoreLastClosed"]}]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["closePane"]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["closePane","newTab"]})"));
        // What moves the focus is the end of it, wherever it stands.
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["newTab","scrollUp"]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":[{"action":"multipleActions","actions":["scrollUp","nextTab"]},"clearBuffer"]})"));
        VERIFY_IS_TRUE(_refused(LR"({"action":"multipleActions","actions":["splitPane","splitPane"]})"));
        VERIFY_IS_FALSE(_refused(LR"({"action":"multipleActions","actions":["scrollUp",{"action":"multipleActions","actions":["togglePaneZoom","nextTab"]}]})"));
        // On its own it may be any of them.
        VERIFY_IS_FALSE(_refused(LR"("closePane")"));
        VERIFY_IS_FALSE(_refused(LR"("newTab")"));
    }

    void OutsideControlActionsTests::EveryActionHasAPlaceInAList()
    {
        // Another name for the same thing is a name nobody checks, so each one
        // here has to be an action.
        size_t anywhere = 0;
        for (const auto& one : KnownActions)
        {
            const auto place = PlaceInList(one.name);
            anywhere += place == InList::Anywhere;
            const std::string name{ one.name };
            // By their names alone, these go somewhere else.
            const auto moves = std::regex_search(name, std::regex{ "^(New|Next|Prev|SwitchTo|MoveFocus|MovePane|MoveTab|FocusPane|SplitPane|DuplicateTab|Open|SwapPane|Restore|Close|Quit|Detach|PopOut)" });
            VERIFY_IS_FALSE(moves && place == InList::Anywhere, _wide(name).c_str());
            if (EndsPrograms(one.name))
            {
                VERIFY_IS_TRUE(place == InList::Never, _wide(name).c_str());
            }
        }
        VERIFY_ARE_EQUAL(size_t{ 53 }, anywhere);
        VERIFY_IS_TRUE(PlaceInList("SomethingNew") == InList::Last);
        VERIFY_IS_TRUE(PlaceInList("SendInput") == InList::Never);
    }

    void OutsideControlActionsTests::WhatEndsProgramsIsKnown()
    {
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"closeTab","index":3})").closes);
        VERIFY_IS_TRUE(ReadAction(LR"("restartConnection")").closes);
        VERIFY_IS_FALSE(ReadAction(LR"("newTab")").closes);
        for (const auto json : { LR"("toggleAlwaysOnTop")", LR"("toggleFullscreen")", LR"({"action":"setFullScreen","isFullScreen":true})", LR"({"action":"setMaximized","isMaximized":false})", LR"({"action":"multipleActions","actions":["scrollUp","toggleFullscreen"]})" })
        {
            VERIFY_IS_TRUE(ReadAction(json).comesToFront, json);
        }
        VERIFY_IS_TRUE(ReadAction(LR"("toggleFocusMode")").comesToFront);
        VERIFY_IS_TRUE(ReadAction(LR"({"action":"setFocusMode","isFocusMode":true})").comesToFront);
        VERIFY_IS_FALSE(ReadAction(LR"("togglePaneZoom")").comesToFront);

        // Whatever Mullion looks up the running programs for ends some.
        const auto source = _source(L"TerminalPage.ControlPipe.cpp", L"TerminalApp");
        const auto from = source.find("void TerminalPage::_controlPipeWouldEnd(");
        VERIFY_IS_TRUE(from != std::string::npos);
        const auto ending = _all(source.substr(from, source.find("\n    }\n", from) - from), R"(case MTSM::ShortcutAction::(\w+):)");
        VERIFY_IS_TRUE(ending.size() > 8);
        for (const auto& action : ending)
        {
            VERIFY_IS_TRUE(action == "MultipleActions" || EndsPrograms(action), _wide(action).c_str());
        }
    }

    void OutsideControlActionsTests::ThePoppedOutPanesAreNamed()
    {
        // There is no page here, so this reads the source. Every closing action
        // finds its panes in one place, and that one looks for a pane that is
        // in a window of its own.
        const auto source = _source(L"TerminalPage.ControlPipe.cpp", L"TerminalApp");
        const auto from = source.find("void TerminalPage::_controlPipeWouldEnd(");
        VERIFY_IS_TRUE(from != std::string::npos);
        const auto body = source.substr(from, source.find("\n    }\n", from) - from);
        const auto add = body.substr(0, body.find("const auto addTab = "));
        VERIFY_IS_TRUE(add.find("PoppedOutPaneContent::Find(one->GetContent())") != std::string::npos);
        VERIFY_ARE_EQUAL(size_t{ 1 }, _all(body, "(GetTerminalControl\\(\\))").size());
    }

    void OutsideControlActionsTests::TheHelperTalksToMullionOnly()
    {
        // Every command goes through the one function that opens a pipe, and
        // that gives up before it writes or reads anything.
        const auto source = _source(L"mullion-pipe.ps1", L"../../skills/mullion/scripts");
        VERIFY_ARE_EQUAL(size_t{ 1 }, _all(source, "(NamedPipeClientStream)").size());
        const auto check = source.find("if (-not $issuer) { throw ");
        VERIFY_IS_TRUE(check != std::string::npos);
        VERIFY_IS_TRUE(source.find("NamedPipeClientStream") < check);
        VERIFY_IS_TRUE(check < source.find("$writer.WriteLine("));
        VERIFY_IS_TRUE(check < source.find("$reader.ReadLine"));
    }

    void OutsideControlActionsTests::ValuesCannotPoseAsSomethingElse()
    {
        // A quote in a value doesn't end it, and nothing in it goes unseen.
        VERIFY_ARE_EQUAL(std::wstring{ L"New tab: commandline \"a\\\", title \\\"b\"" }, _name(LR"({"action":"newTab","commandline":"a\", title \"b"})"));
        VERIFY_ARE_EQUAL(std::wstring{ L"New tab: commandline \"a\x27E8Line break\x27E9" L"b\x27E8" L"300 spaces\x27E9" L"c\"" },
                         _name(LR"({"action":"newTab","commandline":"a\nb)" + std::wstring(300, L' ') + LR"(c"})"));
        VERIFY_ARE_EQUAL(std::wstring{ L"Rename tab: title \"a\x27E8" L"Direction change U+202E\x27E9" L"b\"" }, _name(L"{\"action\":\"renameTab\",\"title\":\"a\x202E" L"b\"}"));
        // A backslash before a quote is one of the value, and so are brackets
        // that look like Mullion's own.
        VERIFY_ARE_EQUAL(std::wstring{ LR"(Rename tab: title "a\\\"b\\")" }, _name(LR"({"action":"renameTab","title":"a\\\"b\\"})"));
        VERIFY_ARE_EQUAL(std::wstring{ L"Rename tab: title \"\x27E8" L"U+27E8\x27E9" L"Enter\x27E8" L"U+27E9\x27E9\"" }, _name(L"{\"action\":\"renameTab\",\"title\":\"\x27E8" L"Enter\x27E9\"}"));
        // Something that isn't a text is shown as what it is.
        VERIFY_ARE_EQUAL(std::wstring{ L"Rename tab: title \"{\\\"a\\\":1}\"" }, _name(LR"({"action":"renameTab","title":{"a":1}})"));
    }
}
