# A program that speaks orzma's protocol, from inside a pane. It does what the files step-1, step-2
# and so on say, one message each, and writes down in program.log what it is told.
param([Parameter(Mandatory)][string]$Results)
$ErrorActionPreference = 'Stop'
$e = [char]27
$buffer = [byte[]]::new(1MB)
$rest = ''
$lines = [Collections.Generic.Queue[string]]::new()
$names = @{}
# Keys, and whether the program was told that the keyboard came or went, which .NET keeps to itself.
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class Input
{
    [StructLayout(LayoutKind.Explicit, Size = 20)]
    struct Record
    {
        [FieldOffset(0)] public ushort Type;
        [FieldOffset(4)] public int Down;
        [FieldOffset(10)] public ushort Key;
        [FieldOffset(16)] public uint Held;
    }
    [DllImport("kernel32.dll")] static extern IntPtr GetStdHandle(int which);
    [DllImport("kernel32.dll")] static extern bool GetNumberOfConsoleInputEvents(IntPtr input, out uint count);
    [DllImport("kernel32.dll", EntryPoint = "ReadConsoleInputW")] static extern bool ReadConsoleInput(IntPtr input, [Out] Record[] records, uint size, out uint count);
    public static List<string> Read()
    {
        var all = new List<string>();
        var input = GetStdHandle(-10);
        uint count;
        while (GetNumberOfConsoleInputEvents(input, out count) && count > 0)
        {
            var records = new Record[count];
            if (!ReadConsoleInput(input, records, count, out count)) break;
            for (var i = 0; i < count; i++)
            {
                var record = records[i];
                if (record.Type == 0x10) all.Add("{\"op\":\"keyboard\",\"here\":" + (record.Down != 0 ? "true" : "false") + "}");
                if (record.Type == 1 && record.Down != 0 && (record.Key < 0x10 || record.Key > 0x12))
                    all.Add("{\"op\":\"key\",\"key\":\"" + (ConsoleKey)record.Key + "\",\"held\":" + record.Held + "}");
            }
        }
        return all;
    }
}
'@

function Write-Log([string]$Line) { Add-Content "$Results\program.log" $Line }

function Send-Message($Message)
{
    [void]$socket.Send([Text.Encoding]::UTF8.GetBytes(($Message | ConvertTo-Json -Compress -Depth 9) + "`n"))
}

# The next answer to a request, if there is one. What isn't an answer is written down.
function Receive-Answer([int]$Milliseconds)
{
    if ($socket.Poll($Milliseconds * 1000, [Net.Sockets.SelectMode]::SelectRead))
    {
        $count = $socket.Receive($buffer)
        if (-not $count) { throw 'The socket closed.' }
        $parts = ($script:rest + [Text.Encoding]::UTF8.GetString($buffer, 0, $count)).Split("`n")
        $script:rest = $parts[-1]
        $parts | Select-Object -SkipLast 1 | Where-Object { $_ } | ForEach-Object { $lines.Enqueue($_) }
    }
    while ($lines.Count)
    {
        $line = $lines.Dequeue()
        $message = $line | ConvertFrom-Json
        if ($null -ne $message.ok) { return $message }
        Write-Log $line
        if ($message.op -eq 'call' -and $message.method -ne 'urlChanged')
        {
            Send-Message @{ op = 'reply'; reqId = $message.reqId; ok = $true; value = "$($message.params.text) from the program" }
        }
    }
}

try
{
    [Console]::TreatControlCAsInput = $true
    $socket = [Net.Sockets.Socket]::new([Net.Sockets.AddressFamily]::Unix, [Net.Sockets.SocketType]::Stream, [Net.Sockets.ProtocolType]::Unspecified)
    $socket.Connect([Net.Sockets.UnixDomainSocketEndPoint]::new($env:ORZMA_SOCK))
    Send-Message @{ op = 'hello'; token = $env:ORZMA_TOKEN }
    [Console]::Write("$e[?1049h$e[2J$e[1;1HA program that was written for orzma$e[2;1H$('-' * 90)")
    Write-Log 'ready'
    for ($n = 1; $true; )
    {
        if ($late = Receive-Answer 30) { Write-Log "unexpected: $($late | ConvertTo-Json -Compress)" }
        [Input]::Read() | ForEach-Object { Write-Log $_ }
        if (-not (Test-Path "$Results\step-$n")) { continue }
        $message = Get-Content "$Results\step-$n" -Raw | ConvertFrom-Json -AsHashtable
        if ($message.op -eq 'end') { break }
        # Under this name the other steps mean what the answer brings.
        $as = $message.as
        $message.Remove('as')
        foreach ($field in 'instance', 'handle')
        {
            if ($message[$field] -and $names[$message[$field]]) { $message[$field] = $names[$message[$field]].$field }
        }
        Send-Message $message
        if ($as)
        {
            for ($i = 0; $i -lt 100 -and -not ($answer = Receive-Answer 50); $i++) { }
            $names[$as] = $answer
            Write-Log (@{ op = 'answer'; to = $message.op; ok = $answer.ok; error = $answer.error } | ConvertTo-Json -Compress)
        }
        Set-Content "$Results\done-$n" ''
        $n++
    }
    $socket.Dispose()
    [Console]::Write("$e[?1049l")
    Start-Sleep 2
}
catch
{
    Write-Log "ERROR $_ $($_.ScriptStackTrace)"
    Start-Sleep 5
}
