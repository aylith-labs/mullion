# Going through the Settings: every page, what opens from it, and the page of every action.

$editor = "$source\src\cascadia\TerminalSettingsEditor"
$seen = [Collections.Generic.HashSet[string]]::new()

function Open-Settings
{
    # They open in a window of their own, and the pipe takes that inside a list only.
    $answer = Invoke-Action @{ action = 'multipleActions'; actions = @(@{ action = 'openSettings'; target = 'settingsUI' }) }
    if (-not $answer.handled) { throw "openSettings was answered with $($answer | ConvertTo-Json -Compress)" }
    $settings = Wait-For 'the Settings' { Find-Settings } 30
    Write-Log "      they are in $($settings.Process)"
    $script:nav = $settings.Nav
    $script:front = $settings.Window
    $script:content = Wait-For 'a page in the Settings' { [Ui]::ById($nav, 'SettingsMainPage_ScrollViewer') }
}

# A page of Mullion's own can have a mark behind its name, which the name above the page doesn't have.
function Get-PlainName($Part) { $Part.Cached.Name -replace '\s*\u25C6$' }

# Where the page is that is shown: "Profiles > Defaults".
function Get-Trail { (Get-Crumbs | ForEach-Object { $_.Cached.Name }) -join ' > ' }

function Get-Crumbs
{
    $bar = [Ui]::ById($nav, 'NavigationBreadcrumbBar')
    # The first one is the "..." that a long trail is folded into. It is there in a short one too, unseen.
    if ($bar) { [Ui]::OfClass($bar, 'Microsoft.UI.Xaml.Controls.BreadcrumbBarItem') | Where-Object { $_.Cached.Name -ne 'More' } }
}

# The pages themselves, by the names and the tags they have in the XAML.
function Get-NavigationItems
{
    $xaml = Get-Content -Raw "$editor\MainPage.xaml"
    foreach ($item in [regex]::Matches($xaml, '(?s)<muxc:NavigationViewItem\s[^>]*?>'))
    {
        if ($item.Value -notmatch 'Tag="(\w+_Nav)"') { continue }
        $tag = $Matches[1]
        if ($item.Value -notmatch 'x:Name="(\w+)"') { throw "the item for $tag has no x:Name" }
        [pscustomobject]@{ Tag = $tag; Id = $Matches[1] }
    }
}

# A page is there once its name is, and something under it.
function Wait-Page([string]$Not, [string]$Is)
{
    $trail = Wait-For ($Is ? "the page $Is" : "another page than $Not") {
        $now = Get-Trail
        if ($now -and $now -ne $Not -and (-not $Is -or $now -eq $Is) -and [Ui]::First($content, [Windows.Automation.Condition]::TrueCondition)) { $now }
    }
    $trail
}

# Opens what is folded, and every list to choose from, and closes the lists again.
function Open-Folded
{
    $opened = @{}
    for ($round = 0; $round -lt 4; $round++)
    {
        $more = $false
        foreach ($part in [Ui]::OfClass($content, 'Microsoft.UI.Xaml.Controls.Expander'))
        {
            $id = $part.GetRuntimeId() -join '.'
            if ($opened[$id] -or -not $part.Cached.IsEnabled) { continue }
            $opened[$id] = $true
            $pattern = Get-Pattern $part ([Windows.Automation.ExpandCollapsePattern])
            if ($pattern.Current.ExpandCollapseState -eq 'Collapsed') { $pattern.Expand(); $more = $true; Add-Count 'groups opened' }
        }
        if (-not $more) { break }
        Start-Sleep -Milliseconds 100
    }
    foreach ($part in [Ui]::OfClass($content, 'ComboBox'))
    {
        if (-not $part.Cached.IsEnabled -or -not $part.Cached.IsExpandCollapsePatternAvailable) { continue }
        $pattern = Get-Pattern $part ([Windows.Automation.ExpandCollapsePattern])
        $pattern.Expand()
        $pattern.Collapse()
        Add-Count 'lists opened'
    }
}

# What leads to another page from here.
function Get-Ways
{
    @([Ui]::OfClass($content, 'SettingsCard') | Where-Object { $_.Cached.ControlType -eq [Windows.Automation.ControlType]::Button -and $_.Cached.IsEnabled })
}

function Push-Crumb([int]$Index)
{
    Push-Part @(Get-Crumbs)[$Index]
}

