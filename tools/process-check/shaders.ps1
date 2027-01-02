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
        @{ name = 'Edge'; shaders = @("$files\edge.glsl"); shaderAnimation = 'always' }))
{
    $number++
    $one + @{ guid = "{11111111-1111-4111-8111-0000000000$('{0:d2}' -f $number)}"; commandline = $shell }
}
Set-Content "$files\plain.hlsl" 'Texture2D t : register(t0); SamplerState s : register(s0); float4 main(float4 p : SV_POSITION, float2 uv : TEXCOORD) : SV_TARGET { return t.Sample(s, uv); }'
function Get-Guid([string]$Name) { ($profiles | Where-Object name -eq $Name).guid }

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

# A device that is lost now and then is replaced. A shader that loses each new one is given up.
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
Start-Sleep 10
Test-That 'there is no shader any more' ((Measure-Color 0 255 0) -eq 0)
Test-That 'the tab still works' (Test-Works $tab)
Start-Sleep 1
Test-That 'and its text is drawn' ((Measure-Color 204 204 204) -gt 200)
Save-Screen 'lost-always'
[void](Invoke-Action $tab @{ action = 'prevTab' })
Test-That 'another tab works' (Test-Works $first)
Save-Screen 'lost-always-other'
Stop-Mullion
Test-NoCrashOf 'mullion.exe' $began
exit $failed
