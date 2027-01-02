# mullion-reader.exe is made to crash and to hang on each kind of thing it reads, in the real app:
# Mullion goes on, says that it can't show this one, and shows the next one.
. "$PSScriptRoot\common.ps1" -Results 'C:\results'
& "$PSScriptRoot\files.ps1" -Folder $files
$began = Get-Date
$port = 47321
$server = Start-Process node "`"$PSScriptRoot\server.mjs`" $port `"$files`"" -PassThru -WindowStyle Hidden

# Whether the server was asked for this.
function Test-Asked([string]$For) { [bool](Wait-For 15 { (Get-Content "$files\requests.txt") -contains $For }) }

# The longest time that the window took to answer while this was going on.
function Measure-Wait([double]$Seconds, [scriptblock]$Until)
{
    $longest = 0
    $end = (Get-Date).AddSeconds($Seconds)
    $clock = [Diagnostics.Stopwatch]::new()
    while ((Get-Date) -lt $end)
    {
        $clock.Restart()
        [void](Get-Pane)
        $longest = [Math]::Max($longest, $clock.ElapsedMilliseconds)
        if (& $Until) { return $longest }
        Start-Sleep -Milliseconds 100
    }
    $longest
}

$web = @{ 'hyperlink.webDetailsSites' = @('network:127.0.0.1'); 'hyperlink.tooltipShowDelay' = 100 }
$profiles = @(
    @{ guid = '{11111111-1111-4111-8111-000000000001}'; name = 'Background that crashes'; commandline = $shell; backgroundImage = "$files\crash.png"; backgroundImageOpacity = 1.0 }
    @{ guid = '{11111111-1111-4111-8111-000000000002}'; name = 'Background that hangs'; commandline = $shell; backgroundImage = "$files\hang.png"; backgroundImageOpacity = 1.0 }
    @{ guid = '{11111111-1111-4111-8111-000000000003}'; name = 'Background'; commandline = $shell; backgroundImage = "$files\good.png"; backgroundImageOpacity = 1.0 }
)

# Whether Windows itself can read a picture.
function Test-Codec([string]$File)
{
    try { [Windows.Media.Imaging.BitmapDecoder]::Create([IO.MemoryStream]::new([IO.File]::ReadAllBytes($File)), 'None', 'OnLoad').Frames.Count -gt 0 } catch { $false }
}
# A server comes without these. What can be had without an account is fetched, if the Store is there.
$kinds = 'webp', 'avif', 'heic'
foreach ($id in '9PG2DK419DRG', '9PMMSR1CGPWG', '9MVZQVXJBQ9V')
{
    try
    {
        $install = Start-Process winget "install --id $id --source msstore --accept-source-agreements --accept-package-agreements --disable-interactivity" -PassThru -WindowStyle Hidden -RedirectStandardOutput "C:\results\winget-$id.txt"
        if (-not $install.WaitForExit(90000)) { $install.Kill() }
    }
    catch { Say "winget: $_" }
}
Say "Windows reads: $(($kinds | Where-Object { Test-Codec "$files\red.$_" }) -join ', ')"
$profiles += foreach ($kind in $kinds) { @{ guid = "{11111111-1111-4111-8111-00000000001$($kinds.IndexOf($kind))}"; name = $kind; commandline = $shell; backgroundImage = "$files\red.$kind"; backgroundImageOpacity = 1.0 } }

Write-Settings ($web + @{ 'hyperlink.openAs' = 'fullCard' }) $profiles
$first = Start-Mullion
Test-That 'there is no reader before there is something to read' ((Get-Reader).Count -eq 0)
# A card that the mouse is on stays, whatever is hovered next.
[TestInput]::Move(1000, 700)

