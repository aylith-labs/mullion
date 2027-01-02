# Every kind of pane, and the window with its tabs on each edge, in light and in dark, with the Settings
# in each of the places they can be.
. "$PSScriptRoot\common.ps1"

# ---- Panes ----

$shelf = 'C:\files'
[void](New-Item -ItemType Directory -Force $shelf)
Set-Content "$shelf\drawing.svg" '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><circle cx="5" cy="5" r="4"/></svg>'
$kinds = [ordered]@{
    shell = @{ }; scratchpad = @{ type = 'scratchpad' }; settings = @{ type = 'settings' }; snippets = @{ type = 'snippets' }; activity = @{ type = 'activity' }
    browser = @{ type = 'browser'; url = 'https://example.com/' }; viewer = @{ type = 'viewer'; path = "$shelf\drawing.svg" }
    link = @{ type = 'x-link-preview' }; markdown = @{ type = 'x-markdown' }; gone = @{ type = 'example' }
}
# A web page and a file open for a person only, never for the pipe. So these all go by a key: ctrl+shift+alt and a letter.
$actions = [Collections.Generic.List[object]]::new()
$bindings = [Collections.Generic.List[object]]::new()
$keys = @{}
function Add-Key([string]$Name, $Action)
{
    $letter = [char]([int][char]'a' + $keys.Count)
    $actions.Add(@{ id = "Check.$Name"; name = "Check $Name"; command = $Action })
    $bindings.Add(@{ id = "Check.$Name"; keys = "ctrl+shift+alt+$letter" })
    $keys[$Name] = 0x11, 0x10, 0x12, [int][char]::ToUpper($letter)
}
foreach ($kind in $kinds.Keys)
{
    Add-Key "split.$kind" (@{ action = 'splitPane'; split = 'right' } + $kinds[$kind])
    Add-Key "tab.$kind" (@{ action = 'newTab' } + $kinds[$kind])
}

function Push-Key([string]$Name)
{
    Set-Foreground
    [TestInput]::Press([int[]]$keys[$Name])
}

# What is between two panes, to drag.
function Get-Splitter { [Ui]::OfType([Ui]::Window((Get-Window)), [Windows.Automation.ControlType]::Thumb) | Where-Object { $_.Cached.Name -like 'Resize the *' } | Select-Object -First 1 }

Part 'Panes' (Get-BaseSettings @{ actions = $actions; keybindings = $bindings; paneTitlebarVisibility = 'always' }) {
    foreach ($kind in $kinds.Keys)
    {
        # Nobody knows this kind, so nothing may open.
        $opens = $kind -ne 'gone'
        Step "$kind in a tab" {
            Push-Key "tab.$kind"
            if ($opens) { [void](Wait-For 'the tab' { (Get-Tabs).Count -eq 2 } 15) }
            Start-Sleep -Milliseconds 500
            Save-Screen "tab-$kind"
        }
        if ($opens)
        {
            Step "$kind in a tab: close" {
                Push-Part ([Ui]::ById((Get-Tabs)[1], 'CloseButton'))
                [void](Wait-For 'the tab to be gone' { (Get-Tabs).Count -eq 1 } 15)
            }
        }
        Step "$kind beside a shell" {
            # The keyboard goes back to the shell, which is the one that hears the keys.
            [TestInput]::Click(400, 600)
            Push-Key "split.$kind"
            if ($opens) { [void](Wait-For 'the pane' { Get-Splitter } 15) }
            Start-Sleep -Milliseconds 500
            Save-Screen "pane-$kind"
        }
        foreach ($action in 'togglePaneZoom', 'togglePaneZoom', 'toggleSplitOrientation', @{ action = 'swapPane'; direction = 'previous' }, @{ action = 'moveFocus'; direction = 'previous' }, 'togglePaneZoom', 'togglePaneZoom', @{ action = 'resizePane'; direction = 'down' }, 'equalizePanes')
        {
            Step "$kind beside a shell, $($action -is [string] ? $action : $action.action)" { [void](Invoke-Action $action); Start-Sleep -Milliseconds 100 }
        }
        Step "$kind beside a shell: close" {
            [void](Invoke-Action 'closeOtherPanes')
            [void](Wait-For 'the pane to be gone' { -not (Get-Splitter) } 15)
        }
        Add-Count 'kinds of panes'
    }
}

# ---- Edges and themes ----

# How light the window is, from 0 to 1.
function Get-Light
{
    $size = [Windows.Forms.SystemInformation]::PrimaryMonitorSize
    $image = [Drawing.Bitmap]::new($size.Width, $size.Height)
    $graphics = [Drawing.Graphics]::FromImage($image)
    $graphics.CopyFromScreen(0, 0, 0, 0, $size)
    $sum = 0
    for ($i = 0; $i -lt 400; $i++) { $sum += $image.GetPixel(($i * 97) % $size.Width, ($i * 61) % ($size.Height - 60)).GetBrightness() }
    $graphics.Dispose()
    $image.Dispose()
    $sum / 400
}

