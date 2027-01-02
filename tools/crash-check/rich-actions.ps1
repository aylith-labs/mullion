# The page of an action of every kind, with every argument it takes.
. "$PSScriptRoot\rich.ps1"

Part 'Actions' (Get-BaseSettings $with) {
    Step 'open the Settings' { Open-Settings }
    Step 'open the actions' { Push-Part (Wait-For 'the actions' { [Ui]::ById($nav, 'ActionsNavItem') }); [void](Wait-For 'the list' { [Ui]::ById($content, 'CommandsListView') }) }
    Visit-Rows (Get-Trail) 'CommandsListView' 'actions' 'CommandNameTextBox'
}

Complete-Check @{ actions = 250 }
