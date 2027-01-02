# Runs in a tab of the test: writes pictures into the terminal, and says when each is done. The
# terminal reads it in order, so what comes after a picture is there only once the picture is done.
param([string]$Folder, [string[]]$Names, [int]$Times = 1, [string]$Say = 'after', [switch]$Kitty)

$out = [Console]::OpenStandardOutput()
function Write-Raw([string]$Text)
{
    $bytes = [Text.Encoding]::ASCII.GetBytes($Text)
    $out.Write($bytes, 0, $bytes.Length)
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
            Write-Raw "`e]1337;File=inline=1;width=10;height=3;preserveAspectRatio=0:$base64`a`r`n"
        }
    }
    Write-Raw "$Say $name`r`n"
}
Write-Raw "$Say ends`r`n"
