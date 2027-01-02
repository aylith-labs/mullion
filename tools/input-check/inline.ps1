# A page between the lines of the terminal: who gets the mouse and the keys.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes

# One with AltGr, where that key and Q are an @.
$languages = New-WinUserLanguageList de-DE
Set-WinUserLanguageList $languages -Force
Start-Sleep 2

function Find-Button([string]$Name, [int]$Seconds = 10, [int]$Every = 250)
{
    $window = [Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle)
    $condition = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty, $Name)
    for ($i = 0; $i -lt $Seconds * 1000 / $Every; $i++)
    {
        $found = $window.FindFirst([Windows.Automation.TreeScope]::Descendants, $condition)
        if ($found) { return $found }
        Start-Sleep -Milliseconds $Every
    }
}

function Invoke-ButtonClick($Button)
{
    $at = $Button.Current.BoundingRectangle
    [TestInput]::Click([int]($at.X + $at.Width / 2), [int]($at.Y + $at.Height / 2))
    Start-Sleep 1
}

function Get-Typed { [string](Get-Content "$Results\typed" -Raw) }

# Types a letter, and says who got it.
function Get-Receiver([string]$Letter)
{
    $typed = (Get-Typed).Length
    $from = Get-PageEventCount
    Write-Text $Letter
    Start-Sleep 1
    $page = @(Get-PageEvent $from 'key').key -contains $Letter
    $terminal = (Get-Typed).Substring($typed).Contains($Letter)
    $page -and $terminal ? 'both' : $page ? 'page' : $terminal ? 'terminal' : 'nobody'
}

function Test-Receiver([string]$What, [string]$Who, [string]$Letter)
{
    $got = Get-Receiver $Letter
    Test-That "$What ($got)" ($got -eq $Who)
}

# From where the page was clicked last, and where it says that was.
function Get-PagePoint([string]$Id)
{
    $rects = (Get-PageEvent -Of 'rects')[-1]
    $x, $y = $rects.of.$Id
    [int]($script:origin[0] + $x * $rects.dpr), [int]($script:origin[1] + $y * $rects.dpr)
}

$script:server = Start-Process node "`"$PSScriptRoot\page.mjs`" $port `"$log`"" -PassThru -WindowStyle Hidden
for ($i = 0; $i -lt 60 -and -not (Test-Path $log); $i++) { Start-Sleep -Milliseconds 500 }
$node = (Get-Command node).Source
Start-Mullion @{ action = 'newTab'; commandline = "`"$node`" `"$PSScriptRoot\inline.mjs`" `"$Results`" http://127.0.0.1:$port/inline" }
for ($i = 0; $i -lt 60 -and -not $app.MainWindowHandle; $i++) { Start-Sleep 1; $app.Refresh() }
Show-Mullion

[void](Find-Button 'Nothing has this name' 3)
$clock = [Diagnostics.Stopwatch]::StartNew()
Set-Content "$Results\go" ''
$show = Find-Button 'Show' 40 20
Test-That 'It asks before it goes to an address' ([bool]$show)
if (-not $show) { Save-Screen 'no-question'; Stop-Page }
$at = $show.Current.BoundingRectangle
[TestInput]::Click([int]($at.X + $at.Width / 2), [int]($at.Y + $at.Height / 2))
$took = $clock.ElapsedMilliseconds
Start-Sleep 1
$show = Find-Button 'Show' 1
Save-Screen '0-question'
if ($took -lt 700) { Test-That "A click at once is no answer ($took ms after the program began)" ([bool]$show) }
else { "-    A click at once: not tested, it came after $took ms" }
if (-not $show) { Stop-Page }
Test-Receiver 'The question leaves the keyboard to the terminal' 'terminal' 'e'
Test-That 'Nothing was loaded before the answer' (-not (Get-PageEvent -Of 'rects'))
Invoke-ButtonClick $show
for ($i = 0; $i -lt 60 -and -not (Get-PageEvent -Of 'rects'); $i++) { Start-Sleep -Milliseconds 500 }
Start-Sleep 3
Save-Screen '1-page'
Test-That 'The page opens' ([bool](Get-PageEvent -Of 'rects'))
if (-not (Get-PageEvent -Of 'rects')) { Stop-Page }
Test-Receiver 'A page that wants the keyboard does not get it' 'terminal' 'f'

