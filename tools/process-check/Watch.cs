// How long the windows of a program take to answer, and which ones there are.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Threading;

public static class TestWatch
{
    delegate bool Each(IntPtr window, IntPtr more);
    [DllImport("user32.dll", SetLastError = true)] static extern IntPtr SendMessageTimeoutW(IntPtr window, uint message, IntPtr w, IntPtr l, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr more);
    [DllImport("user32.dll")] static extern bool IsWindow(IntPtr window);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr window, char[] name, int size);

    static Thread thread;
    static volatile bool stop;
    static long longest;

    // Asks it again and again for nothing, which its thread answers when it is free.
    public static void Start(IntPtr window)
    {
        stop = false;
        longest = 0;
        thread = new Thread(() =>
        {
            var clock = new Stopwatch();
            while (!stop && IsWindow(window))
            {
                clock.Restart();
                SendMessageTimeoutW(window, 0, IntPtr.Zero, IntPtr.Zero, 0, 60000, out _);
                longest = Math.Max(longest, clock.ElapsedMilliseconds);
                Thread.Sleep(5);
            }
        });
        thread.Start();
    }

    // The longest that an answer took, in milliseconds. Waits for the last one.
    public static long Stop()
    {
        stop = true;
        thread.Join();
        return longest;
    }

    // Those with terminals in them, the one in front first.
    public static IntPtr[] Windows(int process)
    {
        var found = new List<IntPtr>();
        EnumWindows((window, _) =>
        {
            GetWindowThreadProcessId(window, out var owner);
            var name = new char[64];
            if (owner == process && IsWindowVisible(window) && new string(name, 0, GetClassNameW(window, name, name.Length)).StartsWith("CASCADIA_HOSTING_WINDOW_CLASS")) { found.Add(window); }
            return true;
        }, IntPtr.Zero);
        return found.ToArray();
    }

    // What its close button does.
    public static void Close(IntPtr window) { PostMessageW(window, 0x10, IntPtr.Zero, IntPtr.Zero); }
}
