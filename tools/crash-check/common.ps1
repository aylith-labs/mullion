# What the crash check's scripts share: starting a portable copy of a finished build, going through it
# step by step, and noticing when it or any process it has started ends, hangs or leaves a dump. It uses
# the same copy, mouse and keys as tools/input-check, and runs on a GitHub runner and nowhere else
# (.github/workflows/crash-check.yml).
param([string]$Copy = 'C:\MullionCheck', [string]$Results = 'C:\results')

. "$PSScriptRoot\..\input-check\common.ps1" -Copy $Copy -Results $Results
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, WindowsBase
# PowerShell has a WindowsBase of its own for compiling, and that one is too old for UIAutomationClient.
$references = @(Get-ChildItem "$PSHOME\ref\*.dll" -Exclude WindowsBase.dll) + @(Get-Item "$PSHOME\UIAutomationClient.dll", "$PSHOME\UIAutomationTypes.dll", "$PSHOME\WindowsBase.dll")
Add-Type -TypeDefinition (Get-Content -Raw "$PSScriptRoot\Check.cs") -ReferencedAssemblies $references.FullName

$source = (Resolve-Path "$PSScriptRoot\..\..").Path
$dumps = 'C:\dumps'
# The script that was started, not the one that only brings this one in.
$suite = [IO.Path]::GetFileNameWithoutExtension((Get-PSCallStack | Where-Object { $_.ScriptName -like "$PSScriptRoot\*" } | Select-Object -Last 1).ScriptName)
$started = Get-Date
$steps = 0
$lastStep = 'none'
$step = 'none'
$app = $null
# The window to press keys in, if it isn't the one of $app.
$front = [IntPtr]::Zero
# The activity log isn't beside the settings of a portable copy, but where every copy that isn't a
# package has it. And how much of it was looked at.
$activityLog = "$env:LOCALAPPDATA\Microsoft\Windows Terminal\activity.jsonl"
$logRead = 0
$failures = [Collections.Generic.List[object]]::new()
$counts = [ordered]@{}
$shell = '{11111111-1111-4111-8111-111111111111}'
[void](New-Item -ItemType Directory -Force $dumps)
[Family]::Watch($Copy)

function Write-Log([string]$Text)
{
    $line = '{0,6:n1}  {1}' -f ((Get-Date) - $started).TotalSeconds, $Text
    Write-Host $line
    Add-Content "$Results\steps.txt" $line
}

function Add-Count([string]$What, [int]$By = 1)
{
    $counts[$What] = [int]$counts[$What] + $By
}

# ---- The copy and its settings ----

# The settings every part starts with. What is in $With comes on top.
function Get-BaseSettings([hashtable]$With = @{})
{
    $settings = @{
        defaultProfile = $shell
        firstWindowPreference = 'defaultProfile'
        launchMode = 'maximized'
        'warning.confirmOnClose' = 'never'
        # The pipe is how this runs actions. Nobody is here to be asked.
        'experimental.controlPipeAsks' = $false
        profiles = @{ list = @(@{ guid = $shell; name = 'Check shell'; commandline = 'cmd.exe /d /k prompt ready$G' }) }
    }
    foreach ($key in $With.Keys) { $settings[$key] = $With[$key] }
    $settings
}

function Write-File([string]$Name, $Content)
{
    if ($Content -isnot [string]) { $Content = $Content | ConvertTo-Json -Depth 30 }
    [IO.File]::WriteAllText("$Copy\settings\$Name", $Content)
}

# Starts Mullion with these settings, as if for the first time unless there is a state.
function Start-App($Settings, $State, $Outside, [switch]$KeepFiles)
{
    if (-not $KeepFiles)
    {
        # The browser of the last Mullion can still be there for a moment, and its files with it.
        Get-ChildItem "$Copy\settings" -Force -Exclude WebView2 | Remove-Item -Recurse -Force
        Write-File 'settings.json' $Settings
        if ($State) { Write-File 'state.json' $State }
        # The question about other programs comes at the first start, in front of everything.
        Write-File 'outside-control.json' ($Outside ?? @{ firstStartDone = $true; may = @{ act = 'allow'; front = 'allow'; see = 'allow'; type = 'allow' }; noAnswerSeconds = 60; notInFront = 'nothing'; programs = @(); version = 1 })
    }
    $script:app = Get-Process -Id ([TestInput]::StartPlain("$Copy\mullion.exe", $Copy))
    # Without it there is no exit code later.
    [void]$app.Handle
}

