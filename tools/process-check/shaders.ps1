# Shaders that the reader crashes or hangs on, one that is too much for the graphics card, and a
# graphics card that is taken away. A runner has none, so Windows draws with the processor.
. "$PSScriptRoot\common.ps1" -Results 'C:\results'
& "$PSScriptRoot\files.ps1" -Folder $files
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Graphics.cs")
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
        @{ name = 'Too slow'; shaders = @("$files\slow.glsl"); shaderAnimation = 'always' }))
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

'--- The graphics card is taken away'
$tab = Open-Tab $first (Get-Guid 'Edge')
Test-That 'there is a shader' ([bool](Wait-For 20 { (Measure-Color 0 255 0) -gt 20000 }))
Save-Screen 'edge'
foreach ($i in 1..4)
{
    Say ([TestGraphics]::LoseDevice())
    Start-Sleep 3
    Say "green pixels after time ${i}: $(Measure-Color 0 255 0)"
    Save-Screen "lost-$i"
}
Start-Sleep 6
Test-That 'the tab works' (Test-Works $tab)
Say "green pixels in the end: $(Measure-Color 0 255 0)"
Save-Screen 'lost-end'

'--- A shader that is too much'
$clock = [Diagnostics.Stopwatch]::StartNew()
$session = (Invoke-Action $first @{ action = 'newTab'; profile = (Get-Guid 'Too slow') }).opened.session
foreach ($i in 1..8)
{
    Start-Sleep 5
    $wait = [Diagnostics.Stopwatch]::StartNew()
    $text = try { Get-Text $session } catch { "nothing: $_" }
    Say "after $($clock.Elapsed.TotalSeconds.ToString('f0')) s the window answers in $($wait.ElapsedMilliseconds) ms, prompt: $($text -match 'ready>')"
}
Save-Screen 'too-slow'
Test-That 'its shell works' (Test-Works $session)
[void](Invoke-Action $first @{ action = 'nextTab' })
Test-That 'another tab works' (Test-Works $first)
Save-Screen 'too-slow-other'
$wait = [Diagnostics.Stopwatch]::StartNew()
[void](Send-Request @{ op = 'run-action'; session = $session; requireContains = 'ready>'; action = 'closePane' })
Test-That "it closes ($($wait.ElapsedMilliseconds) ms)" ([bool](Wait-For 60 { -not (Get-Pane $session) }))
Say "gone after $($wait.ElapsedMilliseconds) ms"

Stop-Mullion
Test-NoCrashOf 'mullion.exe' $began
exit $failed
