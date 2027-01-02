# The same as in test.ps1, in short, for the program as a package. That's how it is installed, and a
# package is started in another way than a program in a folder. Only on a GitHub runner, like the
# others: common.ps1 refuses everywhere else.
param([string]$Payload = 'C:\payload\test-staged', [string]$Results = 'C:\results', [string]$Package = 'WindowsTerminalTest_8wekyb3d8bbwe', [string]$Xaml = "$env:TEMP\mullion-xaml-2.8.4\tools\AppX\x64\Release\Microsoft.UI.Xaml.2.8.appx")
. "$PSScriptRoot\common.ps1" -Copy $Payload -Results $Results
Add-Type -Namespace Test -Name Package -MemberDefinition @'
[DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern int GetPackageFamilyName(IntPtr process, ref int length, System.Text.StringBuilder name);
public static string Of(IntPtr process) { var length = 200; var name = new System.Text.StringBuilder(length); return GetPackageFamilyName(process, ref length, name) == 0 ? name.ToString() : ""; }
'@

[void](New-Item -Force 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock')
Set-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' AllowDevelopmentWithoutDevLicense 1 -Type DWord
$runtime = "$env:TEMP\vclibs.appx"
Invoke-WebRequest 'https://aka.ms/Microsoft.VCLibs.x64.14.00.Desktop.appx' -OutFile $runtime
powershell.exe -NoProfile -Command "`$ErrorActionPreference = 'Continue'; Add-AppxPackage '$runtime'; Add-AppxPackage '$Xaml'; Add-AppxPackage -Register '$Payload\AppxManifest.xml'; Get-AppxPackage WindowsTerminalTest | Format-List Name, Version, InstallLocation"

$settings = "$env:LOCALAPPDATA\Packages\$Package\LocalState"
$activity = "$settings\activity.jsonl"
[void](New-Item -ItemType Directory -Force $settings)
Copy-Item "$Payload\settings\outside-control.json" $settings
Remove-Item "$Payload\settings" -Recurse -Force
$guid = '{11111111-1111-4111-8111-111111111111}'
@{
    defaultProfile = $guid
    firstWindowPreference = 'defaultProfile'
    'warning.confirmOnClose' = 'never'
    'experimental.controlPipeAsks' = $false
    initialCols = 90
    initialRows = 24
    profiles = @{ list = @(@{ guid = $guid; name = 'Prompt'; commandline = 'cmd.exe /k prompt $G' }) }
} | ConvertTo-Json -Depth 9 | Set-Content "$settings\settings.json" -Encoding utf8

# The keeper runs from a copy beside the settings. test.ps1 can have left one of its own.
function Get-Keeper { @(Get-CimInstance Win32_Process -Filter "Name='mullion-keeper.exe'" | Where-Object { $_.ExecutablePath -like "$settings\*" }) }

try
{
    [void][TestInput]::StartPlain("$env:LOCALAPPDATA\Microsoft\WindowsApps\mult.exe", $env:USERPROFILE)
    $first = Wait-For 60 { (Get-Mullion)[0].ProcessId }
    $pane = Wait-For 60 { Get-Pane $first | Where-Object alive }
    Test-That 'it starts' ($null -ne $pane)
    "     as package '$([Test.Package]::Of((Get-Process -Id $first).Handle))'"
    Send-Text $first $pane.session 'echo before-the-crash', "`r"
    $apart = Wait-For 30 { (Get-SettingsProcess)[0].ProcessId }
    Test-That 'the process of the Settings waits' ($null -ne $apart)
    Test-That 'in the same package' ([Test.Package]::Of((Get-Process -Id $apart).Handle) -eq $Package)
    Start-Sleep 6
    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $first)[0].Handle)
    Start-Sleep 1
    $opened = [TestWatch]::OpenSettings(20000)
    '     the window is there after {0:n0} ms, and the first page after {1:n0} ms' -f $opened[0], $opened[1]
    Test-That 'and is shown' ([int]$opened[2] -eq $apart)
    Start-Sleep 2
    Save-Screen 'packaged-1'
    Test-That 'there is a keeper' ((Get-Keeper).Count -eq 1)
    Start-Sleep 5

    Invoke-Crash $first
    $second = Wait-Again $first
    Test-That 'Mullion starts again by itself' ($second -ne 0)
    if (-not $second) { throw 'nothing to look at' }
    Test-That 'as the same package' ([Test.Package]::Of((Get-Process -Id $second).Handle) -eq $Package)
    Test-That 'with the program from before' ($null -ne (Wait-For 30 { (Get-Pane $second).pid -contains $pane.pid }))
    Start-Sleep 3
    Save-Screen 'packaged-2'
    Test-That 'and what it printed' ((Get-Text $second $pane.session 100) -match '(?m)^before-the-crash')
    Test-That 'the Settings are as they were' ((Test-Running $apart) -and (Get-Window $apart).Count -eq 1)
    $crash = Wait-For 10 { Get-Activity 'appCrash' | Where-Object pid -eq $first }
    "     $($crash.reason)"
    Test-That 'the activity log has the crash' ($crash.reason -match 'exception 0x')

    # Nothing may stay behind without a reason.
    $keeper = [int](Get-Keeper)[0].ProcessId
    $process = Get-Process -Id $second
    [void]$process.Handle
    [TestWatch]::Close((Get-Window $second)[0].Handle)
    Test-That 'it closes' ($process.WaitForExit(20000) -and $process.ExitCode -eq 0)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $left = @{ 'its program' = $pane.pid; 'the Settings' = $apart; 'the keeper' = $keeper }
    foreach ($name in $left.Keys)
    {
        $id = $left[$name]
        Test-That "and with it $name" ($null -ne (Wait-For 10 { -not (Test-Running $id) } 50))
        "     after $($clock.ElapsedMilliseconds) ms"
    }
}
catch
{
    Test-That "$_ $($_.ScriptStackTrace)" $false
    Save-Screen 'packaged-error'
}
finally
{
    foreach ($file in 'activity.jsonl', 'last-run.txt', 'state.json') { Copy-Item "$settings\$file" "$Results\packaged-$file" -ErrorAction SilentlyContinue }
    Get-CimInstance Win32_Process | Where-Object { $_.Name -in 'mullion.exe', 'mullion-keeper.exe', 'OpenConsole.exe', 'cmd.exe' } |
        Select-Object ProcessId, ParentProcessId, Name, CommandLine | Format-Table -AutoSize -Wrap | Out-String -Width 220 | Set-Content "$Results\packaged-processes.txt"
}
"$failed failed"
exit $failed