# ---- The window and the pipe ----

function Get-Windows
{
    $all = [Check]::Windows($app.Id)
    @($all.Keys | Where-Object { $all[$_] -match '^CASCADIA_HOSTING_WINDOW_CLASS\|' })
}

function Get-Window { Get-Windows | Select-Object -First 1 }
function Set-Foreground { [void][TestInput]::SetForegroundWindow((Get-Window)) }

# The Settings, wherever they are: in a tab, a dialog or a window of Mullion's, or in a window that another
# process of Mullion's has.
function Find-Settings
{
    foreach ($one in [Family]::Alive)
    {
        foreach ($window in [Check]::Windows($one.Id).Keys)
        {
            $nav = [Ui]::ById([Ui]::Window($window), 'SettingsNav')
            if ($nav) { return [pscustomobject]@{ Window = $window; Nav = $nav; Process = $one } }
        }
    }
}

function Invoke-Pipe([hashtable]$Request, [int]$Seconds = 30)
{
    $Request.reason = "crash check, $step"
    $Request.caller = "tools/crash-check (pid $PID)"
    $answer = [Check]::Ask($app.Id, ($Request | ConvertTo-Json -Depth 30 -Compress), $Seconds * 1000)
    if (-not $answer) { throw 'the control pipe closed before it answered' }
    $answer | ConvertFrom-Json
}

function Get-Tabs($Window = (Get-Window)) { @([Ui]::OfType([Ui]::Window($Window), [Windows.Automation.ControlType]::TabItem)) }

# Whether the tabs are along this edge of a window that fills the screen.
function Test-Edge([string]$Edge)
{
    $tabs = [Ui]::ById([Ui]::Window((Get-Window)), 'TabListView')
    if (-not $tabs) { return $false }
    $at = $tabs.Cached.BoundingRectangle
    $found = $at.Top -lt 25 ? 'top' : $at.Top -gt 600 ? 'bottom' : $at.Left -lt 400 ? 'left' : 'right'
    $found -eq $Edge
}

function Get-Panes { @((Invoke-Pipe @{ op = 'list-panes' }).panes) }

# Runs one action like a key would, in the shell that is there. $Action is what settings.json has for one.
function Invoke-Action($Action, $Pane)
{
    # A new shell has nothing to say for a moment, and some never say this. Then another one has to do.
    for ($i = 0; $i -lt 100; $i++)
    {
        $all = $Pane ? @($Pane) : @(Get-Panes | Where-Object alive | Sort-Object { -not $_.focused })
        if (-not $all) { throw 'there is no shell to run an action in' }
        # The prompt of cmd here, and the one of PowerShell.
        foreach ($one in $all | ForEach-Object { @{ id = $_.id; says = 'ready>' }, @{ id = $_.id; says = 'PS ' } })
        {
            $answer = Invoke-Pipe @{ op = 'run-action'; pane = $one.id; requireContains = $one.says; action = $Action } 60
            if ($answer.error -ne 'needle-gone') { break }
        }
        if ($answer.error -ne 'needle-gone') { break }
        Start-Sleep -Milliseconds 100
    }
    if ($answer.error) { throw "$($Action | ConvertTo-Json -Compress -Depth 9) was answered with $($answer.error)" }
    $answer
}

function Get-Pattern($Part, $Pattern) { $Part.GetCurrentPattern($Pattern::Pattern) }

