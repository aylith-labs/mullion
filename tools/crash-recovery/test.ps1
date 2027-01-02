# What a crash of Mullion costs, for real: two windows with split panes and, in profiles without any
# special setting, programs that count, one that fills the screen, a Unix shell with a long job and
# an ordinary prompt. Mullion is made to crash from outside (Crash.cs), and there is nothing in it
# for that. Then the same for the process with the Settings.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results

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
# Each round starts programs of its own.
"i=0`nwhile true; do echo `"round `$i`" | cat; i=`$((i+1)); sleep 1; done`n" | Set-Content "$Copy\rounds.sh" -Encoding ascii -NoNewline

$script = 'powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File'
$programs = [ordered]@{
    ticks = "$script `"$Copy\ticks.ps1`""
    full = "$script `"$Copy\full.ps1`""
    prompt = 'cmd.exe /k prompt $G& rem prompt'
    plain = 'cmd.exe /k prompt $G& rem plain'
    unix = "`"$env:ProgramFiles\Git\bin\bash.exe`" `"$($Copy -replace '\\', '/')/rounds.sh`""
    kept = 'cmd.exe /k prompt $G& rem kept'
}
$marks = @{ ticks = 'ticks\.ps1'; full = 'full\.ps1'; prompt = 'rem prompt'; plain = 'rem plain'; unix = 'rounds\.sh'; kept = 'rem kept' }
$guids = @{}
$number = 0
foreach ($name in $programs.Keys) { $number++; $guids[$name] = "{$("$number" * 8)-1111-4111-8111-111111111111}" }

function Set-Settings([hashtable]$More)
{
    $all = @{
        defaultProfile = $guids.plain
        firstWindowPreference = 'persistedLayoutAndContent'
        bufferPersistIntervalSeconds = 5
        'warning.confirmOnClose' = 'never'
        'experimental.controlPipeAsks' = $false
        initialCols = 90
        initialRows = 24
        profiles = @{ list = @($programs.Keys | ForEach-Object {
                    $profile = @{ guid = $guids[$_]; name = $_; commandline = $programs[$_] }
                    if ($_ -eq 'kept') { $profile.keepRunning = $true }
                    $profile
                }) }
    }
    foreach ($name in $More.Keys) { $all[$name] = $More[$name] }
    $all | ConvertTo-Json -Depth 9 | Set-Content "$settings\settings.json" -Encoding utf8
}
Set-Settings @{}
@{ persistedWindowLayouts = @(
        @{ initialPosition = '10,10'; tabLayout = @(
                @{ action = 'newTab'; profile = $guids.ticks }
                @{ action = 'splitPane'; split = 'right'; size = 0.5; profile = $guids.full }
                @{ action = 'splitPane'; split = 'down'; size = 0.5; profile = $guids.prompt }
                @{ action = 'newTab'; profile = $guids.plain }
            )
        }
        @{ initialPosition = '140,180'; tabLayout = @(
                @{ action = 'newTab'; profile = $guids.unix }
                @{ action = 'splitPane'; split = 'right'; size = 0.4; profile = $guids.kept }
            )
        })
} | ConvertTo-Json -Depth 9 | Set-Content "$settings\state.json" -Encoding utf8

# Waits until the programs of $of are all in a pane again, or says which are not.
function Wait-Programs([int]$In, [int]$Seconds = 60)
{
    $pids = @($of.Values.pid)
    $ok = Wait-For $Seconds { $now = Get-Pane $In; @($pids | Where-Object { $now.pid -notcontains $_ }).Count -eq 0 } 100
    if (-not $ok)
    {
        $now = Get-Pane $In
        foreach ($name in $of.Keys) { if ($now.pid -notcontains $of[$name].pid) { "     missing: $name, which $((Test-Running $of[$name].pid) ? 'runs' : 'has ended')" | Out-Host } }
    }
    [bool]$ok
}
# Which programs are together in a tab.
function Get-Shape([int]$In)
{
    $tabs = Get-Pane $In | Group-Object { "$($_.window).$($_.tab)" } | ForEach-Object {
        $pids = $_.Group.pid
        @($of.Keys | Where-Object { $pids -contains $of[$_].pid } | Sort-Object) -join '+'
    }
    @($tabs | Sort-Object) -join ', '
}

