# Mullion gets over a crash, and over an error in one page of the Settings, and says so in its activity
# log. tools/crash-check counts both as failures. This provokes one of each and looks whether that
# check sees it. It uses the check's own functions, so it also fails when the log moves or its words
# change. Only on a GitHub runner, like the check.
param([string]$Copy = 'C:\MullionCheck', [string]$Results = 'C:\results')
. "$PSScriptRoot\..\crash-check\common.ps1" -Copy $Copy -Results $Results
. "$PSScriptRoot\..\crash-check\pages.ps1"

$wrong = 0
function Test-That([string]$What, [bool]$Ok)
{
    Write-Host ('{0} {1}' -f ($Ok ? 'ok  ' : 'FAIL'), $What)
    if (-not $Ok) { $script:wrong++ }
}

# What the check says when it looks after every step, with a little time for the log to be written.
function Wait-Trouble
{
    for ($i = 0; $i -lt 40; $i++)
    {
        if ($trouble = Get-Trouble) { Write-Host "     $($trouble | ConvertTo-Json -Compress)"; return $trouble }
        Start-Sleep -Milliseconds 250
    }
}

function Stop-Family
{
    for ($i = 0; $i -lt 20 -and ($left = [Family]::Alive); $i++)
    {
        $left | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction Ignore }
        Start-Sleep -Milliseconds 200
    }
    [Family]::Forget()
}

# The pages are compiled, and all of them are in one file. One that doesn't begin like a compiled
# page can't be read.
function Break-Page([string]$Name)
{
    $file = "$Copy\resources.pri"
    $latin = [Text.Encoding]::Latin1
    $text = $latin.GetString([IO.File]::ReadAllBytes($file))
    $class = $latin.GetString([Text.Encoding]::Unicode.GetBytes("Microsoft.Terminal.Settings.Editor.$Name"))
    $begin = "XBF$([char]0)"
    $at = @(for ($i = $text.IndexOf($class, [StringComparison]::Ordinal); $i -ge 0; $i = $text.IndexOf($class, $i + 1, [StringComparison]::Ordinal)) { $text.LastIndexOf($begin, $i, [StringComparison]::Ordinal) }) | Select-Object -Unique
    if (-not $at) { throw "$Name is not in $file" }
    $bytes = $latin.GetBytes($text)
    foreach ($one in $at) { $bytes[$one] = 0x3F }
    [IO.File]::WriteAllBytes($file, $bytes)
    Write-Host "     broke $Name at $($at -join ', ')"
}

try
{
    Write-Host '--- a crash'
    Start-App (Get-BaseSettings)
    [void](Wait-For 'a shell' { Get-Window; Get-Panes | Where-Object alive } 60)
    # The keeper is told about this Mullion a moment later.
    Start-Sleep 5
    Test-That 'the check has nothing to say at first' ($null -eq (Get-Trouble))
    $first = $app
    [Check]::Break($first)
    Test-That 'Mullion crashes' ($first.WaitForExit(60000) -and $first.ExitCode -ne 0)
    $trouble = Wait-Trouble
    Test-That 'the check sees that' ($trouble.Kind -eq 'ended' -and $trouble.Id -eq $first.Id)

    # As if nobody had looked in that second: the one that comes next is fine, and only the log knows.
    for ($i = 0; $i -lt 150 -and -not ($next = [Family]::Alive | Where-Object { $_.Name -eq 'mullion.exe' -and $_.Id -ne $first.Id -and [Check]::Windows($_.Id).Count }); $i++) { Start-Sleep -Milliseconds 200 }
    Test-That 'Mullion is back' ($null -ne $next)
    $script:app = Get-Process -Id @($next)[0].Id
    [void]$app.Handle
    [Family]::Forget()
    Get-Dumps | Remove-Item
    $trouble = Wait-Trouble
    Save-Screen 'seen-crash'
    Test-That 'and the check sees in the log that it had crashed' ($trouble.Kind -eq 'hid an error' -and $trouble.Code -match 'exception 0x')
    Test-That 'once' ($null -eq (Get-Trouble))
    Stop-Family

    Write-Host '--- a page of the Settings that is broken'
    Break-Page 'Compatibility'
    Start-App (Get-BaseSettings)
    [void](Wait-For 'a shell' { Get-Window; Get-Panes | Where-Object alive } 60)
    Open-Settings
    $settings = Find-Settings
    Test-That 'the Settings open, in a process of their own' ($settings.Process.Id -ne $app.Id)
    Test-That 'and the check has nothing to say' ($null -eq (Get-Trouble))
    Push-Part ([Ui]::ById($nav, 'CompatibilityNavItem'))
    $trouble = Wait-Trouble
    Save-Screen 'seen-page'
    Test-That 'the check sees the page that was left out' ($trouble.Kind -eq 'hid an error' -and $trouble.Code -match 'Compatibility')
    $note = [Ui]::ById($nav, 'LeftOutInfoBar') ?? [Ui]::ById([Ui]::Window($settings.Window), 'LeftOutInfoBar')
    Test-That 'a note says so' ($null -ne $note)
    Open-Page 'Interaction'
    Test-That 'the next page opens' ($null -ne (Wait-For 'that page' { (Get-Trail) -eq 'Interaction' }))
    Test-That 'and nothing has ended' ([Family]::Alive.Id -contains $settings.Process.Id -and -not $app.HasExited -and -not (Get-Crashed))
    Save-Screen 'seen-next-page'
}
catch
{
    Test-That "$_ $($_.ScriptStackTrace)" $false
    Save-Screen 'seen-error'
}
finally
{
    Stop-Family
    Copy-Item $activityLog "$Results\seen-activity.jsonl" -ErrorAction Ignore
}
"$wrong failed"
exit $wrong
