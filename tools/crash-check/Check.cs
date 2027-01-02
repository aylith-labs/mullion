// What the scripts beside this file need from Windows: whether a window still answers, a dump of a
// process that doesn't, Mullion's control pipe, and its controls through UI Automation.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Automation;

public static class Check
{
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr CreateRemoteThread(IntPtr process, IntPtr security, IntPtr stack, IntPtr start, IntPtr argument, uint flags, IntPtr id);

    // Makes a process crash, with a thread that starts where there is no code.
    public static void Break(System.Diagnostics.Process process)
    {
        if (CreateRemoteThread(process.Handle, IntPtr.Zero, IntPtr.Zero, (IntPtr)16, IntPtr.Zero, 0, IntPtr.Zero) == IntPtr.Zero) { throw new System.ComponentModel.Win32Exception(); }
    }

    delegate bool EachWindow(IntPtr window, IntPtr extra);
    [DllImport("user32.dll")] static extern bool EnumWindows(EachWindow each, IntPtr extra);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr window, StringBuilder name, int length);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr window, StringBuilder text, int length);
    [DllImport("user32.dll", SetLastError = true)] static extern IntPtr SendMessageTimeoutW(IntPtr window, uint message, IntPtr w, IntPtr l, uint flags, uint milliseconds, out IntPtr result);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr window, int how);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("dbghelp.dll", SetLastError = true)] static extern bool MiniDumpWriteDump(IntPtr process, int id, IntPtr file, uint type, IntPtr exception, IntPtr stream, IntPtr callback);

    // The windows of a process that somebody would see, each as "class|title".
    public static Dictionary<IntPtr, string> Windows(int process)
    {
        var found = new Dictionary<IntPtr, string>();
        EnumWindows((window, _) =>
        {
            GetWindowThreadProcessId(window, out var owner);
            if (owner == process && IsWindowVisible(window))
            {
                var name = new StringBuilder(256);
                var text = new StringBuilder(512);
                GetClassNameW(window, name, name.Capacity);
                GetWindowTextW(window, text, text.Capacity);
                found[window] = name + "|" + text;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    // Whether the thread of this window takes a message within the time.
    public static bool Answers(IntPtr window, int milliseconds)
    {
        return SendMessageTimeoutW(window, 0, IntPtr.Zero, IntPtr.Zero, 0, (uint)milliseconds, out _) != IntPtr.Zero;
    }

    public static void Dump(System.Diagnostics.Process process, string path)
    {
        using var file = File.Create(path);
        // With the whole memory, the handles and the threads.
        if (!MiniDumpWriteDump(process.Handle, process.Id, file.SafeFileHandle.DangerousGetHandle(), 0x1806, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero))
        {
            throw new Win32Exception();
        }
    }

    // One request to the control pipe (doc/control-pipe.md), and what it answers.
    // What Windows sends everybody when it is switched from light to dark.
    public static void TellTheme()
    {
        SendMessageTimeoutText((IntPtr)0xFFFF, 0x1A, IntPtr.Zero, "ImmersiveColorSet", 2, 5000, out _);
    }

    [DllImport("user32.dll", EntryPoint = "SendMessageTimeoutW", CharSet = CharSet.Unicode)]
    static extern IntPtr SendMessageTimeoutText(IntPtr window, uint message, IntPtr wide, string text, uint flags, uint milliseconds, out IntPtr result);

    public static string Ask(int process, string line, int milliseconds)
    {
        using var pipe = new NamedPipeClientStream(".", "wt-control-" + process, PipeDirection.InOut, PipeOptions.Asynchronous);
        pipe.Connect(Math.Min(milliseconds, 10000));
        using var late = new CancellationTokenSource(milliseconds);
        var bytes = Encoding.UTF8.GetBytes(line + "\n");
        pipe.WriteAsync(bytes, 0, bytes.Length, late.Token).GetAwaiter().GetResult();
        using var reader = new StreamReader(pipe, new UTF8Encoding(false));
        try { return reader.ReadLineAsync(late.Token).AsTask().GetAwaiter().GetResult(); }
        catch (OperationCanceledException) { throw new TimeoutException("the control pipe gave no answer in " + milliseconds + " ms"); }
    }
}

// Every process of the copy that is tested: Mullion, whatever it starts from its own folder, and the
// browser behind its web pages. A part of Mullion that has a process of its own can end without taking
// the window along, and nobody would notice from outside.
public static class Family
{
    public sealed class Member
    {
        public int Id;
        public string Name;
        public long? ExitCode;
        internal IntPtr Handle;

        // Mullion's own processes end with 0. The browser's have numbers that mean something to it, so
        // there only an error of Windows counts. 0xC000013A is Ctrl+C or a console that was closed.
        public bool Crashed { get { return ExitCode is long code && code != 0 && code != 0xC000013A && (!Browser || code >= 0xC0000000 || code == 0x80000003); } }
        bool Browser { get { return Name.Equals("msedgewebview2.exe", StringComparison.OrdinalIgnoreCase); } }
        public override string ToString() { return Name + " (" + Id + ")"; }
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct Entry
    {
        public int Size, Usage, Id;
        public IntPtr Heap;
        public int Module, Threads, Parent, Priority, Flags;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string Name;
    }

    [DllImport("kernel32.dll")] static extern IntPtr CreateToolhelp32Snapshot(uint what, int process);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool Process32FirstW(IntPtr snapshot, ref Entry entry);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool Process32NextW(IntPtr snapshot, ref Entry entry);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, int process);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageNameW(IntPtr process, uint flags, StringBuilder name, ref int length);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr handle, uint milliseconds);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process, out uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

    static readonly Dictionary<int, Member> Running = new Dictionary<int, Member>();
    static readonly List<Member> Gone = new List<Member>();
    static readonly Dictionary<int, string> Others = new Dictionary<int, string>();
    static volatile bool writingDump;
    static string home;

    public static void Watch(string folder)
    {
        home = folder.TrimEnd('\\') + "\\";
        new Thread(() => { while (true) { Look(); Thread.Sleep(30); } }) { IsBackground = true }.Start();
    }

    static void Look()
    {
        var now = new Dictionary<int, Entry>();
        var snapshot = CreateToolhelp32Snapshot(2, 0);
        var entry = new Entry { Size = Marshal.SizeOf<Entry>() };
        for (var more = Process32FirstW(snapshot, ref entry); more; more = Process32NextW(snapshot, ref entry)) { now[entry.Id] = entry; }
        CloseHandle(snapshot);

        lock (Running)
        {
            foreach (var one in new List<Member>(Running.Values))
            {
                if (WaitForSingleObject(one.Handle, 0) != 0) { continue; }
                GetExitCodeProcess(one.Handle, out var code);
                one.ExitCode = code;
                CloseHandle(one.Handle);
                Running.Remove(one.Id);
                Gone.Add(one);
            }
            foreach (var id in new List<int>(Others.Keys)) { if (!now.TryGetValue(id, out var still) || still.Name != Others[id]) { Others.Remove(id); } }
            var dump = false;
            foreach (var one in now.Values)
            {
                dump |= one.Name.Equals("WerFault.exe", StringComparison.OrdinalIgnoreCase);
                if (Running.ContainsKey(one.Id) || Others.ContainsKey(one.Id)) { continue; }
                var handle = OpenProcess(0x101000, false, one.Id);
                var path = new StringBuilder(1024);
                var length = path.Capacity;
                // One that is only just starting can't be asked yet, and is asked again.
                if (handle == IntPtr.Zero) { continue; }
                if (!QueryFullProcessImageNameW(handle, 0, path, ref length)) { CloseHandle(handle); continue; }
                var ours = path.ToString().StartsWith(home, StringComparison.OrdinalIgnoreCase);
                ours |= Running.ContainsKey(one.Parent) && one.Name.Equals("msedgewebview2.exe", StringComparison.OrdinalIgnoreCase);
                if (ours) { Running[one.Id] = new Member { Id = one.Id, Name = one.Name, Handle = handle }; continue; }
                CloseHandle(handle);
                Others[one.Id] = one.Name;
            }
            writingDump = dump;
        }
    }

    public static Member[] Alive { get { lock (Running) { return new List<Member>(Running.Values).ToArray(); } } }
    public static Member[] Ended { get { lock (Running) { return Gone.ToArray(); } } }
    // Windows stops a process that crashed until its dump is written, so it looks as if it were still there.
    public static bool WritingDump { get { return writingDump; } }
    // What ended so far is known, and the next part starts from nothing.
    public static void Forget() { lock (Running) { Gone.Clear(); } }
}

public static class Ui
{
    static readonly CacheRequest Cache = MakeCache();

    static CacheRequest MakeCache()
    {
        var cache = new CacheRequest { AutomationElementMode = AutomationElementMode.Full };
        foreach (var property in new[] {
            AutomationElement.NameProperty, AutomationElement.AutomationIdProperty, AutomationElement.ClassNameProperty,
            AutomationElement.ControlTypeProperty, AutomationElement.IsOffscreenProperty, AutomationElement.IsEnabledProperty,
            AutomationElement.BoundingRectangleProperty, AutomationElement.IsExpandCollapsePatternAvailableProperty,
            AutomationElement.IsInvokePatternAvailableProperty, AutomationElement.IsScrollItemPatternAvailableProperty })
        {
            cache.Add(property);
        }
        return cache;
    }

    public static AutomationElement Window(IntPtr window) { return AutomationElement.FromHandle(window); }

    public static AutomationElement First(AutomationElement root, Condition what)
    {
        using (Cache.Activate()) { return root.FindFirst(TreeScope.Descendants, what); }
    }

    public static AutomationElement ById(AutomationElement root, string id)
    {
        return First(root, new PropertyCondition(AutomationElement.AutomationIdProperty, id));
    }

    public static List<AutomationElement> All(AutomationElement root, Condition what, bool children = false)
    {
        var all = new List<AutomationElement>();
        using (Cache.Activate())
        {
            foreach (AutomationElement one in root.FindAll(children ? TreeScope.Children : TreeScope.Descendants, what)) { all.Add(one); }
        }
        return all;
    }

    public static List<AutomationElement> OfClass(AutomationElement root, string name)
    {
        return All(root, new PropertyCondition(AutomationElement.ClassNameProperty, name));
    }

    public static List<AutomationElement> OfType(AutomationElement root, ControlType type)
    {
        return All(root, new PropertyCondition(AutomationElement.ControlTypeProperty, type));
    }

    public static List<AutomationElement> Everything(AutomationElement root) { return All(root, Condition.TrueCondition); }

    // The names of all items of a list, also of those it has not made yet.
    public static List<AutomationElement> Items(AutomationElement list)
    {
        var all = new List<AutomationElement>();
        var container = (ItemContainerPattern)list.GetCurrentPattern(ItemContainerPattern.Pattern);
        AutomationElement one = null;
        while ((one = container.FindItemByProperty(one, null, null)) != null) { all.Add(one); }
        return all;
    }

    // One item of a list. A long list only makes the ones on screen, so this one is made first.
    public static AutomationElement Item(AutomationElement list, int index)
    {
        var container = (ItemContainerPattern)list.GetCurrentPattern(ItemContainerPattern.Pattern);
        AutomationElement one = null;
        for (var i = 0; i <= index; i++)
        {
            one = container.FindItemByProperty(one, null, null);
            if (one == null) { throw new InvalidOperationException("the list has only " + i + " items"); }
        }
        if (one.TryGetCurrentPattern(VirtualizedItemPattern.Pattern, out var made)) { ((VirtualizedItemPattern)made).Realize(); }
        using (Cache.Activate()) { return one.GetUpdatedCache(Cache); }
    }

    // One line for each control, for somebody who wants to know what was there.
    public static string Describe(AutomationElement root)
    {
        var text = new StringBuilder();
        foreach (var one in Everything(root))
        {
            var box = one.Cached.BoundingRectangle;
            text.Append(one.Cached.ControlType.ProgrammaticName.Replace("ControlType.", "")).Append('\t')
                .Append(one.Cached.AutomationId).Append('\t').Append(one.Cached.ClassName).Append('\t')
                .Append(one.Cached.Name.Replace('\n', ' ').Replace('\r', ' ')).Append('\t')
                .Append(box.IsEmpty ? "-" : (int)box.X + "," + (int)box.Y + " " + (int)box.Width + "x" + (int)box.Height)
                .Append(one.Cached.IsOffscreen ? " offscreen" : "").Append('\n');
        }
        return text.ToString();
    }
}
