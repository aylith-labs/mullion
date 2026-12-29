// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "PaneSessionCapture.h"
#include "ProbeGate.h"
#include <AgentSessionChoice.h>
#include "../../inc/ProcessCaptureImpl.h"

#include <TlHelp32.h>
#include <shellapi.h>
#include <winternl.h>
#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>
#include <til/string.h>
#include <til/u8u16convert.h>

namespace TerminalApp::SessionResume
{
    namespace
    {
        // Shells and hosts that are the pane's scaffolding rather than its
        // work. A pane whose deepest descendant is one of these is running
        // nothing worth bringing back.
        constexpr std::wstring_view ShellNames[]{
            L"cmd", L"powershell", L"pwsh", L"wsl", L"wslhost", L"bash", L"sh", L"zsh", L"fish", L"conhost", L"windowsterminal", L"mullion", L"openconsole"
        };

        // Interpreters that front for the program we actually care about:
        // `node .../claude` is claude, not node.
        constexpr std::wstring_view ScriptHosts[]{
            L"node", L"python", L"python3", L"py", L"ruby", L"bun", L"deno", L"perl"
        };

        bool NameIn(std::wstring_view name, const std::wstring_view* first, size_t count) noexcept
        {
            for (size_t i = 0; i < count; ++i)
            {
                if (til::equals_insensitive_ascii(name, first[i]))
                {
                    return true;
                }
            }
            return false;
        }

        // Record and field separators the WSL probe uses. Chosen because no
        // argv, path or guid can contain them, so parsing never has to guess.
        constexpr wchar_t FieldSep = L'\x1e';
        constexpr wchar_t ArgSep = L'\x1f';

        std::vector<std::wstring> SplitOn(std::wstring_view text, wchar_t sep)
        {
            std::vector<std::wstring> parts;
            size_t start = 0;
            while (start <= text.size())
            {
                const auto next = text.find(sep, start);
                if (next == std::wstring_view::npos)
                {
                    parts.emplace_back(text.substr(start));
                    break;
                }
                parts.emplace_back(text.substr(start, next - start));
                start = next + 1;
            }
            return parts;
        }

        // Every character that isn't alphanumeric becomes '-'. This is the
        // encoding Claude Code uses for its per-project directories:
        // C:\Users\user\projects\terminal -> C--Users-user-projects-terminal
        // /home/user/.claude              -> -home-user--claude
        std::wstring EncodeProjectDir(std::wstring_view path)
        {
            std::wstring encoded;
            encoded.reserve(path.size());
            for (const auto ch : path)
            {
                const auto alnum = (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9');
                encoded.push_back(alnum ? ch : L'-');
            }
            return encoded;
        }

        std::wstring QuoteIfNeeded(std::wstring_view arg)
        {
            if (!arg.empty() && arg.find_first_of(L" \t\"'\\$`|&;<>()*?[]{}~#!") == std::wstring_view::npos)
            {
                return std::wstring{ arg };
            }

            // Single quotes, POSIX style: everything inside is literal, and an
            // embedded quote is spelled by closing, escaping, reopening. The
            // command is typed into the pane's own shell, which on the WSL
            // side is where every recorded argv came from in the first place.
            std::wstring quoted{ L'\'' };
            for (const auto ch : arg)
            {
                if (ch == L'\'')
                {
                    quoted.append(LR"('\'')");
                }
                else
                {
                    quoted.push_back(ch);
                }
            }
            quoted.push_back(L'\'');
            return quoted;
        }

        std::wstring JoinArgv(const std::vector<std::wstring>& argv)
        {
            std::wstring line;
            for (const auto& arg : argv)
            {
                if (!line.empty())
                {
                    line.push_back(L' ');
                }
                line.append(QuoteIfNeeded(arg));
            }
            return line;
        }

        // ---- native Windows process tree ------------------------------------

        struct NativeProcess
        {
            DWORD Pid{};
            DWORD ParentPid{};
            std::wstring Name;
        };

        std::vector<NativeProcess> SnapshotProcesses()
        {
            std::vector<NativeProcess> all;

            wil::unique_handle snapshot{ CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0) };
            if (!snapshot)
            {
                return all;
            }

            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);
            if (Process32FirstW(snapshot.get(), &entry))
            {
                do
                {
                    all.push_back(NativeProcess{ entry.th32ProcessID, entry.th32ParentProcessID, entry.szExeFile });
                } while (Process32NextW(snapshot.get(), &entry));
            }

            return all;
        }

        // The command line of a running process, read straight out of its PEB.
        // ConptyConnection has the same routine privately for the defterm
        // handoff; it lives in another DLL and is not projected, so this is a
        // deliberate second copy rather than a new cross-project WinRT surface
        // built to share twenty lines.
        std::wstring CommandLineOf(DWORD pid)
        {
            wil::unique_handle process{ OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid) };
            if (!process)
            {
                return {};
            }

            // Spelled out locally rather than taken from winternl.h, matching
            // ConptyConnection::_commandlineFromProcess: the public header's
            // version is mostly Reserved fields.
            struct PROCESS_BASIC_INFORMATION
            {
                NTSTATUS ExitStatus;
                PPEB PebBaseAddress;
                ULONG_PTR AffinityMask;
                KPRIORITY BasePriority;
                ULONG_PTR UniqueProcessId;
                ULONG_PTR InheritedFromUniqueProcessId;
            } info{};

            const auto status = NtQueryInformationProcess(process.get(), ProcessBasicInformation, &info, sizeof(info), nullptr);
            if (status < 0 || !info.PebBaseAddress)
            {
                return {};
            }

            PEB peb{};
            if (!ReadProcessMemory(process.get(), info.PebBaseAddress, &peb, sizeof(peb), nullptr) || !peb.ProcessParameters)
            {
                return {};
            }

            RTL_USER_PROCESS_PARAMETERS params{};
            if (!ReadProcessMemory(process.get(), peb.ProcessParameters, &params, sizeof(params), nullptr) || !params.CommandLine.Buffer || params.CommandLine.Length == 0)
            {
                return {};
            }

