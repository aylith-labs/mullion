# A page of a program that was written for orzma: who gets the mouse and the keys.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$log = "$Results\program.log"
$steps = 0

function Invoke-Step([hashtable]$Message)
{
    $script:steps++
    $Message | ConvertTo-Json -Compress -Depth 9 | Set-Content "$Results\next" -NoNewline
    Move-Item "$Results\next" "$Results\step-$steps"
    for ($i = 0; $i -lt 100 -and -not (Test-Path "$Results\done-$steps"); $i++) { Start-Sleep -Milliseconds 100 }
    if (-not (Test-Path "$Results\done-$steps")) { Save-Screen 'stuck'; Get-Content $log; throw "Not done: $($Message.op)" }
}

# What the program wrote down after the first $From lines: its keys, and what its page said.
function Get-Said([int]$From = 0) { @(Get-Content $log -Encoding utf8 | Select-Object -Skip $From | Where-Object { $_ -like '{*' } | ForEach-Object { $_ | ConvertFrom-Json }) }
function Get-Count { @(Get-Content $log).Count }
function Get-PageSaid([int]$From, [string]$What) { @(Get-Said $From | Where-Object { $_.op -eq 'event' -and $_.event -eq $What }).payload }

function Test-Receiver([string]$What, [string]$Who, [int[]]$Keys, [string]$Name)
{
    $from = Get-Count
    [TestInput]::Press($Keys)
    Start-Sleep 1
    $program = @(Get-Said $from | Where-Object { $_.op -eq 'key' -and $_.key -eq $Name }).Count
    $page = @(Get-PageSaid $from 'keydown' | Where-Object { $_.key -eq $Name }).Count
    $got = $page -and $program ? 'both' : $page ? 'page' : $program ? 'program' : 'nobody'
    Test-That "$What ($got)" ($got -eq $Who -and $page + $program -eq 1)
}