# Somewhere in the page, to learn where it is.
$client = [TestInput]::Client($app.MainWindowHandle)
$x = $client.Left + 400
$y = $client.Top + 260
$from = Get-PageEventCount
[TestInput]::Click($x, $y)
Start-Sleep 1
$mouse = @(Get-PageEvent $from 'mouse')
Test-That 'The page gets a click' ($mouse.Count -eq 1)
if (-not $mouse) { Save-Screen 'no-click'; Stop-Page }
$dpr = (Get-PageEvent -Of 'rects')[-1].dpr
$origin = ($x - $mouse[0].x * $dpr), ($y - $mouse[0].y * $dpr)
Test-Receiver 'And then the keyboard' 'page' 'g'

[TestInput]::Click(@(Get-PagePoint 'text')[0], @(Get-PagePoint 'text')[1])
Start-Sleep 1
$from = Get-PageEventCount
Write-Text 'abc'
[TestInput]::Press(0xA5, 0x51)
Start-Sleep 1
Save-Screen '2-typed'
$value = (Get-PageEvent $from 'input')[-1].value
Test-That "Letters and AltGr go into its field ($value)" ($value -eq 'abc@')
Test-That 'And none of them to the program' (-not (Get-Typed).Contains('b'))

$other = [Windows.Forms.Form]@{ Text = 'Another window'; Left = 900; Top = 20; Width = 200; Height = 200; StartPosition = 'Manual' }
$other.Show()
[void][TestInput]::SetForegroundWindow($other.Handle)
[Windows.Forms.Application]::DoEvents()
Start-Sleep 1
Show-Mullion
Test-Receiver 'The page has the keyboard again after a look at another window' 'page' 'h'
$other.Close()

[TestInput]::Press(0x75)
Start-Sleep 1
Test-Receiver 'F6 goes back to the terminal' 'terminal' 'i'
[void][TestInput]::SetForegroundWindow([TestInput]::Desktop())
Start-Sleep 1
Show-Mullion
Test-Receiver 'And it stays there after a look at the desktop' 'terminal' 'j'

[TestInput]::Press(0x11, 0x10, 0x4C)
Start-Sleep 1
Test-Receiver 'Ctrl+Shift+L goes into the page' 'page' 'o'
[TestInput]::Press(0x75)
Start-Sleep 1
Test-Receiver 'And F6 back again' 'terminal' 'p'

$from = Get-PageEventCount
[TestInput]::Move($x, $y)
[TestInput]::Wheel(-3)
Start-Sleep 1
Test-That 'The wheel is not for a page that nobody clicked' (-not (Get-PageEvent $from 'scroll'))
[TestInput]::Click($x, $y)
[TestInput]::Wheel(-3)
Start-Sleep 1
Test-That 'After a click it scrolls the page' ([bool](Get-PageEvent $from 'scroll'))
[TestInput]::Wheel(10)
Start-Sleep 1

[TestInput]::Click(@(Get-PagePoint 'out')[0], @(Get-PagePoint 'out')[1])
$leave = Find-Button "Don't open" 5
Save-Screen '3-link'
Test-That 'A link out of the page asks' ([bool]$leave)
if ($leave)
{
    Invoke-ButtonClick $leave
    Test-That 'And goes away with the answer' (-not (Find-Button "Don't open" 1))
}

