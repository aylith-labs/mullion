# Runs the logic tests that need no Terminal: no msbuild, no XAML, no solution.
#
# .github\workflows\fast-tests.yml runs this beside the full build, so a broken
# protocol or parser reports in a couple of minutes instead of after the
# whole solution has compiled. Every file here is also part of
# Control.Unit.Tests, which still gates the full build.
#
# Four binaries, compiled side by side:
#   mullion-reader.exe       the program itself, which ReaderTests.cpp starts
#   FilePreviewTests.exe     standalone (FILE_PREVIEW_STANDALONE)
#   ProcessCaptureTests.exe  standalone (PROCESS_CAPTURE_STANDALONE)
#   Fast.Unit.Tests.dll      TAEF, from $TaefSources, unchanged test files
#
# To add a suite, append it to $TaefSources. It qualifies when it includes only
# "pch.h" and headers that need nothing compiled from this repo: FAST_TESTS trims
# UnitTests_Control\pch.h down to the support libraries.
#
# Needs .\packages restored (build\packages.config and dep\nuget\packages.config).
[CmdletBinding()]
Param(
    [string]$WorkDir = (Join-Path ($env:RUNNER_TEMP ? $env:RUNNER_TEMP : $env:TEMP) 'fast-tests')
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Tests = "$Root\src\cascadia\UnitTests_Control"
$TaefSources = @(
    "$Tests\ControlPipeProtocolTests.cpp"
    "$Tests\OutsideControlTextTests.cpp"
    "$Tests\OutsideControlActionsTests.cpp"
    "$Tests\OutsideControlGateTests.cpp"
    "$Tests\OutsideControlOriginTests.cpp"
    "$Tests\OutsideControlStoreTests.cpp"
    "$Tests\OutsideControlIdentityTests.cpp"
    "$Tests\OutsideControlServiceTests.cpp"
    "$Tests\AgentSkillTests.cpp"
    "$Tests\ActivityLogTests.cpp"
    "$Tests\ResourceLogTests.cpp"
    "$Tests\ShefrdMoveTests.cpp"
    "$Tests\LinkCardTests.cpp"
    "$Tests\LinkCardFactsTests.cpp"
    "$Tests\LinkCardLayoutTests.cpp"
    "$Tests\WebPageFetcherTests.cpp"
    "$Tests\MullionLinkTests.cpp"
    "$Tests\BrowserInputTests.cpp"
    "$Tests\ViewerInputTests.cpp"
    "$Tests\PublicProxyTests.cpp"
    "$Tests\RichPlacementTests.cpp"
    "$Tests\ShellIntegrationTests.cpp"
    "$Tests\ViModeTests.cpp"
    "$Tests\FontRangesTests.cpp"
    "$Tests\ReadAloudTests.cpp"
    "$Tests\SecretsTests.cpp"
    "$Tests\GradientTests.cpp"
    "$Tests\ReaderTests.cpp"
    "$Tests\DeviceLossesTests.cpp"
    "$Tests\ShaderTrialsTests.cpp"
    "$Tests\KnownAgentsTests.cpp"
    "$Tests\PaneShellTests.cpp"
)

New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null

Import-Module "$Root\tools\OpenConsole.psm1" -Force
Set-MsbuildDevEnvironment

function Find-Package([string]$Filter) {
    $package = Get-ChildItem "$Root\packages" -Directory -Filter $Filter -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1
    if (-not $package) { throw "$Filter is not under .\packages; did the restore run?" }
    return $package.FullName
}

$taef = Join-Path (Find-Package 'Microsoft.Taef.*') 'build'

# The same manifest, triplet and feature as Deploy-TerminalSlots.ps1, so the
# binary cache the full build fills is the one this reads.
$vcpkg = @(
    $(if ($env:VCPKG_ROOT) { Join-Path $env:VCPKG_ROOT 'vcpkg.exe' }),
    $(if ($env:VSINSTALLDIR) { Join-Path $env:VSINSTALLDIR 'VC\vcpkg\vcpkg.exe' }),
    (Get-Command vcpkg.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source)
) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $vcpkg) { throw 'vcpkg.exe not found' }
$vcpkgInstalled = Join-Path $WorkDir 'vcpkg'
& $vcpkg install --x-wait-for-lock --triplet x64-windows-static "--vcpkg-root=$(Split-Path -Parent $vcpkg)" "--x-manifest-root=$Root" "--x-install-root=$vcpkgInstalled" --x-feature=terminal | Out-Host
if ($LASTEXITCODE -ne 0) { throw "vcpkg install failed ($LASTEXITCODE)" }
$vcpkgTriplet = Join-Path $vcpkgInstalled 'x64-windows-static'
if (-not (Test-Path "$vcpkgTriplet\include\wil\resource.h")) { throw 'WIL headers were not installed by vcpkg' }

