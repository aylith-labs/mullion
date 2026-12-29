// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// outside-control.json: what Mullion remembers about programs on the control
// pipe (doc/control-pipe.md, "Asking first"). A file of its own beside
// settings.json, because people share and sync that one, and it is what a
// program would edit first.
//
// Reading is strict. This file says who may type into somebody's shells, so a
// value that isn't one Mullion writes makes the whole file unreadable, and an
// unreadable file means that everything asks. It never means "allow", and never
// "the parts that made sense".

#pragma once

#include "OutsideControlGate.h"

#include <json/json.h>

#include <filesystem>

namespace OutsideGate
{
    inline constexpr int FileVersion = 1;
    inline constexpr size_t MaxFileBytes = 4 * 1024 * 1024;

    namespace store
    {
        template<typename T, size_t N>
        struct Names
        {
            std::array<std::pair<T, const char*>, N> values;

            const char* Of(T value) const noexcept
            {
                for (const auto& [v, name] : values)
                {
                    if (v == value)
                    {
                        return name;
                    }
                }
                return "";
            }

            std::optional<T> From(const Json::Value& json) const
            {
                if (json.isString())
                {
                    const auto text = json.asString();
                    for (const auto& [v, name] : values)
                    {
                        if (text == name)
                        {
                            return v;
                        }
                    }
                }
                return std::nullopt;
            }
        };

        inline constexpr Names<Rule, 3> rules{ { { { Rule::Allow, "allow" }, { Rule::Ask, "ask" }, { Rule::Block, "block" } } } };
        inline constexpr Names<Tie, 4> ties{ { { { Tie::Publisher, "publisher" }, { Tie::File, "file" }, { Tie::Key, "key" }, { Tie::Name, "name" } } } };
        inline constexpr Names<Behind, 3> behinds{ { { { Behind::Flash, "flash" }, { Behind::Notify, "notify" }, { Behind::Nothing, "nothing" } } } };
        inline constexpr Names<Host, 10> hosts{ { { { Host::None, "none" },
                                                    { Host::PowerShell, "powershell" },
                                                    { Host::CommandPrompt, "cmd" },
                                                    { Host::Python, "python" },
                                                    { Host::Node, "node" },
                                                    { Host::WindowsScript, "windowsScript" },
                                                    { Host::VSCode, "vscode" },
                                                    { Host::Wsl, "wsl" },
                                                    { Host::Other, "other" },
                                                    { Host::Unknown, "unknown" } } } };
        inline constexpr std::array<const char*, KindCount> kinds{ "see", "type", "act", "front" };

