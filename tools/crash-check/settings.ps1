# The Settings with the settings a new installation has: every page, and the page of every action.
. "$PSScriptRoot\common.ps1"
. "$PSScriptRoot\pages.ps1"

Part 'Settings' (Get-BaseSettings) {
    Step 'open the Settings' { Open-Settings }
    Visit-Pages
}

Part 'Actions' (Get-BaseSettings) {
    Step 'open the Settings' { Open-Settings }
    Step 'open the actions' { Push-Part (Wait-For 'the actions' { [Ui]::ById($nav, 'ActionsNavItem') }); [void](Wait-For 'the list' { [Ui]::ById($content, 'CommandsListView') }) }
    Visit-Rows (Get-Trail) 'CommandsListView' 'actions' 'CommandNameTextBox'
}

Complete-Check @{ pages = 17; actions = 100 }
