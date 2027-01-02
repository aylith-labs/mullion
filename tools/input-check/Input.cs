// Real keys and a real mouse, for the tests beside this file. Only for a desktop that nobody uses.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class TestInput
{
    [StructLayout(LayoutKind.Sequential)]
    struct KeyData { public ushort Vk, Scan; public uint Flags, Time; public IntPtr Extra; }
    [StructLayout(LayoutKind.Sequential)]
    struct MouseData { public int X, Y; public uint Data, Flags, Time; public IntPtr Extra; }
    [StructLayout(LayoutKind.Explicit)]
    struct Input { [FieldOffset(0)] public uint Type; [FieldOffset(8)] public KeyData Key; [FieldOffset(8)] public MouseData Mouse; }
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    struct Point { public int X, Y; }
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct Startup { public int Size; public string R1, Desktop, Title; public int X, Y, W, H, CW, CH, Fill, Flags; public short Show, R2; public IntPtr R3, In, Out, Err; }
    [StructLayout(LayoutKind.Sequential)]
    struct Started { public IntPtr Process, Thread; public int ProcessId, ThreadId; }
    [StructLayout(LayoutKind.Sequential)]
    struct Label { public IntPtr Sid; public int Attributes; }

    [DllImport("user32.dll")] static extern uint SendInput(uint count, Input[] inputs, int size);
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int index);
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr window, ref Point point);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll")] static extern IntPtr GetKeyboardLayout(uint thread);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll", EntryPoint = "GetShellWindow")] public static extern IntPtr Desktop();
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool SaferCreateLevel(uint scope, uint level, uint open, out IntPtr handle, IntPtr reserved);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool SaferComputeTokenFromLevel(IntPtr level, IntPtr from, out IntPtr token, uint flags, IntPtr reserved);
    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern bool ConvertStringSidToSid(string text, out IntPtr sid);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool SetTokenInformation(IntPtr token, int what, ref Label label, int size);
    [DllImport("advapi32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool CreateProcessAsUser(IntPtr token, string application, string command, IntPtr processAttributes, IntPtr threadAttributes, bool inherit, uint flags, IntPtr environment, string folder, ref Startup startup, out Started started);

    static void Key(int key, bool up)
    {
        var input = new Input { Type = 1 };
        input.Key = new KeyData { Vk = (ushort)key, Scan = (ushort)MapVirtualKey((uint)key, 0), Flags = (up ? 2u : 0u) | (key == 0xA5 ? 1u : 0u) };
        SendInput(1, new[] { input }, Marshal.SizeOf<Input>());
        Thread.Sleep(20);
    }

    static void Mouse(uint flags, uint data = 0, int x = 0, int y = 0)
    {
        var input = new Input { Type = 0 };
        input.Mouse = new MouseData { Flags = flags, Data = data, X = x, Y = y };
        SendInput(1, new[] { input }, Marshal.SizeOf<Input>());
        Thread.Sleep(40);
    }

    // All down, and up again the other way round.
    public static void Press(params int[] keys)
    {
        foreach (var key in keys) { Key(key, false); }
        for (var i = keys.Length - 1; i >= 0; i--) { Key(keys[i], true); }
        Thread.Sleep(80);
    }

    // SetCursorPos would only put the pointer somewhere, and XAML hears nothing of that.
    public static void Move(int x, int y)
    {
        Mouse(0x8001, 0, (x * 65536 + 32768) / GetSystemMetrics(0), (y * 65536 + 32768) / GetSystemMetrics(1));
    }

    public static void Click(int x, int y) { Move(x, y); Mouse(0x2); Mouse(0x4); }

    // 1 is the button for back, 2 the one for forward.
    public static void SideButton(uint which) { Mouse(0x80, which); Mouse(0x100, which); }

    // Notches, and down is negative.
    public static void Wheel(int notches) { for (var i = 0; i < Math.Abs(notches); i++) { Mouse(0x800, unchecked((uint)(Math.Sign(notches) * 120))); } }

    public static void Drag(int x, int y, int toX, int toY)
    {
        Move(x, y);
        Mouse(0x2);
        for (var i = 1; i <= 12; i++) { Move(x + (toX - x) * i / 12, y + (toY - y) * i / 12); }
        Mouse(0x4);
    }

    public static Rect Client(IntPtr window)
    {
        GetClientRect(window, out var rect);
        var corner = new Point();
        ClientToScreen(window, ref corner);
        return new Rect { Left = rect.Left + corner.X, Top = rect.Top + corner.Y, Right = rect.Right + corner.X, Bottom = rect.Bottom + corner.Y };
    }

    public static string Layout(IntPtr window)
    {
        return ((long)GetKeyboardLayout(GetWindowThreadProcessId(window, out _)) & 0xFFFF).ToString("x4");
    }

    static void Check(bool worked) { if (!worked) { throw new Win32Exception(); } }

    // The same person without administrator rights: Mullion opens no page in an elevated window,
    // and everything on a GitHub runner is elevated.
    public static int StartPlain(string application, string folder)
    {
        Check(SaferCreateLevel(2, 0x20000, 1, out var level, IntPtr.Zero));
        Check(SaferComputeTokenFromLevel(level, IntPtr.Zero, out var token, 0, IntPtr.Zero));
        Check(ConvertStringSidToSid("S-1-16-8192", out var medium));
        var label = new Label { Sid = medium, Attributes = 0x20 };
        Check(SetTokenInformation(token, 25, ref label, Marshal.SizeOf<Label>() + 12));
        var startup = new Startup { Size = Marshal.SizeOf<Startup>() };
        Check(CreateProcessAsUser(token, application, null, IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, folder, ref startup, out var started));
        return started.ProcessId;
    }
}
