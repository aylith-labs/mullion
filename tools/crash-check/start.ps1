# Starting: with what was open last time, and with files that are broken. And ending by itself.
. "$PSScriptRoot\common.ps1"

$layout = @{ firstWindowPreference = 'persistedLayoutAndContent'; settingsUIHost = 'tab' }

# ---- What was open last time ----

Part 'Before' (Get-BaseSettings $layout) -LeaveOpen {
    Step 'open tabs and panes' {
        foreach ($action in @(
                @{ action = 'splitPane'; split = 'right' }, @{ action = 'splitPane'; split = 'down'; type = 'snippets' }
                @{ action = 'newTab'; type = 'scratchpad' }, @{ action = 'newTab'; type = 'activity' }, @{ action = 'newTab'; tabTitle = 'Example'; tabColor = '#336699' }
                @{ action = 'groupTab'; name = 'Example'; color = '#AA3366' }, 'toggleTabPinned', @{ action = 'openSettings'; target = 'settingsUI' }))
        {
            [void](Invoke-Action $action)
        }
        $script:tabs = Wait-For 'five tabs' { if ((Get-Tabs).Count -eq 5) { 5 } }
        $script:shells = (Get-Panes).Count
    }
    Step 'open a second window' {
        $script:known = Get-Window
        [void](Invoke-Action @{ action = 'multipleActions'; actions = @(@{ action = 'newWindow' }) })
        $script:second = Wait-For 'a second window' { Get-Windows | Where-Object { $_ -ne $known } }
    }
    Step 'close the second window' {
        [void][Check]::PostMessageW($second, 0x10, 0, 0)
        [void](Wait-For 'one window' { (Get-Windows).Count -eq 1 })
    }
    Step 'close with everything open' { Close-App }
    Add-Count 'times it ended by itself'
}

Part 'Restored' $null -KeepFiles -LeaveOpen {
    Step 'everything is back' {
        [void](Wait-For "$tabs tabs" { Get-Windows | Where-Object { (Get-Tabs $_).Count -eq $tabs } } 30)
        Save-Screen 'restored'
    }
    # A tab that was brought back only starts its shell when somebody looks at it.
    Step 'look at every tab' { for ($i = 0; $i -lt $tabs; $i++) { [void](Invoke-Action 'nextTab'); Start-Sleep -Milliseconds 300 }; [void](Wait-For "$shells shells" { (Get-Panes).Count -ge $shells }) }
    Add-Count 'tabs brought back' $tabs
    Step 'quit' { [void](Invoke-Action @{ action = 'multipleActions'; actions = @('quit') }); if (-not $app.WaitForExit(30000)) { throw 'Mullion is still running 30 seconds after quit' } ; Close-App }
    Add-Count 'times it ended by itself'
}

Part 'Restored again' $null -KeepFiles -LeaveOpen {
    Step 'everything is back' { [void](Wait-For "$tabs tabs" { Get-Windows | Where-Object { (Get-Tabs $_).Count -eq $tabs } } 30) }
    Step 'close the tabs one by one' {
        for ($i = 0; $i -lt 20 -and -not $app.HasExited; $i++)
        {
            $shell = Get-Panes | Where-Object alive | Select-Object -Last 1
            if (-not $shell) { break }
            try { [void](Invoke-Action 'closeTab' $shell) } catch { if (-not $app.WaitForExit(5000)) { throw } }
            [void]$app.WaitForExit(200)
        }
        if (-not $app.HasExited) { [void](Wait-For 'only tabs without a shell' { -not (Get-Panes | Where-Object alive) }) }
        # The last one may have been the last of all.
        if ($app.HasExited) { Close-App }
    }
    if ($app) { Step 'close what is left' { Close-App } }
    Add-Count 'times it ended by itself'
}

# ---- Files that are broken ----

$garbage = -join (1..4000 | ForEach-Object { [char](33 + $_ * 7919 % 90) })
$cut = '{"persistedWindowLayouts":[{"tabLayout":[{"action":"newTab"'
function New-Layout([object[]]$Actions) { @{ persistedWindowLayouts = @(@{ tabLayout = $Actions; initialPosition = '0,0'; initialSize = @{ width = 900; height = 500 } }) } }

