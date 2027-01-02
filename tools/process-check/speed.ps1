# What a program of its own for reading costs: this build and another one in turn, each time
# started anew.
param([string]$Before = 'C:\MullionBefore', [string]$After = 'C:\MullionTest', [int]$Rounds = 7)
. "$PSScriptRoot\common.ps1" -Results 'C:\results'
& "$PSScriptRoot\files.ps1" -Folder $files

# About 20 MB of lines with colors.
$random = [Random]::new(7)
$lines = foreach ($i in 1..2000) { "`e[3$($random.Next(1, 8))m$i`e[m " + (-join (1..90 | ForEach-Object { [char]$random.Next(33, 127) })) }
Set-Content "$files\lines.txt" ($lines * 100) -Encoding ascii

# How long it takes until this is in the tab, as often as one can look.
function Measure-Until([string]$Session, [string]$Text, [double]$Seconds = 120)
{
    $pane = (Get-Pane $Session)[0].id
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($clock.Elapsed.TotalSeconds -lt $Seconds)
    {
        if ((Send-Request @{ op = 'capture-pane'; pane = $pane; lines = 6 }).text -match $Text) { return $clock.Elapsed.TotalMilliseconds }
        Start-Sleep -Milliseconds 2
    }
    throw "'$Text' never came"
}
# From Enter until then.
function Measure-Line([string]$Session, [string]$Line, [string]$To)
{
    Send-Line $Session $Line
    Measure-Until $Session $To
}

$measured = foreach ($round in 0..$Rounds)
{
    foreach ($which in ($round % 2 ? 'before', 'after' : 'after', 'before'))
    {
        $script:copy = $which -eq 'before' ? $Before : $After
        Write-Settings
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $session = Start-Mullion $copy
        $start = $clock.Elapsed.TotalMilliseconds
        Start-Sleep 3
        $app.Refresh()
        $memory = [int]($app.PrivateMemorySize64 / 1MB)
        $workingSet = [int]($app.WorkingSet64 / 1MB)
        $text = Measure-Line $session "cmd /c type $files\lines.txt; cls; 'text' + ' ends'" '(?m)^text ends'
        # The script measures, since only the terminal knows when it is done.
        Send-Line $session "cls; & '$PSScriptRoot\show.ps1' $files photo.png -Measure"
        $times = Wait-For 90 { if ((Get-Text $session) -match '(?m)^times (\S+) (\S+) (\S+) (\S+)') { , ([double[]]$Matches[1..4]) } }
        if (-not $times) { Save-Screen 'no-times'; throw 'The pictures were not measured.' }
        $reader = Get-Reader | ForEach-Object { Get-Process -Id $_.ProcessId } | Sort-Object PrivateMemorySize64 | Select-Object -Last 1
        [void]$app.CloseMainWindow()
        if (-not $app.WaitForExit(20000)) { $app.Kill() }
        # The first time everything is read from a cold disk.
        if ($round -eq 0) { continue }
        [pscustomobject]@{
            which = $which
            start = [int]$start
            memoryMB = $memory
            workingSetMB = $workingSet
            text = [int]$text
            noPicture = $times[0]
            firstPicture = $times[1]
            nextPicture = $times[2]
            hundredPictures = $times[3]
            readerPrivateMB = $reader ? [Math]::Round($reader.PrivateMemorySize64 / 1MB, 1) : 0
            readerWorkingSetMB = $reader ? [Math]::Round($reader.WorkingSet64 / 1MB, 1) : 0
        }
    }
}
$measured | Format-Table -AutoSize | Out-String -Width 200 | Out-Host
function Get-Middle($Numbers) { $sorted = @($Numbers | Sort-Object); $sorted[[int][Math]::Floor($sorted.Count / 2)] }
foreach ($what in 'start', 'memoryMB', 'workingSetMB', 'text', 'noPicture', 'firstPicture', 'nextPicture', 'hundredPictures', 'readerPrivateMB', 'readerWorkingSetMB')
{
    $b = Get-Middle ($measured | Where-Object which -eq 'before').$what
    $a = Get-Middle ($measured | Where-Object which -eq 'after').$what
    '{0,-20} before {1,7}   after {2,7}' -f $what, $b, $a
}
$measured | ConvertTo-Json | Set-Content 'C:\results\speed.json'
