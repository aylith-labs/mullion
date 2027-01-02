# Nothing that waits for mullion-reader.exe may hold a window up. Each thing is done with a reader that
# answers and with one that hangs, and the window may take half a second longer to answer with the
# second one, and no more.
. "$PSScriptRoot\common.ps1" -Results 'C:\results'
& "$PSScriptRoot\files.ps1" -Folder $files
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Watch.cs")
$began = Get-Date

# Each has a file of its own, because what the reader has said about one is remembered.
Copy-Item "$files\good.glsl" "$files\good-unfocused.glsl"
foreach ($name in 'tab', 'unfocused') { Copy-Item "$files\hang.glsl" "$files\hang-$name.glsl" }
foreach ($name in 'close', 'move') { Copy-Item "$files\mullion-reader-hang.hlsl" "$files\mullion-reader-hang-$name.hlsl" }
# The compiler tries to write out all of these steps, and is at it until it's ended.
Set-Content "$files\heavy.glsl" @'
void mainImage(out vec4 c, in vec2 p)
{
    vec2 uv = p / iResolution.xy;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 300; i++)
        for (int j = 0; j < 300; j++)
            sum += texture(iChannel0, uv * float(i) + sum.xy * float(j)) * 0.001;
    c = sum;
}
'@

$number = 0
$profiles = foreach ($one in @(
        @{ name = 'Good'; shaders = @("$files\good.glsl") }
        @{ name = 'Hangs'; shaders = @("$files\hang-tab.glsl") }
        @{ name = 'Good without the focus'; unfocusedAppearance = @{ shaders = @("$files\good-unfocused.glsl") } }
        @{ name = 'Hangs without the focus'; unfocusedAppearance = @{ shaders = @("$files\hang-unfocused.glsl") } }
        @{ name = 'Compiler hangs, close'; 'experimental.pixelShaderPath' = "$files\mullion-reader-hang-close.hlsl" }
        @{ name = 'Compiler hangs, move'; 'experimental.pixelShaderPath' = "$files\mullion-reader-hang-move.hlsl" }
        @{ name = 'Compiler has a lot to do'; shaders = @("$files\heavy.glsl") }
        @{ name = 'Edge'; shaders = @("$files\edge.glsl") }
        @{ name = 'Keeps running'; keepRunning = $true }))
{
    $number++
    $one + @{ guid = "{11111111-1111-4111-8111-0000000000$('{0:d2}' -f $number)}"; commandline = $shell }
}
function Get-Guid([string]$Name) { ($profiles | Where-Object name -eq $Name).guid }

Write-Settings @{
    'rendering.graphicsAPI' = 'direct3d11'
    theme = 'dark'
    keybindings = @(
        @{ keys = 'ctrl+alt+f1'; command = @{ action = 'newWindow'; profile = (Get-Guid 'Keeps running') } }
        @{ keys = 'ctrl+alt+f2'; command = @{ action = 'moveTab'; window = 'new' } }
    )
} $profiles

# The longest time that the window took to answer, from this until that and for some seconds after it:
# what is closed isn't gone at once.
function Measure-Freeze([scriptblock]$Do, [scriptblock]$Until, [double]$Seconds = 40)
{
    [TestWatch]::Start($window)
    try { [void](& $Do) } catch { Say "$_" }
    $script:done = [bool](Wait-For $Seconds $Until 50)
    Start-Sleep 3
    [TestWatch]::Stop()
}
function Test-Freeze([string]$What, [long]$Usual, [long]$Now)
{
    Test-That "$What (the window answers within $Now ms, and within $Usual ms when nothing hangs)" ($done -and $Now -lt $Usual + 500)
}
function Show-Picture([string]$Session, [string]$Name, [string]$Say)
{
    Send-Line $Session "cls; & '$PSScriptRoot\show.ps1' $files $Name -Say $Say"
    [void](Wait-For 10 { (Get-Text $Session) -match "$Say starts" })
    Start-Sleep 1
}
# The new connection is a new session. Gives that.
function Restart([string]$Session, [string]$Shown)
{
    $known = @(Get-Pane | ForEach-Object session)
    try { [void](Invoke-Action $Session 'restartConnection' $Shown) } catch { Say "$_" }
    Wait-For 60 { (Get-Pane | Where-Object { $_.session -notin $known })[0].session }
}
function Test-Gone([string]$Session) { @(Get-Pane $Session).Count -eq 0 }

