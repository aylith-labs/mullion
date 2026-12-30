# Talk to Mullion's control pipe (\\.\pipe\wt-control-<pid>, doc/control-pipe.md).
# Runs under Windows PowerShell 5.1 and PowerShell 7.
#
#   mullion-pipe.ps1 list [text]                 panes, one JSON line each
#   mullion-pipe.ps1 read <pane> [lines]         screen text of a pane (default 40 lines)
#   mullion-pipe.ps1 send <pane> <guard> <text>  type <text>, then Enter as a separate write;
#                                                nothing is written unless <guard> is on screen
#   mullion-pipe.ps1 focus <pane|session-guid>   select the pane's tab and raise its window
#   mullion-pipe.ps1 skill                       print the agent skill the running Mullion ships
#   mullion-pipe.ps1 install-skill               install that skill into the agent harnesses found
#
# A pane is <window>.<tab>.<pane>, or <terminal>:<window>.<tab>.<pane> to talk to one Mullion
# process only. Every request carries `reason` ($env:MULLION_REASON) and `caller`
# ($env:MULLION_CALLER, or this script and its pid). `send` and `focus` need a reason of yours:
# a person may read it to decide.
#
# Called by an agent, a request also says which session started it (`origin`): the agent, the
# folder and the Mullion tab are found here, $env:MULLION_ORIGIN_NAME is the session's title and
# $env:MULLION_ORIGIN_URL a link to it (https or stith). An older Mullion ignores all of it.
#
# $env:MULLION_KEY is your key, if Mullion gave you one. Without one, set $env:MULLION_KEEP_KEY=1
# if you can keep a key for later: the answer to a request can then come with one, printed on
# stderr as "key: mk_...@...". Keep all of it: behind the @ is the Mullion it is for. It is yours
# alone. This script never stores it, and neither should anything beside it: every agent runs this
# same file. Any program can open a pipe with Mullion's name on it, so the key is only sent after
# Windows has said that the other end is the Mullion it is for. No command says anything to anything
# but a Mullion, or repeats what something else says.
#
# The WSL front end (mullion-pipe) passes its arguments as `--args-file <path>`: one base64 line
# each for reason, caller, who started it (its lines as in Get-Origin) and every argument, so no
# quoting has to survive a trip through wsl.exe. The key is not in that file; it comes through the
# environment.

$ErrorActionPreference = 'Stop'
# Pane text is UTF-8 on the wire and stays UTF-8 on the way out; the console default is a code page.
try { [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false) } catch { }
$argv = @($args)
$reason = $env:MULLION_REASON
$caller = $env:MULLION_CALLER