# Presses a button, a card or a row, like somebody who can't use a mouse.
function Push-Part($Part)
{
    if ($Part.Cached.IsInvokePatternAvailable -or $Part.GetSupportedPatterns() -contains [Windows.Automation.InvokePattern]::Pattern)
    {
        (Get-Pattern $Part ([Windows.Automation.InvokePattern])).Invoke()
        return
    }
    if ($Part.Cached.IsScrollItemPatternAvailable) { (Get-Pattern $Part ([Windows.Automation.ScrollItemPattern])).ScrollIntoView() }
    if ($front -ne [IntPtr]::Zero) { [void][TestInput]::SetForegroundWindow($front) }
    $Part.SetFocus()
    [void](Wait-For 'the keyboard to be there' { $Part.Current.HasKeyboardFocus } 3)
    [TestInput]::Press(0x0D)
}

# ---- Steps ----

# Ends the part that is running.
class PartEnded : Exception { PartEnded([string]$Why) : base($Why) { } }

function Wait-For([string]$What, [scriptblock]$Until, [double]$Seconds = 20)
{
    $end = (Get-Date).AddSeconds($Seconds)
    while ($true)
    {
        if ($app.HasExited) { throw "Mullion ended while this waited for $What" }
        if ($one = Get-Crashed) { throw "$one ended while this waited for $What" }
        try { $it = & $Until } catch [Windows.Automation.ElementNotAvailableException] { $it = $null } catch [Runtime.InteropServices.COMException] { $it = $null } catch [TimeoutException] { $it = $null } catch [IO.IOException] { $it = $null }
        if ($it) { return $it }
        if ((Get-Date) -gt $end) { throw "waited $Seconds seconds for $What" }
        Start-Sleep -Milliseconds 50
    }
}

# The first process of Mullion's that ended the way a crash does.
function Get-Crashed { [Family]::Ended | Where-Object Crashed | Select-Object -First 1 }

# The dumps of Mullion's processes. Other programs of the runner can crash too, and that says nothing about Mullion.
function Get-Dumps
{
    $names = @([Family]::Ended.Name) + @([Family]::Alive.Name) + @((Get-ChildItem $Copy -Filter '*.exe').Name) | Select-Object -Unique
    @(Get-ChildItem $dumps -Filter '*.dmp' | Where-Object { $file = $_.Name; $names | Where-Object { $file -like "$_*" -or $file -like 'hang-*' } } | Sort-Object LastWriteTime)
    # The browser keeps its own.
    @(Get-ChildItem "$Copy\settings\WebView2\EBWebView\Crashpad\reports" -Filter '*.dmp' -ErrorAction Ignore)
}

# What Mullion wrote into its activity log about an error that it got over. Somebody's page or command is
# missing then, and that is as much a mistake as a crash, only a quiet one.
function Get-Hidden
{
    if (-not (Test-Path $activityLog)) { return }
    $stream = [IO.File]::Open($activityLog, 'Open', 'Read', 'ReadWrite, Delete')
    try
    {
        if ($stream.Length -lt $script:logRead) { $script:logRead = 0 }
        [void]$stream.Seek($script:logRead, 'Begin')
        $text = [IO.StreamReader]::new($stream).ReadToEnd()
        $script:logRead = $stream.Length
    }
    finally { $stream.Dispose() }
    ($text -split "`n" | Where-Object { $_ -match '"kind":\s*"(appCrash|settingsLeftOut)"' } | ForEach-Object { $_ -match '"reason":\s*"((?:\\.|[^"\\])*)"' ? $Matches[1] : $_ } | Select-Object -Unique) -join '; '
}

