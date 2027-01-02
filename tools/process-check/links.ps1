# Runs in a tab of the test: writes links with these names, one in each row.
param([string]$Base, [string[]]$Names)

$text = "`e[2J`e[H"
foreach ($name in $Names) { $text += "`e]8;;$Base/$name`e\$name`e]8;;`e\`r`n" }
[Console]::Out.Write($text)
