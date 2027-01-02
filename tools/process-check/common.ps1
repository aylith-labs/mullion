# What the tests beside this file share. They open windows, so they run on a GitHub runner
# (.github/workflows/process-check.yml) and nowhere else.
param([Parameter(Mandatory)][string]$Results)

$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true')
{
    throw 'This opens windows and takes the mouse and the keyboard. It only runs on a GitHub runner.'
}

[void](New-Item -ItemType Directory -Force $Results)
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\..\input-check\Input.cs")

$files = 'C:\process-check'
$copy = 'C:\MullionTest'
$shell = '"{0}" -NoLogo -NoProfile -NoExit -Command "function prompt {{ ''ready> '' }}; Set-PSReadLineOption -PredictionSource None"' -f (Get-Process -Id $PID).Path
$failed = 0

function Test-That([string]$What, [bool]$Ok)
{
    '{0} {1}' -f ($Ok ? 'ok  ' : 'FAIL'), $What | Out-Host
    if (-not $Ok) { $script:failed++; Save-Screen "fail-$failed" }
}
function Say([string]$What) { "     $What" | Out-Host }

function Save-Screen([string]$Name)
{
    $image = Get-Screen
    $image.Save("$Results\$Name.png")
    $image.Dispose()
}
function Get-Screen
{
    $size = [Windows.Forms.SystemInformation]::VirtualScreen.Size
    $image = [Drawing.Bitmap]::new($size.Width, $size.Height)
    $graphics = [Drawing.Graphics]::FromImage($image)
    $graphics.CopyFromScreen(0, 0, 0, 0, $size)
    $graphics.Dispose()
    $image
}

# How many of these pixels are on the screen, looking at each fourth one.
function Measure-Color([int]$Red, [int]$Green, [int]$Blue)
{
    $image = Get-Screen
    $area = [Drawing.Rectangle]::new(0, 0, $image.Width, $image.Height)
    $data = $image.LockBits($area, 'ReadOnly', 'Format32bppArgb')
    $pixels = [int[]]::new($image.Width * $image.Height)
    [Runtime.InteropServices.Marshal]::Copy($data.Scan0, $pixels, 0, $pixels.Length)
    $image.UnlockBits($data)
    $image.Dispose()
    $count = 0
    for ($i = 0; $i -lt $pixels.Length; $i += 4)
    {
        $p = $pixels[$i]
        if ([Math]::Abs((($p -shr 16) -band 255) - $Red) -lt 24 -and [Math]::Abs((($p -shr 8) -band 255) - $Green) -lt 24 -and [Math]::Abs(($p -band 255) - $Blue) -lt 24) { $count++ }
    }
    $count * 4
}

# The last thing $Look gives, as soon as it is something, or nothing after $Seconds.
function Wait-For([double]$Seconds, [scriptblock]$Look, [int]$Every = 200)
{
    $end = (Get-Date).AddSeconds($Seconds)
    do
    {
        $result = try { & $Look } catch { $null }
        if ($result) { return $result }
        Start-Sleep -Milliseconds $Every
    } while ((Get-Date) -lt $end)
}

function Send-Request([hashtable]$Request)
{
    $pipe = [IO.Pipes.NamedPipeClientStream]::new('.', "wt-control-$($app.Id)", [IO.Pipes.PipeDirection]::InOut)
    try
    {
        $pipe.Connect(5000)
        $line = ($Request + @{ reason = 'testing what a fault in a reader costs'; caller = "process-check (pid $PID)" }) | ConvertTo-Json -Compress -Depth 9
        $bytes = [Text.Encoding]::UTF8.GetBytes("$line`n")
        $pipe.Write($bytes, 0, $bytes.Length)
        $read = [IO.StreamReader]::new($pipe).ReadLineAsync()
        if (-not $read.Wait(20000)) { throw "no answer in 20 seconds: $line" }
        $answer = $read.Result | ConvertFrom-Json
        if (-not $answer.ok) { throw "$line : $($answer | ConvertTo-Json -Compress)" }
        $answer
    }
    finally
    {
        $pipe.Dispose()
    }
}

