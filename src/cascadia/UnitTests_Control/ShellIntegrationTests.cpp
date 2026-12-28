// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <ShellIntegration.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    // Every shell of every tab goes through this, so most of it is about what
    // has to stay as it is.
    class ShellIntegrationTests
    {
        BEGIN_TEST_CLASS(ShellIntegrationTests)
        END_TEST_CLASS()

        TEST_METHOD(KnowsPowerShell);
        TEST_METHOD(KnowsCmd);
        TEST_METHOD(KnowsWsl);
        TEST_METHOD(KnowsGitBash);
        TEST_METHOD(LeavesTheRestAlone);

        static constexpr std::wstring_view Folder{ L"C:\\Program Files\\Mullion\\ShellIntegration" };
    };

    void ShellIntegrationTests::KnowsPowerShell()
    {
        for (const std::wstring text : { L"pwsh.exe", L"\"C:\\Program Files\\PowerShell\\7\\pwsh.exe\" -NoLogo", L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\PowerShell.exe -ExecutionPolicy Bypass  " })
        {
            const auto launch = ShellIntegration::Prepare(text, Folder);
            VERIFY_IS_TRUE(launch.has_value(), text.c_str());
            const auto kept = text.substr(0, text.find_last_not_of(L' ') + 1);
            VERIFY_IS_TRUE(launch->Commandline.starts_with(kept + L" -NoExit -Command \""));
            VERIFY_ARE_EQUAL(size_t{ 1 }, launch->Environment.size());
            VERIFY_ARE_EQUAL(std::wstring{ Folder }, launch->Environment[0].second);
            VERIFY_IS_FALSE(launch->Wsl);
        }
    }

    void ShellIntegrationTests::KnowsCmd()
    {
        auto launch = ShellIntegration::Prepare(L"C:\\WINDOWS\\System32\\cmd.exe", Folder);
        VERIFY_IS_TRUE(launch.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"C:\\WINDOWS\\System32\\cmd.exe" }, launch->Commandline);
        VERIFY_ARE_EQUAL(std::wstring{ L"PROMPT" }, launch->Environment[0].first);
        VERIFY_ARE_EQUAL(std::wstring{ L"$e]133;D$e\\$e]133;A$e\\$e]9;9;$P$e\\$P$G$e]133;B$e\\" }, launch->Environment[0].second);

        launch = ShellIntegration::Prepare(L"cmd", Folder, L"$T $G");
        VERIFY_IS_TRUE(launch.has_value());
        VERIFY_IS_TRUE(launch->Environment[0].second.find(L"$T $G") != std::wstring::npos);
        VERIFY_IS_FALSE(ShellIntegration::Prepare(L"cmd", Folder, L"$e]133;A$e\\$P$G").has_value());
    }

    void ShellIntegrationTests::KnowsWsl()
    {
        for (const std::wstring text : { L"wsl.exe", L"C:\\WINDOWS\\system32\\wsl.exe -d Ubuntu", L"wsl ~ -d \"My Linux\"", L"wsl.exe --distribution-id {0a1b2c3d-0000-4000-8000-000000000000} --cd \"C:\\my app\"" })
        {
            const auto launch = ShellIntegration::Prepare(text, Folder);
            VERIFY_IS_TRUE(launch.has_value(), text.c_str());
            VERIFY_IS_TRUE(launch->Wsl);
            VERIFY_IS_TRUE(launch->Commandline.starts_with(text + L" -e /bin/sh -c \""));
        }
    }

    void ShellIntegrationTests::KnowsGitBash()
    {
        auto launch = ShellIntegration::Prepare(L"\"C:\\Program Files\\Git\\bin\\bash.exe\" -i -l", Folder);
        VERIFY_IS_TRUE(launch.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"\"C:\\Program Files\\Git\\bin\\bash.exe\" --posix -i -l" }, launch->Commandline);
        VERIFY_ARE_EQUAL(std::wstring{ L"C:/Program Files/Mullion/ShellIntegration/mullion.bash" }, launch->Environment[0].second);
        VERIFY_ARE_EQUAL(size_t{ 1 }, launch->Environment.size());

        launch = ShellIntegration::Prepare(L"D:\\git\\usr\\bin\\bash.exe", Folder, {}, L"~/.env");
        VERIFY_IS_TRUE(launch.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"D:\\git\\usr\\bin\\bash.exe --posix" }, launch->Commandline);
        VERIFY_ARE_EQUAL(std::wstring{ L"~/.env" }, launch->Environment[1].second);
    }

    void ShellIntegrationTests::LeavesTheRestAlone()
    {
        for (const auto text : {
                 L"",
                 L"   ",
                 L"pwsh.exe -NoExit -Command ls",
                 L"pwsh.exe -File a.ps1",
                 L"pwsh.exe a.ps1",
                 L"powershell -ExecutionPolicy",
                 L"cmd.exe /k \"C:\\VS\\VsDevCmd.bat\"",
                 L"wsl.exe -d Ubuntu -- htop",
                 L"wsl.exe -d Ubuntu -e bash",
                 L"wsl.exe htop",
                 L"wsl.exe -d",
                 L"bash.exe",
                 L"C:\\Windows\\System32\\bash.exe",
                 L"C:\\git\\bin\\bash.exe -c ls",
                 L"node.exe",
                 L"ssh.exe demo-host",
             })
        {
            VERIFY_IS_FALSE(ShellIntegration::Prepare(text, Folder).has_value(), text);
        }
    }
}
