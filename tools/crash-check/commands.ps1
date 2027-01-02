# Every command of defaults.json that can run here.
. "$PSScriptRoot\common.ps1"

# What this leaves out, and why. The name is the action, and what follows it narrows it to one argument.
$skipped = [ordered]@{
    'quit' = 'ends the app; start.ps1 closes everything'
    'closeWindow' = 'ends the app; start.ps1 closes windows'
    'openSettings settingsFile' = 'opens the editor of this PC'
    'openSettings defaultsFile' = 'opens the editor of this PC'
    'openSettings directory' = 'opens Explorer'
    'openCWD' = 'opens Explorer'
    'searchWeb' = 'opens the browser of this PC'
    'exportBuffer' = 'waits for a dialog of Windows, not of Mullion'
    'experimental.openTasks' = 'is in defaults.json, and the app knows no such action'
    'splitPane browser' = 'no web page is opened from outside; window.ps1 opens it with a key'
    'newTab browser' = 'no web page is opened from outside; window.ps1 opens it with a key'
    'openSystemMenu' = 'the menu of Windows holds the answer back until somebody chooses'
}

$defaults = Get-Content -Raw "$source\src\cascadia\TerminalSettingsModel\defaults.json"
$defaults = $defaults -replace '(?m)^\s*//.*$' -replace '(?m)\s//\s.*$' -replace ',(\s*[\]}])', '$1' | ConvertFrom-Json -AsHashtable

function Get-Name($Action)
{
    if ($Action -is [string]) { return $Action }
    (@($Action.action) + @($Action.Keys | Where-Object { $_ -ne 'action' } | Sort-Object | ForEach-Object { "$($Action[$_])" })) -join ' '
}

# The commands as they are in the palette: a list for each profile, color scheme or amount becomes one for each.
function Get-Commands($List, $With)
{
    foreach ($command in $List)
    {
        if ($command.iterateOn)
        {
            $each = $command.Clone()
            $each.Remove('iterateOn')
            $names = $command.iterateOn -eq 'schemes' ? @($defaults.schemes.name) : @('Check shell', 'Other shell')
            foreach ($name in $names) { Get-Commands @(($each | ConvertTo-Json -Depth 20).Replace('${scheme.name}', $name).Replace('${profile.name}', $name).Replace('${profile.icon}', '') | ConvertFrom-Json -AsHashtable) }
        }
        elseif ($command.commands) { Get-Commands $command.commands }
        else { , $command.command }
    }
}

# The palette does this without asking, and the pipe does not take some of these from outside. Inside a list it does.
$wrapped = 'newWindow', 'popOutPane', 'paste', 'openOutsideControl', 'globalSummon', 'quakeMode', 'restoreLastClosed', 'moveTab new', 'movePane new', 'moveTabGroup new', 'openSettings settingsUI'

$two = @{ profiles = @{ list = @(@{ guid = $shell; name = 'Check shell'; commandline = 'cmd.exe /d /k prompt ready$G' }, @{ guid = '{22222222-2222-4222-8222-222222222222}'; name = 'Other shell'; commandline = 'cmd.exe /d /k prompt ready$G' }) } }

# The first window that isn't one of $Known is closed again.
function Close-NewWindows([object[]]$Known)
{
    foreach ($window in Get-Windows | Where-Object { $_ -notin $Known })
    {
        [void][Check]::PostMessageW($window, 0x10, 0, 0)
        [void](Wait-For 'the new window to close' { $window -notin (Get-Windows) })
        Add-Count 'windows opened and closed'
    }
}

# Puts away a dialog, a menu or a box that an action left open, so that the next one has the window for itself.
function Clear-Window
{
    Set-Foreground
    [TestInput]::Press(0x1B)
}

function Get-Shells { @(Get-Panes | Where-Object alive) }

