using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

namespace FCLauncher
{
    static class GameProcess
    {
        [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
        [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        static extern bool QueryFullProcessImageNameW(IntPtr h, uint flags, StringBuilder name, ref int size);

        // Process.MainModule needs more rights and fails across 32/64 bit, this query does not
        static string PathOf(int pid)
        {
            IntPtr h = OpenProcess(0x1000 /* PROCESS_QUERY_LIMITED_INFORMATION */, false, pid);
            if (h == IntPtr.Zero) return null;
            try
            {
                var b = new StringBuilder(1024); int n = b.Capacity;
                return QueryFullProcessImageNameW(h, 0, b, ref n) ? b.ToString() : null;
            }
            finally { CloseHandle(h); }
        }

        /// <summary>Ids of the running processes of exactly this exe. HogsFix restarts the game once, so two are normal.</summary>
        public static List<int> Find(string exe)
        {
            var ids = new List<int>();
            foreach (var p in Process.GetProcessesByName(System.IO.Path.GetFileNameWithoutExtension(exe)))
                using (p)
                    if (string.Equals(PathOf(p.Id), exe, StringComparison.OrdinalIgnoreCase)) ids.Add(p.Id);
            return ids;
        }

        [StructLayout(LayoutKind.Sequential)] struct Rect { public int Left, Top, Right, Bottom; }
        [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out Rect r);
        [DllImport("user32.dll")] static extern int GetSystemMetrics(int index);

        /// <summary>True once one of them has a window on screen; with fullScreen, one as large as the main monitor.</summary>
        public static bool HasWindow(string exe, bool fullScreen)
        {
            foreach (int id in Find(exe))
                try
                {
                    using (var p = Process.GetProcessById(id))
                    {
                        var window = p.MainWindowHandle;
                        if (window == IntPtr.Zero) continue;
                        if (!fullScreen) return true;
                        if (GetWindowRect(window, out var r) && r.Right - r.Left >= GetSystemMetrics(0) && r.Bottom - r.Top >= GetSystemMetrics(1)) return true;
                    }
                }
                catch (ArgumentException) { }           // already gone
                catch (InvalidOperationException) { }   // already gone
            return false;
        }

        /// <summary>Ends the game's processes. Returns null, or the first error.</summary>
        public static string Kill(string exe)
        {
            string error = null;
            foreach (int id in Find(exe))
                try { using (var p = Process.GetProcessById(id)) { p.Kill(); p.WaitForExit(3000); } }
                catch (ArgumentException) { }           // already gone
                catch (InvalidOperationException) { }   // already gone
                catch (Win32Exception e) { error = error ?? e.Message; }
            return error;
        }

        public static bool RivaTunerRunning()
        {
            var ps = Process.GetProcessesByName("RTSS");
            foreach (var p in ps) p.Dispose();
            return ps.Length > 0;
        }
    }
}
