# What the tests beside this file share. They take the mouse and the keyboard, so they run on a
# GitHub runner (.github/workflows/input-check.yml) and nowhere else.
param([Parameter(Mandatory)][string]$Copy, [Parameter(Mandatory)][string]$Results)

$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true')
{
    throw 'This takes the mouse and the keyboard. It only runs on a GitHub runner.'
}

[void](New-Item -ItemType Directory -Force $Results, "$Copy\settings")
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Input.cs")

$port = 47311
$log = "$Results\page.log"
$failed = 0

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

function Test-That([string]$What, [bool]$Ok)
{
    '{0} {1}' -f ($Ok ? 'ok  ' : 'FAIL'), $What
    if (-not $Ok) { $script:failed++ }
}

# What the page said after the first $From lines.
function Get-PageEvent([int]$From = 0, [string[]]$Of)
{
    @(Get-Content $log -Encoding utf8 | Select-Object -Skip $From | ForEach-Object { $_ | ConvertFrom-Json } | Where-Object { -not $Of -or $_.event -in $Of })
}

function Get-PageEventCount { @(Get-Content $log).Count }

function Write-Text([string]$Letters)
{
    foreach ($letter in [char[]]$Letters.ToUpperInvariant())
    {
        [TestInput]::Press([int]$letter)
        Start-Sleep -Milliseconds 120
    }
}

# Starts the copy with one tab.
function Start-Mullion([hashtable]$Tab)
{
    @{
        defaultProfile = '{11111111-1111-4111-8111-111111111111}'
        firstWindowPreference = 'persistedLayout'
        'warning.confirmOnClose' = 'never'
        initialPosition = '10,10'
        initialCols = 102
        initialRows = 30
        keybindings = @(@{ keys = 'ctrl+shift+f9'; command = @{ action = 'moveTab'; window = 'new' } })
        profiles = @{ list = @(@{ guid = '{11111111-1111-4111-8111-111111111111}'; name = 'Command Prompt'; commandline = 'cmd.exe' }) }
    } | ConvertTo-Json -Depth 9 | Set-Content "$Copy\settings\settings.json" -Encoding utf8
    @{ persistedWindowLayouts = @(@{ tabLayout = @($Tab) }) } |
        ConvertTo-Json -Depth 9 | Set-Content "$Copy\settings\state.json" -Encoding utf8
    # The question about other programs comes at the first start, in front of everything.
    @{ firstStartDone = $true; may = @{ act = 'ask'; front = 'ask'; see = 'allow'; type = 'ask' }; noAnswerSeconds = 60; notInFront = 'flash'; programs = @(); version = 1 } |
        ConvertTo-Json -Depth 5 | Set-Content "$Copy\settings\outside-control.json" -Encoding utf8

    $script:app = Get-Process -Id ([TestInput]::StartPlain("$Copy\mullion.exe", $Copy))
    # Without it there is no exit code later.
    [void]$app.Handle
}

# Brings the window to the front, so that it gets the keys.
function Show-Mullion
{
    $app.Refresh()
    [void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
    Start-Sleep 1
}

# Opens one page of page.mjs in a browser tab.
function Start-Page([string]$Path)
{
    $script:server = Start-Process node "`"$PSScriptRoot\page.mjs`" $port `"$log`"" -PassThru -WindowStyle Hidden
    for ($i = 0; $i -lt 60 -and -not (Test-Path $log); $i++) { Start-Sleep -Milliseconds 500 }
    Start-Mullion @{ action = 'newTab'; type = 'browser'; url = "http://127.0.0.1:$port$Path" }
    $end = (Get-Date).AddSeconds(60)
    while (-not (Get-PageEvent -Of 'rects'))
    {
        if ($app.HasExited) { throw "Mullion ended with $($app.ExitCode)" }
        if ((Get-Date) -gt $end) { Save-Screen 'no-page'; throw 'The page did not open.' }
        Start-Sleep 1
    }
    Start-Sleep 3
    Show-Mullion
}

# Clicks the element with this id. The page fills the window to the right and to the bottom.
function Invoke-Click([string]$Id)
{
    $page = (Get-PageEvent -Of 'rects')[-1]
    $client = [TestInput]::Client($app.MainWindowHandle)
    $x, $y = $page.of.$Id
    [TestInput]::Click([int]($client.Right + ($x - $page.w) * $page.dpr), [int]($client.Bottom + ($y - $page.h) * $page.dpr))
}

function Stop-Page
{
    [void]$app.CloseMainWindow()
    Test-That 'Mullion closes by itself' $app.WaitForExit(10000)
    if (-not $app.HasExited) { $app.Kill() }
    if ($server) { $server.Kill() }
    exit $failed
}
