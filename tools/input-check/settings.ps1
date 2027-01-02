# The Settings open, and the list of shortcuts in them. When they open, they go through every action
# there is, so one broken action ends the whole app. No unit test starts that part.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes

# The part of the window with this AutomationId, once it is there. Nothing when Mullion ended.
function Find-Part([string]$Id, [int]$Seconds = 30)
{
    $is = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::AutomationIdProperty, $Id)
    $end = (Get-Date).AddSeconds($Seconds)
    while (-not $app.HasExited -and (Get-Date) -lt $end)
    {
        $app.Refresh()
        if ($app.MainWindowHandle -ne 0)
        {
            try
            {
                $part = [Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle).FindFirst('Descendants', $is)
                if ($part) { return $part }
            }
            catch [Windows.Automation.ElementNotAvailableException] { }
        }
        Start-Sleep -Milliseconds 500
    }
}

# A crash can come a moment after the page does.
function Test-Running([string]$What)
{
    $ended = $app.WaitForExit(5000)
    Test-That $What (-not $ended)
    if ($ended)
    {
        'Mullion ended with 0x{0:x8}' -f $app.ExitCode
        exit $failed
    }
}

Start-Mullion @{ action = 'newTab' }
Test-Running 'Mullion starts'
Show-Mullion
Save-Screen '0-start'

[TestInput]::Press(0x11, 0xBC)
$actions = Find-Part 'ActionsNavItem'
Save-Screen '1-settings'
Test-Running 'Mullion still runs with the Settings open'
Test-That 'The Settings open' ($null -ne $actions)

if ($actions)
{
    $actions.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
    $list = Find-Part 'CommandsListView'
    Save-Screen '2-actions'
    Test-Running 'Mullion still runs with Actions open'
    $item = [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty, [Windows.Automation.ControlType]::ListItem)
    Test-That 'Actions lists the shortcuts' ($list -and $list.FindAll('Children', $item).Count -gt 5)
}
Stop-Page
