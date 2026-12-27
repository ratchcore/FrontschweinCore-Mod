using System.Collections.Generic;
using System.Runtime.InteropServices;

namespace FCLauncher
{
    static class Display
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        struct DevMode
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string DeviceName;
            public ushort SpecVersion, DriverVersion, Size, DriverExtra;
            public uint Fields;
            public int X, Y;
            public uint Orientation, FixedOutput;
            public short Color, Duplex, YResolution, TTOption, Collate;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string FormName;
            public ushort LogPixels;
            public uint BitsPerPel, Width, Height, Flags, Frequency, IcmMethod, IcmIntent, MediaType, DitherType, Reserved1, Reserved2, PanningWidth, PanningHeight;
        }
        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        static extern bool EnumDisplaySettingsW(string device, int mode, ref DevMode m);

        // device null = main monitor, which is also the one the game uses
        static bool Query(int mode, out Resolution r)
        {
            var m = new DevMode { Size = (ushort)Marshal.SizeOf(typeof(DevMode)) };
            bool ok = EnumDisplaySettingsW(null, mode, ref m);
            r = new Resolution((int)m.Width, (int)m.Height);
            return ok;
        }

        public static List<Resolution> All()
        {
            var list = new List<Resolution>();
            for (int i = 0; Query(i, out var r); i++) list.Add(r);
            return list;
        }

        public static Resolution Current() => Query(-1, out var r) ? r : new Resolution(1920, 1080);
    }
}