'--- A connection is restarted in the middle of a picture'
# Windows gives each piece of memory a page of its own, and takes the page away when the piece is
# freed. So whoever uses it after that ends right there, and not just now and then.
$heap = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\mullion.exe'
[void](New-Item $heap -Force)
Set-ItemProperty $heap GlobalFlag 0x02000000 -Type DWord
Set-ItemProperty $heap PageHeapFlags 3 -Type DWord
$first = Start-Mullion
Remove-Item $heap
$app.Refresh()
Test-That 'the memory is watched' ([bool]($app.Modules | Where-Object ModuleName -eq 'verifier.dll'))
foreach ($try in 1..14)
{
    # A picture that hangs is given up, and nothing is done with it after that. So these are good ones,
    # one after the other, and the restart comes somewhere in the middle of one.
    Send-Line $first "cls; & '$PSScriptRoot\show.ps1' $files (@('good.png') * 1000) -Say $($try % 2 ? "try$try" : "try$try -Kitty")"
    [void](Wait-For 20 { (Get-Text $first) -match "try$try good" })
    Start-Sleep -Milliseconds (200 + 31 * $try)
    $first = Restart $first "try$try good"
    $works = $first -and [bool](Wait-For 60 { Test-Works $first })
    Test-That "the shell works after restart $try" $works
    if ($app.HasExited) { Say ('Mullion ended with {0:x}' -f $app.ExitCode); break }
}
if ($works)
{
    Send-Line $first "cls; & '$PSScriptRoot\show.ps1' $files good.png -Say after"
    Test-That 'and the next picture is there' ([bool](Wait-For 30 { (Measure-Color 255 0 0) -gt 2000 }))
}
Save-Screen 'restarted'
if ($app.HasExited) { Test-That 'Mullion is still the same process' $false } else { Stop-Mullion }

$first = Start-Mullion
$window = [TestWatch]::Windows($app.Id)[0]

'--- The same, and how long it takes'
Show-Picture $first 'good.png' 'one'
$usual = Measure-Freeze { $script:first = Restart $first 'one starts' } { Start-Sleep 1; Test-Works $first }
Show-Picture $first 'hang.png' 'two'
$now = Measure-Freeze { $script:first = Restart $first 'two starts' } { Start-Sleep 1; Test-Works $first }
Test-Freeze 'a connection is restarted while a picture hangs' $usual $now

'--- A tab opens while the reader hangs on its shader'
# The first tab of all takes longer than any other.
$tab = Open-Tab $first (Get-Guid 'Edge')
$usual = Measure-Freeze { $script:tab = (Invoke-Action $first @{ action = 'newTab'; profile = (Get-Guid 'Good') }).opened.session } { Start-Sleep 4; (Get-Text $tab) -match 'ready>' }
Test-That 'a good shader is there' ([bool](Wait-For 20 { (Measure-Color 0 255 0) -gt 100000 }))
$now = Measure-Freeze { $script:tab = (Invoke-Action $first @{ action = 'newTab'; profile = (Get-Guid 'Hangs') }).opened.session } { Start-Sleep 6; (Get-Text $tab) -match 'ready>' }
Test-Freeze 'it opens' $usual $now
Test-That 'and works' (Test-Works $tab)
Save-Screen 'tab'
Close-Message

'--- Settings are opened while the reader hangs on the shader for a pane without the focus'
$times = foreach ($name in 'Good without the focus', 'Good without the focus', 'Hangs without the focus')
{
    Measure-Freeze {
        $script:tab = (Invoke-Action $first @{ action = 'newTab'; profile = (Get-Guid $name) }).opened.session
        [void](Wait-For 20 { (Get-Text $tab) -match 'ready>' })
        Start-Sleep 1
        Invoke-Action $tab @{ action = 'openSettings'; target = 'settingsUITab' }
    } { Start-Sleep 6; $true }
    Save-Screen ($name -replace ' ', '-')
    Close-Message
    [void](Invoke-Action $first @{ action = 'switchToTab'; index = 0 })
    Start-Sleep 1
}
Test-Freeze 'they open' $times[1] $times[2]