'--- Pictures in the terminal'
Send-Line $first "& '$PSScriptRoot\show.ps1' $files crash.png,failfast.png,good.png -Say one"
Test-That 'a picture that crashes the reader is left out, and the text after it comes' ([bool](Wait-For 20 { (Get-Text $first) -match 'one ends' }))
Test-That 'the next picture is there' ([bool](Wait-For 5 { (Measure-Color 255 0 0) -gt 2000 }))
Save-Screen 'terminal-crash'
Send-Line $first "cls; & '$PSScriptRoot\show.ps1' $files crash.png,good.png -Say two -Kitty"
Test-That 'the same for the kitty protocol' ([bool](Wait-For 20 { (Get-Text $first) -match 'two ends' }) -and [bool](Wait-For 5 { (Measure-Color 255 0 0) -gt 2000 }))

Send-Line $first "cls; & '$PSScriptRoot\show.ps1' $files hang.png,good.png -Say three"
[void](Wait-For 5 { (Get-Text $first) -match 'three starts' })
Start-Sleep 1
$clock = [Diagnostics.Stopwatch]::StartNew()
$second = Open-Tab $first '{11111111-1111-4111-8111-111111111111}' 'three starts'
Test-That "another tab opens and works while the reader hangs ($($clock.ElapsedMilliseconds) ms)" ((Test-Works $second) -and (Get-Text $first) -notmatch 'three ends')
$longest = Measure-Wait 20 { (Get-Text $first) -match 'three ends' }
Test-That "the one that hangs is left out in the end, and the window answered within $longest ms all the time" ((Get-Text $first) -match 'three ends' -and $longest -lt 1000)

Send-Line $second "cls; & '$PSScriptRoot\show.ps1' $files hang.png -Say four; 'ready> '"
[void](Wait-For 5 { (Get-Text $second) -match 'four starts' })
Start-Sleep 1
$clock = [Diagnostics.Stopwatch]::StartNew()
[void](Invoke-Action $second 'closePane' 'four starts')
$gone = Wait-For 15 { (Get-Pane).Count -eq 1 } 50
Test-That "a tab closes while the reader hangs in it ($($clock.ElapsedMilliseconds) ms)" ($gone -and $clock.ElapsedMilliseconds -lt 5000)
Test-That 'and the first one works' (Test-Works $first)

'--- Cards of files'
$script:links = @()
function Write-Links([string]$Base, [string[]]$Names)
{
    $script:links = $Names
    Send-Line $first "& '$PSScriptRoot\links.ps1' '$Base' $($Names -join ',')"
    [void](Wait-For 10 { (Get-Text $first).Split("`n")[0] -eq $Names[0] })
}
# Rests the pointer on a link until its card has words like these, or a color.
function Test-Card([string]$Name, [string]$Words, [int[]]$Color, [string]$Not, [double]$Seconds = 15)
{
    $pane = (Get-Pane $first)[0].id
    [void](Send-Request @{ op = 'hover-cell'; pane = $pane; leave = $true })
    Start-Sleep -Milliseconds 700
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $shown = Send-Request @{ op = 'hover-cell'; pane = $pane; row = $links.IndexOf($Name); column = 1; dwellMs = 1000 }
    $names = @()
    $right = Wait-For $Seconds {
        $script:names = Get-Names
        ((-not $Words) -or ($script:names -match $Words)) -and ((-not $Color) -or ((Measure-Color @Color) -gt 2000))
    }
    $time = $clock.ElapsedMilliseconds
    Save-Screen "card-$($Name -replace '\W', '-')"
    $what = $Words ? "says '$Words'" : 'shows it'
    Test-That "the card of $Name ($($shown.kind)) $what after $time ms" ([bool]$right)
    if ($Not) { Test-That "and not '$Not'" (-not ($script:names -match $Not)) }
    if (-not $right) { Say "names: $(($script:names | Select-Object -Unique) -join ' | ')" }
}
$links = 'good.png', 'crash.png', 'hang.png', 'moving.gif', 'good.pdf', 'crash.pdf', 'hang.pdf', 'good.docx', 'crash.docx', 'hang.docx', 'pictures.md'
Write-Links "file:///$($files -replace '\\', '/')" $links
Test-Card 'crash.png' -Words "This picture can.t be read"
Test-Card 'good.png' -Color 255, 0, 0 -Not 'can.t be read'
Test-Card 'hang.png' -Words "This picture can.t be read" -Seconds 20
Test-Card 'moving.gif' -Color 0, 0, 255 -Not 'can.t be read'
Test-Card 'crash.pdf' -Words 'File could not be rendered'
Test-Card 'good.pdf' -Words 'Page 1 of 1' -Color 0, 0, 255
Test-Card 'hang.pdf' -Words 'File could not be rendered' -Seconds 25
Test-Card 'crash.docx' -Words 'Try again' -Not 'Words of'
Test-Card 'good.docx' -Words 'Words of a good document'
Test-Card 'hang.docx' -Words 'Try again' -Not 'Words of' -Seconds 30
Test-Card 'pictures.md' -Words 'Text after the pictures' -Color 255, 0, 0
Save-Screen 'card-pictures'
Test-Card 'good.png' -Color 255, 0, 0

