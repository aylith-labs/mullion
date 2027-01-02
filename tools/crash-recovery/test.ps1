# What a crash of Mullion costs, for real: nothing that runs in a profile with "keepRunning", and
# no window. Mullion is made to crash from outside (Crash.cs), and there is nothing in it for that.
# It opens windows, so it runs on a GitHub runner (.github/workflows/crash-recovery.yml) and
# nowhere else.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')

$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true')
{
    throw 'This opens windows and makes them crash. It only runs on a GitHub runner.'
}

[void](New-Item -ItemType Directory -Force $Results, "$Copy\settings")
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Crash.cs")
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\..\input-check\Input.cs")

$exe = "$Copy\mullion.exe"
$settings = "$Copy\settings"
$failed = 0

function Test-That([string]$What, [bool]$Ok)
{
    '{0} {1}' -f ($Ok ? 'ok  ' : 'FAIL'), $What | Out-Host
    if (-not $Ok) { $script:failed++ }
}

function Save-Screen([string]$Name)
{
    $size = [Windows.Forms.SystemInformation]::VirtualScreen.Size
    $image = [Drawing.Bitmap]::new($size.Width, $size.Height)
    $graphics = [Drawing.Graphics]::FromImage($image)
    $graphics.CopyFromScreen(0, 0, 0, 0, $size)
    $image.Save("$Results\$Name.png")
    $graphics.Dispose()
    $image.Dispose()
}

# The last thing $Look gives, as soon as it is something, or nothing after $Seconds.
function Wait-For([int]$Seconds, [scriptblock]$Look)
{
    $end = (Get-Date).AddSeconds($Seconds)
    do
    {
        $result = try { & $Look } catch { $null }
        if ($result) { return $result }
        Start-Sleep -Milliseconds 300
    } while ((Get-Date) -lt $end)
}

function Send-Request([int]$To, [hashtable]$Request)
{
    $pipe = [IO.Pipes.NamedPipeClientStream]::new('.', "wt-control-$To", [IO.Pipes.PipeDirection]::InOut)
    try
    {
        $pipe.Connect(5000)
        $line = ($Request + @{ reason = 'testing what a crash costs'; caller = "crash-recovery test.ps1 (pid $PID)" }) | ConvertTo-Json -Compress -Depth 9
        $bytes = [Text.Encoding]::UTF8.GetBytes("$line`n")
        $pipe.Write($bytes, 0, $bytes.Length)
        $answer = [IO.StreamReader]::new($pipe).ReadLine() | ConvertFrom-Json
        if (-not $answer.ok) { throw "$line : $($answer | ConvertTo-Json -Compress)" }
        $answer
    }
    finally
    {
        $pipe.Dispose()
    }
}

function Get-Mullion { @(Get-CimInstance Win32_Process -Filter "Name='mullion.exe'" | Where-Object { $_.ExecutablePath -eq $exe }) }
function Get-Pane([int]$Of) { @((Send-Request $Of @{ op = 'list-panes' }).panes) }
function Get-Text([int]$Of, [string]$Session, [int]$Lines)
{
    $pane = Get-Pane $Of | Where-Object session -eq $Session
    (Send-Request $Of ($Lines ? @{ op = 'capture-pane'; pane = $pane.id; lines = $Lines } : @{ op = 'capture-pane'; pane = $pane.id })).text
}
function Send-Text([int]$To, [string]$Session, [string[]]$Text)
{
    $pane = Get-Pane $To | Where-Object session -eq $Session
    foreach ($part in $Text) { [void](Send-Request $To @{ op = 'send-input'; pane = $pane.id; text = $part }); Start-Sleep -Milliseconds 200 }
}
function Invoke-Action([int]$To, [string]$Session, [string]$Contains, $Action)
{
    [void](Send-Request $To @{ op = 'run-action'; session = $Session; requireContains = $Contains; action = $Action })
}
function Test-Running([int]$Id) { $null -ne (Get-Process -Id $Id -ErrorAction SilentlyContinue) }
function Get-Record
{
    $record = @{}
    Get-Content "$settings\last-run.txt" -ErrorAction SilentlyContinue | ForEach-Object { $name, $value = $_ -split '=', 2; $record[$name] = $value }
    $record
}

