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

    private:
        struct Folder
        {
            Folder() :
                path{ std::filesystem::temp_directory_path() / (L"outside-control-id-" + std::to_wstring(GetCurrentProcessId())) }
            {
                std::filesystem::remove_all(path);
                std::filesystem::create_directories(path);
                path = std::filesystem::canonical(path);
            }
            ~Folder()
            {
                std::error_code ignored;
                std::filesystem::remove_all(path, ignored);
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
            std::filesystem::rename(place, away);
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
}
