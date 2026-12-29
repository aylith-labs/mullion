#requires -Version 7.0
<#
.SYNOPSIS
    Runs a test script, and every window it opens, on a desktop of its own.
.DESCRIPTION
    Windows belong to a desktop, and only the desktop that is on screen has a keyboard, a
    pointer and a window in front. This script makes a second one, starts the given script
    there and waits for it. Whatever that script starts is born on the same desktop, so its
    windows can be opened, brought to front, pressed through UI Automation and pictured with
    PrintWindow, and none of it can be seen, or take the focus, where somebody is working.
    The desktop is never switched to.

    It does not have to be believed. A watcher looks at the real desktop every 50 ms for as
    long as the script runs. If a window of a process of ours is there, or one comes to
    front, everything is ended at once and the exit code is 97.

    One thing would get around the desktop: a console program that asks for a window of its
    own (Start-Process cmd). Windows hands that to the default terminal, which opens it on the
    real desktop. Every program is looked at as it starts, and that ends everything too, with
    96, before it is handed over. Start console programs with -NoNewWindow, or in Mullion.

    Everything runs in one job that is ended when the script is done, when it runs out of
    time, when this script is stopped, and when the program that called it is gone.

    What does not work there, and what is started outside the job, is in
    doc/troubleshooting.md, "Verifying without taking the keyboard". In short: no real mouse
    or keyboard input, and nothing that Windows starts for us instead of us (a packaged app
    by its alias, a page in a browser that is open, a toast). Use a portable copy of
    Mullion, which tools/New-PortableTestCopy.ps1 makes.
.PARAMETER Script
    The .ps1 to run. A program (.exe) works too.
.PARAMETER Arguments
    Its arguments: everything that is not a parameter of this script, as it would be typed.
.PARAMETER UserHome
    Gives the script, and all it starts, a user folder of its own: USERPROFILE, APPDATA and
    LOCALAPPDATA point into it, and so does every known folder below them.
.PARAMETER AppFolder
    Folders of test programs only. A window on the real desktop of a program from one of
    these counts as ours too, also when it was started outside the job.
.PARAMETER WindowsPowerShell
    Runs the script with Windows PowerShell 5.1 instead of PowerShell 7.
.PARAMETER Log
    A file for what the watcher saw, one JSON object a line.
.EXAMPLE
    pwsh -File tools/Invoke-OnOwnDesktop.ps1 C:\tests\cards.ps1 -AppFolder C:\MullionTest -Only jira
.NOTES
    Exit code: that of the script; 96 a console program wanted a window of its own, 97
    something of ours was on the real desktop, 98 out of time, 99 the caller is gone or the script could not be started.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)][string]$Script,
    [Parameter(ValueFromRemainingArguments)][string[]]$Arguments = @(),
    [string]$UserHome,
    [string[]]$AppFolder = @(),
    [string]$WorkingDirectory = $PWD.ProviderPath,
    [int]$TimeoutSeconds = 1800,
    [switch]$WindowsPowerShell,
    [string]$Log
)
$ErrorActionPreference = 'Stop'

