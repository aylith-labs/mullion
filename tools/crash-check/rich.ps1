# The Settings again, with a settings.json that has some of everything: profiles with every setting,
# colors, an action of every kind, rules for links, integrations, a menu with folders, an extension.
. "$PSScriptRoot\common.ps1"
. "$PSScriptRoot\pages.ps1"

$shelf = 'C:\files'
[void](New-Item -ItemType Directory -Force $shelf)
$picture = [Drawing.Bitmap]::new(64, 64)
[Drawing.Graphics]::FromImage($picture).Clear([Drawing.Color]::SteelBlue)
$picture.Save("$shelf\picture.png")

# ---- An action of every kind ----

# What an argument may be. The names come from the table that says which ones there are.
$values = @{
    dismissSelection = $true; singleLine = $true; withControlSequences = $true; copyFormatting = 'html'
    type = ''; commandline = 'cmd.exe /k echo example'; startingDirectory = 'C:\'; tabTitle = 'Example'; tabColor = '#336699'; index = 1
    profile = 'Everything'; suppressApplicationTitle = $true; colorScheme = 'Example 1'; elevate = $false; reloadEnvironmentVariables = $false
    appendCommandLine = $false; resumeCommand = 'example resume'; sessionId = '{22222222-2222-4222-8222-222222222222}'; url = 'https://example.com/'; path = "$shelf\picture.png"
    tabSwitcherMode = 'mru'; input = "echo example`r"; split = 'right'; splitMode = 'duplicate'; size = 0.4; delta = 2; rowsToScroll = 3
    color = '#AA3366'; amount = 10; target = 'settingsUI'; isFocusMode = $false; isFullScreen = $false; isMaximized = $true; title = 'Example'
    launchMode = 'commandLine'; name = 'Example'; queryUrl = 'https://example.com/?q=%s'; text = 'example'; desktop = 'toCurrent'; monitor = 'toMouse'
    toggleVisibility = $true; dropdownDuration = 100; id = 1; clear = 'screen'; opacity = 10; relative = $true; source = 'all'; useCommandline = $true
    foreground = '#FFFFFF'; background = '#202020'; matchMode = 'all'; linkAction = 'copy'; collapsed = $true; window = 'Example'; keyChord = 'ctrl+alt+e'
    actions = @('find', @{ action = 'setTabColor'; color = '#123456' }, @{ action = 'splitPane'; type = 'snippets' }, @{ action = 'multipleActions'; actions = @('nextTab', 'prevTab') })
}
$directions = @{ moveTab = 'forward'; moveTabGroup = 'backward'; findMatch = 'prev'; scrollToMark = 'next'; selectCommand = 'prev'; selectOutput = 'next'; moveFocus = 'previousInOrder'; swapPane = 'parent' }
# Without these there is no such action, so there is no plain one.
$needed = @{ resizePane = 'direction'; moveFocus = 'direction'; swapPane = 'direction'; findMatch = 'direction'; moveTab = 'direction'; moveTabGroup = 'direction'; setColorScheme = 'colorScheme'; sendInput = 'input'; wt = 'commandline'; multipleActions = 'actions' }
$contents = [ordered]@{
    terminal = @{ profile = 'Everything' }; scratchpad = @{ type = 'scratchpad' }; settings = @{ type = 'settings' }; snippets = @{ type = 'snippets' }; activity = @{ type = 'activity' }
    browser = @{ type = 'browser'; url = 'https://example.com/' }; viewer = @{ type = 'viewer'; path = "$shelf\picture.png" }; link = @{ type = 'x-link-preview' }; markdown = @{ type = 'x-markdown' }; unknown = @{ type = 'example' }
}