Part 'Commands' (Get-BaseSettings $two) {
    Set-Clipboard 'rem example'
    $first = Get-Window
    $commands = @(Get-Commands $defaults.actions)
    foreach ($action in $commands)
    {
        $name = Get-Name $action
        $why = $skipped.Keys | Where-Object { $name -eq $_ -or $name.StartsWith("$_ ") } | Select-Object -First 1
        if ($why) { Write-Log "left out: $name ($($skipped[$why]))"; Add-Count 'commands left out'; continue }
        $asked = $name -in $wrapped ? @{ action = 'multipleActions'; actions = @($action) } : $action
        $handled = Step $name {
            # There is always something to close, to move and to swap with.
            $shells = Get-Shells
            if ($shells.Count -lt 3)
            {
                [void](Invoke-Action 'newTab'); [void](Invoke-Action @{ action = 'splitPane'; split = 'auto' })
                [void](Wait-For 'new shells' { (Get-Shells).Count -ge $shells.Count + 2 })
            }
            (Invoke-Action $asked).handled
        }
        Add-Count 'commands'
        if ($handled) { Add-Count 'commands that did something' } else { Write-Log "      nothing took it" }
        Step "after $name" {
            Close-NewWindows $first
            Clear-Window
            # More than these only makes every step slower.
            if ((Get-Shells).Count -gt 8) { [void](Invoke-Action 'closeOtherTabs') }
        }
    }
    Step 'every command was looked at' { if ($commands.Count -lt $defaults.actions.Count) { throw "$($commands.Count) of $($defaults.actions.Count)" } }
}

# The palette and the menu themselves, with the keys. Colors are tried on the shell while the palette is on them.
function Get-Chosen([string]$List) { $all = [Ui]::ById([Ui]::Window((Get-Window)), $List); if ($all) { @((Get-Pattern $all ([Windows.Automation.SelectionPattern])).Current.GetSelection())[0] } }

function Find-InPalette([string]$Text)
{
    $box = Wait-For 'the box of the palette' { [Ui]::ById([Ui]::Window((Get-Window)), '_searchBox') }
    (Get-Pattern $box ([Windows.Automation.ValuePattern])).SetValue($Text)
    [void](Wait-For "'$Text' to be chosen" { ($it = Get-Chosen '_filteredActionsView') -and $it.Current.Name -like "$Text*" })
}

$two.newTabMenu = @(@{ type = 'folder'; name = 'Example folder'; entries = @(@{ type = 'profile'; profile = 'Other shell' }, @{ type = 'folder'; name = 'Inner folder'; entries = @(@{ type = 'profile'; profile = 'Check shell' }) }) }, @{ type = 'separator' }, @{ type = 'remainingProfiles' })
Part 'Palette' (Get-BaseSettings $two) {
    Step 'open the palette' {
        Set-Foreground
        [void](Invoke-Action 'commandPalette')
        [void](Wait-For 'its list' { Get-Chosen '_filteredActionsView' })
    }
    $rows = Step 'count what is in it' { [Ui]::Items([Ui]::ById([Ui]::Window((Get-Window)), '_filteredActionsView')).Count }
    for ($i = 0; $i -lt $rows; $i++)
    {
        [TestInput]::Press(0x28)
        Start-Sleep -Milliseconds 15
        Add-Count 'rows of the palette'
        if ($i % 20 -eq 19) { Step "the palette, row $($i + 2)" { [void](Wait-For 'a row to be chosen' { Get-Chosen '_filteredActionsView' }) } }
    }
    Step 'open the colors in the palette' { Find-InPalette 'Select color scheme'; [TestInput]::Press(0x0D); [void](Wait-For 'the colors' { ($it = Get-Chosen '_filteredActionsView') -and $it.Current.Name -in $defaults.schemes.name }) }
    foreach ($scheme in $defaults.schemes)
    {
        Step "try $((Get-Chosen '_filteredActionsView').Current.Name)" { Start-Sleep -Milliseconds 150; [TestInput]::Press(0x28) }
        Add-Count 'colors tried'
    }
    Step 'choose colors' { [TestInput]::Press(0x0D); [void](Wait-For 'the palette to be gone' { -not (Get-Chosen '_filteredActionsView') }) }
    Step 'the menu for a new tab' {
        [void](Invoke-Action 'openNewTabDropdown')
        $folder = Wait-For 'the folder' { [Ui]::OfType([Ui]::Window((Get-Window)), [Windows.Automation.ControlType]::MenuItem) | Where-Object { $_.Cached.Name -like 'Example folder*' } | Select-Object -First 1 }
        (Get-Pattern $folder ([Windows.Automation.ExpandCollapsePattern])).Expand()
        $inner = Wait-For 'the folder in it' { [Ui]::OfType([Ui]::Window((Get-Window)), [Windows.Automation.ControlType]::MenuItem) | Where-Object { $_.Cached.Name -like 'Inner folder*' } | Select-Object -First 1 }
        (Get-Pattern $inner ([Windows.Automation.ExpandCollapsePattern])).Expand()
        Start-Sleep -Milliseconds 300
        for ($i = 0; $i -lt 3; $i++) { [TestInput]::Press(0x1B) }
    }
}

Complete-Check @{ 'rows of the palette' = 100; 'colors tried' = 10; commands = 150; 'commands that did something' = 100 }