# The page that is shown, and then every page that opens from it. $Way is how to get here again: the
# page on the left, and then which card on each page.
function Visit-Page([string]$Trail, [object[]]$Way = @($Trail))
{
    if (-not $seen.Add($Trail)) { return }
    Add-Count 'pages'
    Step "$Trail`: open everything on it" {
        Open-Folded
        $file = "$Results\page-$Trail" -replace '[^\w-]+(?=[^\\]*$)', '-'
        if ($Way.Count -eq 1) { Save-Screen ([IO.Path]::GetFileName($file)) }
    }
    $ways = @(Get-Ways | ForEach-Object { $_.Cached.Name })
    for ($i = 0; $i -lt $ways.Count; $i++)
    {
        $there = Step "$Trail > $($ways[$i])" {
            $now = Get-Ways
            if ($now.Count -lt $ways.Count) { Open-Folded; $now = Get-Ways }
            if ($now.Count -ne $ways.Count) { throw "$($now.Count) cards lead on from this page, and there were $($ways.Count)" }
            Push-Part $now[$i]
            Wait-Page -Not $Trail
        }
        Visit-Page $there ($Way + $i)
        Step "$Trail`: back" {
            if ($there.StartsWith("$Trail > ")) { Push-Crumb (($Trail -split ' > ').Count - 1) } else { Open-Again $Way }
            [void](Wait-Page -Is $Trail)
        }
    }
}

# A page by its name on the left.
function Open-Page([string]$Name)
{
    $item = [Ui]::All($nav, [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ClassNameProperty, 'Microsoft.UI.Xaml.Controls.NavigationViewItem')) | Where-Object { (Get-PlainName $_) -eq $Name } | Select-Object -First 1
    if (-not $item) { throw "there is no page $Name" }
    Push-Part $item
}

# Goes to a page the long way: a card can lead to a page that isn't under the one it is on.
function Open-Again([object[]]$Way)
{
    Open-Page $Way[0]
    [void](Wait-Page -Is $Way[0])
    foreach ($card in $Way | Select-Object -Skip 1)
    {
        $from = Get-Trail
        Open-Folded
        Push-Part (Get-Ways)[$card]
        [void](Wait-Page -Not $from)
    }
}

function Visit-Pages
{
    $items = @(Get-NavigationItems)
    $tags = @([regex]::Matches((Get-Content -Raw "$editor\NavConstants.h"), 'L"(\w+_Nav)"') | ForEach-Object { $_.Groups[1].Value })
    # These two open from a card on the page for profiles.
    $cards = @{ GlobalProfile_Nav = 'DefaultsNavigator'; ColorSchemes_Nav = 'ColorSchemesNavigator' }
    $visited = @{}
    foreach ($item in $items)
    {
        $before = Get-Trail
        $trail = Step "open $($item.Tag)" {
            $part = Wait-For $item.Id { [Ui]::ById($nav, $item.Id) }
            Push-Part $part
            [void](Wait-For "$($item.Id) to be the one chosen" { (Get-Pattern $part ([Windows.Automation.SelectionItemPattern])).Current.IsSelected })
            Wait-Page -Is (Get-PlainName $part)
        }
        $visited[$item.Tag] = $true
        foreach ($tag in $cards.Keys) { if ([Ui]::ById($content, $cards[$tag])) { $visited[$tag] = $true } }
        Visit-Page $trail
    }
    Step 'every page was opened' {
        $missed = @($tags | Where-Object { -not $visited[$_] })
        if ($tags.Count -lt 10 -or $missed) { throw "$($tags.Count) pages have a tag in NavConstants.h, and this never opened: $($missed -join ', ')" }
    }
    Add-Count 'pages with a tag' $visited.Count
}

# Opens the rows of a list one after the other. One of $Done says that the page behind it is there.
function Visit-Rows([string]$Trail, [string]$List, [string]$What, [string[]]$Done)
{
    $count = Step "$Trail`: read the list" {
        $rows = Wait-For $List { [Ui]::ById($content, $List) }
        $names = [Ui]::Items($rows)
        $names.Count
    }
    for ($i = 0; $i -lt $count; $i++)
    {
        Step "$Trail > $What $($i + 1) of $count" {
            $rows = Wait-For $List { [Ui]::ById($content, $List) }
            $row = [Ui]::Item($rows, $i)
            $script:step += ", $($row.Current.Name)"
            Push-Part $row
            [void](Wait-For "$Done" { $Done | ForEach-Object { [Ui]::ById($content, $_) } })
        }
        Add-Count $What
        Step "$Trail`: back from $What $($i + 1)" {
            Push-Crumb (($Trail -split ' > ').Count - 1)
            [void](Wait-Page -Is $Trail)
        }
    }
    if ($count -eq 0) { Step "$Trail`: has rows" { throw "$List is empty" } }
}