# What is wrong with Mullion right now, or nothing: what happened, to which process, and its exit code.
# After something went wrong a crash can need a moment to show, so $Longer waits for that.
function Get-Trouble([switch]$Longer)
{
    $end = (Get-Date).AddSeconds($Longer ? 4 : 0)
    do
    {
        # A process that crashed stands still until its dump is written.
        for ($i = 0; $i -lt 240 -and [Family]::WritingDump; $i++) { Start-Sleep -Milliseconds 250 }
        $gone = $app -and $app.WaitForExit(50)
        if ($gone) { Start-Sleep -Milliseconds 100 }
        # The window can go because of another process, and then that one is what to look at.
        if ($one = Get-Crashed) { return [pscustomobject]@{ Kind = 'ended'; Name = $one.Name; Id = $one.Id; Code = '0x{0:x8}' -f $one.ExitCode } }
        if ($gone) { return [pscustomobject]@{ Kind = 'ended'; Name = 'mullion.exe'; Id = $app.Id; Code = '0x{0:x8}' -f $app.ExitCode } }
        if ($dump = Get-Dumps | Select-Object -First 1) { return [pscustomobject]@{ Kind = 'left a dump'; Name = $dump.Name -replace '\.exe.*$', '.exe'; Id = 0; Code = '' } }
    } while ((Get-Date) -lt $end)
    if ($hidden = Get-Hidden) { return [pscustomobject]@{ Kind = 'hid an error'; Name = 'mullion.exe'; Id = 0; Code = $hidden } }

    foreach ($one in [Family]::Alive)
    {
        foreach ($window in [Check]::Windows($one.Id).Keys)
        {
            if ([Check]::Answers($window, 15000)) { continue }
            # No answer, because it is ending or because it hangs.
            for ($i = 0; $i -lt 80 -and [Family]::Alive.Id -contains $one.Id; $i++) { Start-Sleep -Milliseconds 250 }
            if ([Family]::Alive.Id -contains $one.Id) { return [pscustomobject]@{ Kind = 'hangs'; Name = $one.Name; Id = $one.Id; Code = '' } }
            return Get-Trouble -Longer
        }
    }
}

function Add-Failure($Trouble, [string]$Why)
{
    $number = $failures.Count + 1
    if ($Trouble -is [string]) { $Trouble = [pscustomobject]@{ Kind = $Trouble; Name = 'mullion.exe'; Id = 0; Code = '' } }
    $failure = [ordered]@{ suite = $suite; part = $part; step = $step; before = $lastStep; process = $Trouble.Name; kind = $Trouble.Kind; why = $Why; exitCode = $Trouble.Code; dump = ''; screen = "$suite-failure-$number.png" }
    Save-Screen "$suite-failure-$number"
    Copy-Item $activityLog "$Results\$suite-failure-$number-activity.jsonl" -ErrorAction Ignore
    if ($Trouble.Kind -eq 'hangs')
    {
        $failure.dump = "hang-$number.dmp"
        try { [Check]::Dump((Get-Process -Id $Trouble.Id), "$dumps\hang-$number.dmp") } catch { $failure.why += " (no dump: $_)" }
    }
    elseif ($app -and -not $app.HasExited)
    {
        try { [IO.File]::WriteAllText("$Results\$suite-failure-$number.txt", [Ui]::Describe([Ui]::Window((Get-Window)))) } catch { }
    }
    # Windows writes the dump before the process is gone, and a little after that it has its name.
    for ($i = 0; $i -lt 20 -and $Trouble.Kind -in 'ended', 'left a dump' -and -not $failure.dump; $i++)
    {
        $failure.dump = [string](Get-Dumps | Where-Object { -not $Trouble.Id -or $_.Name -match "\.$($Trouble.Id)\." } | Select-Object -First 1).Name
        if (-not $failure.dump) { Start-Sleep -Milliseconds 500 }
    }
    $failures.Add([pscustomobject]$failure)
    ConvertTo-Json @($failures) -Depth 5 | Set-Content "$Results\failures.json"
    Write-Log "FAIL  $step"
    Write-Log "      $($Trouble.Name) $($Trouble.Kind) $($Trouble.Code) $($failure.dump)  $Why"
    Write-Log "      the step before: $lastStep"
}

# One thing that is done to Mullion. It has to be there afterwards, and to answer.
function Step([string]$Name, [scriptblock]$Do)
{
    $script:lastStep = $script:step
    $script:step = $Name
    $script:steps++
    Write-Log $Name
    $why = $null
    $got = $null
    try { $got = & $Do } catch { $why = "$_" }
    $trouble = Get-Trouble -Longer:([bool]$why)
    if ($trouble -or $why)
    {
        Add-Failure ($trouble ? $trouble : 'did something else') $why
        throw [PartEnded]::new($Name)
    }
    $got
}

