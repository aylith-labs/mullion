# Shaders that the reader crashes or hangs on, and a graphics device that is lost. A runner has no
# graphics card, so Windows draws with the processor.
. "$PSScriptRoot\common.ps1" -Results 'C:\results'
& "$PSScriptRoot\files.ps1" -Folder $files
$began = Get-Date

$number = 0
$profiles = foreach ($one in @(
        @{ name = 'GLSL that crashes'; shaders = @("$files\crash.glsl") }
        @{ name = 'GLSL that hangs'; shaders = @("$files\hang.glsl") }
        @{ name = 'HLSL that crashes'; 'experimental.pixelShaderPath' = "$files\mullion-reader-crash.hlsl" }
        @{ name = 'HLSL that hangs'; 'experimental.pixelShaderPath' = "$files\mullion-reader-hang.hlsl" }
        @{ name = 'Shader image that crashes'; 'experimental.pixelShaderPath' = "$files\plain.hlsl"; 'experimental.pixelShaderImagePath' = "$files\crash.png" }
        @{ name = 'GLSL'; shaders = @("$files\good.glsl") }
        @{ name = 'Edge'; shaders = @("$files\edge.glsl"); shaderAnimation = 'always' }
        @{ name = 'Preset'; shaders = @("$files\edge.slangp") }))
{
    $number++
    $one + @{ guid = "{11111111-1111-4111-8111-0000000000$('{0:d2}' -f $number)}"; commandline = $shell }
}
Set-Content "$files\plain.hlsl" 'Texture2D t : register(t0); SamplerState s : register(s0); float4 main(float4 p : SV_POSITION, float2 uv : TEXCOORD) : SV_TARGET { return t.Sample(s, uv); }'
function Get-Guid([string]$Name) { ($profiles | Where-Object name -eq $Name).guid }

