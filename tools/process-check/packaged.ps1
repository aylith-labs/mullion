# The same with a package, which is how Mullion is installed: its processes are in a job already, and
# have an identity. Needs the build in C:\payload and the XAML package that New-PortableTestCopy.ps1
# has fetched. Like the others, only on a GitHub runner: common.ps1 stops it anywhere else.
. "$PSScriptRoot\common.ps1" -Results 'C:\results'
& "$PSScriptRoot\files.ps1" -Folder $files
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Token.cs")
$began = Get-Date
$from = 'C:\payload\test-staged'

$key = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock'
[void](New-Item $key -Force)
Set-ItemProperty $key AllowDevelopmentWithoutDevLicense 1 -Type DWord
Add-AppxPackage "$([IO.Path]::GetTempPath())\mullion-xaml-2.8.4\tools\AppX\x64\Release\Microsoft.UI.Xaml.2.8.appx" -ErrorAction Continue
Add-AppxPackage -Register "$from\AppxManifest.xml"
$package = Get-AppxPackage WindowsTerminalTest
$package | Format-List Name, InstallLocation, Status | Out-String | Out-Host
$alias = ([xml](Get-Content -Raw "$from\AppxManifest.xml")).SelectSingleNode("//*[local-name()='ExecutionAlias']").Alias

$copy = $from
Write-Settings -settings "$env:LOCALAPPDATA\Packages\$($package.PackageFamilyName)\LocalState"
$first = Start-Mullion $from {
    Start-Process "$env:LOCALAPPDATA\Microsoft\WindowsApps\$alias"
    (Wait-For 30 { Get-CimInstance Win32_Process -Filter "Name='mullion.exe'" | Where-Object ExecutablePath -like "$from\*" })[0].ProcessId
}

Send-Line $first "& '$PSScriptRoot\show.ps1' $files crash.png,failfast.png,good.png -Say one"
Test-That 'pictures that crash the reader are left out, and the text after them comes' ([bool](Wait-For 20 { (Get-Text $first) -match 'one ends' }))
Test-That 'the next picture is there' ([bool](Wait-For 5 { (Measure-Color 255 0 0) -gt 2000 }))
Save-Screen 'packaged'
$reader = @(Get-Reader)
Test-That 'there is one reader' ($reader.Count -eq 1)
$level = $reader ? [TestToken]::Integrity($reader[0].ProcessId) : 0
Test-That ('its integrity is low: {0:x}' -f $level) ($level -eq 0x1000)
Send-Line $first "cls; & '$PSScriptRoot\show.ps1' $files hang.png,good.png -Say two"
Test-That 'one that hangs is left out' ([bool](Wait-For 30 { (Get-Text $first) -match 'two ends' }) -and [bool](Wait-For 5 { (Measure-Color 255 0 0) -gt 2000 }))
Test-That 'the shell works' (Test-Works $first)
Test-That 'after half a minute without work there is no reader' ([bool](Wait-For 45 { (Get-Reader).Count -eq 0 }))
Stop-Mullion
Test-NoCrashOf 'mullion.exe' $began
exit $failed