# The agent session behind this call: app, name, folder, Mullion tab, link. Nothing if no agent is
# known. An agent started by the other kind has both ids, so then it isn't named.
function Get-Origin {
    $claude = if ($env:CLAUDE_CODE_SESSION_ID) { $env:CLAUDE_CODE_SESSION_ID } else { $env:CLAUDE_SESSION_ID }
    $app = ''
    $url = "$env:MULLION_ORIGIN_URL"
    if ($claude -and -not $env:CODEX_THREAD_ID) {
        $app = 'Claude Code'
        if (-not $url -and $claude -match '^[A-Za-z0-9_-]+$' -and (Get-Command stith -CommandType Application -ErrorAction SilentlyContinue)) { $url = "stith://focus/$claude" }
    } elseif (-not $claude -and $env:CODEX_THREAD_ID) {
        $app = 'Codex'
    } elseif (-not $claude -and -not $env:MULLION_ORIGIN_NAME) {
        return @()
    }
    $folder = (Get-Location).ProviderPath
    $at = "$env:USERPROFILE".TrimEnd('\')
    if ($at -and "$folder\".StartsWith("$at\", [StringComparison]::OrdinalIgnoreCase)) { $folder = '~' + $folder.Substring($at.Length).Replace('\', '/') }
    return @($app, "$env:MULLION_ORIGIN_NAME", $folder, "$env:WT_SESSION", $url)
}

$from = $null
if ($argv.Count -ge 2 -and $argv[0] -eq '--args-file') {
    $lines = @(Get-Content -LiteralPath $argv[1] -Encoding Ascii | ForEach-Object { [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($_)) })
    $reason = $lines[0]
    $caller = $lines[1]
    $from = @($lines[2].Split("`n"))
    $argv = @($lines | Select-Object -Skip 3)
} else {
    $from = @(Get-Origin)
}
$origin = $null
if ($from.Count -ge 5) {
    $origin = [ordered]@{ by = 'agent' }
    $names = 'app', 'name', 'folder', 'session', 'url'
    for ($i = 0; $i -lt $names.Count; $i++) { if ($from[$i]) { $origin[$names[$i]] = $from[$i] } }
}
if (-not $caller) { $caller = "mullion-pipe.ps1 (pid $PID, Windows)" }
$ownKey = $env:MULLION_KEY
$keepsKey = [bool]$ownKey -or ($env:MULLION_KEEP_KEY -eq '1')

function Write-Usage {
    Get-Content -LiteralPath $PSCommandPath | Select-Object -Skip 3 -First 7 | ForEach-Object { $_.Substring(2) } | Write-Host
    exit 2
}

$command = if ($argv.Count -gt 0) { $argv[0] } else { '' }
$rest = @($argv | Select-Object -Skip 1)

# "<terminal>:<pane>" names one Mullion process; a bare pane goes to every one.
$onlyPipe = $null
if ($rest.Count -gt 0 -and $rest[0] -match '^(\d+):(.+)$') {
    $onlyPipe = "wt-control-$($Matches[1])"
    $rest[0] = $Matches[2]
}

function New-Request([string]$op, [hashtable]$fields, [string]$why) {
    $request = [ordered]@{ op = $op }
    foreach ($field in $fields.Keys) { $request[$field] = $fields[$field] }
    $request['reason'] = if ($reason) { $reason } else { $why }
    $request['caller'] = $caller
    if ($origin) { $request['origin'] = $origin }
    return $request
}

# Which Mullion is on the other end of this connection: its package, or the path of its exe if it
# has none. Nothing if that can't be told, or if it isn't Mullion.
function Get-Issuer($client, [long]$terminal) {
    if (-not ('MullionPipe.Server' -as [type])) {
        Add-Type -Namespace MullionPipe -Name Server -UsingNamespace System.Text -MemberDefinition @'
[DllImport("kernel32.dll", SetLastError = true)] public static extern bool GetNamedPipeServerProcessId(IntPtr pipe, out uint pid);
[DllImport("kernel32.dll", SetLastError = true)] public static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
[DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr handle);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern bool QueryFullProcessImageNameW(IntPtr process, uint flags, StringBuilder path, ref uint length);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern int GetPackageFamilyName(IntPtr process, ref uint length, StringBuilder name);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern int GetPackageFullName(IntPtr process, ref uint length, StringBuilder name);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern int GetPackagePathByFullName(string name, ref uint length, StringBuilder path);
'@
    }
    [uint32]$server = 0
    if (-not [MullionPipe.Server]::GetNamedPipeServerProcessId($client.SafePipeHandle.DangerousGetHandle(), [ref]$server) -or $server -ne $terminal) { return $null }
    $process = [MullionPipe.Server]::OpenProcess(0x1000, $false, $server)
    if ($process -eq [IntPtr]::Zero) { return $null }
    try {
        $text = New-Object System.Text.StringBuilder 32768
        [uint32]$length = $text.Capacity
        if (-not [MullionPipe.Server]::QueryFullProcessImageNameW($process, 0, $text, [ref]$length)) { return $null }
        $path = $text.ToString()
        if ([IO.Path]::GetFileName($path) -notin 'mullion.exe', 'WindowsTerminal.exe') { return $null }
        $length = $text.Capacity
        $code = [MullionPipe.Server]::GetPackageFullName($process, [ref]$length, $text)
        if ($code -eq 15700) { return $path } # APPMODEL_ERROR_NO_PACKAGE
        if ($code -ne 0) { return $null }
        # A program can be started inside somebody else's package. Its exe is not in there.
        $package = $text.ToString()
        $length = $text.Capacity
        if ([MullionPipe.Server]::GetPackagePathByFullName($package, [ref]$length, $text) -ne 0) { return $null }
        if ([IO.Path]::GetDirectoryName($path) -ne $text.ToString().TrimEnd('\')) { return $null }
        $length = $text.Capacity
        if ([MullionPipe.Server]::GetPackageFamilyName($process, [ref]$length, $text) -ne 0) { return $null }
        return $text.ToString()
    } finally {
        [void][MullionPipe.Server]::CloseHandle($process)
    }
}

# The person who is asked reads the reason. "type into pane 1.0.3" would tell them nothing.
function Assert-Reason {
    if (-not $reason) {
        [Console]::Error.WriteLine("Set MULLION_REASON first: why you $command, in words the person at this PC can decide by.")
        exit 2
    }
}

# Before any pipe is opened: without a process in front, a pane goes to every Mullion there is.
function Assert-Pane([string]$pane) {
    if ($pane -notmatch '^\d+\.\d+\.\d+$') {
        [Console]::Error.WriteLine("Not a pane: '$pane'. It is <window>.<tab>.<pane>, or <terminal>:<window>.<tab>.<pane>.")
        exit 2
    }
}

function Get-Failure($response) {
    $text = if ($response.message) { "$($response.error): $($response.message)" } else { "$($response.error)" }
    if ($response.keyKept) { $text += ' (Your key is not for this Mullion, so it was not sent.)' }
    return $text
}

function Get-Pipes {
    $names = [System.IO.Directory]::GetFiles('\\.\pipe\') | ForEach-Object { $_.Substring($_.LastIndexOf('\') + 1) } |
        Where-Object { $_ -match '^wt-control-[0-9]{1,10}$' }
    if ($onlyPipe) { $names = $names | Where-Object { $_ -eq $onlyPipe } }
    return @($names)
}

# Sends the requests in order on one connection and returns one parsed response per request.
# With -StopUnlessOk, a request that is not answered ok ends the conversation, so Enter is never
# sent after a text write that was refused. Nothing is sent to a program that isn't Mullion.
function Invoke-Pipe([string]$name, [object[]]$requests, [switch]$StopUnlessOk) {
    $responses = @()
    $client = New-Object System.IO.Pipes.NamedPipeClientStream('.', $name, [System.IO.Pipes.PipeDirection]::InOut, [System.IO.Pipes.PipeOptions]::Asynchronous)
    try {
        $client.Connect(2000)
        $issuer = Get-Issuer $client (Get-Terminal $name)
        if (-not $issuer) { throw 'The program behind this pipe is not Mullion, so nothing was sent to it.' }
        $itsKey = $ownKey -and $ownKey.EndsWith("@$issuer", [StringComparison]::OrdinalIgnoreCase)
        $encoding = New-Object System.Text.UTF8Encoding($false)
        $writer = New-Object System.IO.StreamWriter($client, $encoding)
        $writer.AutoFlush = $true
        $reader = New-Object System.IO.StreamReader($client, $encoding)
        foreach ($request in $requests) {
            $line = [ordered]@{}
            foreach ($field in $request.Keys) { $line[$field] = $request[$field] }
            if ($itsKey) { $line['key'] = $ownKey }
            if ($keepsKey) { $line['canKeepKey'] = $true }
            $writer.WriteLine(($line | ConvertTo-Json -Compress))
            # A person has up to 5 minutes to answer. Whoever says nothing for longer isn't going to.
            $answer = $reader.ReadLineAsync()
            if (-not $answer.Wait(330000)) { throw 'No answer came.' }
            if ($null -eq $answer.Result) { throw 'The pipe was closed without an answer.' }
            $response = $answer.Result | ConvertFrom-Json
            if ($ownKey -and -not $itsKey) { $response | Add-Member -NotePropertyName keyKept -NotePropertyValue $true -Force }
            $responses += $response
            if ("$($response.key)".EndsWith("@$issuer", [StringComparison]::OrdinalIgnoreCase)) { [Console]::Error.WriteLine("key: $($response.key)") }
            if ($StopUnlessOk -and -not $response.ok) { break }
        }
    } catch {
        $responses += [pscustomobject]@{ ok = $false; error = $_.Exception.Message }
    } finally {
        $client.Dispose()
    }
    return $responses
}

function Get-Terminal([string]$name) { return [long]$name.Substring('wt-control-'.Length) }

$pipes = Get-Pipes
if ($pipes.Count -eq 0) {
    [Console]::Error.WriteLine('No Mullion control pipe: Mullion is not running, or "controlPipe" is false in its settings.')
    exit 1
}

switch ($command) {
    'list' {
        $fields = @{}
        if ($rest.Count -gt 0 -and $rest[0]) { $fields['containing'] = $rest[0] }
        $request = New-Request 'list-panes' $fields 'list panes'
        foreach ($name in $pipes) {
            foreach ($response in Invoke-Pipe $name @($request)) {
                if (-not $response.ok) { [Console]::Error.WriteLine("${name}: $(Get-Failure $response)"); continue }
                foreach ($pane in $response.panes) {
                    [ordered]@{ terminal = Get-Terminal $name; id = $pane.id; title = $pane.title; process = $pane.process
                                alive = $pane.alive; focused = $pane.focused; session = $pane.session } | ConvertTo-Json -Compress
                }
            }
        }
    }
    'read' {
        if ($rest.Count -lt 1) { Write-Usage }
        Assert-Pane $rest[0]
        $lines = if ($rest.Count -gt 1) { [int]$rest[1] } else { 40 }
        $request = New-Request 'capture-pane' @{ pane = $rest[0]; lines = $lines } "read pane $($rest[0])"
        $found = $false
        $failure = "No pane $($rest[0])."
        foreach ($name in $pipes) {
            $response = @(Invoke-Pipe $name @($request))[0]
            if ($response.ok) {
                if ($pipes.Count -gt 1) { "--- terminal $(Get-Terminal $name)" }
                $response.text
                $found = $true
            } elseif ($response.error -ne 'no-such-pane') { $failure = Get-Failure $response }
        }
        if (-not $found) { [Console]::Error.WriteLine($failure); exit 1 }
    }
    'send' {
        if ($rest.Count -lt 3 -or -not $rest[1]) { Write-Usage }
        Assert-Pane $rest[0]
        Assert-Reason
        $text = New-Request 'send-input' @{ pane = $rest[0]; text = $rest[2]; requireContains = $rest[1] } ''
        $enter = New-Request 'send-input' @{ pane = $rest[0]; text = "`r"; requireContains = $rest[1] } ''
        $sent = $false
        foreach ($name in $pipes) {
            $responses = @(Invoke-Pipe $name @($text, $enter) -StopUnlessOk)
            if ($responses.Count -eq 2 -and $responses[1].ok) {
                "sent to terminal $(Get-Terminal $name) pane $($rest[0])"
                $sent = $true
            } elseif ($responses[0].error -ne 'no-such-pane') {
                [Console]::Error.WriteLine("terminal $(Get-Terminal $name): $(Get-Failure @($responses | Where-Object { -not $_.ok })[0])")
            }
        }
        if (-not $sent) { exit 1 }
    }
    'focus' {
        if ($rest.Count -lt 1) { Write-Usage }
        Assert-Reason
        $target = $rest[0]
        $fields = if ($target -match '^\{?[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}\}?$') { @{ session = $target } } else { Assert-Pane $target; @{ pane = $target } }
        $request = New-Request 'focus-pane' $fields ''
        $focused = $false
        $failure = "No pane $target."
        foreach ($name in $pipes) {
            $response = @(Invoke-Pipe $name @($request))[0]
            if ($response.ok) { "focused terminal $(Get-Terminal $name) pane $($response.id)"; $focused = $true; break }
            if ($response.error -ne 'no-such-pane') { $failure = Get-Failure $response }
        }
        if (-not $focused) { [Console]::Error.WriteLine($failure); exit 1 }
    }
    { $_ -in 'skill', 'install-skill' } {
        $why = if ($command -eq 'skill') { 'print the agent skill' } else { 'install the agent skill' }
        $request = New-Request $command @{} $why
        foreach ($name in $pipes) {
            $response = @(Invoke-Pipe $name @($request))[0]
            if (-not $response.ok) { [Console]::Error.WriteLine("terminal $(Get-Terminal $name): $(Get-Failure $response)"); continue }
            if ($command -eq 'skill') {
                [Console]::Out.Write($response.text)
            } else {
                foreach ($entry in $response.installed) { "installed  $($entry.path)" }
                foreach ($entry in $response.skipped) { "skipped    $($entry.path)  ($($entry.why))" }
                if (@($response.installed).Count -eq 0 -and @($response.skipped).Count -eq 0) { 'No Claude Code config folder found.' }
            }
            exit 0
        }
        exit 1
    }
    default { Write-Usage }
}
