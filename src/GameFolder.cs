using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace FCLauncher
{
    public sealed class Check
    {
        public string Name { get; set; }
        public bool Ok { get; set; }
        public string Detail { get; set; }
        public string Mark => Ok ? "OK" : Lang.T("FEHLT", "MISSING");
    }

    /// <summary>
    /// A game folder and the test whether it is safe to start. Without HogsFix the game disables every other window on
    /// the desktop, so the launcher refuses to start a folder in which HogsFix would not take effect.
    /// </summary>
    public sealed class GameFolder
    {
        public const string ExeName = "warhogs_.exe";
        // The same two header values HogsFix 0.1 uses to recognise GOG's warhogs_.exe
        const uint GogTimestamp = 0x3A069F75, GogImageSize = 0x15E000;

        public string Dir { get; }
        public string Exe => Path.Combine(Dir, ExeName);
        public string HogsFixIni => Path.Combine(Dir, "HogsFix.ini");

        public string OwnIni => Path.Combine(Dir, "FrontschweinCore.ini");
        public string LaunchBin => Path.Combine(Dir, "launch.bin");
        public string Plugin => Path.Combine(Dir, "FrontschweinCore.asi");

        public GameFolder(string dir) { Dir = dir; }

        public static bool LooksLikeGame(string dir) => !string.IsNullOrEmpty(dir) && File.Exists(Path.Combine(dir, ExeName));

        /// <summary>Folder saved earlier, else a folder next to the launcher, else null.</summary>
        public static string Locate(string saved, string launcherDir)
        {
            if (LooksLikeGame(saved)) return saved;
            string parent = Path.GetDirectoryName(launcherDir.TrimEnd('\\', '/'));
            var places = new List<string> { launcherDir, Path.Combine(launcherDir, "Spiel") };
            if (parent != null) places.Add(Path.Combine(parent, "Spiel"));
            return places.FirstOrDefault(LooksLikeGame);
        }

        public List<Check> Verify()
        {
            var list = new List<Check>();
            bool exe = File.Exists(Exe);
            bool known = exe && IsKnownExe(Exe);
            list.Add(new Check
            {
                Name = Lang.T("Spiel", "Game") + " (" + ExeName + ")",
                Ok = known,
                Detail = !exe ? Lang.T("Datei nicht gefunden", "File not found")
                    : known ? (GameSources.VersionOf(Dir) == GameVersion.Steam ? Lang.T("Steam-Version erkannt", "Steam version found") : Lang.T("GOG-Version erkannt", "GOG version found"))
                    : Lang.T("Unbekannte Version, HogsFix unterstützt sie nicht", "Unknown version, HogsFix does not support it")
            });
            foreach (var f in new[] { ("ASI-Loader", "dinput.dll"), ("HogsFix", "HogsFix.asi"), (Lang.T("HogsFix-Einstellungen", "HogsFix settings"), "HogsFix.ini") })
            {
                bool ok = File.Exists(Path.Combine(Dir, f.Item2));
                list.Add(new Check { Name = f.Item1 + " (" + f.Item2 + ")", Ok = ok, Detail = ok ? Lang.T("Vorhanden", "Present") : Lang.T("Datei nicht gefunden", "File not found") });
            }
            return list;
        }

        public static bool IsKnownExe(string path)
        {
            try
            {
                using (var s = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                using (var r = new BinaryReader(s))
                {
                    if (s.Length < 0x40 || r.ReadUInt16() != 0x5A4D) return false;
                    s.Position = 0x3C;
                    uint pe = r.ReadUInt32();
                    if (pe + 0x54 > s.Length) return false;
                    s.Position = pe;
                    if (r.ReadUInt32() != 0x4550) return false;
                    s.Position = pe + 8;
                    uint timestamp = r.ReadUInt32();
                    s.Position = pe + 0x50;
                    return timestamp == GogTimestamp && r.ReadUInt32() == GogImageSize;
                }
            }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }

        /// <summary>Puts the launcher's own plugin into the folder if it is missing or a different version.</summary>
        public void InstallPlugin(byte[] plugin)
        {
            if (File.Exists(Plugin) && File.ReadAllBytes(Plugin).SequenceEqual(plugin)) return;
            File.WriteAllBytes(Plugin, plugin);
        }

        /// <summary>The mod's field music for FrontschweinCore.asi. A file that is there already stays: it may be the player's own.</summary>
        public void InstallFieldMusic(Stream music)
        {
            var file = Path.Combine(Dir, "MUSIC", "Feld.mp3");
            if (File.Exists(file)) return;
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            using (var to = File.Create(file)) music.CopyTo(to);
        }

        // GOG's own winmm.dll (a wrapper for the CD music). HogsFix plays the music itself. On some PCs Windows loads this
        // file all the same and then never finishes starting the game: no window, one processor core busy.
        public const string GogWinmmHash = "9aca7d1b2649256970d38ecf346cb90cae3545dd2dc73f63bc1030e1cce4cea4";

        /// <summary>Renames GOG's winmm.dll in this folder to winmm.dll.aus. Any other winmm.dll stays. True if it did.</summary>
        public bool SetWinmmAside(string hash = GogWinmmHash)
        {
            string dll = Path.Combine(Dir, "winmm.dll"), aside = dll + ".aus";
            if (!Wqhd.IsFile(dll, hash)) return false;
            if (Wqhd.IsFile(aside, hash)) File.Delete(dll);     // copied again, the saved one is still there
            else File.Move(dll, aside);
            return true;
        }

        public List<string> Plugins()
        {
            try { return Directory.GetFiles(Dir, "*.asi").Select(Path.GetFileName).OrderBy(n => n).ToList(); }
            catch (IOException) { return new List<string>(); }
            catch (UnauthorizedAccessException) { return new List<string>(); }
        }
    }
}