'--- A tab is closed, and moved, while its shader is compiled'
$tab = Open-Tab $first (Get-Guid 'Edge')
[void](Wait-For 20 { (Measure-Color 0 255 0) -gt 20000 })
$close = $usual = Measure-Freeze { Invoke-Action $tab 'closePane' } { Test-Gone $tab }
$tab = Open-Tab $first (Get-Guid 'Compiler hangs, close')
Start-Sleep 2
$now = Measure-Freeze { Invoke-Action $tab 'closePane' } { Test-Gone $tab }
Test-Freeze 'it closes' $usual $now

# Into a window of its own, by key, because a program outside may not do that.
function Move-Tab([string]$Session)
{
    [void][TestInput]::SetForegroundWindow($window)
    [TestInput]::Press(17, 18, 113)
}
function Get-Other { [TestWatch]::Windows($app.Id) | Where-Object { $_ -ne $window } | Select-Object -First 1 }
$times = foreach ($name in 'Edge', 'Compiler hangs, move')
{
    $tab = Open-Tab $first (Get-Guid $name)
    Start-Sleep 2
    Measure-Freeze { Move-Tab $tab } { (Get-Other) -and (Get-Text $tab) -match 'ready>' }
    Start-Sleep 1
    $works = Test-Works $tab
    Save-Screen "moved-$($name -replace '\W+', '-')"
    if ($other = Get-Other) { [TestWatch]::Close($other) }
    [void](Wait-For 30 { -not (Get-Other) })
}
Test-Freeze 'it moves' $times[0] $times[1]
Test-That 'and works there' $works

'--- Another pane gets its shader while the compiler is busy with this one'
$busy = Open-Tab $first (Get-Guid 'Compiler has a lot to do')
Start-Sleep 2
# One that hasn't been compiled before.
Set-Content "$files\edge.glsl" (Get-Content -Raw "$files\edge.glsl").Replace('0.8', '0.7')
$clock = [Diagnostics.Stopwatch]::StartNew()
$tab = Open-Tab $busy (Get-Guid 'Edge')
$there = [bool](Wait-For 30 { (Measure-Color 0 255 0) -gt 20000 })
Test-That "the other one is there after $($clock.ElapsedMilliseconds) ms" ($there -and $clock.ElapsedMilliseconds -lt 8000)
Get-Reader | ForEach-Object { Get-Process -Id $_.ProcessId } | ForEach-Object { Say ('a reader has worked for {0:f1} s' -f $_.CPU) }
$now = Measure-Freeze { Invoke-Action $busy 'closePane' } { Test-Gone $busy }
Test-Freeze 'the busy one closes' $close $now

'--- A window whose programs go on is closed in the middle of a picture'
function Open-Window
{
    $known = @(Get-Pane | ForEach-Object session)
    [void][TestInput]::SetForegroundWindow($window)
    [TestInput]::Press(17, 18, 112)
    $session = Wait-For 30 { (Get-Pane | Where-Object { $_.session -notin $known })[0].session }
    [void](Wait-For 30 { (Get-Text $session) -match 'ready>' })
    Send-Line $session "'program ' + `$PID"
    $script:program = Wait-For 10 { if ((Get-Text $session) -match 'program (\d+)') { [int]$Matches[1] } }
    $session
}
$times = foreach ($name in 'good.png', 'hang.png')
{
    $session = Open-Window
    Show-Picture $session $name 'kept'
    $other = Get-Other
    Measure-Freeze { [TestWatch]::Close($other) } { Test-Gone $session }
    Test-That "$($name): its program goes on" ([bool]$program -and [bool](Get-Process -Id $program -ErrorAction SilentlyContinue))
}
Test-Freeze 'the other window goes on' $times[0] $times[1]
Test-That 'and its shell works' (Test-Works $first)

'--- The last one is closed like that'
$session = Open-Tab $first (Get-Guid 'Keeps running')
Show-Picture $session 'hang.png' 'last'
$clock = [Diagnostics.Stopwatch]::StartNew()
[TestWatch]::Close($window)
$ended = $app.WaitForExit(30000)
Test-That "Mullion ends after $($clock.ElapsedMilliseconds) ms, with $($ended ? $app.ExitCode : 'nothing')" ($ended -and $app.ExitCode -eq 0 -and $clock.ElapsedMilliseconds -lt 6000)
if (-not $ended) { $app.Kill() }
Test-NoCrashOf 'mullion.exe' $began
exit $failed
