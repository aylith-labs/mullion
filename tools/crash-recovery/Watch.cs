// What can be seen of windows, and when, for the tests beside this file.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class TestWatch
{
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }
    public class Window { public long Handle; public int ProcessId; public string Title; public string Place; public Rect Rect; }
    delegate bool Each(IntPtr window, IntPtr parameter);

    [DllImport("user32.dll")] static extern bool EnumWindows(Each each, IntPtr parameter);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, IntPtr extra);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window, uint message, IntPtr wide, IntPtr large);
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr window);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr window, IntPtr dc);
    [DllImport("gdi32.dll")] static extern uint GetPixel(IntPtr dc, int x, int y);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleBitmap(IntPtr dc, int width, int height);
    [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc, IntPtr what);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr what);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern bool BitBlt(IntPtr to, int x, int y, int width, int height, IntPtr from, int fromX, int fromY, uint how);

    // Those that have terminals or Settings in them, and can be seen.
    public static List<Window> Windows()
    {
        var found = new List<Window>();
        EnumWindows((window, _) =>
        {
            var name = new StringBuilder(64);
            GetClassName(window, name, 64);
            if (name.ToString() == "CASCADIA_HOSTING_WINDOW_CLASS" && IsWindowVisible(window))
            {
                var title = new StringBuilder(200);
                GetWindowText(window, title, 200);
                GetWindowThreadProcessId(window, out var process);
                GetWindowRect(window, out var rect);
                found.Add(new Window { Handle = (long)window, ProcessId = process, Title = title.ToString(), Rect = rect, Place = $"{rect.Left},{rect.Top} {rect.Right - rect.Left}x{rect.Bottom - rect.Top}" });
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static int InFront() { GetWindowThreadProcessId(GetForegroundWindow(), out var process); return process; }
    public static void Close(long window) { PostMessage((IntPtr)window, 0x10, IntPtr.Zero, IntPtr.Zero); }

    public static void Keys(params byte[] keys)
    {
        foreach (var key in keys) { keybd_event(key, 0, 0, IntPtr.Zero); }
        for (var i = keys.Length - 1; i >= 0; i--) { keybd_event(keys[i], 0, 2, IntPtr.Zero); }
    }

    // Presses Ctrl+comma, and waits for another window. In ms: when it was there, and when something
    // was drawn in it: a few different colours where its list of pages is.
    public static double[] OpenSettings(int timeout)
    {
        var known = new HashSet<long>();
        foreach (var window in Windows()) { known.Add(window.Handle); }
        var clock = Stopwatch.StartNew();
        Keys(0x11, 0xBC);
        var result = new double[] { -1, -1, 0 };
        while (clock.ElapsedMilliseconds < timeout)
        {
            var window = Windows().Find(w => !known.Contains(w.Handle));
            if (window != null)
            {
                if (result[0] < 0) { result[0] = clock.Elapsed.TotalMilliseconds; result[2] = window.ProcessId; }
                if (Colours(window.Rect) >= 6) { result[1] = clock.Elapsed.TotalMilliseconds; return result; }
            }
            Thread.Sleep(2);
        }
        return result;
    }

    static int Colours(Rect rect)
    {
        // All at once: one pixel of the screen takes as long as all of them, a frame.
        var seen = new HashSet<uint>();
        var screen = GetDC(IntPtr.Zero);
        var copy = CreateCompatibleDC(screen);
        var picture = CreateCompatibleBitmap(screen, 120, 200);
        var before = SelectObject(copy, picture);
        BitBlt(copy, 0, 0, 120, 200, screen, rect.Left + 20, rect.Top + 60, 0x00CC0020);
        for (var y = 0; y < 200; y += 9)
        {
            for (var x = 0; x < 120; x += 5) { seen.Add(GetPixel(copy, x, y)); }
        }
        SelectObject(copy, before);
        DeleteObject(picture);
        DeleteDC(copy);
        ReleaseDC(IntPtr.Zero, screen);
        return seen.Count;
    }
}