function Switch-Theme([bool]$Light)
{
    Set-ItemProperty HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Themes\Personalize AppsUseLightTheme ([int]$Light)
    [Check]::TellTheme()
}

# Opens the Settings, and looks at each page of the navigation for a moment.
function Show-Settings
{
    # With the Settings in a window of their own the pipe takes this inside a list only.
    [void](Invoke-Action @{ action = 'multipleActions'; actions = @(@{ action = 'openSettings'; target = 'settingsUI' }) })
    $nav = (Wait-For 'the Settings' { Find-Settings } 30).Nav
    $items = Wait-For 'its pages' { $all = @([Ui]::OfClass($nav, 'Microsoft.UI.Xaml.Controls.NavigationViewItem')); if ($all.Count -gt 10) { , $all } }
    foreach ($item in $items | Where-Object { $_.Cached.AutomationId -like '*NavItem' })
    {
        Push-Part $item
        [void](Wait-For "$($item.Cached.AutomationId) to be the one chosen" { (Get-Pattern $item ([Windows.Automation.SelectionItemPattern])).Current.IsSelected })
        Add-Count 'pages looked at'
    }
}

$edges = 'left', 'bottom', 'right', 'top'
Part 'Edges' (Get-BaseSettings @{ settingsUIHost = 'tab' }) {
    Step 'open tabs and panes' {
        foreach ($action in @(
                @{ action = 'splitPane'; split = 'right' }, @{ action = 'splitPane'; split = 'down'; type = 'snippets' }, @{ action = 'newTab'; type = 'scratchpad' }, @{ action = 'newTab'; type = 'activity' }
                @{ action = 'groupTab'; name = 'Example'; color = '#AA3366' }, 'newTab', 'toggleTabPinned', @{ action = 'setTabColor'; color = '#336699' }, 'newTab'))
        {
            [void](Invoke-Action $action)
        }
        Show-Settings
    }
    foreach ($edge in $edges)
    {
        # It follows the theme from corner to corner, and a shell doesn't.
        Step "tabs: $edge, go to the Settings" { [void](Invoke-Action @{ action = 'openSettings'; target = 'settingsUI' }) }
        Step "tabs: $edge" {
            Write-File 'settings.json' (Get-BaseSettings @{ tabPosition = $edge; settingsUIHost = 'tab' })
            [void](Wait-For "the tabs: $edge" { Test-Edge $edge })
        }
        foreach ($light in $false, $true)
        {
            $name = "tabs: $edge, $($light ? 'light' : 'dark')"
            Step $name {
                Switch-Theme $light
                [void](Wait-For ($light ? 'light' : 'dark') { ((Get-Light) -gt 0.5) -eq $light })
                Save-Screen "edge-$edge-$($light ? 'light' : 'dark')"
            }
            Add-Count 'theme flips'
        }
        foreach ($action in 'newTab', 'openTabRenamer', 'openTabColorPicker', 'openNewTabDropdown', 'tabSearch', 'commandPalette', 'toggleTabGroup', 'toggleTabGroup', 'toggleFocusMode', 'toggleFocusMode', 'toggleFullscreen', 'toggleFullscreen', @{ action = 'moveTab'; direction = 'backward' }, 'toggleTabPinned', 'toggleTabPinned', 'nextTab', 'closeTab')
        {
            Step "tabs: $edge, $($action -is [string] ? $action : $action.action)" { [void](Invoke-Action $action); Start-Sleep -Milliseconds 150; Set-Foreground; [TestInput]::Press(0x1B) }
        }
        Add-Count 'edges'
    }
}

foreach ($place in 'dialog', 'window')
{
    Part "Settings in a $place" (Get-BaseSettings @{ settingsUIHost = $place }) {
        Step "open the Settings in a $place" { Show-Settings; Save-Screen "settings-$place" }
        foreach ($light in $false, $true) { Step "Settings in a $place, $($light ? 'light' : 'dark')" { Switch-Theme $light; Start-Sleep -Milliseconds 700 } }
        Step "close the Settings in a $place" {
            if ($place -eq 'dialog') { Set-Foreground; [TestInput]::Press(0x1B) }
            else { [void][Check]::PostMessageW((Find-Settings).Window, 0x10, 0, 0) }
            [void](Wait-For 'the Settings to be gone' { -not (Find-Settings) })
        }
        Step "open the Settings in a $place again" { Show-Settings }
        Add-Count 'places for the Settings'
    }
}

Complete-Check @{ 'kinds of panes' = $kinds.Count; edges = 4; 'theme flips' = 8; 'places for the Settings' = 2; 'pages looked at' = 60 }