'--- Cards of web pages'
Write-Settings ($web + @{ 'hyperlink.openAs' = 'oneLine' }) $profiles
Start-Sleep 3
Write-Links "http://127.0.0.1:$port" 'good', 'crash', 'hang', 'again', 'picture'
Test-Card 'crash' -Words '127.0.0.1' -Not 'A page that crashes'
Test-Card 'good' -Words 'A page like any other'
Test-Card 'hang' -Words '127.0.0.1' -Not 'A page that hangs'
Test-Card 'again' -Words 'The page after that'

'--- The browser behind a page'
Write-Settings ($web + @{ 'hyperlink.openAs' = 'fullCard' }) $profiles
Start-Sleep 3
# The browser itself, or the part of it that has the page.
function Get-Browser([switch]$Page)
{
    @(Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" | Where-Object { $_.CommandLine -like "*$copy*" -and ($Page ? $_.CommandLine -match '--type=renderer' : $_.CommandLine -notmatch '--type=') })
}
function Stop-Browser([switch]$Page)
{
    # A browser that ends before it has a page is started again by WebView2 itself.
    [void](Wait-For 20 { Get-Browser -Page })
    Start-Sleep 3
    foreach ($one in Get-Browser -Page:$Page) { Say "ends $($one.ProcessId)"; Stop-Process -Id $one.ProcessId -Force }
}
# A card with a page has the keyboard, and stays for it.
function Close-Card
{
    [void][TestInput]::SetForegroundWindow($app.MainWindowHandle)
    [TestInput]::Press(27)
    Start-Sleep 1
}
$gone = "This page can.t be shown in the card"
Test-Card 'good' -Words 'A page like any other'
Stop-Browser -Page
Test-That 'the card says so when the process of its page ends' ([bool](Wait-For 15 { (Get-Names) -match $gone }))
Save-Screen 'page-ended'
Close-Card
Test-Card 'again' -Words 'The page after that' -Not $gone
Test-That 'and the next page is there' ([bool](Wait-For 20 { Get-Browser -Page }))
Stop-Browser
Test-That 'the card says so when the whole browser ends' ([bool](Wait-For 15 { (Get-Names) -match $gone }))
Save-Screen 'browser-ended'
Close-Card
Test-Card 'picture' -Words 'A page with a bad picture'
Test-That 'its picture was asked for' (Test-Asked '/crash.png?page')
Close-Card
Test-Card 'good' -Words 'A page like any other' -Not $gone
Test-That 'and the next page is there' ([bool](Wait-For 20 { Get-Browser -Page }))
Start-Sleep 2
Save-Screen 'page-in-the-end'
Close-Card
[void](Send-Request @{ op = 'hover-cell'; pane = (Get-Pane $first)[0].id; leave = $true })

'--- Background pictures'
Send-Line $first "cls"
$before = Measure-Color 255 0 0
foreach ($which in 1, 2)
{
    $tab = Open-Tab $first "{11111111-1111-4111-8111-00000000000$which}"
    Test-That "a tab whose background picture $($which -eq 1 ? 'crashes' : 'hangs') the reader works" (Test-Works $tab)
    Start-Sleep 2
    Test-That 'and has no picture' ((Measure-Color 255 0 0) -lt 20000)
}
$tab = Open-Tab $first '{11111111-1111-4111-8111-000000000003}'
Test-That 'a good background picture is there' ([bool](Wait-For 10 { (Measure-Color 255 0 0) -gt 100000 }))
Save-Screen 'background'
Test-That 'and its tab works' (Test-Works $tab)

'--- Background pictures of kinds that Windows reads with packages from the Store'
foreach ($kind in $kinds)
{
    if (-not (Test-Codec "$files\red.$kind")) { Say "Windows can't read $kind here"; continue }
    [void](Invoke-Action $first @{ action = 'switchToTab'; index = 0 })
    Start-Sleep 1
    $tab = Open-Tab $first ($profiles | Where-Object name -eq $kind).guid
    Test-That "one that is $kind is there" ([bool](Wait-For 10 { (Measure-Color 255 0 0) -gt 100000 }))
    Save-Screen "background-$kind"
}

Stop-Mullion

'--- The picture of a page between the lines'
# It is there while the page waits for an answer to whether it may be opened.
Write-Settings
$first = Start-Mullion
# Leaves a line of its own at the end, so that one knows that the page's place was made.
function Show-Page([string]$Name, [string]$Say)
{
    Send-Line $first "cls; node '$PSScriptRoot\..\place.mjs' http://127.0.0.1:$port/good --rows 8 --cols 40 --png $files\$Name.png; '$Say ' + (40 + 2)"
    [bool](Wait-For 20 { (Get-Text $first) -match "$Say 42" })
}
Test-That 'a good one is shown' ((Show-Page 'good' 'first') -and [bool](Wait-For 15 { (Measure-Color 255 0 0) -gt 10000 }))
Save-Screen 'page-good'
$rows = (Get-Text $first).Split("`n").TrimEnd().IndexOf('first 42')
foreach ($what in 'crash', 'hang')
{
    Test-That "one that makes the reader $what is not, and the text after it comes" (Show-Page $what "then$what")
    $longest = Measure-Wait 12 { $false }
    Test-That "the window answered within $longest ms all the time" ($longest -lt 1000)
    Test-That 'there is no picture' ((Measure-Color 255 0 0) -lt 2000)
    Test-That 'its place is as large' ((Get-Text $first).Split("`n").TrimEnd().IndexOf("then$what 42") -eq $rows)
    Save-Screen "page-$what"
    Test-That 'the shell works' (Test-Works $first)
}
Test-That 'the next one is shown' ((Show-Page 'good' 'last') -and [bool](Wait-For 15 { (Measure-Color 255 0 0) -gt 10000 }))
Save-Screen 'page-next'
Stop-Mullion

'--- Icons from the web'
Write-Settings @{} @(
    @{ guid = '{11111111-1111-4111-8111-000000000004}'; name = 'Icon that crashes'; commandline = $shell; icon = "http://127.0.0.1:$port/crash.png?icon" }
    @{ guid = '{11111111-1111-4111-8111-000000000005}'; name = 'Icon'; commandline = $shell; icon = "http://127.0.0.1:$port/good.png?icon" }
)
[void](Start-Mullion)
Test-That 'both were asked for' ((Test-Asked '/crash.png?icon') -and (Test-Asked '/good.png?icon'))
Start-Sleep 3
$kept = @(Get-ChildItem "$copy\settings\RemoteIcons" -ErrorAction SilentlyContinue)
Test-That "only the good one is kept ($($kept.Count))" ($kept.Count -eq 1 -and $kept[0].Length -eq (Get-Item "$files\good.png").Length)
Say "asked for: $((Get-Content "$files\requests.txt" | Select-Object -Unique) -join ' ')"
# It says that it has no such icon yet.
Close-Card
Stop-Mullion
Test-NoCrashOf 'mullion.exe' $began
$server.Kill()
exit $failed
