# Every page again, with the full settings.json.
. "$PSScriptRoot\rich.ps1"

Part 'Pages' (Get-BaseSettings $with) {
    Step 'open the Settings' { Open-Settings }
    Visit-Pages
    Step 'open the colors' { Open-Page 'Profiles'; Push-Part (Wait-For 'the card for colors' { [Ui]::ById($content, 'ColorSchemesNavigator') }); [void](Wait-For 'the list' { [Ui]::ById($content, 'ColorSchemeListView') }) }
    Visit-Rows (Get-Trail) 'ColorSchemeListView' 'color schemes' 'ColorsHeader', 'DuplicateSchemeButton' # Those that come with the app can only be copied.
}

Complete-Check @{ pages = 40; 'color schemes' = 13 }
