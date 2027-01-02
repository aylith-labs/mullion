# What it costs that programs can outlive a crash: the same things with this build and with another
# one, by turns, because no two minutes on a runner are alike.
param([string]$Copy = 'C:\MullionTest', [string]$Other = 'C:\MullionOther', [string]$Results = 'C:\results', [int]$Rounds = 4)
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results

# Opens 8 panes, one after another, and looks at one of them.
@'
param($Out)
# What a program sees of a terminal: how long it takes to print a lot...
$text = [Text.StringBuilder]::new()
for ($i = 0; $i -lt 4000; $i++) { [void]$text.Append("$([char]27)[3$($i % 8)m$i The quick brown fox jumps over the lazy dog, and then once more.`r`n") }
$stream = [Console]::OpenStandardOutput()
$bytes = [Text.Encoding]::UTF8.GetBytes($text.ToString())
$clock = [Diagnostics.Stopwatch]::StartNew()
for ($i = 0; $i -lt 60; $i++) { $stream.Write($bytes, 0, $bytes.Length) }
$stream.Flush()
$seconds = $clock.Elapsed.TotalSeconds
Set-Content $Out ([Math]::Round(60 * $bytes.Length / 1MB / $seconds, 2))
"$([char]27)[mdone"
# ...and then it says which key it got, as soon as it has it.
while ($true) { $key = [Console]::ReadKey($true).KeyChar; [Console]::Write("$([char]27)[2J$([char]27)[Hgot $key") }
'@ | Set-Content "$env:TEMP\measure-pane.ps1" -Encoding utf8

function Measure-Build([string]$Folder)
{
    $script:exe = "$Folder\mullion.exe"
    $script:Copy = $Folder
    $settings = "$Folder\settings"
    Remove-Item $settings -Recurse -Force -ErrorAction SilentlyContinue
    [void](New-Item -ItemType Directory -Force $settings)
    Copy-Item "$script:own\settings-for-measuring\*" $settings
    $result = @{}

    $id = [TestInput]::StartPlain($exe, $Folder)
    $first = Wait-For 60 { Get-Pane $id | Where-Object alive } 20
    [void](Wait-For 20 { (Get-Text $id $first[0].session) -match 'ready>' } 20)
    Start-Sleep 12
    $before = Get-Cost $id

    # Until the prompt of a new pane is there.
    $starts = for ($i = 0; $i -lt 8; $i++)
    {
        $known = @((Get-Pane $id).session)
        $clock = [Diagnostics.Stopwatch]::StartNew()
        Invoke-Action $id $first[0].session 'ready>' 'newTab'
        $there = Wait-For 20 { $pane = Get-Pane $id | Where-Object { $known -notcontains $_.session }; if ($pane -and (Get-Text $id $pane.session) -match 'ready>') { $pane } } 5
        if (-not $there) { throw 'a new tab has no prompt' }
        $clock.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 700
    }
    $result.start = Get-Median $starts
    Start-Sleep 5
    $result.pane = [Math]::Round(((Get-Cost $id) - $before) / 8, 2)
    $result.keeper = (Get-Program mullion-keeper | ForEach-Object { Get-Megabytes $_.ProcessId } | Measure-Object -Sum).Sum

    $last = $there.session
    $out = "$env:TEMP\measure-out.txt"
    Remove-Item $out -ErrorAction SilentlyContinue
    Send-Text $id $last "powershell -NoProfile -ExecutionPolicy Bypass -File `"$env:TEMP\measure-pane.ps1`" `"$out`"", "`r"
    [void](Wait-For 120 { (Get-Text $id $last) -match 'done' })
    $result.throughput = [double](Get-Content $out)

    # A real key, until what the program says to it can be read from the screen.
    [void][TestInput]::SetForegroundWindow([IntPtr](Get-Window $id)[0].Handle)
    Start-Sleep 1
    $pane = (Get-Pane $id | Where-Object session -eq $last).id
    $keys = for ($i = 0; $i -lt 60; $i++)
    {
        $letter = [char](97 + $i % 26)
        $clock = [Diagnostics.Stopwatch]::StartNew()
        [TestWatch]::Keys([byte](65 + $i % 26))
        while ($clock.ElapsedMilliseconds -lt 3000 -and (Send-Request $id @{ op = 'capture-pane'; pane = $pane }).text -notmatch "got $letter") { }
        $clock.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 30
    }
    $result.key = Get-Median $keys

    foreach ($process in @(Get-Program mullion) + @(Get-Program mullion-keeper)) { Stop-Process -Id $process.ProcessId -Force -ErrorAction SilentlyContinue }
    Start-Sleep 3
    Get-CimInstance Win32_Process -Filter "Name='OpenConsole.exe'" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    Start-Sleep 1
    $result
}

# Everything of Mullion's except the shells themselves and the Settings.
function Get-Cost([int]$Id)
{
    $consoles = @(Get-CimInstance Win32_Process -Filter "Name='OpenConsole.exe'" | ForEach-Object ProcessId)
    $keepers = @(Get-Program mullion-keeper | ForEach-Object ProcessId)
    (@($Id) + $consoles + $keepers | ForEach-Object { Get-Megabytes $_ } | Measure-Object -Sum).Sum
}

$own = $Copy
[void](New-Item -ItemType Directory -Force "$own\settings-for-measuring")
@{
    defaultProfile = '{11111111-1111-4111-8111-111111111111}'
    firstWindowPreference = 'defaultProfile'
    'warning.confirmOnClose' = 'never'
    'experimental.controlPipeAsks' = $false
    initialCols = 100
    initialRows = 30
    profiles = @{ list = @(@{ guid = '{11111111-1111-4111-8111-111111111111}'; name = 'Prompt'; commandline = 'cmd.exe /k prompt ready$G' }) }
} | ConvertTo-Json -Depth 9 | Set-Content "$own\settings-for-measuring\settings.json" -Encoding utf8
Copy-Item "$settings\outside-control.json" "$own\settings-for-measuring"

$all = @{ this = @(); other = @() }
for ($round = 0; $round -lt $Rounds; $round++)
{
    foreach ($which in ($round % 2 ? @('other', 'this') : @('this', 'other')))
    {
        $result = Measure-Build ($which -eq 'this' ? $own : $Other)
        "$which $($result | ConvertTo-Json -Compress)"
        $all[$which] += $result
    }
}

''
'{0,-34} {1,10} {2,10}' -f '', 'this build', 'the other'
foreach ($line in @(@('start', 'a new pane has its prompt, ms'), @('pane', 'memory for each pane, MB'), @('keeper', 'the keeper, MB'), @('key', 'a key is on the screen, ms'), @('throughput', 'a program prints, MB/s')))
{
    $name = $line[0]
    $this, $that = foreach ($which in 'this', 'other') { Get-Median @($all[$which] | ForEach-Object { $_[$name] }) }
    '{0,-34} {1,10} {2,10}' -f $line[1], $this, $that
}
$all | ConvertTo-Json -Depth 5 | Set-Content "$Results\measured.json"