function Start-Compile([string]$Name, [string[]]$ClArgs) {
    $obj = Join-Path $WorkDir "$Name.obj"
    New-Item -ItemType Directory -Force -Path $obj | Out-Null
    $psi = [System.Diagnostics.ProcessStartInfo]::new('cl.exe')
    $psi.UseShellExecute = $false
    # ArgumentList, so a path with a space in it is escaped for us.
    foreach ($a in @('/nologo', '/EHsc', '/std:c++20', '/DNOMINMAX', '/DWIN32_LEAN_AND_MEAN', '/DUNICODE', '/D_UNICODE', "/Fo:$obj\", "/I$vcpkgTriplet\include") + $ClArgs) {
        $psi.ArgumentList.Add($a)
    }
    return @{ Name = $Name; Process = [System.Diagnostics.Process]::Start($psi) }
}

$libs = 'WindowsApp.lib', 'ole32.lib', 'oleaut32.lib', 'advapi32.lib'
$previewExe = Join-Path $WorkDir 'FilePreviewTests.exe'
$captureExe = Join-Path $WorkDir 'ProcessCaptureTests.exe'
$fastDll = Join-Path $WorkDir 'Fast.Unit.Tests.dll'
$readerExe = Join-Path $WorkDir 'mullion-reader.exe'
$reader = "$Root\src\cascadia\Reader"
$readerLibs = 'shlwapi.lib', 'shcore.lib', 'windowscodecs.lib', 'd2d1.lib', 'd3dcompiler.lib', 'user32.lib', 'delayimp.lib'

# The defines and /Zc switches are common.build.pre.props' and
# common.build.tests.props'; /MT matches the static vcpkg triplet.
$includes = @(
    "$Root\src\inc", "$Root\src\inc\test", "$Root\src\cascadia\inc", "$Root\src\cascadia\WinRTUtils\inc",
    "$Root\dep", "$Root\dep\Console", "$Root\dep\Win32K",
    "$Root\oss\chromium", "$Root\oss\interval_tree", "$Root\oss\pcg\include",
    "$taef\Include", "$vcpkgTriplet\include"
) | ForEach-Object { "/I$_" }

$timer = [System.Diagnostics.Stopwatch]::StartNew()
$compiles = @(
    Start-Compile 'FilePreviewTests' (@('/DFILE_PREVIEW_STANDALONE', "$Tests\FilePreviewTests.cpp", "/Fe:$previewExe", '/link') + $libs)
    Start-Compile 'ProcessCaptureTests' (@('/DPROCESS_CAPTURE_STANDALONE', "$Tests\ProcessCaptureTests.cpp", "/Fe:$captureExe", '/link') + $libs)
    Start-Compile 'mullion-reader' (@(
            '/MP', '/MT', '/O2', '/utf-8', '/permissive-', '/Zc:preprocessor', '/Zc:__cplusplus', '/DNDEBUG', '/D_WINDOWS',
            "$reader\mullion-reader.cpp", "$reader\ReadPicture.cpp", "$reader\ReadText.cpp", "$Root\src\cascadia\TerminalControl\GlslShader.cpp",
            "/Fe:$readerExe", '/link', '/SUBSYSTEM:WINDOWS', '/DELAYLOAD:d2d1.dll', '/DELAYLOAD:d3dcompiler_47.dll', '/DELAYLOAD:urlmon.dll', '/DELAYLOAD:xmllite.dll'
        ) + @(Get-ChildItem "$vcpkgTriplet\lib" -Filter *.lib | Where-Object Name -match '^(glslang|SPIRV|spirv|OSDependent|GenericCodeGen|MachineIndependent)' | ForEach-Object FullName) + $readerLibs + $libs)
    Start-Compile 'Fast.Unit.Tests' (@(
            '/MP', '/LD', '/MT', '/utf-8', '/permissive-', '/Zc:preprocessor', '/Zc:__cplusplus',
            '/DFAST_TESTS', '/DNDEBUG', '/D_WINDOWS', '/DEXTERNAL_BUILD', '/DINLINE_TEST_METHOD_MARKUP', '/DUNIT_TESTING',
            '/D_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING'
        ) + $includes + $TaefSources + @(
            "/Fe:$fastDll", '/link', "/LIBPATH:$taef\Library\x64", "/LIBPATH:$vcpkgTriplet\lib",
            'Wex.Logger.lib', 'Wex.Common.lib', 'TE.Common.lib', 'jsoncpp.lib', 'fmt.lib'
        ) + $libs)
)
foreach ($c in $compiles) { $c.Process.WaitForExit() }
$broken = @($compiles | Where-Object { $_.Process.ExitCode -ne 0 } | ForEach-Object { $_.Name })
if ($broken) { throw "did not compile: $($broken -join ', ')" }
Write-Host ("compiled in {0:N0}s" -f $timer.Elapsed.TotalSeconds)

# Run all of them before failing, so one run names everything that broke.
$failed = @()
foreach ($exe in $previewExe, $captureExe) {
    Write-Host "== $(Split-Path -Leaf $exe) ==" -ForegroundColor Cyan
    & $exe | Out-Host
    if ($LASTEXITCODE -ne 0) { $failed += Split-Path -Leaf $exe }
}

Write-Host "== $(Split-Path -Leaf $fastDll) ==" -ForegroundColor Cyan
& "$taef\Binaries\x64\te.exe" $fastDll | Tee-Object -Variable taefOutput | Out-Host
if ($LASTEXITCODE -ne 0) { $failed += Split-Path -Leaf $fastDll }

# A suite that quietly stopped being discovered would otherwise read as a pass.
$declared = @($TaefSources | ForEach-Object { Select-String -LiteralPath $_ -Pattern '^\s*TEST_METHOD\(' }).Count
$summary = [regex]::Match(($taefOutput -join "`n"), 'Summary: Total=(\d+)')
$ran = if ($summary.Success) { [int]$summary.Groups[1].Value } else { 0 }
if ($ran -lt $declared) { $failed += "$(Split-Path -Leaf $fastDll) ran $ran of $declared tests" }

if ($failed) { throw "failing: $($failed -join ', ')" }
Write-Host "fast tests passed" -ForegroundColor Green
