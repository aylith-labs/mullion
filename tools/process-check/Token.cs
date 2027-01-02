// How much a process may do.
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class TestToken
{
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int id);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool OpenProcessToken(IntPtr process, uint access, out IntPtr token);
    [DllImport("advapi32.dll", SetLastError = true)] static extern bool GetTokenInformation(IntPtr token, int what, IntPtr data, int size, out int needed);
    [DllImport("advapi32.dll")] static extern IntPtr GetSidSubAuthority(IntPtr sid, uint index);

    // 0x1000 is low, 0x2000 is what programs usually have, 0x3000 is an administrator.
    public static int Integrity(int id)
    {
        var process = OpenProcess(0x400, false, id);
        if (process == IntPtr.Zero || !OpenProcessToken(process, 8, out var token)) { throw new Win32Exception(); }
        var data = Marshal.AllocHGlobal(256);
        if (!GetTokenInformation(token, 25, data, 256, out _)) { throw new Win32Exception(); }
        var level = Marshal.ReadInt32(GetSidSubAuthority(Marshal.ReadIntPtr(data), 0));
        Marshal.FreeHGlobal(data);
        CloseHandle(token);
        CloseHandle(process);
        return level;
    }
}
