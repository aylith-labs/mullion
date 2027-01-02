# What the tests beside this file share. They open windows, type into them and make them crash, so
# they run on a GitHub runner (.github/workflows/crash-recovery.yml) and nowhere else.
param([Parameter(Mandatory)][string]$Copy, [Parameter(Mandatory)][string]$Results)

$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true')
{
    throw 'This opens windows and makes them crash. It only runs on a GitHub runner.'
}

[void](New-Item -ItemType Directory -Force $Results, "$Copy\settings")
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Crash.cs")
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Watch.cs")
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\..\input-check\Input.cs")

$exe = "$Copy\mullion.exe"
$settings = "$Copy\settings"
# The log of a copy in a folder isn't in that folder.
$activity = "$env:LOCALAPPDATA\Microsoft\Windows Terminal\activity.jsonl"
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
function Wait-For([int]$Seconds, [scriptblock]$Look, [int]$Every = 300)
{
    $end = (Get-Date).AddSeconds($Seconds)
    do
    {
        $result = try { & $Look } catch { $null }
        if ($result) { return $result }
        Start-Sleep -Milliseconds $Every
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

# The process with the terminals, and the one with the Settings.
function Get-Program([string]$Name) { @(Get-CimInstance Win32_Process -Filter "Name='$Name.exe'" | Where-Object { $_.ExecutablePath -like "$Copy\*" }) }
function Get-Mullion { @(Get-Program mullion | Where-Object CommandLine -notlike '*--settings-only*') }
function Get-SettingsProcess { @(Get-Program mullion | Where-Object CommandLine -like '*--settings-only*') }
function Get-Window([int]$Of) { @([TestWatch]::Windows() | Where-Object ProcessId -eq $Of) }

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
function Test-Running([int[]]$Id) { @($Id | Where-Object { -not (Get-Process -Id $_ -ErrorAction SilentlyContinue) }).Count -eq 0 }
function Get-Record
{
    $record = @{}
    Get-Content "$settings\last-run.txt" -ErrorAction SilentlyContinue | ForEach-Object { $name, $value = $_ -split '=', 2; $record[$name] = $value }
    $record
}
function Get-Activity([string]$Kind) { @(Get-Content $activity | ConvertFrom-Json | Where-Object kind -eq $Kind) }
function Get-State { Get-Content "$settings\state.json" -Raw | ConvertFrom-Json -AsHashtable }

function Get-Names([int]$Of) { @(powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\Uia.ps1" -Of $Of | Where-Object { $_ }) }
function Test-Enabled([int]$Of, [string]$Name) { (powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\Uia.ps1" -Of $Of -Do enabled -Name $Name -Type Button) -eq 'True' }

# With the mouse. $false if there is no such thing to click.
function Invoke-Click([int]$Of, [string]$Name, [string]$Type)
{
    $place = Wait-For 10 { powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\Uia.ps1" -Of $Of -Do place -Name $Name -Type $Type }
    if (-not $place) { return $false }
    $x, $y = $place -split ' '
    [TestInput]::Click([int]$x, [int]$y)
    Start-Sleep -Milliseconds 700
    $true
}

function Get-Megabytes([int]$Of) { [Math]::Round((Get-Process -Id $Of).PrivateMemorySize64 / 1MB, 1) }
function Get-Median([double[]]$Of) { $sorted = @($Of | Sort-Object); [Math]::Round($sorted[[int][Math]::Floor(($sorted.Count - 1) / 2)], 1) }

function Invoke-Crash([int]$Id)
{
    $process = Get-Process -Id $Id
    [void]$process.Handle
    [TestCrash]::Crash($Id)
    if (-not $process.WaitForExit(60000)) { throw "process $Id did not end" }
    $script:lastCrash = Get-Date
    "     process $Id has crashed with $('{0:x8}' -f $process.ExitCode)" | Out-Host
}

# After two crashes within a minute it doesn't start again.
function Wait-Minute
{
    $seconds = 63 - ((Get-Date) - $script:lastCrash).TotalSeconds
    if ($seconds -gt 0) { Start-Sleep $seconds }
}

# The one that comes after process $Id, by itself.
function Wait-Again([int]$Id, [int]$Seconds = 30)
{
    $next = Wait-For $Seconds { Get-Mullion | Where-Object ProcessId -ne $Id } 100
    if ($next) { [int]$next[0].ProcessId } else { 0 }
}

# The numbers of a program that counts. There must be all of them, and none twice.
function Test-Count([string]$Text, [string]$Word, [int]$Since)
{
    $numbers = @([regex]::Matches($Text, "(?m)^$Word (\d+)\s*$") | ForEach-Object { [int]$_.Groups[1].Value })
    $bad = @(for ($i = 1; $i -lt $numbers.Count; $i++) { if ($numbers[$i] -ne $numbers[$i - 1] + 1) { "$($numbers[$i - 1]) > $($numbers[$i])" } })
    "     $Word $($numbers[0]) to $($numbers[-1]), $($numbers.Count) of them; not in order: $($bad -join ', ')" | Out-Host
    $numbers.Count -gt 5 -and -not $bad -and $numbers[-1] -gt $Since
}
function Get-Count([string]$Text, [string]$Word) { [int]([regex]::Matches($Text, "(?m)^$Word (\d+)\s*$") | Select-Object -Last 1).Groups[1].Value }

# Nobody has to answer a question in here.
@{ firstStartDone = $true; may = @{ act = 'allow'; front = 'allow'; see = 'allow'; type = 'allow' }; noAnswerSeconds = 60; notInFront = 'flash'; programs = @(); version = 1 } |
    ConvertTo-Json -Depth 5 | Set-Content "$settings\outside-control.json" -Encoding utf8
