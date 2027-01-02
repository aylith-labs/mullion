# Runs in a tab of the test: writes pictures into the terminal, and says when each is done. The
# terminal reads it in order, so what comes after a picture is there only once the picture is done.
param([string]$Folder, [string[]]$Names, [int]$Times = 1, [string]$Say = 'after', [switch]$Kitty, [switch]$Measure)

$out = [Console]::OpenStandardOutput()
function Write-Raw([string]$Text)
{
    $bytes = [Text.Encoding]::ASCII.GetBytes($Text)
    $out.Write($bytes, 0, $bytes.Length)
}
function Write-Picture([string]$Base64) { Write-Raw "`e]1337;File=inline=1;width=10;height=3;preserveAspectRatio=0:$Base64`a`r`n" }

# Milliseconds until the terminal is through with what this writes: it is asked something after that,
# and answers in order.
function Measure-Terminal([scriptblock]$Write)
{
    $clock = [Diagnostics.Stopwatch]::StartNew()
    & $Write
    Write-Raw "`e_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA`e\"
    $answer = ''
    while (-not $answer.EndsWith("`e\"))
    {
        if ($clock.Elapsed.TotalSeconds -gt 60) { throw "no answer: $answer" }
        if ([Console]::KeyAvailable) { $answer += [Console]::ReadKey($true).KeyChar }
    }
    $clock.Elapsed.TotalMilliseconds
}
if ($Measure)
{
    $picture = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$Folder\$($Names[0])"))
    $middle = { @($input | Sort-Object)[10] }
    $nothing = 1..21 | ForEach-Object { Measure-Terminal { } } | & $middle
    $first = Measure-Terminal { Write-Picture $picture }
    $next = 1..21 | ForEach-Object { Measure-Terminal { Write-Picture $picture } } | & $middle
    $hundred = Measure-Terminal { for ($i = 0; $i -lt 100; $i++) { Write-Picture $picture } }
    Write-Raw (@('times', $nothing, $first, $next, $hundred | ForEach-Object { $_ -is [double] ? $_.ToString('f1', [cultureinfo]::InvariantCulture) : $_ }) -join ' ')
    Write-Raw "`r`n"
    return
}

Write-Raw "$Say starts`r`n"
foreach ($name in $Names)
{
    $base64 = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$Folder\$name"))
    for ($i = 0; $i -lt $Times; $i++)
    {
        if ($Kitty)
        {
            for ($at = 0; $at -lt $base64.Length; $at += 4096)
            {
                $part = $base64.Substring($at, [Math]::Min(4096, $base64.Length - $at))
                Write-Raw "`e_G$($at ? '' : 'a=T,f=100,c=10,r=3,q=2,')m=$([int]($at + 4096 -lt $base64.Length));$part`e\"
            }
            Write-Raw "`r`n"
        }
        else
        {
            Write-Picture $base64
        }
    }
    Write-Raw "$Say $name`r`n"
}
Write-Raw "$Say ends`r`n"
