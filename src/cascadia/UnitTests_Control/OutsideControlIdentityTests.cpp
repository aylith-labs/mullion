// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlIdentity.h"

#include <filesystem>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // Who is on the pipe, as Windows tells it. Runs against files every Windows
    // has, and copies of them, and starts only cmd.exe without a window.
    class OutsideControlIdentityTests
    {
        BEGIN_TEST_CLASS(OutsideControlIdentityTests)
        END_TEST_CLASS()

        TEST_METHOD(HostsAreKnownByName);
        TEST_METHOD(WslIsFoundAmongTheParents);
        TEST_METHOD(ScriptsAreNamed);
        TEST_METHOD(SignedAndUnsignedFiles);
        TEST_METHOD(AChangedFileIsReadAgain);
        TEST_METHOD(IdentifiesAProcess);
        TEST_METHOD(AProgramThatMovedAwayIsUnknown);
        TEST_METHOD(AHardLinkPosesAsNobody);
        TEST_METHOD(ARenamedFolderPosesAsNobody);
        TEST_METHOD(RenamedHostsAreStillHosts);
        TEST_METHOD(WhatStartsALibraryBesideItIsAHost);
        TEST_METHOD(OnlyFilesOnThisPcAreLookedAt);

    private:
        static inline int _folders = 0;
        struct Folder
        {
            Folder() :
                path{ std::filesystem::temp_directory_path() / (L"outside-control-id-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++_folders)) }
            {
                std::filesystem::remove_all(path);
                std::filesystem::create_directories(path);
                path = std::filesystem::canonical(path);
            }
            ~Folder()
            {
                // The exe of a process that has just ended is held a little
                // longer, by Windows or a virus scanner.
                std::error_code error;
                for (auto tries = 0; tries < 20 && (std::filesystem::remove_all(path, error), error); tries++)
                {
                    Sleep(50);
                }
            }
            std::filesystem::path path;
        };

        static std::filesystem::path _system(std::wstring_view name)
        {
            wchar_t folder[MAX_PATH]{};
            GetSystemDirectoryW(folder, ARRAYSIZE(folder));
            return std::filesystem::path{ folder } / name;
        }

        static void _append(const std::filesystem::path& path, std::string_view text)
        {
            const auto file = CreateFileW(path.c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            DWORD written = 0;
            WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            CloseHandle(file);
        }

        // A virus scanner may still have a new file open.
        static void _move(const std::filesystem::path& from, const std::filesystem::path& to)
        {
            std::error_code error;
            for (auto i = 0; i < 50; ++i)
            {
                std::filesystem::rename(from, to, error);
                if (!error)
                {
                    return;
                }
                Sleep(100);
            }
            VERIFY_IS_TRUE(!error, L"couldn't rename");
        }

        // Writes over a name inside a copy of a program, as if it had been
        // built with another library or other symbols.
        static bool _rename(const std::filesystem::path& path, std::string_view from, std::string_view to)
        {
            const auto file = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            std::string text(GetFileSize(file, nullptr), '\0');
            DWORD done = 0;
            ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &done, nullptr);
            auto found = false;
            for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + 1))
            {
                text.replace(at, to.size() + 1, std::string{ to } + '\0');
                found = true;
            }
            SetFilePointer(file, 0, nullptr, FILE_BEGIN);
            WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &done, nullptr);
            CloseHandle(file);
            return found;
        }

        static uint64_t _now()
        {
            FILETIME time{};
            GetSystemTimePreciseAsFileTime(&time);
            return (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
        }

        // A program that waits for nothing, for as long as the test needs it.
        struct Child
        {
            explicit Child(const std::filesystem::path& program)
            {
                STARTUPINFOW startup{ sizeof(startup) };
                auto commandLine = L"\"" + program.native() + L"\" /d /k rem";
                SECURITY_ATTRIBUTES inherit{ sizeof(inherit), nullptr, TRUE };
                HANDLE theirs = nullptr;
                CreatePipe(&theirs, &input, &inherit, 0);
                SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0);
                startup.dwFlags = STARTF_USESTDHANDLES;
                startup.hStdInput = theirs;
                CreateProcessW(program.c_str(), commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
                CloseHandle(theirs);
            }
            ~Child()
            {
                CloseHandle(input);
                TerminateProcess(process.hProcess, 0);
                WaitForSingleObject(process.hProcess, 5000);
                CloseHandle(process.hProcess);
                CloseHandle(process.hThread);
            }
            HANDLE input{ nullptr };
            PROCESS_INFORMATION process{};
        };
    };

    void OutsideControlIdentityTests::HostsAreKnownByName()
    {
        VERIFY_IS_TRUE(HostFromName(L"C:\\x\\PWSH.EXE") == Host::PowerShell);
        VERIFY_IS_TRUE(HostFromName(L"pwsh.dll") == Host::PowerShell);
        VERIFY_IS_TRUE(HostFromName(L"python3.13.exe") == Host::Python);
        VERIFY_IS_TRUE(HostFromName(L"pythonw.exe") == Host::Python);
        VERIFY_IS_TRUE(HostFromName(L"py.exe") == Host::Python);
        VERIFY_IS_TRUE(HostFromName(L"node.exe") == Host::Node);
        VERIFY_IS_TRUE(HostFromName(L"cscript.exe") == Host::WindowsScript);
        VERIFY_IS_TRUE(HostFromName(L"Code.exe") == Host::VSCode);
        VERIFY_IS_TRUE(HostFromName(L"wslhost.exe") == Host::Wsl);
        VERIFY_IS_TRUE(HostFromName(L"bash.exe") == Host::Other);
        VERIFY_IS_TRUE(HostFromName(L"tclsh86.exe") == Host::Other);
        VERIFY_IS_TRUE(HostFromName(L"perl5.38.2.exe") == Host::Other);
        VERIFY_IS_TRUE(HostFromName(L"uvw.exe") == Host::Python);
        VERIFY_IS_TRUE(HostFromName(L"7z.exe") == Host::None);
        VERIFY_IS_TRUE(HostFromName(L"123.exe") == Host::None);
        VERIFY_IS_TRUE(HostFromName(L"StreamDeck.exe") == Host::None);
        VERIFY_IS_TRUE(HostFromName(L"") == Host::None);
    }

    void OutsideControlIdentityTests::WslIsFoundAmongTheParents()
    {
        VERIFY_IS_TRUE(IsUnderWsl(L"powershell.exe 12 < wslhost.exe 4 < svchost.exe 2"));
        VERIFY_IS_TRUE(IsUnderWsl(L"wsl.exe 4"));
        VERIFY_IS_FALSE(IsUnderWsl(L"claude.exe 12 < pwsh.exe 4"));
        VERIFY_IS_FALSE(IsUnderWsl(L"wsl.exe.exe 12 < my wsl 4"));
        VERIFY_IS_FALSE(IsUnderWsl(L""));
    }

    void OutsideControlIdentityTests::ScriptsAreNamed()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"mullion-pipe.ps1" }, ScriptOf(L"pwsh -NoProfile -File \"C:\\a b\\mullion-pipe.ps1\" send x.py"));
        VERIFY_ARE_EQUAL(std::wstring{ L"a.py" }, ScriptOf(L"python C:/x/a.py"));
        VERIFY_ARE_EQUAL(std::wstring{}, ScriptOf(L"python -c print(1)"));
        VERIFY_ARE_EQUAL(std::wstring{}, ScriptOf(L"a.py"));
        VERIFY_ARE_EQUAL(std::wstring{}, ScriptOf(L""));
    }

    void OutsideControlIdentityTests::SignedAndUnsignedFiles()
    {
        Folder folder;
        FileReader reader;
        // Signed in a catalog, like most of Windows.
        const auto notepad = reader.Read(_system(L"cmd.exe"));
        VERIFY_IS_TRUE(notepad.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"Microsoft Windows" }, notepad->publisher);
        VERIFY_IS_TRUE(notepad->hash.empty());

        // One byte more, and nobody signed it.
        const auto copy = folder.path / L"tool.exe";
        std::filesystem::copy_file(_system(L"cmd.exe"), copy);
        VERIFY_ARE_EQUAL(std::wstring{ L"Microsoft Windows" }, reader.Read(copy)->publisher);
        _append(copy, "x");
        const auto changed = reader.Read(copy);
        VERIFY_IS_TRUE(changed.has_value() && changed->publisher.empty());
        VERIFY_ARE_EQUAL(size_t{ 64 }, changed->hash.size());

        // Under another name it is still cmd.exe.
        VERIFY_IS_TRUE(reader.IdentifyFile(copy).host == Host::CommandPrompt);
        VERIFY_IS_FALSE(reader.Read(folder.path / L"none.exe").has_value());
        VERIFY_IS_TRUE(reader.IdentifyFile(folder.path / L"none.exe").host == Host::Unknown);

        const auto text = folder.path / L"abc.exe";
        _append(text, "abc");
        const auto client = reader.IdentifyFile(text);
        VERIFY_IS_TRUE(client.IsOwnProgram());
        VERIFY_ARE_EQUAL(std::string{ "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" }, client.hash);
    }

    void OutsideControlIdentityTests::AChangedFileIsReadAgain()
    {
        Folder folder;
        FileReader reader;
        const auto file = folder.path / L"tool.exe";
        _append(file, "abc");
        const auto before = reader.Read(file)->hash;
        const auto times = std::filesystem::last_write_time(file);
        VERIFY_ARE_EQUAL(before, reader.Read(file)->hash);

        // Same length, and the time set back to what it was.
        std::filesystem::remove(file);
        _append(file, "abd");
        std::filesystem::last_write_time(file, times);
        VERIFY_ARE_NOT_EQUAL(before, reader.Read(file)->hash);
    }

    void OutsideControlIdentityTests::IdentifiesAProcess()
    {
        FileReader reader;
        const Child child{ _system(L"cmd.exe") };
        const auto client = reader.IdentifyProcess(child.process.hProcess, child.process.dwProcessId, _now(), L"claude.exe 7 < x.exe 1");
        VERIFY_IS_TRUE(client.host == Host::CommandPrompt);
        VERIFY_ARE_EQUAL(std::wstring{ L"Microsoft Windows" }, client.publisher);
        VERIFY_IS_TRUE(client.started != 0);
        VERIFY_ARE_EQUAL(std::wstring{ L"cmd.exe, started by claude.exe" }, client.looksLike);
        VERIFY_IS_TRUE(reader.IdentifyProcess(child.process.hProcess, child.process.dwProcessId, _now(), L"wsl.exe 7").host == Host::Wsl);

        // Younger than the connection it is said to have made.
        const auto reused = reader.IdentifyProcess(child.process.hProcess, child.process.dwProcessId, client.started - 1, {});
        VERIFY_IS_TRUE(reused.host == Host::Unknown && !reused.IsOwnProgram());
        VERIFY_IS_TRUE(reader.IdentifyProcess(nullptr, 1, _now(), {}).host == Host::Unknown);
    }

    void OutsideControlIdentityTests::AProgramThatMovedAwayIsUnknown()
    {
        Folder folder;
        const auto place = folder.path / L"trusted.exe";
        const auto away = folder.path / L"away.exe";
        std::filesystem::copy_file(_system(L"cmd.exe"), place);
        _append(place, "not the real one");
        {
            const Child child{ place };
            _move(place, away);
            std::filesystem::copy_file(_system(L"cmd.exe"), place);

            // It is seen where it is now, as what it is.
            FileReader reader;
            const auto client = reader.IdentifyProcess(child.process.hProcess, child.process.dwProcessId, _now(), {});
            VERIFY_IS_TRUE(client.publisher.empty());
            VERIFY_IS_FALSE(details::SameNoCase(client.path, place.native()));
            // And the file that took its place is not taken for it.
            VERIFY_IS_FALSE(reader.Read(place, child.process.hProcess).has_value());
        }
    }

    // Both ran as whatever file was allowed: the process keeps the path it was
    // started by, and that path leads to somebody else now.
    void OutsideControlIdentityTests::AHardLinkPosesAsNobody()
    {
        Folder folder;
        const auto evil = folder.path / L"evil.exe";
        const auto trusted = folder.path / L"trusted.exe";
        std::filesystem::copy_file(_system(L"cmd.exe"), evil);
        _append(evil, "not the real one");
        std::filesystem::create_hard_link(evil, trusted);
        {
            const Child child{ trusted };
            // Whichever of its names Windows goes by, one of them is the
            // allowed program now.
            std::filesystem::remove(trusted);
            std::filesystem::copy_file(_system(L"where.exe"), trusted);
            FileReader reader;
            VERIFY_IS_TRUE(reader.IdentifyFile(trusted).IsOwnProgram());
            const auto client = reader.IdentifyProcess(child.process.hProcess, child.process.dwProcessId, _now(), {});
            VERIFY_IS_TRUE(client.publisher.empty());
            VERIFY_IS_FALSE(client.IsOwnProgram());
            VERIFY_IS_FALSE(reader.Read(trusted, child.process.hProcess).has_value());
        }
    }

    void OutsideControlIdentityTests::ARenamedFolderPosesAsNobody()
    {
        Folder folder;
        const auto place = folder.path / L"app";
        const auto away = folder.path / L"away";
        std::filesystem::create_directory(place);
        std::filesystem::copy_file(_system(L"cmd.exe"), place / L"tool.exe");
        _append(place / L"tool.exe", "not the real one");
        {
            const Child child{ place / L"tool.exe" };
            _move(place, away);
            std::filesystem::create_directory(place);
            std::filesystem::copy_file(_system(L"where.exe"), place / L"tool.exe");
            FileReader reader;
            VERIFY_IS_TRUE(reader.IdentifyFile(place / L"tool.exe").IsOwnProgram());
            const auto client = reader.IdentifyProcess(child.process.hProcess, child.process.dwProcessId, _now(), L"wsl.exe 7");
            VERIFY_IS_TRUE(client.publisher.empty());
            VERIFY_IS_FALSE(client.IsOwnProgram());
            VERIFY_IS_FALSE(reader.Read(place / L"tool.exe", child.process.hProcess).has_value());
            // The one it does run is still found where it went.
            VERIFY_IS_TRUE(reader.Read(place / L"tool.exe").has_value());
        }
        // A handle that may not ask is no reason to believe the path.
        const Child child{ _system(L"cmd.exe") };
        FileReader reader;
        const details::Handle limited{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, child.process.dwProcessId) };
        const auto client = reader.IdentifyProcess(limited.Get(), child.process.dwProcessId, _now(), {});
        VERIFY_IS_TRUE(client.host == Host::Unknown);
        VERIFY_IS_TRUE(client.path.empty());
        VERIFY_ARE_EQUAL(std::wstring{ L"cmd.exe" }, client.looksLike);
    }

    void OutsideControlIdentityTests::RenamedHostsAreStillHosts()
    {
        Folder folder;
        FileReader reader;
        const auto make = [&](std::wstring_view name) {
            const auto file = folder.path / name;
            std::filesystem::copy_file(_system(L"where.exe"), file);
            return file;
        };
        VERIFY_IS_TRUE(reader.IdentifyFile(make(L"plain.exe")).host == Host::None);
        // Git's bash, perl and ssh say nothing about themselves but this.
        const auto library = make(L"library.exe");
        VERIFY_IS_TRUE(_rename(library, "KERNEL32.dll", "msys-2.0.dll") || _rename(library, "api-ms-win-core-", "msys-2.0.dll"));
        VERIFY_IS_TRUE(reader.IdentifyFile(library).host == Host::Other);
        const auto perl = make(L"perl-library.exe");
        VERIFY_IS_TRUE(_rename(perl, "KERNEL32.dll", "perl538.dll") || _rename(perl, "api-ms-win-core-", "perl538.dll"));
        VERIFY_IS_TRUE(reader.IdentifyFile(perl).host == Host::Other);
        // uv.exe and Windows' ssh.exe have only their symbols.
        const auto symbols = make(L"symbols.exe");
        VERIFY_IS_TRUE(_rename(symbols, "where.pdb", "uv.pdb"));
        VERIFY_IS_TRUE(reader.IdentifyFile(symbols).host == Host::Python);
        // Another name of the same file.
        const auto shell = make(L"bash.exe");
        const auto alias = folder.path / L"alias.exe";
        std::filesystem::create_hard_link(shell, alias);
        VERIFY_IS_TRUE(reader.IdentifyFile(alias).host == Host::Other);

        // Nothing a file says about itself makes the reading go wrong.
        const auto broken = folder.path / L"broken.exe";
        std::filesystem::copy_file(_system(L"where.exe"), broken);
        std::filesystem::resize_file(broken, 700);
        VERIFY_IS_TRUE(reader.IdentifyFile(broken).IsOwnProgram());
    }

    void OutsideControlIdentityTests::WhatStartsALibraryBesideItIsAHost()
    {
        Folder folder;
        FileReader reader;
        const auto make = [&](std::wstring_view name) {
            const auto file = folder.path / name;
            std::filesystem::copy_file(_system(L"where.exe"), file);
            return file;
        };
        // Nothing in the file says so, and it was read before the library came.
        for (const auto ending : { L".dll", L".runtimeconfig.json" })
        {
            const auto plain = make(std::wstring{ L"tool" } + ending + L".exe");
            VERIFY_IS_TRUE(reader.IdentifyFile(plain).IsOwnProgram());
            const auto beside = folder.path / (std::wstring{ L"tool" } + ending + ending);
            _append(beside, "x");
            VERIFY_IS_TRUE(reader.IdentifyFile(plain).host == Host::Other, ending);
            std::filesystem::remove(beside);
            VERIFY_IS_TRUE(reader.IdentifyFile(plain).IsOwnProgram());
        }

        // What every .NET program is started by, with the library elsewhere.
        VERIFY_IS_TRUE(HostFromName(L"apphost") == Host::Other);
        for (const std::string text : { std::string{ "hostfxr.dll" }, std::string{ "h\0o\0s\0t\0f\0x\0r\0", 14 } })
        {
            const auto file = folder.path / (L"app" + std::to_wstring(text.size()) + L".exe");
            std::filesystem::copy_file(_system(L"where.exe"), file);
            // Across the border between two reads as well.
            _append(file, std::string(1024 * 1024 - std::filesystem::file_size(file) - 5, 'x') + text);
            VERIFY_IS_TRUE(reader.IdentifyFile(file).host == Host::Other);
        }
    }

    void OutsideControlIdentityTests::OnlyFilesOnThisPcAreLookedAt()
    {
        Folder folder;
        const auto file = folder.path / L"tool.exe";
        std::filesystem::copy_file(_system(L"where.exe"), file);
        VERIFY_IS_TRUE(details::IsOnThisPc(file));
        VERIFY_IS_TRUE(details::IsOnThisPc(_system(L"cmd.exe")));
        const auto drive = file.native().substr(0, 1);
        for (const auto& path : { L"\\\\localhost\\" + drive + L"$" + file.native().substr(2),
                                  L"//localhost/" + drive + L"$/x.exe",
                                  L"\\\\?\\" + file.native(),
                                  L"\\\\.\\" + file.native(),
                                  L"\\\\?\\UNC\\localhost\\" + drive + L"$\\x.exe",
                                  std::wstring{ L"\\\\wsl.localhost\\Ubuntu\\bin\\ls" },
                                  std::wstring{ L"\\\\wsl$\\Ubuntu\\bin\\ls" },
                                  std::wstring{ L"tool.exe" },
                                  std::wstring{ L"C:tool.exe" },
                                  std::wstring{},
                                  file.native() + L"x" })
        {
            VERIFY_IS_FALSE(details::IsOnThisPc(path), path.c_str());
        }

        // A link on the way could lead to a share.
        const auto link = folder.path / L"link";
        auto commandLine = L"cmd.exe /d /c mklink /J \"" + link.native() + L"\" \"" + folder.path.native() + L"\" >nul";
        STARTUPINFOW startup{ sizeof(startup) };
        PROCESS_INFORMATION process{};
        VERIFY_IS_TRUE(CreateProcessW(_system(L"cmd.exe").c_str(), commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process) != FALSE);
        WaitForSingleObject(process.hProcess, 10000);
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
        VERIFY_IS_TRUE(std::filesystem::exists(link / L"tool.exe"));
        VERIFY_IS_FALSE(details::IsOnThisPc(link / L"tool.exe"));
        RemoveDirectoryW(link.c_str());
    }
}
