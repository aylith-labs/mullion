// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../WindowsTerminal/ControlPipeProtocol.h"
#include "../WindowsTerminal/AgentSkill.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    // What the pipe prints (`skill`) and what it installs (`install-skill`) is
    // pinned to the source in skills/mullion, byte for byte. CI separately checks
    // that the packaged copy, which is what a running Mullion reads, is the same.
    class AgentSkillTests
    {
        BEGIN_TEST_CLASS(AgentSkillTests)
        END_TEST_CLASS()

        TEST_METHOD(SourceIsAValidSkill);
        TEST_METHOD(SkillResponseIsTheSourceFile);
        TEST_METHOD(InstallCopiesTheSourceByteForByte);
        TEST_METHOD(OnlyHomesWithClaudeCodeAreTargets);
        TEST_METHOD(ParsesAndFormatsTheSkillOps);

        // skills/mullion in this checkout, found from this file's own path.
        static std::filesystem::path _source()
        {
            const std::filesystem::path self{ __FILE__ };
            return self.parent_path().parent_path().parent_path().parent_path() / L"skills" / L"mullion";
        }

        static std::filesystem::path _scratch(const wchar_t* name)
        {
            auto dir = std::filesystem::temp_directory_path() / (std::wstring{ L"mullion-skill-test-" } + name + L"-" + std::to_wstring(GetCurrentProcessId()));
            std::error_code ec;
            std::filesystem::remove_all(dir, ec);
            std::filesystem::create_directories(dir);
            return dir;
        }

        static void _write(const std::filesystem::path& file, std::string_view bytes)
        {
            std::filesystem::create_directories(file.parent_path());
            std::ofstream out{ file, std::ios::binary };
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        }

        // Every source file, as a path relative to the skill folder.
        static std::vector<std::filesystem::path> _sourceFiles()
        {
            std::vector<std::filesystem::path> files;
            for (const auto& entry : std::filesystem::recursive_directory_iterator{ _source() })
            {
                if (entry.is_regular_file())
                {
                    files.push_back(std::filesystem::relative(entry.path(), _source()));
                }
            }
            return files;
        }
    };

    void AgentSkillTests::SourceIsAValidSkill()
    {
        const auto source = _source();
        Log::Comment(NoThrowString().Format(L"Source: %s", source.c_str()));
        const auto skill = AgentSkill::ReadBytes(source / L"SKILL.md");
        VERIFY_IS_TRUE(skill.has_value(), L"skills/mullion/SKILL.md is readable");

        VERIFY_IS_TRUE(skill->starts_with("---\nname: mullion\ndescription: "), L"frontmatter names the skill and describes it");
        VERIFY_IS_TRUE(std::count(skill->begin(), skill->end(), '\n') < 500, L"under 500 lines, as harnesses load it whole");

        for (const auto script : { L"scripts/mullion-pipe", L"scripts/mullion-pipe.ps1" })
        {
            const auto bytes = AgentSkill::ReadBytes(source / script);
            VERIFY_IS_TRUE(bytes.has_value(), script);
            // bash refuses a script with CRs in it ("$'\r': command not found").
            VERIFY_IS_TRUE(bytes->find('\r') == std::string::npos, script);
        }
    }

    void AgentSkillTests::SkillResponseIsTheSourceFile()
    {
        const auto skill = AgentSkill::ReadBytes(_source() / L"SKILL.md");
        VERIFY_IS_TRUE(skill.has_value());

        const auto response = ControlPipe::SkillResponse(*skill);
        VERIFY_IS_TRUE(response.find('\n') == std::string::npos, L"one line on the wire");

        Json::Value root;
        Json::CharReaderBuilder builder;
        const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
        std::string errors;
        VERIFY_IS_TRUE(reader->parse(response.data(), response.data() + response.size(), &root, &errors));
        VERIFY_IS_TRUE(root["ok"].asBool());
        VERIFY_ARE_EQUAL(std::string{ "mullion" }, root["name"].asString());
        VERIFY_IS_TRUE(root["text"].asString() == *skill, L"the printed text is SKILL.md, byte for byte");
    }

    void AgentSkillTests::InstallCopiesTheSourceByteForByte()
    {
        const auto home = _scratch(L"install");
        const auto skillsDir = home / L".claude" / L"skills";
        std::filesystem::create_directories(skillsDir);

        Log::Comment(L"A stale file from an older version must not survive a reinstall");
        _write(skillsDir / L"mullion" / L"scripts" / L"stale.sh", "old");
        // Someone else's skill beside ours is left alone.
        _write(skillsDir / L"other" / L"SKILL.md", "other");

        for (auto round = 0; round < 2; ++round)
        {
            const auto result = AgentSkill::Install(_source(), skillsDir);
            VERIFY_IS_TRUE(result.ok, NoThrowString().Format(L"round %d: %s", round, result.why.c_str()));
            VERIFY_ARE_EQUAL((skillsDir / L"mullion").wstring(), result.path.wstring());

            const auto files = _sourceFiles();
            VERIFY_IS_TRUE(files.size() >= 3);
            for (const auto& file : files)
            {
                const auto want = AgentSkill::ReadBytes(_source() / file);
                const auto have = AgentSkill::ReadBytes(result.path / file);
                VERIFY_IS_TRUE(have.has_value(), file.c_str());
                VERIFY_IS_TRUE(*want == *have, file.c_str());
            }
            VERIFY_IS_FALSE(std::filesystem::exists(result.path / L"scripts" / L"stale.sh"));
            VERIFY_IS_TRUE(std::filesystem::exists(skillsDir / L"other" / L"SKILL.md"));
        }

        std::error_code ec;
        std::filesystem::remove_all(home, ec);
    }

    void AgentSkillTests::OnlyHomesWithClaudeCodeAreTargets()
    {
        const auto home = _scratch(L"targets");

        Log::Comment(L"No .claude: Claude Code was never set up here, so nothing is a target");
        std::filesystem::create_directories(home / L".claude-profiles" / L"work");
        VERIFY_ARE_EQUAL(0u, static_cast<unsigned>(AgentSkill::ClaudeSkillsDirs(home).size()));

        Log::Comment(L".claude, then each profile folder in name order; a stray file is not a profile");
        std::filesystem::create_directories(home / L".claude");
        std::filesystem::create_directories(home / L".claude-profiles" / L"personal");
        _write(home / L".claude-profiles" / L"notes.txt", "not a profile");
        const auto dirs = AgentSkill::ClaudeSkillsDirs(home);
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned>(dirs.size()));
        VERIFY_ARE_EQUAL((home / L".claude" / L"skills").wstring(), dirs[0].wstring());
        VERIFY_ARE_EQUAL((home / L".claude-profiles" / L"personal" / L"skills").wstring(), dirs[1].wstring());
        VERIFY_ARE_EQUAL((home / L".claude-profiles" / L"work" / L"skills").wstring(), dirs[2].wstring());

        VERIFY_ARE_EQUAL(0u, static_cast<unsigned>(AgentSkill::ClaudeSkillsDirs({}).size()));

        std::error_code ec;
        std::filesystem::remove_all(home, ec);
    }

    void AgentSkillTests::ParsesAndFormatsTheSkillOps()
    {
        const auto skill = ControlPipe::ParseRequest(R"({"op":"skill","reason":"r","caller":"c"})");
        VERIFY_IS_TRUE(skill.has_value());
        VERIFY_IS_TRUE(skill->op == ControlPipe::Op::Skill);
        VERIFY_ARE_EQUAL(std::wstring{ L"skill" }, std::wstring{ ControlPipe::OpName(skill->op) });

        const auto install = ControlPipe::ParseRequest(R"({"op":"install-skill","reason":"r","caller":"c"})");
        VERIFY_IS_TRUE(install.has_value());
        VERIFY_IS_TRUE(install->op == ControlPipe::Op::InstallSkill);
        VERIFY_ARE_EQUAL(std::wstring{ L"install-skill" }, std::wstring{ ControlPipe::OpName(install->op) });

        VERIFY_ARE_EQUAL(std::string{ R"({"error":"skill-missing","ok":false})" }, ControlPipe::ErrorResponse(ControlPipe::Error::SkillMissing));

        const auto installed = ControlPipe::InstallSkillResponse({
            { LR"(C:\Users\a\.claude\skills\mullion)", true, {} },
            { LR"(\\wsl.localhost\Ubuntu\home\a\.claude-profiles\x\skills\mullion)", false, L"skills folder is a link to another folder" },
        });
        VERIFY_ARE_EQUAL(
            std::string{ R"({"installed":[{"path":"C:\\Users\\a\\.claude\\skills\\mullion"}],"ok":true,"skipped":[{"path":"\\\\wsl.localhost\\Ubuntu\\home\\a\\.claude-profiles\\x\\skills\\mullion","why":"skills folder is a link to another folder"}]})" },
            installed);

        Log::Comment(L"ping tells an agent that has never seen the pipe where the skill is");
        const auto ping = ControlPipe::PingResponse(1, { 1 });
        VERIFY_IS_TRUE(ping.find(R"(\"op\":\"skill\")") != std::string::npos, NoThrowString().Format(L"%hs", ping.c_str()));
    }
}
