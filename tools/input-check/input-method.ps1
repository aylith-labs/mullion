# Japanese, typed through an input method: in a page, and in the address box, which XAML draws.
# The screenshots show whether the list of words is at the text.
param([string]$Copy = 'C:\MullionTest', [string]$Results = 'C:\results')
. "$PSScriptRoot\common.ps1" -Copy $Copy -Results $Results

Start-Page '/typing'
for ($try = 0; $try -lt 4 -and [TestInput]::Layout($app.MainWindowHandle) -ne '0411'; $try++)
{
    [TestInput]::Press(0x5B, 0x20)
    Start-Sleep 2
}
Test-That 'The keyboard is Japanese' ([TestInput]::Layout($app.MainWindowHandle) -eq '0411')

# The key that turns it on. With the first letter it asks about being the default one.
[TestInput]::Press(0x19)
Start-Sleep 1
Write-Text 'a'
Start-Sleep 4
Get-Process GoogleIMEJaTool -ErrorAction SilentlyContinue | ForEach-Object { $_.Kill() }
[void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
Start-Sleep 1
[TestInput]::Press(0x1B)
[TestInput]::Press(0x1B)
Start-Sleep 1

$from = Get-PageEventCount
Write-Text 'nihongo'
Start-Sleep 2
Save-Screen '1-typed'
Test-That 'The page gets what is being typed' ((Get-PageEvent $from 'compositionupdate')[-1].data -eq 'にほんご')
[TestInput]::Press(0x20)
Start-Sleep 1
Save-Screen '2-chosen'
[TestInput]::Press(0x0D)
Start-Sleep 1
$end = Get-PageEvent $from 'compositionend'
Test-That 'The page gets the word' ($end.Count -eq 1 -and $end[0].data -eq '日本語')

$from = Get-PageEventCount
[TestInput]::Press(0x11, 0x4C)
Start-Sleep 1
Write-Text 'nihongo'
Start-Sleep 2
Save-Screen '3-address-box'
Test-That 'The page gets nothing of what is typed in the address box' ((Get-PageEvent $from @('input', 'compositionupdate')).Count -eq 0)
[TestInput]::Press(0x1B)
[TestInput]::Press(0x1B)
Start-Sleep 1
Write-Text 'hai'
Start-Sleep 1
Save-Screen '4-back'
Test-That 'Back in the page, it gets it again' ((Get-PageEvent $from 'compositionupdate')[-1].data -eq 'はい')
Stop-Page
