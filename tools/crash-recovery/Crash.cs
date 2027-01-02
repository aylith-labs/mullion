// Ends a program the way a bug in it does, for the tests beside this file. It needs nothing in the
// program itself: a thread that starts where there is no code is a crash like any other, with a
// report and a dump of its own.
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class TestCrash
{
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int id);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr CreateRemoteThread(IntPtr process, IntPtr security, IntPtr stack, IntPtr start, IntPtr argument, uint flags, out uint id);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

    public static void Crash(int id)
    {
        var process = OpenProcess(0x43A, false, id);
        if (process == IntPtr.Zero) { throw new Win32Exception(); }
        var thread = CreateRemoteThread(process, IntPtr.Zero, IntPtr.Zero, (IntPtr)0x10, IntPtr.Zero, 0, out _);
        if (thread == IntPtr.Zero) { throw new Win32Exception(); }
        CloseHandle(thread);
        CloseHandle(process);
    }
}