# Everything with a name in the windows of a process. Windows PowerShell, because the newer one
# doesn't come with this.
function Get-Names([int]$Of)
{
    $script = @"
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
`$of = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::ProcessIdProperty), $Of
foreach (`$window in [Windows.Automation.AutomationElement]::RootElement.FindAll('Children', `$of)) {
  `$window.Current.Name
  foreach (`$element in `$window.FindAll('Descendants', [Windows.Automation.Condition]::TrueCondition)) { `$element.Current.Name }
}
"@
    @(powershell.exe -NoProfile -EncodedCommand ([Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($script))) 2>$null | Where-Object { $_ })
}

# How long after its start a process had something with this name in a window, in seconds.
function Measure-Start([int]$Of, [string]$Name)
{
    $script = @"
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
`$of = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::ProcessIdProperty), $Of
`$name = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty), '$Name'
`$process = Get-Process -Id $Of
for (`$i = 0; `$i -lt 300; `$i++) {
  `$window = [Windows.Automation.AutomationElement]::RootElement.FindFirst('Children', `$of)
  if (`$window -and `$window.FindFirst('Descendants', `$name)) { [int]((Get-Date) - `$process.StartTime).TotalMilliseconds; break }
  Start-Sleep -Milliseconds 50
}
"@
    [int](powershell.exe -NoProfile -EncodedCommand ([Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($script))) 2>$null) / 1000
}

function Get-Megabytes([int]$Of) { [int]((Get-Process -Id $Of).PrivateMemorySize64 / 1MB) }

function Invoke-Crash([int]$Id)
{
    $process = Get-Process -Id $Id
    [void]$process.Handle
    [TestCrash]::Crash($Id)
    if (-not $process.WaitForExit(60000)) { throw "process $Id did not end" }
    $code = '{0:x8}' -f $process.ExitCode
    "     process $Id has crashed with $code" | Out-Host
}

# The one that comes after process $Id, by itself.
function Wait-Again([int]$Id, [int]$Seconds = 30)
{
    $next = Wait-For $Seconds { Get-Mullion | Where-Object { $_.ProcessId -ne $Id -and $_.CommandLine -notlike '*--settings-only*' } }
    if ($next) { [int]$next[0].ProcessId } else { 0 }
}

# The numbers of a program that counts. There must be all of them, and none twice.
function Test-Ticks([string]$Text, [int]$Since)
{
    $ticks = @([regex]::Matches($Text, '(?m)^tick (\d+)$') | ForEach-Object { [int]$_.Groups[1].Value })
    $bad = @(for ($i = 1; $i -lt $ticks.Count; $i++) { if ($ticks[$i] -ne $ticks[$i - 1] + 1) { "$($ticks[$i - 1]) > $($ticks[$i])" } })
    "     ticks $($ticks[0]) to $($ticks[-1]), $($ticks.Count) of them; not in order: $($bad -join ', ')" | Out-Host
    $ticks.Count -gt 5 -and -not $bad -and $ticks[-1] -gt $Since
}

@'
$e = [char]27
'before the full screen'
[Console]::Write("$e]2;Full$e\$e[?1049h$e[2J$e[3;5H$e[1;32mFull screen$e[m$e[?25l")
while ($true)
{
    $key = [Console]::ReadKey($true).KeyChar
    if ($key -eq 'q') { break }
    [Console]::Write("$e[5;5Hkey: $key")
}
[Console]::Write("$e[?25h$e[?1049l")
'after the full screen'
Start-Sleep 3600
'@ | Set-Content "$Copy\full.ps1" -Encoding utf8
@'
for ($i = 0; ; $i++) { "tick $i"; Start-Sleep -Milliseconds 500 }
'@ | Set-Content "$Copy\ticks.ps1" -Encoding utf8

$ids = @{ ticks = '{11111111-1111-4111-8111-111111111111}'; full = '{22222222-2222-4222-8222-222222222222}'; cmd = '{33333333-3333-4333-8333-333333333333}'; plain = '{44444444-4444-4444-8444-444444444444}' }
$script = 'powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File'
@{
    defaultProfile = $ids.plain
    firstWindowPreference = 'persistedLayoutAndContent'
    bufferPersistIntervalSeconds = 5
    'warning.confirmOnClose' = 'never'
    'experimental.controlPipeAsks' = $false
    initialPosition = '10,10'
    initialCols = 120
    initialRows = 40
    profiles = @{ list = @(
            @{ guid = $ids.ticks; name = 'Ticks'; keepRunning = $true; commandline = "$script `"$Copy\ticks.ps1`"" }
            @{ guid = $ids.full; name = 'Full'; keepRunning = $true; commandline = "$script `"$Copy\full.ps1`"" }
            @{ guid = $ids.cmd; name = 'Kept'; keepRunning = $true; commandline = 'cmd.exe /k prompt $G' }
            @{ guid = $ids.plain; name = 'Plain'; commandline = 'cmd.exe /k prompt $G' }
        )
    }
} | ConvertTo-Json -Depth 9 | Set-Content "$settings\settings.json" -Encoding utf8
@{ persistedWindowLayouts = @(@{ tabLayout = @(
                @{ action = 'newTab'; profile = $ids.ticks }
                @{ action = 'splitPane'; split = 'right'; size = 0.5; profile = $ids.full }
                @{ action = 'splitPane'; split = 'down'; size = 0.5; profile = $ids.cmd }
                @{ action = 'newTab'; profile = $ids.plain }
            )
        })
} | ConvertTo-Json -Depth 9 | Set-Content "$settings\state.json" -Encoding utf8
@{ firstStartDone = $true; may = @{ act = 'allow'; front = 'allow'; see = 'allow'; type = 'allow' }; noAnswerSeconds = 60; notInFront = 'flash'; programs = @(); version = 1 } |
    ConvertTo-Json -Depth 5 | Set-Content "$settings\outside-control.json" -Encoding utf8

try
{
    '--- a crash'
    $first = [TestInput]::StartPlain($exe, $Copy)
    $panes = Wait-For 60 { $all = Get-Pane $first; if ($all.Count -eq 4 -and @($all | Where-Object alive).Count -eq 4) { $all } }
    Test-That 'four panes run' ($null -ne $panes)
    $of = @{}
    foreach ($pane in $panes)
    {
        $line = (Get-CimInstance Win32_Process -Filter "ProcessId=$($pane.pid)").CommandLine
        $name = $line -match 'ticks\.ps1' ? 'ticks' : $line -match 'full\.ps1' ? 'full' : $pane.tab -eq 0 ? 'cmd' : 'plain'
        $of[$name] = $pane
    }
    "     $(($of.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value.pid)" }) -join ', ')"
    [void](Wait-For 20 { (Get-Text $first $of.full.session) -match 'Full screen' })
    Send-Text $first $of.cmd.session 'echo before-the-crash', "`r"
    Send-Text $first $of.full.session 'a'
    Start-Sleep 14
    Test-That 'the full screen program reads keys' ((Get-Text $first $of.full.session) -match 'key: a')
    $text = Get-Text $first $of.ticks.session
    $before = [int][regex]::Matches($text, 'tick (\d+)')[-1].Groups[1].Value
    Save-Screen '1-before'
    Copy-Item "$settings\state.json" "$Results\1-state.json"

    Invoke-Crash $first
    $second = Wait-Again $first
    Test-That 'Mullion starts again by itself' ($second -ne 0)
    if (-not $second) { throw 'nothing to look at' }
    $panes = Wait-For 60 { $all = Get-Pane $second; if ($all.Count -eq 4) { $all } }
    Test-That 'all four panes are back' ($null -ne $panes)
    foreach ($name in 'ticks', 'full', 'cmd')
    {
        $now = $panes | Where-Object session -eq $of[$name].session
        Test-That "the program of '$name' is the same process as before" ($now -and (Test-Running $of[$name].pid) -and (Wait-For 10 { (Get-Pane $second | Where-Object session -eq $of[$name].session).pid -eq $of[$name].pid }))
    }
    Start-Sleep 4
    Save-Screen '2-after'
    $text = Get-Text $second $of.ticks.session 200
    Set-Content "$Results\2-ticks.txt" $text
    Test-That 'the one that counts has gone on, with nothing missing and nothing twice' (Test-Ticks $text ($before + 5))
    $text = Get-Text $second $of.cmd.session 200
    Set-Content "$Results\2-cmd.txt" $text
    Test-That 'the text from before is there once' ([regex]::Matches($text, '(?m)^before-the-crash').Count -eq 1)
    Send-Text $second $of.cmd.session 'echo after-the-crash', "`r"
    Test-That 'and it takes commands' ($null -ne (Wait-For 10 { (Get-Text $second $of.cmd.session) -match '(?m)^after-the-crash' }))
    $text = Get-Text $second $of.full.session
    Set-Content "$Results\2-full.txt" $text
    Test-That 'the full screen is there' ($text -match '(?m)^    Full screen' -and $text -match 'key: a' -and $text -notmatch 'before the full screen')
    Send-Text $second $of.full.session 'b'
    Test-That 'and reads keys' ($null -ne (Wait-For 10 { (Get-Text $second $of.full.session) -match 'key: b' }))

    $names = Get-Names $second
    Test-That 'there is a note' ($names -contains 'Mullion crashed' -and @($names -match 'Your windows are back').Count -gt 0)
    $crash = Wait-For 10 { Get-Content "$settings\activity.jsonl" | ConvertFrom-Json | Where-Object kind -eq 'appCrash' }
    "     $($crash | ConvertTo-Json -Compress)"
    Test-That 'the activity log has the crash, with the build and the dump' ($crash -and $crash.pid -eq $first -and $crash.reason -match 'exception 0x' -and $crash.reason -match 'build \w+' -and $crash.reason -match '\.dmp')

    '--- once more within a minute'
    Invoke-Crash $second
    Test-That 'this time it does not start again' ((Wait-Again $second 15) -eq 0)
    Test-That 'and the programs still run' ((Test-Running $of.ticks.pid) -and (Test-Running $of.full.pid) -and (Test-Running $of.cmd.pid))
    $third = [TestInput]::StartPlain($exe, $Copy)
    $panes = Wait-For 60 { $all = Get-Pane $third; if ($all.Count -eq 4) { $all } }
    Test-That 'a start by hand brings them back' ($null -ne (Wait-For 15 { $all = Get-Pane $third; $all.pid -contains $of.ticks.pid -and $all.pid -contains $of.full.pid -and $all.pid -contains $of.cmd.pid }))
    Start-Sleep 3
    Save-Screen '3-by-hand'
    $text = Get-Text $third $of.ticks.session 400
    Set-Content "$Results\3-ticks.txt" $text
    Test-That 'it has still counted without a gap' (Test-Ticks $text $before)

    '--- the Settings'
    Start-Sleep 60
    $memory = Get-Megabytes $third
    Invoke-Action $third $of.cmd.session 'after-the-crash' @{ action = 'openSettings'; target = 'settingsUI' }
    Test-That 'they open in a tab' ($null -ne (Wait-For 30 { (Get-Names $third) -contains 'Startup' }))
    Start-Sleep 6
    Save-Screen '4-settings-tab'
    "     in a tab they take $((Get-Megabytes $third) - $memory) MB more"
    Test-That 'the record says that they are in front' ((Get-Record).settings -eq '1')
    Invoke-Crash $third
    $fourth = Wait-Again $third
    Test-That 'Mullion starts again by itself' ($fourth -ne 0)
    if (-not $fourth) { throw 'nothing to look at' }
    Test-That 'with the programs' ($null -ne (Wait-For 30 { $all = Get-Pane $fourth; $all.pid -contains $of.ticks.pid -and $all.pid -contains $of.full.pid -and $all.pid -contains $of.cmd.pid }))
    Start-Sleep 3
    Save-Screen '5-after-settings'
    $names = Get-Names $fourth
    Test-That 'without the Settings, and the note says so' ($names -notcontains 'Startup' -and @($names -match 'Settings caused it').Count -gt 0)
    Invoke-Action $fourth $of.cmd.session 'after-the-crash' @{ action = 'openSettings'; target = 'settingsUI' }
    $apart = Wait-For 20 { Get-Mullion | Where-Object CommandLine -like '*--settings-only*' }
    Test-That 'now they open in a process of their own' ($null -ne $apart)
    $seconds = Measure-Start $apart.ProcessId 'Startup'
    Test-That 'which shows them' ($seconds -gt 0)
    Start-Sleep 5
    "     it shows them after $seconds s, and takes $(Get-Megabytes $apart.ProcessId) MB"
    Save-Screen '6-settings-apart'
    $state = Get-Content "$settings\state.json" -Raw | ConvertFrom-Json
    Test-That 'and leaves the saved windows alone' (@($state.persistedWindowLayouts.tabLayout).Count -ge 4)
    Invoke-Crash $apart.ProcessId
    Start-Sleep 5
    Test-That 'a crash of it ends nothing else' ((Test-Running $fourth) -and (Get-Pane $fourth).pid -contains $of.cmd.pid -and -not (Get-Mullion | Where-Object CommandLine -like '*--settings-only*'))
    Test-That 'and is in the activity log' ($null -ne (Wait-For 10 { Get-Content "$settings\activity.jsonl" | ConvertFrom-Json | Where-Object { $_.kind -eq 'appCrash' -and $_.pid -eq $apart.ProcessId } }))

    '--- closing'
    Invoke-Action $fourth $of.ticks.session 'tick' 'closePane'
    Test-That 'a closed pane ends its program' ($null -ne (Wait-For 15 { -not (Test-Running $of.ticks.pid) }))
    $process = Get-Process -Id $fourth
    [void]$process.Handle
    [void]$process.CloseMainWindow()
    Test-That 'Mullion closes' ($process.WaitForExit(20000) -and $process.ExitCode -eq 0)
    Test-That 'the others go on, as they did before' ((Test-Running $of.full.pid) -and (Test-Running $of.cmd.pid))
    Test-That 'and it does not start again' ((Wait-Again $fourth 10) -eq 0)
    $fifth = [TestInput]::StartPlain($exe, $Copy)
    Test-That 'the next start has them' ($null -ne (Wait-For 60 { $all = Get-Pane $fifth; $all.pid -contains $of.full.pid -and $all.pid -contains $of.cmd.pid }))
    Start-Sleep 3
    Save-Screen '7-after-closing'
    Test-That 'and nothing to say' ((Get-Names $fifth) -notcontains 'Mullion crashed')
    Send-Text $fifth $of.full.session 'q'
    Test-That 'what was on the screen before the full screen program is still below it' ($null -ne (Wait-For 10 { $text = Get-Text $fifth $of.full.session; $text -match 'before the full screen' -and $text -match 'after the full screen' -and $text -notmatch 'key: b' }))
}
catch
{
    Test-That "$_ $($_.ScriptStackTrace)" $false
    Save-Screen 'error'
}
finally
{
    foreach ($file in 'activity.jsonl', 'last-run.txt', 'state.json') { Copy-Item "$settings\$file" $Results -ErrorAction SilentlyContinue }
    Get-CimInstance Win32_Process | Where-Object { $_.Name -in 'mullion.exe', 'mullion-keeper.exe', 'OpenConsole.exe', 'cmd.exe', 'powershell.exe' } |
        Select-Object ProcessId, ParentProcessId, Name, CommandLine | Format-Table -AutoSize -Wrap | Out-String -Width 220 | Set-Content "$Results\processes.txt"
}
"$failed failed"
exit $failed