try
{
    '--- a crash'
    $first = [TestInput]::StartPlain($exe, $Copy)
    $panes = Wait-For 60 { $all = Get-Pane $first; if ($all.Count -eq 6 -and @($all | Where-Object alive).Count -eq 6) { $all } }
    Test-That 'six panes run' ($null -ne $panes)
    $of = [ordered]@{}
    foreach ($name in $programs.Keys)
    {
        $of[$name] = $panes | Where-Object { (Get-CimInstance Win32_Process -Filter "ProcessId=$($_.pid)").CommandLine -match $marks[$name] }
    }
    "     $(($of.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value.pid) in $($_.Value.id)" }) -join ', ')"
    "     $($panes[0] | ConvertTo-Json -Compress)"
    [void](Wait-For 20 { (Get-Text $first $of.full.session) -match 'Full screen' })
    Send-Text $first $of.prompt.session 'echo before-the-crash', "`r"
    Send-Text $first $of.full.session 'a'
    Start-Sleep 14
    Test-That 'the full screen program reads keys' ((Get-Text $first $of.full.session) -match 'key: a')
    $ticks = Get-Count (Get-Text $first $of.ticks.session) 'tick'
    $rounds = Get-Count (Get-Text $first $of.unix.session) 'round'
    $places = @(Get-Window $first | ForEach-Object Place | Sort-Object)
    $shape = Get-Shape $first
    Test-That 'in two windows' ($places.Count -eq 2)
    Save-Screen '1-before'
    Copy-Item "$settings\state.json" "$Results\1-state.json"

    $clock = [Diagnostics.Stopwatch]::StartNew()
    Invoke-Crash $first
    $second = Wait-Again $first
    Test-That 'Mullion starts again by itself' ($second -ne 0)
    if (-not $second) { throw 'nothing to look at' }
    $started = $clock.Elapsed.TotalSeconds
    Test-That 'with every program in a pane, and each the same process as before' (Wait-Programs $second)
    [void](Wait-For 20 { (Get-Window $second).Count -eq 2 } 50)
    '     it was started after {0:n1} s, and all of it was back after {1:n1} s' -f $started, $clock.Elapsed.TotalSeconds
    Start-Sleep 4
    Save-Screen '2-after'
    $now = @(Get-Window $second | ForEach-Object Place | Sort-Object)
    "     windows at $($places -join ' and '), and now at $($now -join ' and ')"
    Test-That 'the windows are where they were' (($now -join ' ') -eq ($places -join ' '))
    Test-That 'with the same tabs and panes' ((Get-Pane $second).Count -eq 6 -and (Get-Shape $second) -eq $shape)
    $text = Get-Text $second $of.ticks.session 200
    Set-Content "$Results\2-ticks.txt" $text
    Test-That 'the one that counts has gone on, with nothing missing and nothing twice' (Test-Count $text 'tick' ($ticks + 5))
    $text = Get-Text $second $of.unix.session 200
    Set-Content "$Results\2-unix.txt" $text
    Test-That 'and so has the long job of the Unix shell' (Test-Count $text 'round' ($rounds + 2))
    $text = Get-Text $second $of.prompt.session 200
    Set-Content "$Results\2-prompt.txt" $text
    Test-That 'the text from before is there once' ([regex]::Matches($text, '(?m)^before-the-crash').Count -eq 1)
    Send-Text $second $of.prompt.session 'echo after-the-crash', "`r"
    Test-That 'and the prompt takes commands' ($null -ne (Wait-For 10 { (Get-Text $second $of.prompt.session) -match '(?m)^after-the-crash' }))
    $text = Get-Text $second $of.full.session
    Set-Content "$Results\2-full.txt" $text
    Test-That 'the full screen is there' ($text -match '(?m)^    Full screen' -and $text -match 'key: a' -and $text -notmatch 'before the full screen')
    Send-Text $second $of.full.session 'b'
    Test-That 'and reads keys' ($null -ne (Wait-For 10 { (Get-Text $second $of.full.session) -match 'key: b' }))

    $names = Get-Names $second
    Test-That 'there is one note' (@($names -eq 'Mullion crashed').Count -eq 1)
    "     $(@($names -match 'programs|windows are back') -join ' / ')"
    $crash = Wait-For 10 { Get-Activity 'appCrash' }
    "     $($crash | ConvertTo-Json -Compress)"
    Test-That 'the activity log has the crash, with the build and the dump' ($crash -and $crash.pid -eq $first -and $crash.reason -match 'exception 0x' -and $crash.reason -match 'build \w+' -and $crash.reason -match '\.dmp')

    '--- once more within a minute'
    Invoke-Crash $second
    Test-That 'this time it does not start again' ((Wait-Again $second 15) -eq 0)
    Test-That 'and the programs still run' (Test-Running $of.Values.pid)
    $third = [TestInput]::StartPlain($exe, $Copy)
    Test-That 'a start by hand brings them back' (Wait-Programs $third)
    Start-Sleep 3
    Save-Screen '3-by-hand'
    $text = Get-Text $third $of.ticks.session 400
    Set-Content "$Results\3-ticks.txt" $text
    Test-That 'it has still counted without a gap' (Test-Count $text 'tick' $ticks)

    '--- the keeper ends'
    Wait-Minute
    $keeper = [int](Get-Program mullion-keeper)[0].ProcessId
    Stop-Process -Id $keeper -Force
    $next = Wait-For 20 { Get-Program mullion-keeper | Where-Object ProcessId -ne $keeper }
    Test-That 'Mullion starts another one' ($null -ne $next)
    Test-That 'and no program notices' ((Test-Running $of.Values.pid) -and (Wait-Programs $third 5))
    Send-Text $third $of.prompt.session 'echo without-a-keeper', "`r"
    Test-That 'the prompt takes commands' ($null -ne (Wait-For 10 { (Get-Text $third $of.prompt.session) -match '(?m)^without-a-keeper' }))
    Start-Sleep 5

    '--- a crash right after a new tab, with windows that are not to be restored'
    Set-Settings @{ firstWindowPreference = 'defaultProfile' }
    Start-Sleep 5
    Invoke-Action $third $of.prompt.session 'without-a-keeper' @{ action = 'newTab'; commandline = 'cmd.exe /k prompt $G& rem young' }
    $young = Wait-For 10 { Get-Pane $third | Where-Object { $_.alive -and $of.Values.pid -notcontains $_.pid } } 50
    $of['young'] = $young
    Start-Sleep -Milliseconds 500
    Invoke-Crash $third
    $fourth = Wait-Again $third
    Test-That 'Mullion starts again by itself' ($fourth -ne 0)
    if (-not $fourth) { throw 'nothing to look at' }
    Test-That 'with everything, and the new tab as well' (Wait-Programs $fourth)
    Start-Sleep 3
    Save-Screen '4-young'
    Test-That 'and nothing else' ((Get-Pane $fourth).Count -eq 7)

    '--- the Settings'
    $apart = Wait-For 20 { Get-SettingsProcess }
    Test-That 'their process waits already' ($null -ne $apart)
    Test-That 'without a window that can be seen' ((Get-Window $apart[0].ProcessId).Count -eq 0)
    Start-Sleep 6
    "     it takes $(Get-Megabytes $apart[0].ProcessId) MB, of which $([int]((Get-Process -Id $apart[0].ProcessId).WorkingSet64 / 1MB)) MB are in memory"
    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $fourth)[0].Handle)
    Start-Sleep 1
    $opened = [TestWatch]::OpenSettings(20000)
    '     the window is there after {0:n0} ms, and the first page after {1:n0} ms' -f $opened[0], $opened[1]
    $shown = [int]$opened[2]
    Test-That 'Ctrl+, shows that one' ($shown -eq $apart[0].ProcessId)
    Test-That 'at once' ($opened[1] -ge 0 -and $opened[1] -lt 1000)
    Start-Sleep 2
    Save-Screen '5-settings'
    Test-That 'it has the keyboard' ([TestWatch]::InFront() -eq $shown)
    $names = Get-Names $shown
    Test-That 'with its pages' ($names -contains 'Startup' -and $names -contains 'Interaction')
    Test-That 'and nothing that belongs to terminals' ($names -notcontains 'New tab' -and $names -notcontains 'Control pipe activity')

    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $fourth)[0].Handle)
    Start-Sleep 1
    [TestWatch]::Keys(0x11, 0xBC)
    Test-That 'a second time brings it to the front' ($null -ne (Wait-For 5 { [TestWatch]::InFront() -eq $shown }))
    Test-That 'and opens no other' ((Get-Window $shown).Count -eq 1 -and @(Get-SettingsProcess).Count -eq 1)

    # A link from a terminal to one page.
    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $fourth)[-1].Handle)
    Start-Sleep 1
    $clicked = (Invoke-Click $fourth 'Control pipe activity' 'Button') -and (Invoke-Click $fourth 'Show all in Activity')
    Save-Screen '6-page'
    Test-That 'a button in a terminal window shows its page there' ($clicked -and $null -ne (Wait-For 10 { [TestWatch]::InFront() -eq $shown -and (Get-Names $shown) -match '^Refused \d' }))
    $place = (Get-Window $shown)[0]
    "     they are at $($place.Place)"
    Test-That 'with the title bar on the screen' ($place.Rect.Top -ge 0)

    # A change, which is not saved at first.
    Test-That 'another page' ((Invoke-Click $shown 'Interaction' 'ListItem'))
    $changed = (Invoke-Click $shown 'Its own window') -and (Invoke-Click $shown 'A tab' 'ListItem')
    Start-Sleep 1
    Save-Screen '7-changed'
    Test-That 'a change can be saved' ($changed -and (Test-Enabled $shown 'Save'))
    [TestWatch]::Close((Get-Window $shown)[0].Handle)
    Start-Sleep 2
    Test-That 'closing asks about it first' ((Get-Window $shown).Count -eq 1 -and @((Get-Names $shown) -match 'close again to discard').Count -gt 0)
    [void](Invoke-Click $shown 'Save' 'Button')
    Test-That 'it is saved' ($null -ne (Wait-For 5 { (Get-Content "$settings\settings.json" -Raw | ConvertFrom-Json).settingsUIHost -eq 'tab' }))
    Start-Sleep 2

    # The terminals go, and the Settings stay.
    Wait-Minute
    Invoke-Crash $fourth
    $fifth = Wait-Again $fourth
    Test-That 'Mullion crashes, and is back with everything' ($fifth -and (Wait-Programs $fifth))
    Start-Sleep 2
    Save-Screen '8-settings-stay'
    Test-That 'the Settings are as they were' ((Test-Running $shown) -and (Get-Window $shown).Count -eq 1)

    # They can't have that process for themselves forever: their host is a tab now.
    [TestWatch]::Close((Get-Window $shown)[0].Handle)
    Test-That 'they close' ($null -ne (Wait-For 10 { -not (Test-Running $shown) }))
    $geometry = Wait-For 5 { (Get-State)['persistedWindowGeometries']['(settings)'] }
    Test-That 'and Mullion keeps their place' ($null -ne $geometry)
    Start-Sleep 8
    Test-That 'no other one is started, now that they open in a tab' (@(Get-SettingsProcess).Count -eq 0)

    '--- the Settings in a tab'
    $memory = Get-Megabytes $fifth
    Invoke-Action $fifth $of.prompt.session 'without-a-keeper' @{ action = 'openSettings'; target = 'settingsUI' }
    Test-That 'Mullion has the change' ($null -ne (Wait-For 30 { (Get-Names $fifth) -contains 'Startup' }))
    Start-Sleep 6
    Save-Screen '9-settings-tab'
    "     in a tab they take $((Get-Megabytes $fifth) - $memory) MB more"
    Test-That 'the record says that they are in front' ((Get-Record).settings -eq '1')
    Wait-Minute
    Invoke-Crash $fifth
    $sixth = Wait-Again $fifth
    Test-That 'a crash is not theirs alone there, but the programs stay' ($sixth -and (Wait-Programs $sixth))
    Start-Sleep 3
    $now = @(Get-Window $sixth | ForEach-Object Place | Sort-Object)
    "     windows at $($now -join ' and ')"
    Test-That 'the windows are as large as before the first crash' (($now -join ' ') -eq ($places -join ' '))
    Save-Screen '10-after-settings'
    $names = Get-Names $sixth
    Test-That 'they are left out, and the note says so' ($names -notcontains 'Startup' -and @($names -match 'Settings caused it').Count -gt 0)
    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $sixth)[0].Handle)
    Start-Sleep 1
    $opened = [TestWatch]::OpenSettings(30000)
    '     without a process that waits: a window after {0:n0} ms, and the first page after {1:n0} ms' -f $opened[0], $opened[1]
    $shown = [int]$opened[2]
    Test-That 'now they open in a process of their own after all' ($shown -ne $sixth -and @(Get-SettingsProcess).ProcessId -contains $shown)
    Start-Sleep 5
    "     it takes $(Get-Megabytes $shown) MB"

    '--- the Settings crash'
    Invoke-Crash $shown
    Start-Sleep 3
    Save-Screen '11-note'
    Test-That 'nothing else ends' ((Test-Running $sixth) -and (Wait-Programs $sixth 5))
    Test-That 'a note says so' (@((Get-Names $sixth) -eq 'Settings crashed').Count -eq 1)
    $crash = Wait-For 15 { Get-Activity 'appCrash' | Where-Object pid -eq $shown }
    "     $($crash.reason)"
    Test-That 'and so does the activity log' ($crash.reason -match 'exception 0x')
    Test-That 'its button opens them again' ((Invoke-Click $sixth 'Open again' 'Button') -and ($null -ne (Wait-For 20 { @(Get-SettingsProcess | Where-Object { (Get-Window $_.ProcessId).Count }).Count })))
    $shown = [int](Get-SettingsProcess)[0].ProcessId

    '--- closing'
    Invoke-Action $sixth $of.ticks.session 'tick' 'closePane'
    Test-That 'a closed pane ends its program' ($null -ne (Wait-For 15 { -not (Test-Running $of.ticks.pid) }))
    $windows = Get-Window $sixth
    $process = Get-Process -Id $sixth
    [void]$process.Handle
    foreach ($window in $windows) { [TestWatch]::Close($window.Handle); Start-Sleep 1 }
    Test-That 'Mullion closes' ($process.WaitForExit(20000) -and $process.ExitCode -eq 0)
    $ended = @('full', 'prompt', 'plain', 'unix', 'young')
    Test-That 'that ends its programs' ($null -ne (Wait-For 15 { -not @($ended | Where-Object { Test-Running $of[$_].pid }) }))
    Test-That 'but not the one that is to go on' (Test-Running $of.kept.pid)
    Test-That 'nor the keeper that has it' (@(Get-Program mullion-keeper).Count -eq 1)
    Test-That 'and the Settings' ($null -ne (Wait-For 10 { -not (Test-Running $shown) }))
    Test-That 'and it does not start again' ((Wait-Again $sixth 10) -eq 0)
    $last = [TestInput]::StartPlain($exe, $Copy)
    $panes = Wait-For 60 { $all = Get-Pane $last; if (@($all | Where-Object alive).Count) { $all } }
    Start-Sleep 4
    Save-Screen '12-after-closing'
    Test-That 'the next start has one new tab, as its setting says' ((Get-Pane $last).Count -eq 1)
    Test-That 'and nothing to say' ((Get-Names $last) -notcontains 'Mullion crashed')

    '--- as administrator'
    Set-Settings @{}
    $high = (Start-Process $exe -PassThru).Id
    $pane = Wait-For 60 { Get-Pane $high | Where-Object alive }
    $apart = Wait-For 30 { Get-SettingsProcess | Where-Object ParentProcessId -eq $high }
    Test-That 'a window has Settings in a process of their own as well' ($pane -and $apart)
    Start-Sleep 6
    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $high)[0].Handle)
    Start-Sleep 1
    Test-That 'which Ctrl+, shows' ([int][TestWatch]::OpenSettings(20000)[2] -eq $apart[0].ProcessId)
    Invoke-Crash $high
    Test-That 'but it does not start again by itself' ($null -eq (Wait-For 15 { Get-Mullion | Where-Object ProcessId -notin $last, $high }))
}
catch
{
    Test-That "$_ $($_.ScriptStackTrace)" $false
    Save-Screen 'error'
}
finally
{
    foreach ($file in $activity, "$settings\last-run.txt", "$settings\state.json", "$settings\settings.json") { Copy-Item $file $Results -ErrorAction SilentlyContinue }
    Get-CimInstance Win32_Process | Where-Object { $_.Name -in 'mullion.exe', 'mullion-keeper.exe', 'OpenConsole.exe', 'cmd.exe', 'powershell.exe', 'bash.exe' } |
        Select-Object ProcessId, ParentProcessId, Name, CommandLine | Format-Table -AutoSize -Wrap | Out-String -Width 220 | Set-Content "$Results\processes.txt"
}
"$failed failed"
exit $failed