if (-not ('Mullion.OwnDesktop' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace Mullion {
public sealed class OwnDesktop : IDisposable {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct STARTUPINFOEX {
        public int cb; public string reserved, desktop, title; public int x, y, w, h, cx, cy, fill, flags; public short show, cb2;
        public IntPtr reserved2, input, output, error, attributes; }
    [StructLayout(LayoutKind.Sequential)] struct PROCESS_INFORMATION { public IntPtr process, thread; public int pid, tid; }
    [StructLayout(LayoutKind.Sequential)] struct BASIC { public long a, b; public uint flags; public UIntPtr c, d; public uint e; public UIntPtr f; public uint g, h; }
    [StructLayout(LayoutKind.Sequential)] struct EXTENDED { public BASIC basic; public ulong i1, i2, i3, i4, i5, i6; public UIntPtr m1, m2, m3, m4; }
    [StructLayout(LayoutKind.Sequential)] struct ACCOUNTING { public long a, b, c, d; public uint faults, total, active, terminated; }
    [StructLayout(LayoutKind.Sequential)] struct LASTINPUT { public uint size, time; }
    [StructLayout(LayoutKind.Sequential)] struct MSG { public IntPtr h; public uint m; public IntPtr w, l; public uint t; public int x, y; }
    delegate bool EnumProc(IntPtr h, IntPtr l);
    delegate void EventProc(IntPtr hook, uint what, IntPtr h, int obj, int child, uint thread, uint time);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern IntPtr CreateDesktopW(string name, IntPtr a, IntPtr b, uint flags, uint access, IntPtr security);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern IntPtr OpenDesktopW(string name, uint flags, bool inherit, uint access);
    [DllImport("user32.dll", SetLastError = true)] static extern bool CloseDesktop(IntPtr h);
    [DllImport("user32.dll", SetLastError = true)] static extern bool SetThreadDesktop(IntPtr h);
    [DllImport("user32.dll", SetLastError = true)] static extern bool EnumDesktopWindows(IntPtr desktop, EnumProc e, IntPtr l);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern bool GetLastInputInfo(ref LASTINPUT l);
    [DllImport("user32.dll")] static extern IntPtr SetWinEventHook(uint min, uint max, IntPtr module, EventProc e, uint pid, uint thread, uint flags);
    [DllImport("user32.dll")] static extern bool UnhookWinEvent(IntPtr h);
    [DllImport("user32.dll")] static extern uint MsgWaitForMultipleObjects(uint n, IntPtr[] handles, bool all, uint ms, uint mask);
    [DllImport("user32.dll")] static extern bool PeekMessageW(out MSG m, IntPtr h, uint a, uint b, uint remove);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern bool CreateProcessW(string app, StringBuilder line, IntPtr a, IntPtr b, bool inherit, uint flags, IntPtr env, string dir, ref STARTUPINFOEX si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool InitializeProcThreadAttributeList(IntPtr list, int count, int flags, ref IntPtr size);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool UpdateProcThreadAttribute(IntPtr list, uint flags, IntPtr what, IntPtr value, IntPtr size, IntPtr a, IntPtr b);
    [DllImport("kernel32.dll")] static extern void DeleteProcThreadAttributeList(IntPtr list);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr CreateJobObjectW(IntPtr a, IntPtr name);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool SetInformationJobObject(IntPtr job, int what, ref EXTENDED info, int size);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool QueryInformationJobObject(IntPtr job, int what, out ACCOUNTING info, int size, IntPtr got);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll")] static extern bool TerminateJobObject(IntPtr job, uint code);
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr p, uint code);
    [DllImport("kernel32.dll")] static extern bool IsProcessInJob(IntPtr p, IntPtr job, out bool yes);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageNameW(IntPtr p, uint flags, StringBuilder s, ref int n);
    [DllImport("kernel32.dll")] static extern uint ResumeThread(IntPtr t);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr p, out uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [StructLayout(LayoutKind.Sequential)] struct PORT { public IntPtr key, port; }
    [StructLayout(LayoutKind.Sequential)] struct PROCESS_BASIC { public IntPtr a, peb, b, c, d, e; }
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr CreateIoCompletionPort(IntPtr file, IntPtr port, IntPtr key, uint n);
    [DllImport("kernel32.dll")] static extern bool GetQueuedCompletionStatus(IntPtr port, out uint what, out IntPtr key, out IntPtr value, uint ms);
    [DllImport("kernel32.dll", EntryPoint = "SetInformationJobObject", SetLastError = true)] static extern bool SetJobPort(IntPtr job, int what, ref PORT port, int size);
    [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p, IntPtr at, byte[] to, IntPtr n, out IntPtr got);
    [DllImport("ntdll.dll")] static extern int NtQueryInformationProcess(IntPtr p, int what, out PROCESS_BASIC info, int size, IntPtr got);

    public readonly string Name = "mullion-test-" + Guid.NewGuid().ToString("N").Substring(0, 12);
    public readonly ConcurrentQueue<string> Output = new ConcurrentQueue<string>();
    public readonly ConcurrentQueue<string> Errors = new ConcurrentQueue<string>();
    public readonly ConcurrentQueue<string> Seen = new ConcurrentQueue<string>();
    public int Pid, Looks, FrontChanges, ExitCode = 99, LongestGap;
    public string Leak, Ended = "";
    public readonly Dictionary<string, int> Others = new Dictionary<string, int>();

    IntPtr _desktop, _job, _process, _caller, _port; string[] _roots; int _over; long _until;
    readonly ManualResetEventSlim _done = new ManualResetEventSlim(), _ready = new ManualResetEventSlim();
    Thread _watcher, _starts, _out, _err; Exception _failed;
    readonly System.Diagnostics.Stopwatch _clock = System.Diagnostics.Stopwatch.StartNew();
    static void Check(bool ok, string what) { if (!ok) throw new Win32Exception(Marshal.GetLastWin32Error(), what + ": " + new Win32Exception(Marshal.GetLastWin32Error()).Message); }

    public OwnDesktop(string line, string dir, string environment, string[] roots, int caller, int timeoutMs) {
        _roots = roots; _until = timeoutMs;
        try {
            _desktop = CreateDesktopW(Name, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero); Check(_desktop != IntPtr.Zero, "CreateDesktop");
            _job = CreateJobObjectW(IntPtr.Zero, IntPtr.Zero); Check(_job != IntPtr.Zero, "CreateJobObject");
            var info = new EXTENDED(); info.basic.flags = 0x2000; // kill on close, and no way out of the job
            Check(SetInformationJobObject(_job, 9, ref info, Marshal.SizeOf(info)), "SetInformationJobObject");
            _port = CreateIoCompletionPort((IntPtr)(-1), IntPtr.Zero, IntPtr.Zero, 1); Check(_port != IntPtr.Zero, "CreateIoCompletionPort");
            var port = new PORT { port = _port }; Check(SetJobPort(_job, 7, ref port, Marshal.SizeOf(port)), "SetInformationJobObject");
            _starts = new Thread(Starts) { IsBackground = true, Name = "starts", Priority = ThreadPriority.Highest }; _starts.Start();
            if (caller != 0) _caller = OpenProcess(0x00100000, false, (uint)caller);
            // The watcher looks before anything of ours exists, so what is there already is known.
            _watcher = new Thread(Watch) { IsBackground = true, Name = "watcher", Priority = ThreadPriority.AboveNormal }; _watcher.Start();
            _ready.Wait(); if (_failed != null) throw new Exception("the watcher did not start: " + _failed.Message);
            Start(line, dir, environment);
        } catch { Dispose(); throw; }
    }

    void Start(string line, string dir, string environment) {
        var o = new AnonymousPipeServerStream(PipeDirection.In, HandleInheritability.Inheritable);
        var e = new AnonymousPipeServerStream(PipeDirection.In, HandleInheritability.Inheritable);
        var i = new AnonymousPipeServerStream(PipeDirection.Out, HandleInheritability.Inheritable);
        IntPtr size = IntPtr.Zero; InitializeProcThreadAttributeList(IntPtr.Zero, 1, 0, ref size);
        IntPtr list = Marshal.AllocHGlobal(size), handles = Marshal.AllocHGlobal(3 * IntPtr.Size), env = Marshal.StringToHGlobalUni(environment);
        try {
            Check(InitializeProcThreadAttributeList(list, 1, 0, ref size), "InitializeProcThreadAttributeList");
            var si = new STARTUPINFOEX(); si.cb = Marshal.SizeOf(si); si.desktop = "WinSta0\\" + Name; si.flags = 0x100; si.attributes = list;
            si.input = i.ClientSafePipeHandle.DangerousGetHandle(); si.output = o.ClientSafePipeHandle.DangerousGetHandle(); si.error = e.ClientSafePipeHandle.DangerousGetHandle();
            Marshal.WriteIntPtr(handles, 0, si.input); Marshal.WriteIntPtr(handles, IntPtr.Size, si.output); Marshal.WriteIntPtr(handles, 2 * IntPtr.Size, si.error);
            Check(UpdateProcThreadAttribute(list, 0, (IntPtr)0x20002, handles, (IntPtr)(3 * IntPtr.Size), IntPtr.Zero, IntPtr.Zero), "UpdateProcThreadAttribute");
            PROCESS_INFORMATION pi;
            // Suspended until it is in the job; no console window, because the default terminal would open one.
            Check(CreateProcessW(null, new StringBuilder(line), IntPtr.Zero, IntPtr.Zero, true, 0x4 | 0x400 | 0x80000 | 0x08000000, env, dir, ref si, out pi), "CreateProcess");
            _process = pi.process; Pid = pi.pid;
            if (!AssignProcessToJobObject(_job, pi.process)) { int why = Marshal.GetLastWin32Error(); TerminateProcess(pi.process, 99); CloseHandle(pi.thread); throw new Win32Exception(why, "AssignProcessToJobObject"); }
            ResumeThread(pi.thread); CloseHandle(pi.thread);
        } finally {
            DeleteProcThreadAttributeList(list); Marshal.FreeHGlobal(list); Marshal.FreeHGlobal(handles); Marshal.FreeHGlobal(env);
            o.DisposeLocalCopyOfClientHandle(); e.DisposeLocalCopyOfClientHandle(); i.Dispose();
        }
        _out = Pump(o, Output); _err = Pump(e, Errors);
    }
    static Thread Pump(Stream s, ConcurrentQueue<string> to) {
        var t = new Thread(() => { try { using (var r = new StreamReader(s, new UTF8Encoding(false))) { string l; while ((l = r.ReadLine()) != null) to.Enqueue(l); } } catch (IOException) { } }) { IsBackground = true };
        t.Start(); return t;
    }

    void End(string why, int code) {
        if (Interlocked.Exchange(ref _over, 1) != 0) return;
        Ended = why; ExitCode = code; if (_job != IntPtr.Zero) TerminateJobObject(_job, (uint)code);
    }
    public void Stop(string why) { End(why, 99); }

    // ---- programs that start ------------------------------------------------------------------------
    // The job says so the moment a process of ours exists. Its console is in its parameters: a
    // handle it got from its parent, -3 for none that shows, -2 for a new one, 0 for a new one
    // because the parent had none. A new one that is not hidden goes to the default terminal.
    void Starts() {
        uint what; IntPtr key, value;
        while (!_done.IsSet) {
            if (!GetQueuedCompletionStatus(_port, out what, out key, out value, 200) || what != 6) continue;
            var p = OpenProcess(0x410, false, (uint)value); if (p == IntPtr.Zero) continue;
            try {
                PROCESS_BASIC info; IntPtr at = IntPtr.Zero, got; var b = new byte[0xb0];
                if (NtQueryInformationProcess(p, 0, out info, Marshal.SizeOf(typeof(PROCESS_BASIC)), IntPtr.Zero) != 0) continue;
                for (int i = 0; i < 50 && at == IntPtr.Zero; i++) { if (ReadProcessMemory(p, IntPtr.Add(info.peb, 0x20), b, (IntPtr)8, out got)) at = (IntPtr)BitConverter.ToInt64(b, 0); if (at == IntPtr.Zero) Thread.Sleep(0); }
                if (at == IntPtr.Zero || !ReadProcessMemory(p, IntPtr.Add(info.peb, 0x128), b, (IntPtr)4, out got)) continue;
                int subsystem = BitConverter.ToInt32(b, 0); if (!ReadProcessMemory(p, at, b, (IntPtr)b.Length, out got)) continue;
                long console = BitConverter.ToInt64(b, 0x10); int show = (BitConverter.ToInt32(b, 0xa4) & 1) != 0 ? BitConverter.ToInt32(b, 0xa8) & 0xffff : -1;
                var s = new StringBuilder(1024); int n = s.Capacity; QueryFullProcessImageNameW(p, 0, s, ref n);
                bool opens = subsystem == 3 && (console == 0 || console == -2), hidden = show == 0 || show == 2 || show == 6 || show == 7 || show == 11;
                Seen.Enqueue("{\"ms\":" + _clock.ElapsedMilliseconds + ",\"what\":\"start\",\"who\":\"" + J(Path.GetFileName(s.ToString())) + " (pid " + (long)value + ")\",\"subsystem\":" + subsystem + ",\"console\":" + console + ",\"show\":" + show + "}");
                if (opens && (!hidden || Strict)) End(Path.GetFileName(s.ToString()) + " wanted a console window of its own, which the default terminal opens on the real desktop (use -NoNewWindow)", 96);
            } finally { CloseHandle(p); }
        }
    }
    public static bool Strict; // for the test of this: a hidden console, which is never handed over, counts too

    // ---- the real desktop -----------------------------------------------------------------------------
    readonly HashSet<IntPtr> _known = new HashSet<IntPtr>(), _shown = new HashSet<IntPtr>();
    IntPtr _front; bool _first = true;
    static uint Idle() { var l = new LASTINPUT { size = 8 }; GetLastInputInfo(ref l); return unchecked((uint)Environment.TickCount - l.time); }
    static string J(string s) { return s.Replace("\\", "\\\\").Replace("\"", "\\\""); }
    // Whose window it is. No titles: they are private, and nothing here needs them.
    bool Ours(IntPtr h, out string who) {
        uint pid; GetWindowThreadProcessId(h, out pid); var cls = new StringBuilder(200); GetClassNameW(h, cls, 200);
        string path = ""; bool ours = false; var p = OpenProcess(0x1000, false, pid);
        if (p != IntPtr.Zero) {
            var s = new StringBuilder(1024); int n = s.Capacity; if (QueryFullProcessImageNameW(p, 0, s, ref n)) path = s.ToString();
            bool inJob; ours = IsProcessInJob(p, _job, out inJob) && inJob; CloseHandle(p);
        }
        foreach (var r in _roots) if (path.StartsWith(r, StringComparison.OrdinalIgnoreCase)) ours = true;
        who = (path == "" ? "?" : Path.GetFileName(path)) + " (pid " + pid + ", " + cls + ")"; return ours;
    }
    void Note(string what, IntPtr h, string who, bool ours) {
        Seen.Enqueue("{\"ms\":" + _clock.ElapsedMilliseconds + ",\"what\":\"" + what + "\",\"window\":" + (long)h + ",\"who\":\"" + J(who) + "\",\"ours\":" + (ours ? "true" : "false") + ",\"lastInputMs\":" + Idle() + "}");
    }
    void Caught(string what, IntPtr h, string who) { if (Leak == null) Leak = what + ": " + who; End("something of ours was on the real desktop", 97); }
    void Front(IntPtr h, string how) {
        if (h == _front || h == IntPtr.Zero) return; _front = h; string who; bool ours = Ours(h, out who);
        if (!_first) { FrontChanges++; Note(how, h, who, ours); } if (ours) Caught("in front", h, who);
    }
    void Look(IntPtr desktop) {
        var here = new HashSet<IntPtr>();
        EnumDesktopWindows(desktop, (h, l) => {
            here.Add(h); bool visible = IsWindowVisible(h);
            if (_known.Contains(h) && (!visible || _shown.Contains(h))) return true;
            string who; bool ours = Ours(h, out who); _known.Add(h);
            if (ours) { Note(visible ? "window" : "hidden window", h, who, true); Caught(visible ? "a window" : "a hidden window", h, who); }
            if (visible) { _shown.Add(h); if (!_first && !ours) { Note("window", h, who, false); var k = who.Substring(0, who.IndexOf(" (pid")); int n; Others.TryGetValue(k, out n); Others[k] = n + 1; } }
            return true;
        }, IntPtr.Zero);
        _known.IntersectWith(here); _shown.IntersectWith(here);
        Front(GetForegroundWindow(), "front"); Looks++;
    }
    void Watch() {
        IntPtr real = IntPtr.Zero, hook = IntPtr.Zero;
        try {
            real = OpenDesktopW("Default", 0, false, 0x1 | 0x8 | 0x40); Check(real != IntPtr.Zero, "OpenDesktop"); // read, hook, enumerate
            Check(SetThreadDesktop(real), "SetThreadDesktop");
            // A look every 50 ms, and in between Windows itself says when another window comes to front.
            EventProc heard = (a, what, h, b, c, d, e) => Front(h, "front, by event"); hook = SetWinEventHook(3, 3, IntPtr.Zero, heard, 0, 0, 0);
            if (hook == IntPtr.Zero) throw new Exception("SetWinEventHook");
            Look(real); _first = false; _ready.Set(); long last = _clock.ElapsedMilliseconds;
            while (!_done.IsSet) {
                MsgWaitForMultipleObjects(0, null, false, 50, 0x4ff); MSG m; while (PeekMessageW(out m, IntPtr.Zero, 0, 0, 1)) { }
                long now = _clock.ElapsedMilliseconds; if (now - last > LongestGap) LongestGap = (int)(now - last); last = now;
                Look(real);
                if (_process != IntPtr.Zero && now > _until) End("out of time", 98);
                if (_caller != IntPtr.Zero && WaitForSingleObject(_caller, 0) == 0) End("the program that called this is gone", 99);
            }
            GC.KeepAlive(heard);
        } catch (Exception e) { _failed = e; End("the watcher stopped: " + e.Message, 97); _ready.Set(); }
        finally { if (hook != IntPtr.Zero) UnhookWinEvent(hook); }
    }

    public bool Wait(int ms) { return WaitForSingleObject(_process, (uint)ms) == 0; }
    // After the script: ends what it left behind, and looks on until all of that is gone.
    public int Finish() {
        uint code; GetExitCodeProcess(_process, out code); End("done", unchecked((int)code));
        ACCOUNTING left; for (int i = 0; i < 100 && QueryInformationJobObject(_job, 1, out left, Marshal.SizeOf(typeof(ACCOUNTING)), IntPtr.Zero) && left.active > 0; i++) Thread.Sleep(50);
        Thread.Sleep(200); _done.Set(); _watcher.Join(2000); _out.Join(2000); _err.Join(2000);
        if (Leak != null) ExitCode = 97; return ExitCode;
    }
    public double Seconds { get { return _clock.ElapsedMilliseconds / 1000.0; } }
    public void Dispose() {
        End("stopped", 99); _done.Set(); if (_watcher != null) _watcher.Join(2000);
        if (_job != IntPtr.Zero) CloseHandle(_job); if (_process != IntPtr.Zero) CloseHandle(_process); if (_caller != IntPtr.Zero) CloseHandle(_caller);
        if (_starts != null) _starts.Join(2000); if (_port != IntPtr.Zero) CloseHandle(_port); _port = IntPtr.Zero;
        if (_desktop != IntPtr.Zero) CloseDesktop(_desktop); _job = _process = _caller = _desktop = IntPtr.Zero;
    }
}
}
'@
}

function Quote([string]$text) {
    if ($text -and $text -notmatch '[\s"]') { return $text }
    '"' + ($text -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"'
}

$Script = (Resolve-Path -LiteralPath $Script).ProviderPath
$line = if ($Script -like '*.ps1') {
    $shell = if ($WindowsPowerShell) { "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" } else { (Get-Process -Id $PID).Path }
    @($shell, '-NoLogo', '-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', $Script)
} else { @($Script) }
$line = (@($line) + $Arguments | ForEach-Object { Quote $_ }) -join ' '

$environment = [Collections.Generic.SortedDictionary[string, string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($v in Get-ChildItem env:) { $environment[$v.Name] = $v.Value }
if ($UserHome) {
    $UserHome = [IO.Path]::GetFullPath($UserHome)
    $new = [ordered]@{ USERPROFILE = $UserHome; APPDATA = "$UserHome\AppData\Roaming"; LOCALAPPDATA = "$UserHome\AppData\Local" }
    foreach ($k in $new.Keys) { $environment[$k] = $new[$k]; [void](New-Item -ItemType Directory -Force $new[$k]) }
    $environment['HOMEDRIVE'] = $UserHome.Substring(0, 2); $environment['HOMEPATH'] = $UserHome.Substring(2)
}
$block = (@($environment.Keys | ForEach-Object { "$_=$($environment[$_])" }) -join "`0") + "`0`0"
$roots = [string[]]@($AppFolder | Where-Object { $_ } | ForEach-Object { [IO.Path]::GetFullPath($_).TrimEnd('\') + '\' })
$caller = (Get-Process -Id $PID).Parent

[Mullion.OwnDesktop]::Strict = $env:OWN_DESKTOP_STRICT -eq '1'
$run = [Mullion.OwnDesktop]::new($line, $WorkingDirectory, $block, $roots, $(if ($caller) { $caller.Id } else { 0 }), $TimeoutSeconds * 1000)
$code = 99; $text = $null
try {
    do {
        $over = $run.Wait(100); if ($over) { $code = $run.Finish() }
        while ($run.Output.TryDequeue([ref]$text)) { $text }
        while ($run.Errors.TryDequeue([ref]$text)) { [Console]::Error.WriteLine($text) }
    } while (-not $over)
} finally {
    $run.Dispose()
    if ($Log) { [IO.File]::WriteAllLines([IO.Path]::GetFullPath($Log, $PWD.ProviderPath), [string[]]$run.Seen.ToArray()) }
}
$other = @($run.Others.Keys | Sort-Object | ForEach-Object { "$_ x$($run.Others[$_])" }) -join ', '
$sum = "own desktop: $($run.Ended), exit $code, $([math]::Round($run.Seconds, 1)) s. On the real desktop, in $($run.Looks) looks (longest gap $($run.LongestGap) ms): " +
    $(if ($run.Leak) { "OURS WAS THERE, $($run.Leak)" } else { 'nothing of ours' }) +
    "; another window came to front $($run.FrontChanges) times$(if ($other) { "; new windows of others: $other" })"
[Console]::Error.WriteLine($sum)
exit $code
