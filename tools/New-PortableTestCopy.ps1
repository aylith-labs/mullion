#requires -Version 7.0
<#
.SYNOPSIS
    Makes a portable copy of a staged build, for tests on a desktop of their own.
.DESCRIPTION
    A packaged Mullion is started by Windows, which always puts it on the desktop somebody is
    working on. A portable copy is an ordinary program: it opens on the desktop of whatever
    starts it. This makes one the way the portable download is made, with its settings in
    <To>\settings. It is told apart from every other Mullion by its path, so a second session
    that wants to test at the same time makes a copy of its own. Starts nothing.
.EXAMPLE
    pwsh tools/New-PortableTestCopy.ps1 -From C:\TerminalSlots\test-staged-ci -To C:\MullionTest
#>
[CmdletBinding()]
param(
    [string]$From = 'C:\TerminalSlots\test-staged-ci',
    [string]$To = 'C:\MullionTest',
    [string]$XamlAppX,
    [string]$XamlVersion = '2.8.4'
)
$ErrorActionPreference = 'Stop'
$marker = 'made-by-New-PortableTestCopy.txt'
if (-not (Test-Path "$From\AppxManifest.xml")) { throw "$From is not a staged build" }
if ((Test-Path $To) -and -not (Test-Path "$To\$marker")) { throw "$To exists and was not made by this script" }
$busy = @(Get-Process mullion -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$To\*" })
if ($busy) { throw "a copy from $To is running, pid $($busy.Id -join ', '); close it first" }

if (-not $XamlAppX) {
    $cache = Join-Path ([IO.Path]::GetTempPath()) "mullion-xaml-$XamlVersion"
    $XamlAppX = "$cache\tools\AppX\x64\Release\Microsoft.UI.Xaml.2.8.appx"
    if (-not (Test-Path $XamlAppX)) {
        [void](New-Item -ItemType Directory -Force $cache)
        Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/microsoft.ui.xaml/$XamlVersion/microsoft.ui.xaml.$XamlVersion.nupkg" -OutFile "$cache\xaml.zip"
        Expand-Archive "$cache\xaml.zip" $cache -Force
    }
}
$made = @(& "$PSScriptRoot\..\build\scripts\New-UnpackagedTerminalDistribution.ps1" -TerminalLayout $From -XamlAppX $XamlAppX -PortableMode | Where-Object { $_ -is [IO.DirectoryInfo] })
if ($made.Count -ne 1) { throw 'the distribution script gave no folder' }
foreach ($file in 'mullion.exe', 'Microsoft.UI.Xaml.dll', 'resources.pri', '.portable') {
    if (-not (Test-Path (Join-Path $made[0] $file))) { throw "missing in the copy: $file" }
}
if (Test-Path $To) { Remove-Item $To -Recurse -Force }
Move-Item $made[0].FullName $To
Set-Content "$To\$marker" "from $From"
$left = Split-Path $made[0].FullName
if ((Split-Path $left -Leaf) -match '^tmp[0-9a-f]{4}\.tmp$') { Remove-Item $left -Recurse -Force }
"$To is ready, made from $From"
