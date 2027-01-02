// What dxcap -forcetdr does: tells Windows that a graphics card hangs, and it takes the device away
// from every program that uses it. Needs administrator rights.
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class TestGraphics
{
    [StructLayout(LayoutKind.Sequential)]
    struct Adapter { public uint Handle; public uint LuidLow; public int LuidHigh; public uint Sources; public int Precise; }
    [StructLayout(LayoutKind.Sequential)]
    struct Adapters { public uint Count; public IntPtr List; }
    [StructLayout(LayoutKind.Sequential)]
    struct Escape { public uint Adapter, Device; public int Type; public uint Flags; public IntPtr Data; public uint Size; public uint Context; }
    [StructLayout(LayoutKind.Sequential)]
    struct Close { public uint Adapter; }

    [DllImport("gdi32.dll")] static extern int D3DKMTEnumAdapters2(ref Adapters adapters);
    [DllImport("gdi32.dll")] static extern int D3DKMTEscape(ref Escape escape);
    [DllImport("gdi32.dll")] static extern int D3DKMTCloseAdapter(ref Close close);

    // Gives what Windows said for each card.
    public static string LoseDevice()
    {
        var adapters = new Adapters();
        D3DKMTEnumAdapters2(ref adapters);
        var size = Marshal.SizeOf<Adapter>();
        adapters.List = Marshal.AllocHGlobal(size * (int)adapters.Count);
        var said = $"{adapters.Count} adapters, {D3DKMTEnumAdapters2(ref adapters):x8}:";
        var data = Marshal.AllocHGlobal(4);
        for (var i = 0; i < adapters.Count; i++)
        {
            var adapter = Marshal.PtrToStructure<Adapter>(adapters.List + i * size);
            Marshal.WriteInt32(data, 0);
            var escape = new Escape { Adapter = adapter.Handle, Type = 2, Data = data, Size = 4 };
            said += $" {D3DKMTEscape(ref escape):x8}";
            var close = new Close { Adapter = adapter.Handle };
            D3DKMTCloseAdapter(ref close);
        }
        Marshal.FreeHGlobal(data);
        Marshal.FreeHGlobal(adapters.List);
        return said;
    }
}