# From the text below into the page, and let go there.
$from = Get-PageEventCount
[TestInput]::Drag($client.Left + 60, $client.Bottom - 30, $x, $y)
Start-Sleep 1
Save-Screen '4-selected'
Test-That 'A selection that ends over the page stays with the terminal' (-not (Get-PageEvent $from 'mouse'))
[TestInput]::Click($x, $y)
Start-Sleep 1
Test-Receiver 'The next click is for the page' 'page' 'k'

# With something selected, the terminal doesn't follow the output.
[TestInput]::Click($client.Left + 60, $client.Bottom - 30)
Start-Sleep 1
Test-Receiver 'A click on the text gives the keyboard back' 'terminal' 'm'
[TestInput]::Click($x, $y)
Start-Sleep 1

Set-Content "$Results\next" ((1..60 | ForEach-Object { "line $_`r`n" }) -join '') -NoNewline
Move-Item "$Results\next" "$Results\do"
Start-Sleep 2
Save-Screen '5-away'
Test-Receiver 'A page that scrolled out of view gives the keyboard back' 'terminal' 'l'

# The same one again, at the bottom, and closed with its button.
$e = [char]27
Set-Content "$Results\next" "$("`r`n" * 12)$e[12A$e]6473;0;p;i=$(Get-Content "$Results\id");r=10;c=80$e\$e[12B`r" -NoNewline
Move-Item "$Results\next" "$Results\do"
Start-Sleep 4
Save-Screen '6-again'
Test-That 'What was allowed is not asked about again' (-not (Find-Button 'Show' 1))
Test-That 'The button to close a page waits for the pointer' (-not (Find-Button 'Close this page' 1))
[TestInput]::Move($x, $client.Bottom - 150)
Start-Sleep 1
Save-Screen '7-pointed-at'
$close = Find-Button 'Close this page' 5
Test-That 'The pointer on a page brings it' ([bool]$close)
if ($close)
{
    Invoke-ButtonClick $close
    Start-Sleep 1
    Save-Screen '8-closed'
    $from = Get-PageEventCount
    [TestInput]::Click($x, $client.Bottom - 150)
    Start-Sleep 1
    Test-That 'And it closes the page' (-not (Get-PageEvent $from 'mouse'))
    Test-Receiver 'The keyboard is still with the terminal' 'terminal' 'n'
}

# Once more, and into a window of its own. The only tab of a window doesn't move, so there is another.
Set-Content "$Results\next" "$("`r`n" * 12)$e[12A$e]6473;0;p;i=$(Get-Content "$Results\id");r=10;c=80$e\$e[12B`r" -NoNewline
Move-Item "$Results\next" "$Results\do"
Start-Sleep 3
[TestInput]::Press(0x11, 0x10, 0x54)
Start-Sleep 3
[TestInput]::Press(0x11, 0x10, 0x09)
Start-Sleep 1
$first = $app.MainWindowHandle
$from = Get-PageEventCount
[TestInput]::Press(0x11, 0x10, 0x78)
Start-Sleep 6
Save-Screen '9-moved'
$second = [TestInput]::GetForegroundWindow()
Test-That 'The tab moves to a window of its own' ($second -ne $first)
if ($second -ne $first)
{
    Test-That 'Its page comes along' ([bool](Get-PageEvent $from 'rects'))
    $moved = [Windows.Automation.AutomationElement]::FromHandle($second)
    $question = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty, 'Show')
    Test-That 'And is not asked about again' (-not $moved.FindFirst([Windows.Automation.TreeScope]::Descendants, $question))
    Test-Receiver 'The terminal has the keyboard there' 'terminal' 'q'
    $there = [TestInput]::Client($second)
    $from = Get-PageEventCount
    [TestInput]::Click($there.Left + 400, $there.Bottom - 150)
    Start-Sleep 1
    Test-That 'And the page gets a click' ([bool](Get-PageEvent $from 'mouse'))
    Test-Receiver 'And then the keyboard' 'page' 'r'
    [TestInput]::Press(0x12, 0x73)
    Start-Sleep 3
}
Stop-Page