        inline std::string Narrow(std::wstring_view text)
        {
            std::string out;
            if (!text.empty())
            {
                const auto size = static_cast<int>(text.size());
                const auto length = WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr);
                out.resize(std::max(length, 0));
                WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), length, nullptr, nullptr);
            }
            return out;
        }

        inline std::optional<std::wstring> Widen(std::string_view text)
        {
            std::wstring out;
            if (!text.empty())
            {
                const auto size = static_cast<int>(text.size());
                const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
                if (length <= 0)
                {
                    return std::nullopt;
                }
                out.resize(length);
                MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, out.data(), length);
            }
            return out;
        }

        // Absent is empty; anything but a string is wrong.
        inline bool ReadText(const Json::Value& object, const char* name, std::wstring& out)
        {
            const auto& value = object[name];
            if (value.isNull())
            {
                return !object.isMember(name);
            }
            if (!value.isString())
            {
                return false;
            }
            auto text = Widen(value.asString());
            if (!text)
            {
                return false;
            }
            out = std::move(*text);
            return true;
        }

        template<typename T>
        bool ReadNumber(const Json::Value& object, const char* name, T& out)
        {
            const auto& value = object[name];
            if (!object.isMember(name))
            {
                return true;
            }
            if (!value.isUInt64() || value.isBool() || value.asUInt64() > static_cast<uint64_t>(INT64_MAX))
            {
                return false;
            }
            out = static_cast<T>(value.asUInt64());
            return true;
        }

        // { "see": "allow", … }, any of the four left out.
        inline bool ReadRules(const Json::Value& object, std::array<Rule, KindCount>& out)
        {
            if (!object.isObject())
            {
                return false;
            }
            for (size_t i = 0; i < KindCount; i++)
            {
                if (object.isMember(kinds[i]))
                {
                    const auto rule = rules.From(object[kinds[i]]);
                    if (!rule)
                    {
                        return false;
                    }
                    out[i] = *rule;
                }
            }
            return true;
        }

        inline std::optional<Program> ReadProgram(const Json::Value& json)
        {
            if (!json.isObject())
            {
                return std::nullopt;
            }
            Program out;
            const auto tie = ties.From(json["knownBy"]);
            const auto host = hosts.From(json["host"]);
            if (!tie || !host || !ReadNumber(json, "id", out.id) || out.id == 0 ||
                !ReadText(json, "name", out.name) || !ReadText(json, "path", out.path) || !ReadText(json, "publisher", out.publisher) ||
                !ReadNumber(json, "since", out.since) || !ReadNumber(json, "lastRequest", out.lastRequest) || !ReadNumber(json, "requests", out.requests) ||
                !ReadRules(json["may"], out.kinds))
            {
                return std::nullopt;
            }
            out.tie = *tie;
            out.host = *host;

            std::wstring hash;
            if (!ReadText(json, "sha256", hash))
            {
                return std::nullopt;
            }
            const auto parsed = FromHex(Narrow(hash));
            // Each tie needs what it is tied to. Without this check, an entry
            // with no publisher would be a permission for every file that has
            // none.
            switch (out.tie)
            {
            case Tie::Publisher:
                if (out.path.empty() || out.publisher.empty() || out.host != Host::None)
                {
                    return std::nullopt;
                }
                break;
            case Tie::File:
                if (!parsed || out.host != Host::None || !out.publisher.empty())
                {
                    return std::nullopt;
                }
                out.hash = ToHex(*parsed);
                break;
            case Tie::Key:
                if (!parsed)
                {
                    return std::nullopt;
                }
                out.keyHash = *parsed;
                break;
            case Tie::Name:
            default:
                if (out.name.empty() || std::any_of(out.kinds.begin(), out.kinds.end(), [](Rule rule) { return rule != Rule::Unset && rule != Rule::Block; }))
                {
                    return std::nullopt;
                }
                break;
            }

            if (json.isMember("actions"))
            {
                const auto& actions = json["actions"];
                if (!actions.isArray() || out.tie == Tie::Name)
                {
                    return std::nullopt;
                }
                for (const auto& action : actions)
                {
                    Grant grant;
                    grant.kind = Kind::Act;
                    if (!action.isObject() || !ReadText(action, "action", grant.action) || !ReadText(action, "name", grant.actionName) || grant.action.empty())
                    {
                        return std::nullopt;
                    }
                    out.grants.push_back(std::move(grant));
                }
            }
            return out;
        }
    }

    inline std::string WriteSaved(const Saved& saved)
    {
        using namespace store;

        Json::Value root{ Json::objectValue };
        root["version"] = FileVersion;
        root["firstStartDone"] = saved.settings.firstStartDone;
        root["noAnswerSeconds"] = saved.settings.noAnswerSeconds;
        root["notInFront"] = behinds.Of(saved.settings.behind);
        Json::Value may{ Json::objectValue };
        for (size_t i = 0; i < KindCount; i++)
        {
            may[kinds[i]] = rules.Of(saved.settings.kinds[i]);
        }
        root["may"] = std::move(may);

        Json::Value programs{ Json::arrayValue };
        for (const auto& program : saved.programs)
        {
            if (program.temporary || program.tie == Tie::HostInTab)
            {
                continue;
            }
            Json::Value json{ Json::objectValue };
            json["id"] = Json::Value::UInt64{ program.id };
            json["name"] = Narrow(program.name);
            json["knownBy"] = ties.Of(program.tie);
            json["host"] = hosts.Of(program.host);
            json["since"] = Json::Value::UInt64{ static_cast<uint64_t>(program.since) };
            json["lastRequest"] = Json::Value::UInt64{ static_cast<uint64_t>(program.lastRequest) };
            json["requests"] = Json::Value::UInt64{ program.requests };
            if (!program.path.empty())
            {
                json["path"] = Narrow(program.path);
            }
            if (!program.publisher.empty())
            {
                json["publisher"] = Narrow(program.publisher);
            }
            if (program.tie == Tie::File)
            {
                json["sha256"] = program.hash;
            }
            else if (program.tie == Tie::Key)
            {
                json["sha256"] = ToHex(program.keyHash);
            }
            Json::Value rows{ Json::objectValue };
            for (size_t i = 0; i < KindCount; i++)
            {
                if (program.kinds[i] != Rule::Unset)
                {
                    rows[kinds[i]] = rules.Of(program.kinds[i]);
                }
            }
            json["may"] = std::move(rows);
            Json::Value actions{ Json::arrayValue };
            for (const auto& grant : program.grants)
            {
                if (grant.kind == Kind::Act && grant.tab == 0 && !grant.action.empty())
                {
                    Json::Value action{ Json::objectValue };
                    action["action"] = Narrow(grant.action);
                    action["name"] = Narrow(grant.actionName);
                    actions.append(std::move(action));
                }
            }
            if (!actions.empty())
            {
                json["actions"] = std::move(actions);
            }
            programs.append(std::move(json));
        }
        root["programs"] = std::move(programs);

        Json::StreamWriterBuilder builder;
        builder["indentation"] = "    ";
        builder["emitUTF8"] = true;
        return Json::writeString(builder, root) + "\n";
    }

    // Nothing for a file that isn't exactly what WriteSaved makes, a newer
    // version's included.
    inline std::optional<Saved> ReadSaved(std::string_view text)
    try
    {
        using namespace store;

        if (text.size() > MaxFileBytes)
        {
            return std::nullopt;
        }
        Json::CharReaderBuilder builder;
        builder["allowComments"] = false;
        builder["failIfExtra"] = true;
        builder["rejectDupKeys"] = true;
        builder["stackLimit"] = 32;
        const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
        Json::Value root;
        std::string errors;
        if (!reader->parse(text.data(), text.data() + text.size(), &root, &errors) || !root.isObject() ||
            !root["version"].isInt() || root["version"].asInt() != FileVersion ||
            !root["firstStartDone"].isBool() || !root["may"].isObject() || !root["programs"].isArray())
        {
            return std::nullopt;
        }

        Saved out;
        out.settings.firstStartDone = root["firstStartDone"].asBool();
        const auto behind = behinds.From(root["notInFront"]);
        if (!behind || !ReadNumber(root, "noAnswerSeconds", out.settings.noAnswerSeconds) || !IsNoAnswerTime(out.settings.noAnswerSeconds))
        {
            return std::nullopt;
        }
        out.settings.behind = *behind;
        out.settings.kinds.fill(Rule::Ask);
        if (!ReadRules(root["may"], out.settings.kinds))
        {
            return std::nullopt;
        }
        for (const auto& json : root["programs"])
        {
            auto program = ReadProgram(json);
            if (!program)
            {
                return std::nullopt;
            }
            out.programs.push_back(std::move(*program));
        }
        return out;
    }
    catch (...)
    {
        // jsoncpp reports a depth it won't follow by throwing.
        return std::nullopt;
    }

    namespace store
    {
        // Whether two entries are the answer about one program.
        inline bool SameProgram(const Program& a, const Program& b) noexcept
        {
            if (a.tie != b.tie)
            {
                return false;
            }
            switch (a.tie)
            {
            case Tie::Publisher:
                return a.publisher == b.publisher && details::SameNoCase(a.path, b.path);
            case Tie::File:
                return a.hash == b.hash && details::SameNoCase(a.path, b.path);
            case Tie::Key:
                return SameHash(a.keyHash, b.keyHash);
            case Tie::Name:
                return details::SameNoCase(a.name, b.name);
            default:
                return false;
            }
        }

        inline const Program* FindSame(const std::vector<Program>& programs, const Program& program) noexcept
        {
            const auto found = std::find_if(programs.begin(), programs.end(), [&](const Program& other) { return SameProgram(other, program); });
            return found == programs.end() ? nullptr : &*found;
        }

        // Whoever changed it from what both started with. If both did, the
        // stricter one.
        inline Rule MergeRule(Rule base, Rule mine, Rule theirs) noexcept
        {
            if (mine == base || mine == theirs)
            {
                return theirs;
            }
            if (theirs == base)
            {
                return mine;
            }
            return mine == Rule::Block || theirs == Rule::Block ? Rule::Block : Rule::Ask;
        }

        // What one side blocked while the other took the entry away: only that,
        // and nothing it was allowed.
        inline std::optional<Program> BlockedSince(const Program& before, const Program& now)
        {
            auto out = now;
            auto isNew = false;
            for (size_t i = 0; i < KindCount; i++)
            {
                const auto isBlocked = now.kinds[i] == Rule::Block;
                isNew |= isBlocked && before.kinds[i] != Rule::Block;
                out.kinds[i] = isBlocked ? Rule::Block : Rule::Unset;
            }
            out.grants.clear();
            return isNew ? std::optional{ std::move(out) } : std::nullopt;
        }
    }

    // What this process wants saved and couldn't save, together with what
    // somebody else wrote in the meantime. `base` is what both started from.
    // What was taken back on either side stays taken back, and a block on
    // either side stays.
    inline Saved MergeSaved(const Saved& base, const Saved& mine, const Saved& theirs)
    {
        using namespace store;

        Saved out;
        out.settings = theirs.settings;
        for (size_t i = 0; i < KindCount; i++)
        {
            out.settings.kinds[i] = MergeRule(base.settings.kinds[i], mine.settings.kinds[i], theirs.settings.kinds[i]);
        }
        if (mine.settings.noAnswerSeconds != base.settings.noAnswerSeconds)
        {
            out.settings.noAnswerSeconds = mine.settings.noAnswerSeconds;
        }
        if (mine.settings.behind != base.settings.behind)
        {
            out.settings.behind = mine.settings.behind;
        }
        out.settings.firstStartDone = mine.settings.firstStartDone || theirs.settings.firstStartDone;

        for (const auto& their : theirs.programs)
        {
            const auto before = FindSame(base.programs, their);
            const auto my = FindSame(mine.programs, their);
            if (!my)
            {
                // Taken away here, unless it was blocked there since.
                if (!before)
                {
                    out.programs.push_back(their);
                }
                else if (auto blocked = BlockedSince(*before, their))
                {
                    out.programs.push_back(std::move(*blocked));
                }
                continue;
            }
            auto one = their;
            for (size_t i = 0; i < KindCount; i++)
            {
                one.kinds[i] = MergeRule(before ? before->kinds[i] : Rule::Unset, my->kinds[i], their.kinds[i]);
            }
            const auto has = [](const Program* program, const Grant& grant) {
                return program && std::find(program->grants.begin(), program->grants.end(), grant) != program->grants.end();
            };
            std::erase_if(one.grants, [&](const Grant& grant) { return has(before, grant) && !has(my, grant); });
            for (const auto& grant : my->grants)
            {
                if (!has(before, grant) && !has(&one, grant))
                {
                    one.grants.push_back(grant);
                }
            }
            if (one.IsBlocked())
            {
                one.grants.clear();
            }
            if (one.IsBlocked() != their.IsBlocked())
            {
                one.since = my->since;
            }
            one.lastRequest = std::max(my->lastRequest, their.lastRequest);
            one.requests = std::max(my->requests, their.requests);
            if (!one.IsEmpty())
            {
                out.programs.push_back(std::move(one));
            }
        }

        uint64_t next = 1;
        for (const auto* programs : { &mine.programs, &theirs.programs })
        {
            for (const auto& program : *programs)
            {
                next = std::max(next, program.id + 1);
            }
        }
        for (const auto& my : mine.programs)
        {
            if (FindSame(theirs.programs, my))
            {
                continue;
            }
            // New here, or taken away there. What was taken away comes back
            // only as a block.
            const auto before = FindSame(base.programs, my);
            auto blocked = before ? BlockedSince(*before, my) : std::nullopt;
            if (before && !blocked)
            {
                continue;
            }
            auto one = blocked ? std::move(*blocked) : my;
            if (std::any_of(out.programs.begin(), out.programs.end(), [&](const Program& other) { return other.id == one.id; }))
            {
                one.id = next++;
            }
            out.programs.push_back(std::move(one));
        }
        return out;
    }

    // The file, shared with every other Mullion of the same package: an
    // elevated one has the same folder.
    class SavedFile
    {
    public:
        enum class State
        {
            // Not there: nothing has been saved yet.
            Missing,
            Read,
            // There, and not to be trusted.
            Broken,
            // There, and somebody else has it open. Looked at again next time.
            Busy,
            // As it was at the last call.
            Same,
        };

        explicit SavedFile(std::filesystem::path path) :
            _path{ std::move(path) } {}

        const std::filesystem::path& Path() const noexcept { return _path; }

        // Looks whether the file changed, and reads it if so. Cheap enough to
        // call for every request: one look at the file's times.
        State Read(Saved& out) noexcept
        try
        {
            Stamp stamp{};
            const auto there = _look(stamp);
            if (_known && stamp == _stamp)
            {
                return State::Same;
            }
            _known = true;
            _stamp = stamp;
            if (there == ERROR_FILE_NOT_FOUND || there == ERROR_PATH_NOT_FOUND)
            {
                return State::Missing;
            }
            if (there != ERROR_SUCCESS)
            {
                _error = there;
                _known = false;
                return State::Busy;
            }

            std::string text;
            if (!_readAll(text))
            {
                _error = GetLastError();
                _known = false;
                return State::Busy;
            }
            if (auto saved = ReadSaved(text))
            {
                out = std::move(*saved);
                return State::Read;
            }
            return State::Broken;
        }
        catch (...)
        {
            _known = false;
            return State::Busy;
        }

        // Moves a file that can't be read out of the way, so that saving does
        // not destroy what somebody may want to repair. False: it is still
        // there, and must not be written over.
        bool KeepAside() noexcept
        try
        {
            SYSTEMTIME now{};
            GetLocalTime(&now);
            wchar_t suffix[64]{};
            swprintf_s(suffix, L".broken-%04u-%02u-%02u-%02u%02u%02u.json", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
            auto aside = _path;
            aside.replace_filename(_path.stem().native() + suffix);
            if (!MoveFileExW(_path.c_str(), aside.c_str(), MOVEFILE_WRITE_THROUGH))
            {
                _error = GetLastError();
                return _error == ERROR_FILE_NOT_FOUND;
            }
            _aside = aside;
            _known = false;
            return true;
        }
        catch (...)
        {
            return false;
        }

        const std::filesystem::path& Aside() const noexcept { return _aside; }

        // Why the last thing that went wrong did. Never 0.
        DWORD Error() const noexcept { return _error == ERROR_SUCCESS ? ERROR_WRITE_FAULT : _error; }

        // All of it or none: written beside the file, flushed, and moved over
        // it. A crash or a full disk leaves the old file.
        bool Write(const Saved& saved) noexcept
        try
        {
            const auto text = WriteSaved(saved);
            auto temporary = _path;
            temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
            {
                const auto file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (file == INVALID_HANDLE_VALUE)
                {
                    _error = GetLastError();
                    return false;
                }
                DWORD written = 0;
                const auto whole = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size() && FlushFileBuffers(file);
                _error = whole ? ERROR_SUCCESS : GetLastError();
                CloseHandle(file);
                if (!whole)
                {
                    DeleteFileW(temporary.c_str());
                    return false;
                }
            }
            if (!MoveFileExW(temporary.c_str(), _path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            {
                _error = GetLastError();
                DeleteFileW(temporary.c_str());
                return false;
            }
            _look(_stamp);
            _known = true;
            return true;
        }
        catch (...)
        {
            return false;
        }

    private:
        struct Stamp
        {
            uint64_t written{ 0 };
            uint64_t created{ 0 };
            uint64_t size{ 0 };
            bool operator==(const Stamp&) const = default;
        };

        DWORD _look(Stamp& stamp) const noexcept
        {
            stamp = {};
            WIN32_FILE_ATTRIBUTE_DATA data{};
            if (!GetFileAttributesExW(_path.c_str(), GetFileExInfoStandard, &data))
            {
                return GetLastError();
            }
            const auto join = [](DWORD high, DWORD low) { return (static_cast<uint64_t>(high) << 32) | low; };
            stamp.written = join(data.ftLastWriteTime.dwHighDateTime, data.ftLastWriteTime.dwLowDateTime);
            stamp.created = join(data.ftCreationTime.dwHighDateTime, data.ftCreationTime.dwLowDateTime);
            stamp.size = join(data.nFileSizeHigh, data.nFileSizeLow);
            return data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? static_cast<DWORD>(ERROR_ACCESS_DENIED) : static_cast<DWORD>(ERROR_SUCCESS);
        }

        bool _readAll(std::string& out) const
        {
            const auto file = CreateFileW(_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
            {
                return false;
            }
            LARGE_INTEGER size{};
            // Of a file that is too long, enough to see that it is.
            auto good = GetFileSizeEx(file, &size) != FALSE;
            size.QuadPart = std::min(size.QuadPart, static_cast<LONGLONG>(MaxFileBytes + 1));
            if (good)
            {
                out.resize(static_cast<size_t>(size.QuadPart));
                DWORD read = 0;
                good = ReadFile(file, out.data(), static_cast<DWORD>(out.size()), &read, nullptr) && read == out.size();
            }
            const auto error = GetLastError();
            CloseHandle(file);
            SetLastError(error);
            if (good && out.starts_with("\xEF\xBB\xBF"))
            {
                out.erase(0, 3);
            }
            return good;
        }

        std::filesystem::path _path;
        std::filesystem::path _aside;
        Stamp _stamp;
        DWORD _error{ ERROR_SUCCESS };
        bool _known{ false };
    };
}