            std::wstring commandLine(params.CommandLine.Length / sizeof(wchar_t), L'\0');
            if (!ReadProcessMemory(process.get(), params.CommandLine.Buffer, commandLine.data(), params.CommandLine.Length, nullptr))
            {
                return {};
            }
            return commandLine;
        }

        // The working directory of a running process, read from the same PEB. A pane's
        // own cwd is only known when its shell reports one (OSC 7 / 9;9), and plain
        // PowerShell does not -- so without this a claude started in a project came
        // back in the profile's home, where --resume or --continue finds the wrong
        // conversation or none.
        //
        // winternl.h hides CurrentDirectory inside RTL_USER_PROCESS_PARAMETERS's
        // Reserved2. Its DosPath is the UNICODE_STRING after MaximumLength, Length,
        // Flags, DebugFlags (16 bytes) and five pointer-sized fields (ConsoleHandle,
        // ConsoleFlags, StandardInput, StandardOutput, StandardError): 0x38 on 64-bit,
        // 0x24 on 32-bit. That layout has not moved since NT 3.1, and every debugger
        // and process explorer reads it the same way. Same-bitness only, like
        // CommandLineOf.
        std::wstring CurrentDirectoryOf(DWORD pid)
        {
            wil::unique_handle process{ OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid) };
            if (!process)
            {
                return {};
            }

            struct PROCESS_BASIC_INFORMATION
            {
                NTSTATUS ExitStatus;
                PPEB PebBaseAddress;
                ULONG_PTR AffinityMask;
                KPRIORITY BasePriority;
                ULONG_PTR UniqueProcessId;
                ULONG_PTR InheritedFromUniqueProcessId;
            } info{};

            const auto status = NtQueryInformationProcess(process.get(), ProcessBasicInformation, &info, sizeof(info), nullptr);
            if (status < 0 || !info.PebBaseAddress)
            {
                return {};
            }

            PEB peb{};
            if (!ReadProcessMemory(process.get(), info.PebBaseAddress, &peb, sizeof(peb), nullptr) || !peb.ProcessParameters)
            {
                return {};
            }

            constexpr size_t currentDirectoryOffset = 16 + 5 * sizeof(void*);
            UNICODE_STRING dosPath{};
            const auto at = reinterpret_cast<const BYTE*>(peb.ProcessParameters) + currentDirectoryOffset;
            if (!ReadProcessMemory(process.get(), at, &dosPath, sizeof(dosPath), nullptr) || !dosPath.Buffer || dosPath.Length == 0 || dosPath.Length > 32767 * sizeof(wchar_t))
            {
                return {};
            }

            std::wstring directory(dosPath.Length / sizeof(wchar_t), L'\0');
            if (!ReadProcessMemory(process.get(), dosPath.Buffer, directory.data(), dosPath.Length, nullptr))
            {
                return {};
            }
            // Stored with a trailing separator ("C:\work\"). Keep it only for a root.
            while (directory.size() > 3 && (directory.back() == L'\\' || directory.back() == L'/'))
            {
                directory.pop_back();
            }
            return directory;
        }

        std::vector<std::wstring> SplitCommandLine(const std::wstring& commandLine)
        {
            std::vector<std::wstring> argv;
            if (commandLine.empty())
            {
                return argv;
            }

            auto count = 0;
            const wil::unique_hlocal_ptr<PWSTR[]> parsed{ CommandLineToArgvW(commandLine.c_str(), &count) };
            if (!parsed)
            {
                return argv;
            }
            for (auto i = 0; i < count; ++i)
            {
                argv.emplace_back(parsed.get()[i]);
            }
            return argv;
        }

        // The SHALLOWEST descendant that isn't shell scaffolding -- the first
        // thing the pane's shell actually launched.
        //
        // Not the deepest: an agent spawns children of its own, so a pane
        // running `claude` has node processes for every MCP server hanging off
        // it, and the deepest descendant is one of those rather than claude.
        // The WSL side gets this right from the terminal's foreground process
        // group; Windows has no equivalent, so depth from the pane's own root
        // stands in for it.
        //
        // Depth, rather than "the first name we recognize", so a pane running
        // something no table covers still reports honestly and BuildPlan is
        // left to decide whether policy allows it back.
        std::optional<DWORD> FirstWorkerBelow(DWORD rootPid, const std::vector<NativeProcess>& all)
        {
            std::map<DWORD, std::vector<DWORD>> childrenOf;
            std::map<DWORD, std::wstring> nameOf;
            for (const auto& proc : all)
            {
                childrenOf[proc.ParentPid].push_back(proc.Pid);
                nameOf[proc.Pid] = proc.Name;
            }

            std::optional<DWORD> best;
            auto bestDepth = std::numeric_limits<int>::max();

            std::vector<std::pair<DWORD, int>> queue{ { rootPid, 0 } };
            std::vector<DWORD> seen{ rootPid };
            while (!queue.empty())
            {
                const auto [pid, depth] = queue.back();
                queue.pop_back();

                if (depth > 0)
                {
                    const auto name = BaseName(nameOf[pid]);
                    if (!NameIn(name, ShellNames, std::size(ShellNames)) && depth < bestDepth)
                    {
                        bestDepth = depth;
                        best = pid;
                    }
                }

                const auto kids = childrenOf.find(pid);
                if (kids == childrenOf.end())
                {
                    continue;
                }
                for (const auto child : kids->second)
                {
                    // A parent pid can be recycled onto an unrelated process;
                    // without this the walk can loop forever.
                    if (std::find(seen.begin(), seen.end(), child) != seen.end())
                    {
                        continue;
                    }
                    seen.push_back(child);
                    queue.emplace_back(child, depth + 1);
                }
            }
            return best;
        }

        // The conversations of a directory, and when each was last written.
        // For a Claude Code that does not record which one it has open.
        std::vector<AgentSessionChoice::Transcript> TranscriptsForCwd(const std::wstring& cwd)
        {
            std::vector<AgentSessionChoice::Transcript> found;
            if (cwd.empty())
            {
                return {};
            }

            wchar_t profile[MAX_PATH]{};
            DWORD length = ARRAYSIZE(profile);
            if (!GetEnvironmentVariableW(L"USERPROFILE", profile, length))
            {
                return {};
            }

            const auto dir = std::wstring{ profile } + LR"(\.claude\projects\)" + EncodeProjectDir(cwd);
            WIN32_FIND_DATAW data{};
            wil::unique_hfind find{ FindFirstFileW((dir + LR"(\*.jsonl)").c_str(), &data) };
            if (!find)
            {
                return {};
            }
            do
            {
                if (data.nFileSizeLow == 0 && data.nFileSizeHigh == 0)
                {
                    continue;
                }
                const uint64_t written = (static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
                std::wstring name{ data.cFileName };
                if (const auto dot = name.rfind(L'.'); dot != std::wstring::npos)
                {
                    name.erase(dot);
                }
                found.push_back({ written, std::move(name) });
            } while (FindNextFileW(find.get(), &data));
            return found;
        }

        // What Claude Code records about each of its running processes in
        // %USERPROFILE%\.claude\sessions\<pid>.json.
        struct ClaudeRecord
        {
            // Empty for a conversation with nothing saved yet, which --resume
            // would refuse.
            std::wstring SessionId;
            bool Working{ false };
        };

        std::wstring ClaudeHome()
        {
            wchar_t profile[MAX_PATH]{};
            const auto length = GetEnvironmentVariableW(L"USERPROFILE", profile, ARRAYSIZE(profile));
            return length == 0 || length >= ARRAYSIZE(profile) ? std::wstring{} : std::wstring{ profile } + LR"(\.claude)";
        }

        // The value of a string property. Enough for this file, whose values we
        // want hold no escapes: a quote inside any other value is escaped, so
        // `"key":"` cannot appear in one.
        std::string JsonString(std::string_view json, std::string_view key)
        {
            const auto needle = fmt::format(FMT_COMPILE("\"{}\":\""), key);
            const auto start = json.find(needle);
            if (start == std::string_view::npos)
            {
                return {};
            }
            const auto value = json.substr(start + needle.size());
            return std::string{ value.substr(0, value.find('"')) };
        }

        // In any project folder, not only the one for the current directory: a
        // project that was moved keeps its conversations under the old path, and
        // Claude Code finds them there by id.
        bool ClaudeTranscriptExists(const std::wstring& home, const std::wstring& sessionId)
        {
            WIN32_FIND_DATAW data{};
            const wil::unique_hfind find{ FindFirstFileW((home + LR"(\projects\*)").c_str(), &data) };
            if (!find)
            {
                return false;
            }
            do
            {
                if (WI_IsFlagSet(data.dwFileAttributes, FILE_ATTRIBUTE_DIRECTORY) && data.cFileName[0] != L'.')
                {
                    const auto path = fmt::format(FMT_COMPILE(LR"({}\projects\{}\{}.jsonl)"), home, data.cFileName, sessionId);
                    WIN32_FILE_ATTRIBUTE_DATA info{};
                    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) && (info.nFileSizeLow != 0 || info.nFileSizeHigh != 0))
                    {
                        return true;
                    }
                }
            } while (FindNextFileW(find.get(), &data));
            return false;
        }

        // When a process started, as a FILETIME. 0 when it cannot be read.
        uint64_t StartedAt(DWORD pid)
        {
            const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
            FILETIME created{};
            FILETIME ignored{};
            if (!process || !GetProcessTimes(process.get(), &created, &ignored, &ignored, &ignored))
            {
                return 0;
            }
            return (static_cast<uint64_t>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
        }

        std::string ReadClaudeRecord(const std::wstring& path)
        {
            const wil::unique_hfile file{ CreateFileW(path.c_str(),
                                                      GENERIC_READ,
                                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                                      nullptr,
                                                      OPEN_EXISTING,
                                                      FILE_ATTRIBUTE_NORMAL,
                                                      nullptr) };
            std::string json(16 * 1024, '\0');
            DWORD read = 0;
            if (!file || !ReadFile(file.get(), json.data(), static_cast<DWORD>(json.size()), &read, nullptr))
            {
                return {};
            }
            json.resize(read);
            return json;
        }

        // Every conversation some process has recorded as its own, in a pane of
        // ours or not. A record that was left behind only makes us more careful.
        std::vector<std::wstring> RecordedClaudeSessions()
        {
            std::vector<std::wstring> ids;
            const auto directory = ClaudeHome() + LR"(\sessions\)";
            WIN32_FIND_DATAW data{};
            const wil::unique_hfind find{ FindFirstFileW((directory + L"*.json").c_str(), &data) };
            if (find)
            {
                do
                {
                    ids.push_back(til::u8u16(JsonString(ReadClaudeRecord(directory + data.cFileName), "sessionId")));
                } while (FindNextFileW(find.get(), &data));
            }
            return ids;
        }

        // nullopt when there is no record for this very process: an older Claude
        // Code, or a file left by an earlier process that had the same pid.
        std::optional<ClaudeRecord> ClaudeRecordOf(DWORD pid)
        {
            const auto home = ClaudeHome();
            if (home.empty())
            {
                return std::nullopt;
            }
            const auto json = ReadClaudeRecord(fmt::format(FMT_COMPILE(LR"({}\sessions\{}.json)"), home, pid));
            const auto startedAt = StartedAt(pid);
            if (startedAt == 0 || JsonString(json, "procStart") != std::to_string(startedAt))
            {
                return std::nullopt;
            }

            ClaudeRecord record;
            const auto status = JsonString(json, "status");
            record.Working = !status.empty() && status != "idle";
            record.SessionId = til::u8u16(JsonString(json, "sessionId"));
            if (record.SessionId.find_first_not_of(L"0123456789abcdefABCDEF-") != std::wstring::npos ||
                !ClaudeTranscriptExists(home, record.SessionId))
            {
                record.SessionId.clear();
            }
            return record;
        }

        // Every live agy process holds an open handle to
        // %USERPROFILE%\.gemini\antigravity-cli\presence\<conversation-id>.lock.
        // Filtering first with share mode 0 skips idle lock files without
        // touching the kernel handle table; FileProcessIdsUsingFileInformation
        // (class 47) then maps each open lock straight to its owning PID, so
        // multiple agy panes in the same directory never collide.
        std::map<DWORD, std::wstring> AgySessionsByPid()
        {
            std::map<DWORD, std::wstring> byPid;

            wchar_t profile[MAX_PATH]{};
            const DWORD length = GetEnvironmentVariableW(L"USERPROFILE", profile, ARRAYSIZE(profile));
            if (length == 0 || length >= ARRAYSIZE(profile))
            {
                return byPid;
            }

            using NtQueryInformationFileFn = NTSTATUS(NTAPI*)(
                HANDLE FileHandle,
                PIO_STATUS_BLOCK IoStatusBlock,
                PVOID FileInformation,
                ULONG Length,
                FILE_INFORMATION_CLASS FileInformationClass);

            const auto ntdll = GetModuleHandleW(L"ntdll.dll");
            const auto queryFile = ntdll ? reinterpret_cast<NtQueryInformationFileFn>(GetProcAddress(ntdll, "NtQueryInformationFile")) : nullptr;
            if (!queryFile)
            {
                return byPid;
            }

            struct FileProcessIdsUsingFileInfo
            {
                ULONG NumberOfProcessIdsInList;
                ULONG_PTR ProcessIdList[1];
            };
            constexpr auto FileProcessIdsUsingFileInformationClass = static_cast<FILE_INFORMATION_CLASS>(47);
            constexpr auto StatusInfoLengthMismatch = static_cast<NTSTATUS>(0xC0000004UL);

            const auto baseDir = std::wstring{ profile } + LR"(\.gemini\antigravity-cli)";
            const auto presenceDir = baseDir + LR"(\presence)";
            const auto conversationsDir = baseDir + LR"(\conversations)";
            const auto selfPid = GetCurrentProcessId();

            WIN32_FIND_DATAW data{};
            wil::unique_hfind find{ FindFirstFileW((presenceDir + LR"(\*.lock)").c_str(), &data) };
            if (!find)
            {
                return byPid;
            }

            std::vector<BYTE> buffer(4096);
            do
            {
                if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                {
                    continue;
                }

                const auto lockPath = presenceDir + L"\\" + data.cFileName;

                // Share mode 0 fails with ERROR_SHARING_VIOLATION iff another
                // process currently holds a data handle to this lock file.
                {
                    wil::unique_hfile probe{ CreateFileW(lockPath.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
                    if (probe || GetLastError() != ERROR_SHARING_VIOLATION)
                    {
                        continue;
                    }
                }

                std::wstring id{ data.cFileName };
                if (const auto dot = id.rfind(L'.'); dot != std::wstring::npos)
                {
                    id.erase(dot);
                }
                if (id.empty())
                {
                    continue;
                }

                // Confirm a non-empty conversation database exists before
                // handing out --conversation <id>, matching the Claude check.
                WIN32_FILE_ATTRIBUTE_DATA dbAttr{};
                const auto dbPath = conversationsDir + L"\\" + id + L".db";
                if (!GetFileAttributesExW(dbPath.c_str(), GetFileExInfoStandard, &dbAttr) ||
                    (dbAttr.nFileSizeLow == 0 && dbAttr.nFileSizeHigh == 0))
                {
                    continue;
                }

                wil::unique_hfile handle{ CreateFileW(lockPath.c_str(),
                                                      FILE_READ_ATTRIBUTES,
                                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                                      nullptr,
                                                      OPEN_EXISTING,
                                                      FILE_ATTRIBUTE_NORMAL,
                                                      nullptr) };
                if (!handle)
                {
                    continue;
                }

                IO_STATUS_BLOCK iosb{};
                NTSTATUS status = StatusInfoLengthMismatch;
                while (status == StatusInfoLengthMismatch)
                {
                    status = queryFile(handle.get(),
                                       &iosb,
                                       buffer.data(),
                                       static_cast<ULONG>(buffer.size()),
                                       FileProcessIdsUsingFileInformationClass);
                    if (status == StatusInfoLengthMismatch)
                    {
                        if (buffer.size() >= 1024 * 1024)
                        {
                            break;
                        }
                        buffer.resize(buffer.size() * 2);
                    }
                }
                if (status < 0)
                {
                    continue;
                }

                const auto* info = reinterpret_cast<const FileProcessIdsUsingFileInfo*>(buffer.data());
                const auto maxEntries = (buffer.size() - offsetof(FileProcessIdsUsingFileInfo, ProcessIdList)) / sizeof(ULONG_PTR);
                const auto count = std::min<size_t>(info->NumberOfProcessIdsInList, maxEntries);
                for (size_t i = 0; i < count; ++i)
                {
                    const auto pid = static_cast<DWORD>(info->ProcessIdList[i]);
                    if (pid != 0 && pid != selfPid)
                    {
                        byPid[pid] = id;
                    }
                }
            } while (FindNextFileW(find.get(), &data));

            return byPid;
        }

        // ---- WSL probe -------------------------------------------------------

        // Reports every process carrying a WT_SESSION: its pid, parent, process
        // group, the foreground group of its terminal, cwd, the agent session
        // directory it holds open, and argv. The caller matches WT_SESSION back
        // to a pane and picks the foreground process out of the group.
        //
        // Two filters carry all the weight, and without them the answer is
        // noise. A daemon started from a pane INHERITS that pane's WT_SESSION
        // and keeps it forever, so on this machine one guid covered 143
        // processes across unrelated shells:
        //
        //   tpgid > 0            drops detached daemons, which have no
        //                        controlling terminal and so can never be
        //                        what a pane is showing.
        //   no ownership marker  drops everything a multiplexer owns.
        //                        HERDR_ENV/TMUX/STY/ZELLIJ are set on the
        //                        processes shefrd, tmux, screen and zellij
        //                        run for themselves; those are the daemon's
        //                        to restore, and recursing into them would
        //                        start a second copy of every agent inside.
        //
        // With both, that same guid resolves to exactly the two processes that
        // belong to the pane: its shell, and the shefrd client in front of it.
        //
        // Fed to `sh -s` on stdin rather than passed as -c "...", which keeps
        // every quote in here literal instead of surviving two rounds of
        // expansion on the way through wsl.exe.
        constexpr std::string_view WslProbeScript = R"SH(
for d in /proc/[0-9]*; do
  p=${d##*/}
  [ -r "$d/environ" ] || continue
  e=$(tr '\0' '\n' < "$d/environ" 2>/dev/null)
  w=$(printf '%s\n' "$e" | grep -am1 '^WT_SESSION=' | cut -d= -f2)
  [ -n "$w" ] || continue
  printf '%s\n' "$e" | grep -aqE '^(HERDR_ENV|TMUX|STY|ZELLIJ)=' && continue
  s=$(sed 's/.*) //' "$d/stat" 2>/dev/null)
  [ -n "$s" ] || continue
  set -- $s
  [ "$6" -gt 0 ] 2>/dev/null || continue
  a=$(tr '\0\n' '\037 ' < "$d/cmdline" 2>/dev/null)
  c=$(readlink "$d/cwd" 2>/dev/null)
  g=$(ls -l "$d/fd" 2>/dev/null | grep -o '/tmp/claude-[0-9]*/[^/ ]*/[0-9a-f][0-9a-f-]*' | head -1)
  if [ -n "$g" ]; then
    enc=${g%/*}; enc=${enc##*/}
    uid=${g##*/}
    t=""
    for r in "$HOME/.claude" "$HOME"/.claude-profiles/*; do
      f="$r/projects/$enc/$uid.jsonl"
      if [ -s "$f" ]; then t="$f"; break; fi
    done
    [ -n "$t" ] || uid=""
    g="$uid"
  else
    ag=$(ls -l "$d/fd" 2>/dev/null | grep -o '/[^ ]*/antigravity-cli/presence/[0-9a-f][0-9a-f-]*\.lock' | head -1)
    if [ -n "$ag" ]; then
      base=${ag%/presence/*}
      uid=${ag##*/}; uid=${uid%.lock}
      if [ -s "$base/conversations/$uid.db" ] || [ -s "$d/root$base/conversations/$uid.db" ]; then
        g="$uid"
      fi
    fi
  fi
  b=""
  if [ -r "$HOME/.claude/sessions/$p.json" ]; then
    b=$(grep -o '"status":"[a-z]*"' "$HOME/.claude/sessions/$p.json" | head -1 | cut -d'"' -f4)
  fi
  printf '%s\036%s\036%s\036%s\036%s\036%s\036%s\036%s\036%s\n' "$w" "$p" "$2" "$3" "$6" "$c" "$g" "$a" "$b"
done
exit 0
)SH";

        // How long one probe may take before its whole process tree is
        // killed. A healthy probe on a busy distro finishes in a second or
        // two; this is the "WSL is not answering" line.
        constexpr unsigned long WslProbeTimeoutMs = 10'000;

        // One gate per distro, shared by every window in the process: each
        // window's persist tick asks independently, and without a shared gate
        // two windows meant two wsl.exe per tick.
        struct WslGates
        {
            std::mutex Mutex;
            std::map<std::wstring, ::TerminalApp::ProbeGate> ByDistro;
        };

        WslGates& Gates()
        {
            static WslGates gates;
            return gates;
        }

        // Runs `wsl.exe -d <distro> -- sh -s`, writes the script to its stdin
        // and reads stdout to EOF -- unless the gate says not now, in which
        // case nothing runs and the answer is nullopt ("unknown", which the
        // caller must not confuse with "nothing is running").
        //
        // History, because it explains every line of this: until 2026-09-30
        // this was fired on every persist tick with nothing tracking the
        // previous call. When wslservice wedged, each wsl.exe hung; the
        // deadline killed it, but its conhost survived, and a new probe
        // started ~15 s later regardless. The job object in CaptureProcessEx
        // now takes the conhost with it, and the gate means a probe starts
        // only when none is outstanding, and backs off (30 s doubling to
        // 5 min) while WSL is not answering.
        std::optional<std::string> RunWslProbe(const std::wstring& distro, bool urgent)
        {
            auto& gates = Gates();
            {
                std::lock_guard lock{ gates.Mutex };
                if (!gates.ByDistro[distro].TryBegin(GetTickCount64(), urgent))
                {
                    return std::nullopt;
                }
            }

            ::TerminalUtils::CaptureResult result;
            try
            {
                result = ::TerminalUtils::CaptureProcessEx(fmt::format(LR"(wsl.exe -d {} -- sh -s)", distro), WslProbeScript, WslProbeTimeoutMs);
            }
            // Falls through as a failure: the gate must be released either way.
            CATCH_LOG();

            // Anything but a clean exit is "not answering": a hang, a launch
            // failure, or wsl.exe reporting an error (the script itself ends
            // in `exit 0`).
            const auto answered = result.Outcome == ::TerminalUtils::CaptureOutcome::Exited && result.ExitCode == 0;

            auto transition = ::TerminalApp::ProbeGate::Transition::None;
            uint64_t backoffMs = 0;
            {
                std::lock_guard lock{ gates.Mutex };
                auto& gate = gates.ByDistro[distro];
                transition = gate.End(GetTickCount64(), answered);
                backoffMs = gate.CurrentBackoffMs();
            }

            // Once per state change, never per poll.
            if (transition == ::TerminalApp::ProbeGate::Transition::WentDown)
            {
                LOG_HR_MSG(HRESULT_FROM_WIN32(result.Outcome == ::TerminalUtils::CaptureOutcome::TimedOut ? ERROR_TIMEOUT : ERROR_BAD_ENVIRONMENT),
                           "session resume: WSL distro '%ls' is not answering (%hs); backing off from %llus, doubling to 300s",
                           distro.c_str(),
                           result.Outcome == ::TerminalUtils::CaptureOutcome::TimedOut ? "timed out" :
                           result.Outcome == ::TerminalUtils::CaptureOutcome::LaunchFailed ? "launch failed" :
                                                                                          "exited with an error",
                           backoffMs / 1000);
            }
            else if (transition == ::TerminalApp::ProbeGate::Transition::Recovered)
            {
                OutputDebugStringW(fmt::format(L"session resume: WSL distro '{}' is answering again\n", distro).c_str());
            }

            if (!answered)
            {
                return std::nullopt;
            }
            return std::move(result.Output);
        }

        struct WslRecord
        {
            std::wstring Session;
            long Pid{};
            long ParentPid{};
            long Pgrp{};
            long Tpgid{};
            std::wstring Cwd;
            std::wstring AgentSessionId;
            std::vector<std::wstring> Argv;
            bool Working{ false };
        };

        long ToLong(const std::wstring& text) noexcept
        {
            try
            {
                return text.empty() ? 0 : std::stol(text);
            }
            catch (...)
            {
                return 0;
            }
        }

        std::vector<WslRecord> ParseWslProbe(const std::string& output)
        {
            std::vector<WslRecord> records;
            const auto wide = til::u8u16(output);

            std::wistringstream lines{ wide };
            std::wstring line;
            while (std::getline(lines, line))
            {
                if (!line.empty() && line.back() == L'\r')
                {
                    line.pop_back();
                }
                const auto fields = SplitOn(line, FieldSep);
                if (fields.size() < 8)
                {
                    continue;
                }

                WslRecord record;
                record.Session = fields[0];
                record.Pid = ToLong(fields[1]);
                record.ParentPid = ToLong(fields[2]);
                record.Pgrp = ToLong(fields[3]);
                record.Tpgid = ToLong(fields[4]);
                record.Cwd = fields[5];
                record.AgentSessionId = fields[6];
                record.Working = fields.size() > 8 && !fields[8].empty() && fields[8] != L"idle";
                for (auto& arg : SplitOn(fields[7], ArgSep))
                {
                    if (!arg.empty())
                    {
                        record.Argv.push_back(std::move(arg));
                    }
                }
                if (!record.Argv.empty())
                {
                    records.push_back(std::move(record));
                }
            }
            return records;
        }
    }

    std::wstring_view BaseName(std::wstring_view argv0) noexcept
    {
        if (const auto slash = argv0.find_last_of(L"/\\"); slash != std::wstring_view::npos)
        {
            argv0 = argv0.substr(slash + 1);
        }
        if (const auto dot = argv0.find_last_of(L'.'); dot != std::wstring_view::npos && dot != 0)
        {
            const auto ext = argv0.substr(dot + 1);
            if (til::equals_insensitive_ascii(ext, L"exe") || til::equals_insensitive_ascii(ext, L"cmd") ||
                til::equals_insensitive_ascii(ext, L"bat") || til::equals_insensitive_ascii(ext, L"ps1"))
            {
                argv0 = argv0.substr(0, dot);
            }
        }
        return argv0;
    }

    std::wstring_view ProgramName(const std::vector<std::wstring>& argv) noexcept
    {
        if (argv.empty())
        {
            return {};
        }
        const auto name = BaseName(argv[0]);
        const auto hosted = NameIn(name, ScriptHosts, std::size(ScriptHosts)) && argv.size() > 1 && !argv[1].starts_with(L'-');
        return hosted ? BaseName(argv[1]) : name;
    }

    std::vector<std::wstring> SplitArguments(const std::wstring& commandLine)
    {
        return SplitCommandLine(commandLine);
    }

    std::vector<std::wstring> StripClaudePrompt(const std::vector<std::wstring>& argv)
    {
        // Flags that take no value, so what follows one is the prompt.
        static constexpr std::wstring_view switches[]{
            L"--dangerously-skip-permissions", L"--allow-dangerously-skip-permissions", L"--verbose", L"--ide", L"--chrome", L"--no-chrome", L"--strict-mcp-config", L"--disable-slash-commands", L"--bare"
        };
        // Flags that take any number of values.
        static constexpr std::wstring_view lists[]{
            L"--allowedTools", L"--allowed-tools", L"--disallowedTools", L"--disallowed-tools", L"--tools", L"--add-dir", L"--mcp-config", L"--betas"
        };

        std::vector<std::wstring> kept;
        kept.reserve(argv.size());
        auto takesOne = false;
        auto takesMany = false;
        for (size_t i = 0; i < argv.size(); ++i)
        {
            const auto& arg = argv[i];
            if (i == 0)
            {
                kept.push_back(arg);
                continue;
            }
            if (arg.starts_with(L'-'))
            {
                takesMany = NameIn(arg, lists, std::size(lists));
                takesOne = !takesMany && arg.find(L'=') == std::wstring::npos && !NameIn(arg, switches, std::size(switches));
                // These pick a conversation too, and would argue with --resume
                // or make another copy of it.
                if (arg == L"--session-id")
                {
                    ++i;
                    takesOne = false;
                }
                else if (arg == L"-c" || arg == L"--continue" || arg == L"--fork-session" || arg.starts_with(L"--session-id="))
                {
                    takesOne = false;
                }
                else
                {
                    kept.push_back(arg);
                }
                continue;
            }
            if (takesOne || takesMany)
            {
                kept.push_back(arg);
                takesOne = false;
            }
        }
        return kept;
    }

    const AgentRow* FindAgent(std::wstring_view name) noexcept
    {
        for (const auto& row : AgentTable)
        {
            if (til::equals_insensitive_ascii(name, row.Name))
            {
                return &row;
            }
        }
        return nullptr;
    }

    bool IsMultiplexer(std::wstring_view name) noexcept
    {
        return NameIn(name, MultiplexerNames.data(), MultiplexerNames.size());
    }

    std::vector<std::wstring> StripSessionSelectors(const std::vector<std::wstring>& argv)
    {
        std::vector<std::wstring> stripped;
        stripped.reserve(argv.size());

        auto skipValue = false;
        for (size_t i = 0; i < argv.size(); ++i)
        {
            const auto& arg = argv[i];
            if (skipValue)
            {
                skipValue = false;
                continue;
            }

            if (arg == L"--resume" || arg == L"-r" || arg == L"--session" || arg == L"--thread" || arg == L"--conversation")
            {
                skipValue = true;
                continue;
            }
            if (arg == L"--continue" ||
                arg.starts_with(L"--resume=") || arg.starts_with(L"--session=") ||
                arg.starts_with(L"--thread=") || arg.starts_with(L"--conversation="))
            {
                continue;
            }
            // codex resumes through a subcommand, and only in first position.
            // Its session id follows as a bare argument, so dropping the
            // subcommand alone would leave the id behind as codex's first
            // positional and change what the command means.
            if (i == 1 && arg == L"resume")
            {
                skipValue = i + 1 < argv.size() && !argv[i + 1].starts_with(L'-');
                continue;
            }
            stripped.push_back(arg);
        }
        return stripped;
    }

    namespace
    {
        // The session name a multiplexer was started with, if it names one.
        // tmux and zellij spell it -s, screen -S, and any of them may take
        // --session; -t is how tmux and screen name a target to attach to.
        std::wstring SessionNameIn(const std::vector<std::wstring>& argv)
        {
            for (size_t i = 1; i < argv.size(); ++i)
            {
                const auto& arg = argv[i];
                if ((arg == L"-s" || arg == L"-S" || arg == L"-t" || arg == L"--session") && i + 1 < argv.size())
                {
                    return argv[i + 1];
                }
                for (const std::wstring_view prefix : { L"--session=", L"-s=", L"-S=" })
                {
                    if (arg.starts_with(prefix))
                    {
                        return arg.substr(prefix.size());
                    }
                }
            }
            return {};
        }

        // How to get BACK into a multiplexer, which is not the command that
        // started it. Replaying the launch verbatim is actively wrong: `tmux
        // new-session -s demo` answers "duplicate session: demo" and leaves
        // the pane at a prompt with the session still detached.
        //
        // shefrd and herdr are the exception -- their client attaches to the
        // running server on its own, so the bare command is already the right
        // answer. The rest need an explicit attach, spelled differently by
        // each. The `||` fallbacks are safe because this is typed into the
        // pane's own shell: if there is nothing to attach to, because the
        // server died with the machine, a fresh session is the sane outcome.
        std::wstring MultiplexerResume(std::wstring_view name, const std::vector<std::wstring>& argv)
        {
            const auto session = SessionNameIn(argv);

            if (til::equals_insensitive_ascii(name, L"tmux"))
            {
                // In control mode, its windows are tabs of this one.
                const auto control = std::ranges::find_if(argv, [](const std::wstring& arg) { return arg.starts_with(L"-C"); });
                const auto tmux = control != argv.end() ? L"tmux " + *control : std::wstring{ L"tmux" };
                return session.empty() ? fmt::format(FMT_COMPILE(L"{} attach || {}"), tmux, tmux) :
                                         fmt::format(FMT_COMPILE(L"{} new-session -A -s {}"), tmux, QuoteIfNeeded(session));
            }
            if (til::equals_insensitive_ascii(name, L"screen"))
            {
                // -R reattaches if it can and creates if it cannot, which is
                // exactly the semantic wanted here.
                return session.empty() ? L"screen -R" :
                                         fmt::format(FMT_COMPILE(L"screen -R {}"), QuoteIfNeeded(session));
            }
            if (til::equals_insensitive_ascii(name, L"zellij"))
            {
                return session.empty() ? L"zellij attach || zellij" :
                                         fmt::format(FMT_COMPILE(L"zellij attach -c {}"), QuoteIfNeeded(session));
            }

            // shefrd, herdr: the client attaches by itself.
            return std::wstring{ name };
        }
    }

    bool ResumesAgentSession(std::wstring_view commandLine) noexcept
    {
        // The program is the first whitespace-delimited token; BuildPlan never
        // quotes it, because a program name that needed quoting would not have
        // matched a table row in the first place.
        const auto end = commandLine.find_first_of(L" \t");
        if (end == std::wstring_view::npos)
        {
            // No arguments at all, so no selector either -- a bare multiplexer
            // or a plain replay.
            return false;
        }

        // Matched against Program as well as Name, because a row may rename
        // what it runs: `cursor` is resumed by invoking `cursor-agent`.
        const auto program = BaseName(commandLine.substr(0, end));
        for (const auto& row : AgentTable)
        {
            if (til::equals_insensitive_ascii(program, row.Name) ||
                til::equals_insensitive_ascii(program, row.Program))
            {
                return commandLine.find(row.Selector) != std::wstring_view::npos;
            }
        }
        return false;
    }

    std::optional<ResumePlan> BuildPlan(const CapturedPane& captured, const Policy& policy)
    {
        if (captured.Argv.empty())
        {
            return std::nullopt;
        }

        // `node /path/to/claude` is claude, not node. Owned rather than a view,
        // because the interpreter gets dropped from the argv below and that
        // would leave a view dangling into a vector that has moved on.
        const auto& original = captured.Argv;
        auto name = std::wstring{ BaseName(original[0]) };
        auto hostLaunched = false;
        if (NameIn(name, ScriptHosts, std::size(ScriptHosts)) && original.size() > 1 && !original[1].starts_with(L'-'))
        {
            name = std::wstring{ BaseName(original[1]) };
            hostLaunched = true;
        }

        const auto matches = [&](const std::vector<std::wstring>& list) {
            return std::any_of(list.begin(), list.end(), [&](const auto& entry) {
                return til::equals_insensitive_ascii(name, BaseName(entry));
            });
        };

        // An exclusion beats every other reason to bring something back,
        // including an explicit extra entry -- it is the only way to say "not
        // this one" about a program the built-in lists already cover.
        if (matches(policy.Excluded))
        {
            return std::nullopt;
        }

        const auto* agent = FindAgent(name);
        const auto multiplexer = IsMultiplexer(name);
        const auto extra = matches(policy.Extra);

        const auto allowed = (agent && policy.Agents) || (multiplexer && policy.Multiplexers) || extra;
        if (!allowed)
        {
            return std::nullopt;
        }

        // A multiplexer's daemon outlives us and still owns its shells, so the
        // bare command reattaches. Anything the user added by hand replays as
        // it was: we know nothing about its session model.
        // Getting back into a multiplexer is an attach, not a re-launch.
        if (multiplexer)
        {
            return ResumePlan{ MultiplexerResume(name, original), false, captured.Cwd };
        }

        if (!agent)
        {
            // Replayed exactly as found, interpreter and all: we are not
            // rewriting a command we have no table row for.
            return ResumePlan{ JoinArgv(original), false, captured.Cwd };
        }

        auto argv = original;
        if (hostLaunched)
        {
            // Drop the interpreter. The row names a program to run, and
            // `claude /usr/lib/claude --foo` would run neither.
            argv.erase(argv.begin());
        }

        if (captured.AgentSessionId.empty())
        {
            // Even without a discovered session id (a fresh prompt before the
            // first turn, or an agent whose store we don't probe), invoke the
            // bare program name rather than the full path from the PEB:
            // QuoteIfNeeded wraps Windows paths in single quotes, which
            // PowerShell rejects in command position (`'C:\...\agy.exe' --flag`).
            if (argv.empty())
            {
                return std::nullopt;
            }
            argv[0] = std::wstring{ agent->Program };
            if (agent->Name == L"claude" && !AgentSessionChoice::IsSubcommand(argv))
            {
                // Which conversation it was is not known, and --continue would
                // open the newest one of the folder, whoever's that is. Nor is
                // it known whether the opening prompt was answered already.
                if (AgentSessionChoice::Forks(argv))
                {
                    argv = StripSessionSelectors(argv);
                }
                argv = StripClaudePrompt(argv);
            }
            const auto line = JoinArgv(argv);
            return ResumePlan{ line, ResumesAgentSession(line), captured.Cwd };
        }

        auto rebuilt = StripSessionSelectors(argv);
        if (agent->Name == L"claude")
        {
            rebuilt = StripClaudePrompt(rebuilt);
        }
        if (rebuilt.empty())
        {
            return std::nullopt;
        }
        // Run the program the row names, keeping every other flag the user
        // launched it with -- `claude --dangerously-skip-permissions` must come
        // back with that flag, not as a bare `claude`.
        rebuilt[0] = std::wstring{ agent->Program };

        switch (agent->Style)
        {
        // A subcommand lands in the same place a flag does -- after everything
        // the command was already carrying. That is what keeps a global flag
        // applying to it: `codex --yolo resume <id>`, which is the order codex
        // wants, rather than `codex resume <id> --yolo`. The two styles differ
        // in the token they add, not in where it goes; only StripSessionSelectors
        // has to tell them apart, because an old subcommand is removed
        // differently from an old flag.
        case SelectorStyle::FlagSpace:
        case SelectorStyle::Subcommand:
            rebuilt.emplace_back(agent->Selector);
            rebuilt.push_back(captured.AgentSessionId);
            break;
        case SelectorStyle::FlagEquals:
            rebuilt.push_back(std::wstring{ agent->Selector } + L"=" + captured.AgentSessionId);
            break;
        }

        return ResumePlan{ JoinArgv(rebuilt), true, captured.Cwd };
    }

    std::vector<std::wstring> RunningIn(const std::vector<unsigned long>& rootPids)
    {
        std::vector<std::wstring> running;
        if (rootPids.empty())
        {
            return running;
        }
        const auto all = SnapshotProcesses();
        for (const auto root : rootPids)
        {
            auto pid = FirstWorkerBelow(root, all);
            if (!pid)
            {
                // A profile can start its program without a shell, like `ssh host`.
                const auto self = std::find_if(all.begin(), all.end(), [&](const auto& process) { return process.Pid == root; });
                if (self == all.end() || NameIn(BaseName(self->Name), ShellNames, std::size(ShellNames)))
                {
                    continue;
                }
                pid = root;
            }
            auto commandLine = CommandLineOf(*pid);
            if (commandLine.empty())
            {
                const auto process = std::find_if(all.begin(), all.end(), [&](const auto& one) { return one.Pid == *pid; });
                commandLine = process == all.end() ? std::wstring{} : process->Name;
            }
            if (!commandLine.empty())
            {
                running.push_back(std::move(commandLine));
            }
        }
        return running;
    }

    CaptureOutput Capture(const std::vector<PaneProbe>& panes, bool urgent)
    {
        CaptureOutput out;
        auto& captured = out.Panes;
        if (panes.empty())
        {
            return out;
        }

        // --- WSL panes: one probe per distinct distro, never per pane.
        std::vector<std::wstring> distros;
        for (const auto& pane : panes)
        {
            if (!pane.Distro.empty() && std::find(distros.begin(), distros.end(), pane.Distro) == distros.end())
            {
                distros.push_back(pane.Distro);
            }
        }

        std::vector<WslRecord> wslRecords;
        std::vector<std::wstring> unanswered;
        for (const auto& distro : distros)
        {
            const auto output = RunWslProbe(distro, urgent);
            if (!output)
            {
                unanswered.push_back(distro);
                continue;
            }
            auto parsed = ParseWslProbe(*output);
            wslRecords.insert(wslRecords.end(), std::make_move_iterator(parsed.begin()), std::make_move_iterator(parsed.end()));
        }

        for (const auto& pane : panes)
        {
            if (pane.Distro.empty())
            {
                continue;
            }
            // Skipped, backed off or timed out: we learned nothing about this
            // pane, which is not the same as learning it runs nothing.
            if (std::find(unanswered.begin(), unanswered.end(), pane.Distro) != unanswered.end())
            {
                out.Unknown.push_back(pane.SessionId);
                continue;
            }

            std::vector<const WslRecord*> mine;
            for (const auto& record : wslRecords)
            {
                if (til::equals_insensitive_ascii(record.Session, pane.SessionId))
                {
                    mine.push_back(&record);
                }
            }
            if (mine.empty())
            {
                continue;
            }

            // The shell is the one process in the set whose parent isn't also
            // in it -- every descendant inherited the same WT_SESSION.
            const WslRecord* shell = nullptr;
            for (const auto* record : mine)
            {
                const auto parentInSet = std::any_of(mine.begin(), mine.end(), [&](const auto* other) { return other->Pid == record->ParentPid; });
                if (!parentInSet && (!shell || record->Pid < shell->Pid))
                {
                    shell = record;
                }
            }
            if (shell)
            {
                out.ShellCwds.emplace(pane.SessionId, shell->Cwd);
            }
            if (!shell || shell->Tpgid <= 0 || shell->Tpgid == shell->Pgrp)
            {
                // Nothing in the foreground but the shell itself.
                continue;
            }

            const WslRecord* foreground = nullptr;
            for (const auto* record : mine)
            {
                if (record->Pgrp == shell->Tpgid && record->Pid != shell->Pid)
                {
                    // Prefer the group leader; a pipeline puts several
                    // processes in one group and the leader is the one typed.
                    if (!foreground || record->Pid == record->Pgrp)
                    {
                        foreground = record;
                    }
                }
            }
            if (!foreground)
            {
                continue;
            }

            CapturedPane found{ pane.SessionId, foreground->Argv, foreground->AgentSessionId, {} };
            found.Pid = static_cast<unsigned long>(foreground->Pid);
            found.Working = foreground->Working;
            captured.push_back(std::move(found));
        }

        // --- native panes
        const auto anyNative = std::any_of(panes.begin(), panes.end(), [](const auto& pane) { return pane.Distro.empty(); });
        if (anyNative)
        {
            const auto all = SnapshotProcesses();
            std::optional<std::map<DWORD, std::wstring>> agySessionsByPid;

            // The Claude Code panes nothing says the conversation of.
            struct Unnamed
            {
                size_t Index{};
                std::wstring Cwd;
            };
            std::vector<Unnamed> unnamed;

            for (const auto& pane : panes)
            {
                if (!pane.Distro.empty() || pane.RootPid == 0)
                {
                    continue;
                }
                auto worker = FirstWorkerBelow(pane.RootPid, all);
                if (pane.IncludeRoot)
                {
                    const auto root = std::find_if(all.begin(), all.end(), [&](const auto& proc) { return proc.Pid == pane.RootPid; });
                    if (root != all.end() && !NameIn(BaseName(root->Name), ShellNames, std::size(ShellNames)))
                    {
                        worker = root->Pid;
                    }
                    out.ShellCwds.emplace(pane.SessionId, CurrentDirectoryOf(pane.RootPid));
                }
                if (!worker)
                {
                    continue;
                }
                auto argv = SplitCommandLine(CommandLineOf(*worker));
                if (argv.empty())
                {
                    continue;
                }

                CapturedPane found{ pane.SessionId, std::move(argv), {}, {} };
                // The program's own directory beats the pane's: it is what the
                // program actually runs in, and it is known even when the shell
                // never reported a cwd.
                found.Pid = *worker;
                found.Cwd = CurrentDirectoryOf(*worker);
                const auto cwd = found.Cwd.empty() ? pane.Cwd : found.Cwd;
                if (found.Cwd.empty())
                {
                    found.Cwd = pane.Cwd;
                }

                auto name = BaseName(found.Argv[0]);
                if (NameIn(name, ScriptHosts, std::size(ScriptHosts)) && found.Argv.size() > 1 && !found.Argv[1].starts_with(L'-'))
                {
                    name = BaseName(found.Argv[1]);
                }

                // Claude Code says which conversation each of its processes has
                // open. A version that does not may have been given one.
                const auto isClaude = til::equals_insensitive_ascii(name, L"claude");
                if (const auto record = isClaude ? ClaudeRecordOf(*worker) : std::nullopt)
                {
                    found.AgentSessionId = record->SessionId;
                    found.Working = record->Working;
                }
                else if (isClaude && !AgentSessionChoice::IsSubcommand(found.Argv))
                {
                    if (auto id = AgentSessionChoice::FromArguments(found.Argv); !id.empty() && ClaudeTranscriptExists(ClaudeHome(), id))
                    {
                        found.AgentSessionId = std::move(id);
                    }
                    else if (!cwd.empty())
                    {
                        unnamed.push_back({ captured.size(), cwd });
                    }
                }
                else if (til::equals_insensitive_ascii(name, L"agy"))
                {
                    if (!agySessionsByPid)
                    {
                        agySessionsByPid = AgySessionsByPid();
                    }
                    if (const auto entry = agySessionsByPid->find(*worker); entry != agySessionsByPid->end())
                    {
                        found.AgentSessionId = entry->second;
                    }
                }

                captured.push_back(std::move(found));
            }

            // Last, when every conversation that is known to be somebody's is.
            if (!unnamed.empty())
            {
                auto taken = RecordedClaudeSessions();
                for (const auto& pane : captured)
                {
                    taken.push_back(pane.AgentSessionId);
                }
                for (const auto& pane : unnamed)
                {
                    const auto sharing = std::ranges::count_if(unnamed, [&](const auto& other) { return til::equals_insensitive_ascii(other.Cwd, pane.Cwd); });
                    if (sharing == 1)
                    {
                        auto& found = captured[pane.Index];
                        found.AgentSessionId = AgentSessionChoice::OnlyOne(TranscriptsForCwd(pane.Cwd), StartedAt(found.Pid), taken);
                    }
                }
            }
        }

        return out;
    }
}
