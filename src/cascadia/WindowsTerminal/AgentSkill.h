// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Mullion's agent skill: the SKILL.md and scripts that let a coding agent drive
// the control pipe (skills/mullion in the repo, Skills\mullion beside the
// binaries once packaged). The pipe's `skill` op prints it and `install-skill`
// copies it into each Claude Code config folder found.
//
// Header-only and free of Terminal types, like ControlPipeProtocol.h, so the
// install itself is tested on its own: UnitTests_Control/AgentSkillTests.cpp.

#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace AgentSkill
{
    inline constexpr std::wstring_view Name{ L"mullion" };

    // Skills\mullion beside the binaries.
    inline std::filesystem::path PackagedDir(const std::filesystem::path& binariesDir)
    {
        return binariesDir / L"Skills" / std::wstring{ Name };
    }

    inline std::optional<std::string> ReadBytes(const std::filesystem::path& file)
    {
        std::ifstream stream{ file, std::ios::binary };
        if (!stream)
        {
            return std::nullopt;
        }
        return std::string{ std::istreambuf_iterator<char>{ stream }, std::istreambuf_iterator<char>{} };
    }

    namespace details
    {
        // A junction, a symlink, or a WSL symlink seen through \\wsl.localhost: a
        // folder that is really somewhere else. Installing through one would write
        // into whatever it points at, which is usually a folder installed anyway.
        inline bool IsLink(const std::filesystem::path& path) noexcept
        {
            const auto attributes = GetFileAttributesW(path.c_str());
            return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
        }

        inline bool IsDirectory(const std::filesystem::path& path) noexcept
        {
            std::error_code ec;
            return std::filesystem::is_directory(path, ec);
        }
    }

    // The skills folders of Claude Code's config directories under one home:
    // <home>\.claude\skills, then <profile>\skills for every folder in
    // <home>\.claude-profiles (a CLAUDE_CONFIG_DIR each). Only homes where
    // Claude Code has been set up count, so .claude itself must exist.
    inline std::vector<std::filesystem::path> ClaudeSkillsDirs(const std::filesystem::path& home)
    {
        std::vector<std::filesystem::path> dirs;
        if (home.empty() || !details::IsDirectory(home / L".claude"))
        {
            return dirs;
        }
        dirs.push_back(home / L".claude" / L"skills");

        std::error_code ec;
        std::vector<std::filesystem::path> profiles;
        for (std::filesystem::directory_iterator it{ home / L".claude-profiles", ec }, end; !ec && it != end; it.increment(ec))
        {
            if (details::IsDirectory(it->path()))
            {
                profiles.push_back(it->path() / L"skills");
            }
        }
        std::sort(profiles.begin(), profiles.end());
        dirs.insert(dirs.end(), profiles.begin(), profiles.end());
        return dirs;
    }

    struct InstallResult
    {
        std::filesystem::path path;
        bool ok{};
        // Why it was skipped or failed; empty when ok.
        std::wstring why;
    };

    namespace details
    {
        inline std::wstring Message(const std::error_code& ec)
        {
            const auto text = ec.message();
            return std::wstring{ text.begin(), text.end() };
        }

        // Every file under source has a byte-identical twin under target.
        inline bool SameFiles(const std::filesystem::path& source, const std::filesystem::path& target)
        {
            std::error_code ec;
            for (std::filesystem::recursive_directory_iterator it{ source, ec }, end; !ec && it != end; it.increment(ec))
            {
                if (!it->is_regular_file(ec))
                {
                    continue;
                }
                const auto relative = std::filesystem::relative(it->path(), source, ec);
                const auto want = ReadBytes(it->path());
                const auto have = ReadBytes(target / relative);
                if (ec || !want || !have || *want != *have)
                {
                    return false;
                }
            }
            return !ec;
        }
    }

    // Replaces <skillsDir>\mullion with a copy of source and reads it back. The
    // folder is Mullion's to replace: a stale file from an older version must not
    // survive, so it is removed first rather than copied over.
    inline InstallResult Install(const std::filesystem::path& source, const std::filesystem::path& skillsDir)
    {
        const auto target = skillsDir / std::wstring{ Name };
        InstallResult result{ target };
        if (details::IsLink(skillsDir))
        {
            result.why = L"skills folder is a link to another folder";
            return result;
        }
        if (details::IsLink(target))
        {
            result.why = L"mullion is a link; left alone";
            return result;
        }

        std::error_code ec;
        std::filesystem::create_directories(skillsDir, ec);
        if (!ec)
        {
            std::filesystem::remove_all(target, ec);
        }
        if (!ec)
        {
            std::filesystem::copy(source, target, std::filesystem::copy_options::recursive, ec);
        }
        if (ec)
        {
            result.why = details::Message(ec);
            return result;
        }
        if (!details::SameFiles(source, target))
        {
            result.why = L"copy does not match the source";
            return result;
        }
        result.ok = true;
        return result;
    }
}