# What is in settings.json, what is in state.json, and what has to be on screen then (nothing: it starts as if nothing was wrong).
$broken = [ordered]@{
    'settings.json that is cut off' = @{ settings = '{ "profiles": { "list": [ { "name": "Check shell",'; says = 'Failed to load settings' }
    'settings.json with no JSON in it' = @{ settings = $garbage; says = 'Failed to load settings' }
    'settings.json that is empty' = @{ settings = '' }
    'settings.json that is a list' = @{ settings = '[1, 2, 3]' }
    'settings.json with the wrong kind of everything' = @{ settings = '{ "profiles": 5, "actions": "x", "schemes": {}, "keybindings": 7, "themes": [1, "two", null], "theme": 3, "newTabMenu": {}, "integrations": [], "hyperlink.tooltipRules": 9, "defaultProfile": {} }'; says = 'Failed to load settings' }
    'settings.json without a profile' = @{ settings = '{ "profiles": { "list": [ ] }, "disabledProfileSources": ["Windows.Terminal.PowershellCore", "Windows.Terminal.Wsl", "Windows.Terminal.Azure"], "defaultProfile": "{99999999-9999-4999-8999-999999999999}" }' }
    'an action and a pane nobody knows' = @{ settings = Get-BaseSettings @{ actions = @(@{ id = 'Check.a'; command = 'exampleAction' }, @{ id = 'Check.b'; command = @{ action = 'newTab'; type = 'examplePane' } }, @{ id = 'Check.c'; command = 5 }, @{ id = 'Check.d'; command = @{ action = 'splitPane'; split = 'inside' } }, @{ command = $null }, 7); keybindings = @(@{ id = 'Check.a'; keys = 'ctrl+shift+nothing' }, @{ id = 'Check.b' }, 3); newTabMenu = @(@{ type = 'example' }, 4) } }
    'state.json with no JSON in it' = @{ settings = Get-BaseSettings $layout; state = $garbage }
    'state.json that is cut off' = @{ settings = Get-BaseSettings $layout; state = $cut }
    'state.json with the wrong kind of everything' = @{ settings = Get-BaseSettings $layout; state = '{ "persistedWindowLayouts": 5, "recentCommands": {}, "dismissedMessages": "x", "generatedProfiles": [1], "persistedWorkspaces": [], "persistedWindowGeometries": [1], "linkCardSizes": 3, "expandedSettingsGroups": "x", "settingsDialogWidth": "x" }' }
    'a layout with an action and a pane nobody knows' = @{ settings = Get-BaseSettings $layout; state = New-Layout @(@{ action = 'exampleAction' }, @{ action = 'newTab'; type = 'examplePane' }, @{ action = 'splitPane'; type = 'examplePane' }, @{ action = 'newTab'; profile = $shell; commandline = 'cmd.exe /d /k prompt ready$G' }, 5) }
    'a layout that is empty' = @{ settings = Get-BaseSettings $layout; state = New-Layout @() }
    'a layout with a program that is gone' = @{ settings = Get-BaseSettings $layout; state = New-Layout @(@{ action = 'newTab'; commandline = 'C:\files\gone.exe'; startingDirectory = 'Z:\gone' }, @{ action = 'moveFocus'; direction = 'left' }, @{ action = 'switchToTab'; index = 90 }) }
    'outside-control.json with no JSON in it' = @{ settings = Get-BaseSettings; outside = $garbage }
}

foreach ($name in $broken.Keys)
{
    $files = $broken[$name]
    Part $name $files.settings -State $files.state -Outside $files.outside -NoPane {
        Step "$name`: it is there" {
            [void](Wait-For 'the window with its tabs' { [Ui]::ById([Ui]::Window((Get-Window)), 'TabListView') } 30)
            if ($files.says) { [void](Wait-For "'$($files.says)'" { [Ui]::Describe([Ui]::Window((Get-Window))).Contains($files.says) }) }
            Save-Screen "broken-$($name -replace '[^\w]+', '-')"
        }
        Add-Count 'broken files'
    }
}

Part 'Broken while it runs' (Get-BaseSettings) {
    Step 'settings.json gets cut off' {
        Write-File 'settings.json' '{ "profiles": '
        [void](Wait-For 'a message' { [Ui]::Describe([Ui]::Window((Get-Window))).Contains('Failed to reload settings') })
        Save-Screen 'broken-while-it-runs'
    }
    Step 'settings.json is whole again' {
        [void][TestInput]::SetForegroundWindow((Get-Window))
        [TestInput]::Press(0x1B)
        Write-File 'settings.json' (Get-BaseSettings @{ tabPosition = 'left' })
        [void](Wait-For 'the tabs on the left' { Test-Edge 'left' })
    }
    Add-Count 'broken files'
}

# ---- And this check itself ----

# Mullion is made to crash here, and then one of the processes it starts, so that a check that can't see
# that any more doesn't go unnoticed.
foreach ($who in 'mullion.exe', 'OpenConsole.exe')
{
    $part = 'A crash on purpose'
    Write-Log "== $part, $who"
    $step = "make $who crash"
    $steps++
    try
    {
        Start-App (Get-BaseSettings @{ debugFeatures = $true })
        [void](Wait-For 'a shell' { Get-Panes | Where-Object alive } 60)
        $one = Wait-For $who { [Family]::Alive | Where-Object Name -eq $who | Select-Object -First 1 }
        if ($who -ne 'mullion.exe') { [Check]::Break((Get-Process -Id $one.Id)) }
        else { try { [void](Invoke-Action @{ action = 'multipleActions'; actions = @('breakIntoDebugger') }) } catch { } }
        for ($i = 0; $i -lt 80 -and -not ((Get-Crashed) -and (Get-Dumps)); $i++) { Start-Sleep -Milliseconds 250 }
        $trouble = Get-Trouble -Longer
        $dump = Get-Dumps | Select-Object -First 1
        if ($trouble.Kind -ne 'ended' -or $trouble.Id -ne $one.Id -or -not $dump) { throw "$one was made to crash, and this saw '$($trouble.Name) $($trouble.Kind)' and $($dump ? 'a' : 'no') dump" }
        Write-Log "      $($trouble.Name) $($trouble.Kind) with $($trouble.Code) and left $($dump.Name)"
        if ($who -ne 'mullion.exe') { Write-Log "      Mullion itself $($app.HasExited ? 'ended with 0x{0:x}' -f $app.ExitCode : 'is still there')" }
        Add-Count 'crashes noticed'
    }
    catch { Add-Failure 'was not checked' "$_ There were: $([Family]::Alive -join ', ')" }
    [Family]::Alive | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction Ignore }
    [void]$app.WaitForExit(10000)
    Start-Sleep -Milliseconds 500
    [Family]::Forget()
    Get-Dumps | Remove-Item
}

Complete-Check @{ 'times it ended by itself' = 3; 'tabs brought back' = 5; 'broken files' = $broken.Count + 1; 'crashes noticed' = 2 }
