# The mouse and the keys of a page in a browser pane.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results

Start-Page '/form'
Save-Screen '0-start'

$from = Get-PageEventCount
Invoke-Click 'text'
Start-Sleep 1
Write-Text 'abc'
Start-Sleep 1
Test-That 'A click puts the caret in a field' ((Get-PageEvent $from 'input')[-1].value -eq 'abc')

foreach ($round in 1, 2)
{
    $from = Get-PageEventCount
    Invoke-Click 'list'
    Start-Sleep 1
    Save-Screen "1-list-$round"
    $after = Get-PageEvent $from
    $press = [array]::IndexOf(@($after.event), 'mouse')
    Test-That "The page keeps the keyboard when its list is clicked, round $round" ($press -ge 0 -and @($after[$press..($after.Count - 1)].event) -notcontains 'blur')
    [TestInput]::Press(0x1B)
    Start-Sleep 1
}

function Test-Lead([string]$What, [string]$To, [scriptblock]$How)
{
    $from = Get-PageEventCount
    & $How
    Start-Sleep 2
    $pages = @((Get-PageEvent $from 'rects').page)
    Test-That $What ($pages.Count -gt 0 -and $pages[-1] -eq $To)
}
Test-Lead 'A link opens' 'Second page' { Invoke-Click 'next' }
Test-Lead 'The side button for back' 'Form' { [TestInput]::SideButton(1) }
Test-Lead 'The side button for forward' 'Second page' { [TestInput]::SideButton(2) }
Test-Lead 'Alt+Left with no pane beside' 'Form' { [TestInput]::Press(0x12, 0x25) }
Test-Lead 'Alt+Right with no pane beside' 'Second page' { [TestInput]::Press(0x12, 0x27) }
Save-Screen '2-end'
Stop-Page