# A part has a Mullion of its own, so that one crash doesn't hide what comes after it.
function Part([string]$Name, $Settings, [scriptblock]$Do, $State, $Outside, [switch]$KeepFiles, [switch]$NoPane, [switch]$LeaveOpen)
{
    $script:part = $Name
    $script:front = [IntPtr]::Zero
    Write-Log "== $Name"
    try
    {
        Step "$Name`: start" {
            Start-App $Settings $State $Outside -KeepFiles:$KeepFiles
            [void](Wait-For 'a window' { Get-Window } 60)
            if (-not $NoPane) { [void](Wait-For 'a shell' { Get-Panes | Where-Object alive } 60) }
        }
        & $Do
        if (-not $LeaveOpen)
        {
            Step "$Name`: close" { Close-App }
        }
    }
    catch [PartEnded] { }
    catch
    {
        # This script's own mistake is a failure too.
        Add-Failure 'was not checked' "$_ $($_.ScriptStackTrace)"
    }
    finally
    {
        $ends = [Family]::Ended | Where-Object ExitCode | Group-Object Name, ExitCode | ForEach-Object { '{0} times {1} 0x{2:x}' -f $_.Count, $_.Group[0].Name, $_.Group[0].ExitCode }
        if ($ends) { Write-Log "      ended with a number: $($ends -join ', ')" }
        # What is still there goes, and the next part looks for processes and dumps of its own.
        for ($i = 0; $i -lt 20 -and ($left = [Family]::Alive); $i++)
        {
            $left | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction Ignore }
            Start-Sleep -Milliseconds 200
        }
        [Family]::Forget()
        # Windows writes two for some crashes, and they say the same.
        Get-Dumps | Where-Object { $_.Name -match '^(.+)\(\d+\)(\..+)$' -and (Test-Path -LiteralPath "$dumps\$($Matches[1])$($Matches[2])") } | Remove-Item
        Get-Dumps | Move-Item -Destination (New-Item -ItemType Directory -Force "$Results\dumps") -Force
    }
}

# Closes every window, and waits until the process is gone by itself.
function Close-App
{
    foreach ($window in Get-Windows) { [void][Check]::PostMessageW($window, 0x10, 0, 0) }
    if (-not $app.WaitForExit(30000)) { throw 'Mullion is still running 30 seconds after its last window was closed' }
    if ($app.ExitCode -ne 0) { throw ('Mullion ended with 0x{0:x8} when it was closed' -f $app.ExitCode) }
    # Gone is what was asked for here. What it started may end now as well, or stay, but not crash.
    $script:app = $null
    for ($i = 0; $i -lt 20 -and [Family]::Alive; $i++) { Start-Sleep -Milliseconds 100 }
    if ([Family]::Alive) { Write-Log "      still there: $([Family]::Alive -join ', ')" }
}

# The end of every script. What was asked for has to have happened: no steps is a failure.
function Complete-Check([hashtable]$AtLeast)
{
    foreach ($what in $AtLeast.Keys)
    {
        if ([int]$counts[$what] -lt $AtLeast[$what])
        {
            $script:step = "count $what"
            $script:app = $null
            Add-Failure 'was not checked' "$([int]$counts[$what]) $what, and it should be at least $($AtLeast[$what])"
        }
    }
    $counts['steps'] = $steps
    $seconds = [int]((Get-Date) - $started).TotalSeconds
    [ordered]@{ suite = $suite; seconds = $seconds; failures = $failures.Count; counts = $counts } | ConvertTo-Json -Depth 5 | Set-Content "$Results\done.json"
    Write-Log "$steps steps, $($failures.Count) failures, $seconds seconds"
    $counts.GetEnumerator() | ForEach-Object { Write-Host "  $($_.Key): $($_.Value)" }
    exit ($failures.Count -or $steps -eq 0 ? 1 : 0)
}
