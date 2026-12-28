using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;

namespace FCLauncher
{
    /// <summary>
    /// 2560 x 1440 in a borderless window. Windows' Direct3D 7 stops at 2048 pixels, so dgVoodoo2 takes its place: the
    /// game runs at 1280 x 720 and dgVoodoo2 draws everything at twice that size.
    /// </summary>
    public sealed class Wqhd
    {
        public static readonly Resolution Size = new Resolution(2560, 1440), GameSize = new Resolution(1280, 720);

        // dgVoodoo2 2.87.8, MS\x86. Only these exact files are copied into the game folder or removed from it.
        static readonly (string name, string hash)[] Dlls =
        {
            ("DDraw.dll", "3ca5e2ea7cbcb9565d9d6a4bb4030c83c06170052a9b4f3552274c5360024ab7"),
            ("D3DImm.dll", "930e9061f3a476b9a7b33ed80df44ae8a9a9a712d05a3e3e2f07a4b22e9c8b74")
        };
        const string Conf = "dgVoodoo.conf";

        readonly GameFolder game;
        readonly string source;     // folder with the dgVoodoo2 files, next to the launcher
        string OwnIni => game.OwnIni;

        public Wqhd(GameFolder game, string source) { this.game = game; this.source = source; }

        /// <summary>The needed dgVoodoo2 files are there and the screen is large enough.</summary>
        public static bool Available(string source, Resolution screen) =>
            screen.Width >= Size.Width && screen.Height >= Size.Height
            && File.Exists(Path.Combine(source, Conf)) && Dlls.All(d => IsFile(Path.Combine(source, d.name), d.hash));

        public bool On => new IniFile(OwnIni).GetInt("Start", "Wqhd", 0) != 0;

        /// <summary>Switches the settings. The DLLs follow in Prepare, because a running game keeps them locked.</summary>
        public void Set(bool on)
        {
            if (on == On) return;
            var own = new IniFile(OwnIni);
            var fix = new IniFile(game.HogsFixIni);
            if (on) own.Set("Start", "Windowed", fix.GetInt("Display", "Windowed", 0).ToString());
            own.Set("Start", "Wqhd", on ? "1" : "0");
            // dgVoodoo2 makes the window itself and offers 16-bit modes without the Windows compatibility layer
            fix.Set("Display", "Windowed", on ? "0" : own.Get("Start", "Windowed", "0"));
            fix.Set("Display", "Shim16Bit", on ? "0" : "1");
            // The own file goes first: it remembers the previous window setting
            own.Save();
            fix.Save();
        }

        /// <summary>Before every start: puts the dgVoodoo2 files into the game folder or takes them out again.</summary>
        public void Prepare()
        {
            bool on = On;
            if (on)
                foreach (var d in Dlls)
                {
                    string to = Path.Combine(game.Dir, d.name);
                    if (File.Exists(to) && !IsFile(to, d.hash))
                        throw new IOException(Lang.T("Im Spielordner liegt schon eine andere " + d.name + ". Sie wird nicht überschrieben.",
                            "The game folder already holds a different " + d.name + ". It will not be overwritten."));
                }
            foreach (var d in Dlls)
            {
                string to = Path.Combine(game.Dir, d.name);
                if (on && !File.Exists(to)) File.Copy(Path.Combine(source, d.name), to);
                else if (!on && IsFile(to, d.hash)) File.Delete(to);
            }
            if (!on) return;
            WriteConf();
            // In case HogsFix.ini was changed or replaced by hand since the choice
            var fix = new IniFile(game.HogsFixIni);
            if (fix.GetInt("Display", "Windowed", 0) == 0 && fix.GetInt("Display", "Shim16Bit", 1) == 0) return;
            fix.Set("Display", "Windowed", "0"); fix.Set("Display", "Shim16Bit", "0");
            fix.Save();
        }

        void WriteConf()
        {
            string to = Path.Combine(game.Dir, Conf);
            File.Copy(Path.Combine(source, Conf), to, true);
            var c = new IniFile(to);
            c.Set("General", "FullScreenMode", " false");
            c.Set("General", "ScalingMode", " stretched_ar");               // menus are 4:3
            c.Set("GeneralExt", "WindowedAttributes", " borderless, fullscreensize");
            c.Set("GeneralExt", "FullscreenAttributes", " fake");
            c.Set("DirectX", "Resolution", " 2x");
            c.Set("DirectX", "AppControlledScreenMode", " false");          // stays open when another window gets the focus
            c.Set("DirectX", "dgVoodooWatermark", " false");
            c.Save();
        }

        internal static bool IsFile(string path, string hash)
        {
            if (!File.Exists(path)) return false;
            using (var s = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            using (var sha = SHA256.Create())
                return string.Concat(sha.ComputeHash(s).Select(b => b.ToString("x2"))) == hash;
        }
    }
}