Start-Mullion @{ action = 'newTab'; commandline = "pwsh.exe -NoProfile -File `"$PSScriptRoot\orzma-program.ps1`" `"$Results`"" }
for ($i = 0; $i -lt 120 -and -not (Test-Path $log); $i++) { Start-Sleep -Milliseconds 500 }
Show-Mullion
Invoke-Step @{ as = 'page'; op = 'register'; kind = 'dir'; root = $PSScriptRoot; entry = 'orzma.html'; forward_keys = @(@{ mods = @('ctrl'); key = 'q' }, @{ key = 'esc' }) }
Invoke-Step @{ op = 'mount'; instance = 'page'; row = 3; col = 2; rows = 14; cols = 80 }

$root = [Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
$condition = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty, 'Show')
for ($i = 0; $i -lt 40 -and -not ($show = $root.FindFirst([Windows.Automation.TreeScope]::Descendants, $condition)); $i++) { Start-Sleep -Milliseconds 250 }
Start-Sleep 1
Save-Screen '0-question'
Test-That 'It asks about the program' ([bool]$show)
if (-not $show) { Stop-Page }
Test-That 'Nothing was loaded before the answer' (-not (Get-PageSaid 0 'answered'))
$at = $show.Current.BoundingRectangle
[TestInput]::Click([int]($at.X + $at.Width / 2), [int]($at.Y + $at.Height / 2))
for ($i = 0; $i -lt 60 -and -not (Get-PageSaid 0 'answered'); $i++) { Start-Sleep -Milliseconds 500 }
Start-Sleep 2
Save-Screen '1-page'
Test-That "The page calls its program ($((Get-PageSaid 0 'answered').value))" ((Get-PageSaid 0 'answered').value -eq 'Hello from the program')
Test-Receiver 'The program has the keyboard first' 'program' 0x46 'f'

$client = [TestInput]::Client($app.MainWindowHandle)
$x = $client.Left + 400
$y = $client.Top + 220
$from = Get-Count
[TestInput]::Move($x, $y)
[TestInput]::Wheel(-3)
Start-Sleep 1
Test-That 'The wheel scrolls its page without a click' ([bool](Get-PageSaid $from 'scroll'))
[TestInput]::Wheel(10)
Start-Sleep 1
$from = Get-Count
[TestInput]::Click($x, $y)
Start-Sleep 1
$mouse = @(Get-PageSaid $from 'mouse')
Test-That 'The page gets a click' ($mouse.Count -eq 1)
if (-not $mouse) { Save-Screen 'no-click'; Stop-Page }
Test-That 'And the program learns that its page has the keyboard' ([bool]@(Get-Said $from | Where-Object { $_.op -eq 'focus_changed' -and $_.focused }))
Test-That 'But not that its terminal lost it' (-not @(Get-Said $from | Where-Object op -eq 'keyboard'))
Test-Receiver 'And then the keyboard' 'page' 0x47 'g'
Test-Receiver 'A key that the program wants goes to it' 'program' 0x11, 0x51 'q'
Test-Receiver 'And another one' 'program' 0x1B 'Escape'
Test-Receiver 'The page keeps the keyboard' 'page' 0x48 'h'

$left = $x - $mouse[0].x * $mouse[0].dpr
$top = $y - $mouse[0].y * $mouse[0].dpr
[TestInput]::Click([int]($left + 80 * $mouse[0].dpr), [int]($top + 70 * $mouse[0].dpr))
Start-Sleep 1
$from = Get-Count
Write-Text 'abc'
Start-Sleep 1
Save-Screen '2-typed'
$value = @(Get-PageSaid $from 'input')[-1].text
Test-That "Letters go into its field ($value)" ($value -eq 'abc')

# The frame is at 360, 20 in the page.
[TestInput]::Click([int]($left + 440 * $mouse[0].dpr), [int]($top + 60 * $mouse[0].dpr))
Start-Sleep 1
$from = Get-Count
[TestInput]::Press(0x4E)
Start-Sleep 1
Test-That 'A frame in the page gets keys, and can tell the program' (@(Get-PageSaid $from 'frame')[-1].key -eq 'n')
Test-Receiver 'A key that the program wants goes to it from there too' 'program' 0x11, 0x51 'q'
Invoke-Step @{ op = 'set_forward_keys'; handle = 'page'; keys = @(@{ key = 'o' }) }
Start-Sleep 1
Test-Receiver 'And a new one' 'program' 0x4F 'o'

[TestInput]::Press(0x75)
Start-Sleep 1
Test-Receiver 'F6 goes back to the terminal' 'program' 0x49 'i'
Invoke-Step @{ op = 'focus'; instance = 'page' }
Start-Sleep 1
Test-Receiver 'The program gives its page the keyboard' 'page' 0x4A 'j'
Invoke-Step @{ op = 'focus'; instance = $null }
Start-Sleep 1
Test-Receiver 'And takes it back' 'program' 0x4B 'k'

$other = [Windows.Forms.Form]@{ Text = 'Another window'; Left = 900; Top = 20; Width = 200; Height = 200; StartPosition = 'Manual' }
$other.Show()
$from = Get-Count
[void][TestInput]::SetForegroundWindow($other.Handle)
[Windows.Forms.Application]::DoEvents()
Start-Sleep 1
Test-That 'The program is told when its terminal loses the keyboard' (@(Get-Said $from | Where-Object op -eq 'keyboard')[-1].here -eq $false)
Invoke-Step @{ op = 'focus'; instance = 'page' }
Start-Sleep 1
Test-That 'It does not take the keyboard from another window' ([TestInput]::GetForegroundWindow() -eq $other.Handle)
Show-Mullion
Test-Receiver 'Nor later' 'program' 0x4C 'l'
$other.Close()

# One that is only there to look at.
Invoke-Step @{ as = 'picture'; op = 'register'; kind = 'inline'; html = '<body style="background:#063">Only to look at<script>addEventListener("mousedown", () => orzma.emit("picture", {}))</script>'; interactive = $false }
Invoke-Step @{ op = 'mount'; instance = 'picture'; row = 19; col = 2; rows = 6; cols = 80 }
Start-Sleep 3
Save-Screen '3-two'
$from = Get-Count
[TestInput]::Click($x, $client.Bottom - 110)
Start-Sleep 1
Test-That 'A page that is only to look at gets no click' (-not (Get-PageSaid $from 'picture'))

[TestInput]::Click($x, $y)
Start-Sleep 1
Invoke-Step @{ op = 'unmount'; instance = 'page' }
Start-Sleep 1
Save-Screen '4-unmounted'
Test-Receiver 'A page that is taken away gives the keyboard back' 'program' 0x4D 'm'
Get-Content $log | Where-Object { $_ -notlike '{*' }
Stop-Page