function Get-Pane([string]$Session) { @((Send-Request @{ op = 'list-panes' }).panes | Where-Object { -not $Session -or $_.session -eq $Session }) }
function Get-Text([string]$Session) { (Send-Request @{ op = 'capture-pane'; pane = (Get-Pane $Session)[0].id }).text }
function Send-Line([string]$Session, [string]$Text)
{
    $pane = (Get-Pane $Session)[0].id
    [void](Send-Request @{ op = 'send-input'; pane = $pane; text = $Text })
    Start-Sleep -Milliseconds 150
    [void](Send-Request @{ op = 'send-input'; pane = $pane; text = "`r" })
}
# $Shown is something that is on the screen of that tab, which the pipe wants to hear first.
function Invoke-Action([string]$Session, $Action, [string]$Shown = 'ready>')
{
    Send-Request @{ op = 'run-action'; session = $Session; requireContains = $Shown; action = $Action }
}
# Gives the session of the new tab, once there is a prompt in it.
function Open-Tab([string]$From, [string]$Profile, [string]$Shown = 'ready>')
{
    $session = (Invoke-Action $From @{ action = 'newTab'; profile = $Profile } $Shown).opened.session
    if (-not (Wait-For 30 { (Get-Text $session) -match 'ready>' })) { Say "no prompt in the tab of $Profile" }
    $session
}
# What Mullion says about a shader stays in front, and has the keyboard, until it's closed.
function Close-Message
{
    [void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
    [TestInput]::Press(27)
    Start-Sleep 1
}
# Types something, and says whether it came out.
function Test-Works([string]$Session)
{
    $number = Get-Random -Minimum 10000 -Maximum 99999
    Send-Line $Session "'it works ' + ($number + 1)"
    [bool](Wait-For 10 { (Get-Text $Session) -match "it works $($number + 1)" })
}

# Everything with a name in the windows of Mullion. Windows PowerShell, because the newer one
# doesn't come with this.
function Get-Names
{
    $script = @"
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
`$of = New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::ProcessIdProperty), $($app.Id)
foreach (`$window in [Windows.Automation.AutomationElement]::RootElement.FindAll('Children', `$of)) {
  `$window.Current.Name
  foreach (`$element in `$window.FindAll('Descendants', [Windows.Automation.Condition]::TrueCondition)) { `$element.Current.Name }
}
"@
    [Console]::OutputEncoding = [Text.Encoding]::UTF8
    @(powershell.exe -NoProfile -EncodedCommand ([Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($script))) 2>$null | Where-Object { $_ })
}

function Get-Reader { @(Get-CimInstance Win32_Process -Filter "Name='mullion-reader.exe'" | Where-Object ExecutablePath -like "$copy\*") }

function Write-Settings([hashtable]$More = @{}, [hashtable[]]$Profiles = @(), [string]$settings = "$copy\settings")
{
    [void](New-Item -ItemType Directory -Force $settings)
    $all = @{
        defaultProfile = '{11111111-1111-4111-8111-111111111111}'
        'warning.confirmOnClose' = 'never'
        initialPosition = '10,10'
        initialCols = 100
        initialRows = 30
        profiles = @{ list = @(@{ guid = '{11111111-1111-4111-8111-111111111111}'; name = 'Plain'; commandline = $shell }) + $Profiles }
    }
    foreach ($key in $More.Keys) { $all[$key] = $More[$key] }
    $all | ConvertTo-Json -Depth 9 | Set-Content "$settings\settings.json" -Encoding utf8
    # The question about other programs comes at the first start, in front of everything.
    @{ firstStartDone = $true; may = @{ act = 'allow'; front = 'allow'; see = 'allow'; type = 'allow' }; noAnswerSeconds = 60; notInFront = 'flash'; programs = @(); version = 1 } |
        ConvertTo-Json -Depth 5 | Set-Content "$settings\outside-control.json" -Encoding utf8
}

# Gives the session of its first tab. $How starts it some other way, and gives its id.
function Start-Mullion([string]$From = 'C:\MullionTest', [scriptblock]$How = { [TestInput]::StartPlain("$From\mullion.exe", $From) })
{
    $script:copy = $From
    $env:MULLION_READER_TEST = '1'
    $script:app = Get-Process -Id (& $How)
    [void]$app.Handle
    $session = Wait-For 60 { (Get-Pane)[0].session } 20
    if (-not $session) { Save-Screen 'no-start'; throw "Mullion did not start. Ended: $($app.HasExited)" }
    if (-not (Wait-For 60 { (Get-Text $session) -match 'ready>' } 20)) { Save-Screen 'no-prompt'; throw 'There is no prompt.' }
    $app.Refresh()
    [void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
    $session
}

function Stop-Mullion
{
    Test-That 'Mullion is still the same process' (-not $app.HasExited)
    $app.Refresh()
    [void]$app.CloseMainWindow()
    $ended = $app.WaitForExit(30000)
    Test-That "Mullion closes by itself, with $($ended ? $app.ExitCode : 'nothing')" ($ended -and $app.ExitCode -eq 0)
    if (-not $ended) { $app.Kill() }
    Test-That 'and no reader stays behind' ([bool](Wait-For 5 { (Get-Reader).Count -eq 0 }))
}

function Test-NoCrashOf([string]$Name, [datetime]$Since)
{
    $events = @(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; ProviderName = 'Application Error', 'Application Hang'; StartTime = $Since } -ErrorAction SilentlyContinue | Where-Object Message -match $Name)
    $events | ForEach-Object { Say ($_.Message -split "`n" | Select-Object -First 4 | Join-String -Separator ' ') }
    Test-That "no crash of $Name in the event log" ($events.Count -eq 0)
}