function Get-EveryAction
{
    $table = Get-Content -Raw "$source\src\cascadia\inc\OutsideControlActionTable.h"
    $terminal = [regex]::Match($table, '#define OUTSIDE_NEW_TERMINAL "([^"]*)"').Groups[1].Value
    foreach ($one in [regex]::Matches($table, '(?m)^\s*\{ "(\w+)", "([^"]+)", ("[^"]*")?\s*(OUTSIDE_NEW_TERMINAL)?'))
    {
        $key = $one.Groups[2].Value
        $arguments = @("$($one.Groups[3].Value.Trim('"')) $($one.Groups[4].Success ? $terminal : '')" -split ' ' | Where-Object { $_ } | ForEach-Object { $_.TrimStart('!') } | Where-Object { $_ -ne '__content' })
        if (-not $needed[$key]) { @{ id = "Check.$key"; name = "Plain $key"; command = $key } }
        if (-not $arguments) { continue }
        $full = @{ action = $key }
        foreach ($argument in $arguments)
        {
            $value = $argument -eq 'direction' ? ($directions[$key] ?? 'left') : $values[$argument]
            if ($null -eq $value) { Write-Host "::warning::$key has an argument this has no example for: $argument"; continue }
            if ($value -ne '') { $full[$argument] = $value }
        }
        # A name from a list is another list for these.
        if ($key -eq 'adjustFontSize') { $full.delta = -1 }
        @{ id = "Check.$key.full"; name = "Full $key"; command = $full }
        if ($one.Groups[4].Success)
        {
            foreach ($kind in $contents.Keys) { @{ id = "Check.$key.$kind"; name = "$key $kind"; command = @{ action = $key } + $contents[$kind] } }
        }
    }
    @{ name = 'Example group'; commands = @(@{ name = 'Inside'; command = 'find' }, @{ name = 'Every profile'; iterateOn = 'profiles'; command = @{ action = 'newTab'; profile = '${profile.name}' } }) }
    @{ name = 'Scheme ${scheme.name}'; iterateOn = 'schemes'; command = @{ action = 'setColorScheme'; colorScheme = '${scheme.name}' } }
    # One without a name and an id, like most people write them, and two with an icon.
    @{ command = @{ action = 'splitPane'; type = 'browser'; url = 'https://example.org/' } }
    @{ id = 'Check.icon.picture'; name = 'With a picture'; icon = "$shelf\picture.png"; command = 'find' }
    @{ id = 'Check.icon.missing'; name = 'With a picture that is gone'; icon = "$shelf\gone.png"; command = 'find' }
}

# ---- Everything else ----

$black = '#101418'
function New-Scheme([string]$Name, [int]$Shade)
{
    $scheme = @{ name = $Name; background = $black; foreground = '#E0E0E0'; cursorColor = '#FFFFFF'; selectionBackground = '#335577' }
    foreach ($color in 'black', 'red', 'green', 'yellow', 'blue', 'purple', 'cyan', 'white')
    {
        $scheme[$color] = '#{0:X2}6090' -f ($Shade * 7 % 256)
        $scheme["bright$($color.Substring(0, 1).ToUpper())$($color.Substring(1))"] = '#{0:X2}90C0' -f ($Shade * 11 % 256)
    }
    $scheme
}

$looks = @{
    colorScheme = @{ light = 'Example 1'; dark = 'Example 2' }; foreground = '#DDEEFF'; background = '#102030'; selectionBackground = '#405060'; cursorColor = '#FF8800'
    cursorShape = 'vintage'; cursorHeight = 40; backgroundImage = "$shelf\picture.png"; backgroundImageOpacity = 0.3; backgroundImageStretchMode = 'uniform'; backgroundImageAlignment = 'topRight'
    backgroundGradient = @('#102030', '#304050', '#203010'); backgroundGradientMotion = 'drift'; 'experimental.retroTerminalEffect' = $true; shaders = @("$shelf\gone.hlsl", 'ms-appx:///gone.hlsl'); shaderAnimation = 'always'
    intenseTextStyle = 'all'; adjustIndistinguishableColors = 'always'; useAcrylic = $true; opacity = 70
}
$everything = @{
    guid = '{33333333-3333-4333-8333-333333333333}'; name = 'Everything'; commandline = 'cmd.exe /k echo example'; startingDirectory = '%USERPROFILE%'; icon = "$shelf\picture.png"
    tabTitle = 'Example'; tabColor = '#336699'; suppressApplicationTitle = $true; closeOnExit = 'never'; historySize = 5000; snapOnInput = $false; altGrAliasing = $false; antialiasingMode = 'cleartype'; scrollbarState = 'always'
    padding = '1, 2, 3, 4'; bellStyle = @('audible', 'window', 'taskbar'); bellSound = @("$shelf\gone.wav", 'C:\Windows\Media\ding.wav'); environment = @{ EXAMPLE = 'one'; OTHER = '%EXAMPLE%;two' }
    rightClickContextMenu = $true; elevate = $false; shellIntegration = $false; keepRunning = $true; autoMarkPrompts = $true; showMarksOnScrollbar = $true; notifyOnCommandFinish = 'always'; notifyOnCommandFinishAfter = 3; notifyOnCommandFinishAction = @('tab', 'taskbar')
    watchFor = @('example', 'error:'); watchForAction = 'tab'; 'compatibility.allowDECRQCRA' = $true; 'compatibility.allowOSC777' = $true; tmuxControl = $true; pathTranslationStyle = 'wsl'; dragDropDelimiter = ', '
    font = @{ face = 'Cascadia Mono, Consolas, Gone Font'; size = 13.5; weight = 'semi-light'; axes = @{ wght = 350; slnt = -5 }; features = @{ ss01 = 1; calt = 0 }; boldFace = 'Consolas'; boldWeight = 800; italicFace = 'Gone Font'; ranges = @('U+2500-257F: Consolas', 'U+E000-F8FF: Gone Font'); cellWidth = '0.6'; cellHeight = '1.3'; builtinGlyphs = $false; colorGlyphs = $false }
    unfocusedAppearance = $looks
} + $looks

$with = @{
    actions = @(Get-EveryAction)
    keybindings = @(@{ id = 'Check.newTab.browser'; keys = 'ctrl+alt+f1' }, @{ id = 'Check.newTab.browser'; keys = 'ctrl+alt+f2' }, @{ id = 'Check.find'; keys = 'ctrl+alt+f3' }, @{ id = 'Check.gone'; keys = 'ctrl+alt+f4' }, @{ id = $null; keys = 'ctrl+shift+w' })
    schemes = @(1..12 | ForEach-Object { New-Scheme "Example $_" $_ })
    themes = @(
        @{ name = 'Example theme'; window = @{ applicationTheme = 'light'; frame = 'accent'; unfocusedFrame = '#445566'; useMica = $true; 'experimental.rainbowFrame' = $true }; settings = @{ theme = 'dark' }; tabRow = @{ background = 'terminalBackground'; unfocusedBackground = '#11223344' }; tab = @{ background = 'accent'; unfocusedBackground = '#00000000'; iconStyle = 'monochrome'; showCloseButton = 'hover' } }
        @{ name = 'Empty theme' }
    )
    theme = @{ light = 'Example theme'; dark = 'dark' }
    profiles = @{
        defaults = @{ font = @{ size = 11 }; colorScheme = 'Example 3' }
        list = @(
            @{ guid = $shell; name = 'Check shell'; commandline = 'cmd.exe /d /k prompt ready$G' }
            $everything
            @{ guid = '{44444444-4444-4444-8444-444444444444}'; name = 'Letter as icon'; icon = 'A'; commandline = "$shelf\gone.exe" }
            @{ guid = '{55555555-5555-4555-8555-555555555555}'; name = 'Hidden one'; hidden = $true; colorScheme = 'Gone scheme' }
            @{ guid = '{66666666-6666-4666-8666-666666666666}'; name = 'Left behind'; source = 'Example.Gone' }
            @{ name = 'No guid'; commandline = 'powershell.exe'; icon = 'none' }
        )
    }
    'hyperlink.tooltipRules' = @(
        @{ name = 'Example pages'; match = 'link'; schemes = @('https', 'http'); pattern = '^https://example\.com/'; showDelay = 10; hideDelay = 20; maxWidth = 300; buttons = @('copyLink', 'showInPane', 'open'); showInPane = $true; primaryAction = 'copy'; alternativeAction = 'Check.find'; actions = @(@{ name = 'Example'; id = 'Check.find'; icon = 'A' }, @{ name = 'Gone'; id = 'Check.gone' }) }
        @{ name = 'Example keys'; match = 'text'; integration = 'jira'; pattern = '\bEXMPL-\d+\b' }
        @{ name = 'Example pictures'; match = 'link'; schemes = @('file'); fileTypeGroup = 'image'; preview = $true }
        @{ name = 'Example files'; match = 'link'; schemes = @('file'); extensions = @('.one', 'two'); enabled = $false }
        @{ name = 'Broken pattern'; match = 'text'; pattern = '([' }
        @{ name = 'Gone integration'; match = 'link'; integration = 'gone'; pattern = '.' }
        @{ }
    )
    'hyperlink.webDetails' = 'ask'
    'hyperlink.webDetailsSites' = @('example.com', 'example.org')
    'hyperlink.fieldRows' = @{ web = @(, @('title', 'site')); image = @(, @('gone')) }
    'hyperlink.manualRuleOrder' = $false
    integrations = @{
        jira = @{ enabled = $true; settings = @{ host = 'example.atlassian.net' }; fields = @{ gone = $true }; tabs = @{ gone = $false } }
        github = @{ enabled = $true; settings = @{ repoOwners = 'example'; autoPickOwner = 'true' }; fields = @('title', 'state') }
        stith = @{ enabled = $true; settings = @{ baseUrl = 'https://stith.example.com' } }
        gone = @{ enabled = $true; settings = @{ example = 'one' } }
    }
    newTabMenu = @(
        @{ type = 'folder'; name = 'Example folder'; icon = 'A'; inline = 'never'; allowEmpty = $true; entries = @(@{ type = 'profile'; profile = 'Everything'; icon = "$shelf\picture.png" }, @{ type = 'separator' }, @{ type = 'folder'; name = 'Inner folder'; entries = @(@{ type = 'matchProfiles'; name = '^Left' }, @{ type = 'action'; id = 'Check.newTab.browser' }) }, @{ type = 'folder'; name = 'Empty folder'; allowEmpty = $true; entries = @() }) }
        @{ type = 'separator' }, @{ type = 'action'; id = 'Check.newTab.viewer'; icon = 'B' }, @{ type = 'action'; id = 'Check.gone' }, @{ type = 'profile'; profile = 'Gone profile' }
        @{ type = 'matchProfiles'; commandline = 'powershell' }, @{ type = 'matchProfiles'; source = 'Example.Gone' }, @{ type = 'remainingProfiles' }
    )
    disabledProfileSources = @('Windows.Terminal.Wsl')
    viMode = $true; streamerModeHide = @('example'); moreAgents = @('example-agent'); resumeExtraPrograms = @('example'); resumeExcludedPrograms = @('other'); showTabIndex = $true; inactivePaneDim = 20; inactivePaneDimColor = '#102030'
    paneTitlebarVisibility = 'always'; tabWidthMode = 'titleLength'; 'aylith.imprint' = $true; debugFeatures = $true; launchMode = 'maximized'
}

# An extension brings a profile and colors of its own, and changes one that is there.
$pack = New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\Microsoft\Windows Terminal\Fragments\ExamplePack"
@{
    profiles = @(@{ guid = '{77777777-7777-4777-8777-777777777777}'; name = 'From an extension'; commandline = 'cmd.exe'; colorScheme = 'Extension colors' }, @{ updates = '{33333333-3333-4333-8333-333333333333}'; tabTitle = 'Changed' })
    schemes = @(New-Scheme 'Extension colors' 20)
} | ConvertTo-Json -Depth 9 | Set-Content "$pack\pack.json"