# What is said stays in front until it's closed.
function Close-Message
{
    [void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
    [TestInput]::Press(27)
    Start-Sleep 1
}

Write-Settings @{ 'rendering.graphicsAPI' = 'direct3d11'; theme = 'dark' } $profiles
$first = Start-Mullion

foreach ($name in 'GLSL that crashes', 'GLSL that hangs', 'HLSL that crashes', 'HLSL that hangs', 'Shader image that crashes')
{
    "--- $name"
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $tab = Open-Tab $first (Get-Guid $name)
    Say "the tab was there after $($clock.ElapsedMilliseconds) ms"
    Test-That 'the tab works' (Test-Works $tab)
    $said = Wait-For 30 { Get-Names | Where-Object { $_ -match 'shader' -and $_ -ne $name } }
    Test-That "it says what is wrong after $($clock.ElapsedMilliseconds) ms" ([bool]$said)
    Say "it says: $(($said | Select-Object -Unique) -join ' | ')"
    Save-Screen ($name -replace ' ', '-')
    [void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
    [TestInput]::Press(27)
    Start-Sleep 1
}

'--- A good one after that'
$tab = Open-Tab $first (Get-Guid 'GLSL')
Test-That 'its shader is there' ([bool](Wait-For 20 { (Measure-Color 0 255 0) -gt 100000 }))
Save-Screen 'good-shader'

Stop-Mullion

# A device that is lost now and then is replaced. A shader that loses each new one is left out.
function Test-Loss([int]$Times)
{
    $env:MULLION_SHADER_TEST = $Times
    $first = Start-Mullion
    $tab = Open-Tab $first (Get-Guid 'Edge')
    Test-That 'the tab works' (Test-Works $tab)
    $first, $tab
    $env:MULLION_SHADER_TEST = ''
}
'--- The graphics device is lost twice'
$first, $tab = Test-Loss 2
Test-That 'there is a shader after that' ([bool](Wait-For 20 { (Measure-Color 0 255 0) -gt 20000 }))
Save-Screen 'lost-twice'
Stop-Mullion

'--- It is lost again and again'
$first, $tab = Test-Loss 100000
$left = 'stopped several times'
Test-That 'it says so' ([bool](Wait-For 20 { (Get-Names) -match $left }))
Save-Screen 'lost-always'
Close-Message
Test-That 'there is no shader any more' ((Measure-Color 0 255 0) -eq 0)
Test-That 'the tab still works' (Test-Works $tab)
Start-Sleep 1
Test-That 'and its text is drawn' ((Measure-Color 204 204 204) -gt 200)
# It was lost three times for all of them together.
$clock = [Diagnostics.Stopwatch]::StartNew()
$other = Open-Tab $tab (Get-Guid 'Edge')
Test-That 'another tab with this shader says so too' ([bool](Wait-For 20 { (Get-Names) -match $left }))
Test-That "without losing anything ($($clock.ElapsedMilliseconds) ms)" ((Measure-Color 0 255 0) -eq 0 -and (Test-Works $other))
Close-Message
$tab = $other
[void](Invoke-Action $tab @{ action = 'prevTab' })
Test-That 'another tab works' (Test-Works $first)
Save-Screen 'lost-always-other'
Stop-Mullion
Test-NoCrashOf 'mullion.exe' $began

# A shader is in the settings. So one that ends Mullion is there at the next start as well, and would
# end it again and again.
$trials = "$copy\settings\ShaderTrials"
function Get-Trial { @(Get-ChildItem $trials -File -ErrorAction SilentlyContinue) }
function Test-Ends([string]$Name)
{
    "--- $Name ends Mullion"
    $ended = 'Mullion ended while it was trying this shader'
    # The shader is the one of the first tab, as it is for whoever has it in the settings for all.
    Write-Settings @{ 'rendering.graphicsAPI' = 'direct3d11'; theme = 'dark'; defaultProfile = (Get-Guid $Name) } $profiles
    $env:MULLION_SHADER_TEST = 'end'
    $env:MULLION_READER_TEST = '1'
    $script:app = Get-Process -Id ([TestInput]::StartPlain("$copy\mullion.exe", $copy))
    [void]$app.Handle
    Test-That 'the first start ends' ($app.WaitForExit(60000) -and $app.ExitCode -ne 0)
    Test-That 'and leaves a note' ((Get-Trial).Count -eq 1)
    # One that starts by itself after that, if there is one, has to go first.
    Start-Sleep 5
    Get-Process mullion -ErrorAction SilentlyContinue | Where-Object Path -eq "$copy\mullion.exe" | ForEach-Object { Say "$($_.Id) was started by itself"; Stop-Process -Id $_.Id -Force }

    foreach ($start in 'second', 'third')
    {
        $first = Start-Mullion
        Test-That "the $start start works" (Test-Works $first)
        Test-That 'and says why there is no shader' ([bool](Wait-For 20 { (Get-Names) -match $ended }))
        Test-That 'there is none' ((Measure-Color 0 255 0) -eq 0)
        Save-Screen "ended-$Name-$start"
        Close-Message
        Stop-Mullion
    }
    $env:MULLION_SHADER_TEST = ''

    $first = Start-Mullion
    Test-That 'it is still left out when nothing would end' ([bool](Wait-For 20 { (Get-Names) -match $ended }) -and (Measure-Color 0 255 0) -eq 0)
    Close-Message
    # Off, and on again.
    [void](Invoke-Action $first 'toggleShaderEffects')
    Start-Sleep 1
    [void](Invoke-Action $first 'toggleShaderEffects')
    Test-That 'somebody who wants it gets it' ([bool](Wait-For 20 { (Measure-Color 0 255 0) -gt 20000 }))
    Save-Screen "wanted-$Name"
    Test-That 'and once it has drawn for a while there is no note' ([bool](Wait-For 15 { (Get-Trial).Count -eq 0 }))
    # Somebody else ends it. That is not the shader's doing.
    Stop-Process -Id $app.Id -Force
    [void]$app.WaitForExit(10000)
    Start-Sleep 5
    Get-Process mullion -ErrorAction SilentlyContinue | Where-Object Path -eq "$copy\mullion.exe" | ForEach-Object { Say "$($_.Id) was started by itself"; Stop-Process -Id $_.Id -Force }
    $first = Start-Mullion
    Test-That 'it is there at the next start' ([bool](Wait-For 20 { (Measure-Color 0 255 0) -gt 20000 }))
    # Closed while it is being tried.
    Stop-Mullion
    Test-That 'and closing leaves no note' ((Get-Trial).Count -eq 0)
}
Test-Ends 'Preset'
Test-Ends 'Edge'
exit $failed
