using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace FCLauncher
{
    public enum GameVersion { Gog, Steam }

    /// <summary>
    /// The player's own Hogs of War, from GOG or Steam. Both have the same warhogs_.exe. It is only read: the mod goes into
    /// a copy.
    /// </summary>
    public static class GameSources
    {
        public const string SteamAppId = "389900", FolderName = "HogsofWar";

        /// <summary>Steam's copy brings its own start menu and library, GOG's does not.</summary>
        public static GameVersion VersionOf(string dir) =>
            File.Exists(Path.Combine(dir, "steam_api.dll")) || File.Exists(Path.Combine(dir, "HOWMenu.exe")) ? GameVersion.Steam : GameVersion.Gog;

        /// <summary>The library folders in Steam's steamapps\libraryfolders.vdf.</summary>
        public static List<string> Libraries(string vdf) =>
            Regex.Matches(vdf, "\"path\"\\s+\"((?:\\\\.|[^\"\\\\])*)\"").Cast<Match>()
                 .Select(m => Regex.Replace(m.Groups[1].Value, @"\\(.)", "$1")).ToList();

        /// <summary>Where the game of that version is installed, or null.</summary>
        public static string Find(GameVersion version)
        {
            try
            {
                return (version == GameVersion.Steam ? SteamPlaces() : GogPlaces())
                    .FirstOrDefault(d => GameFolder.LooksLikeGame(d) && VersionOf(d) == version);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is System.Security.SecurityException) { return null; }
        }

        static IEnumerable<string> SteamPlaces()
        {
            var roots = new List<string>();
            using (var key = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam"))
                if (key?.GetValue("SteamPath") is string path) roots.Add(path.Replace('/', '\\'));
            roots.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Steam"));
            foreach (var root in roots)
            {
                string vdf = Path.Combine(root, "steamapps", "libraryfolders.vdf");
                var libraries = new List<string> { root };
                if (File.Exists(vdf)) libraries.AddRange(Libraries(File.ReadAllText(vdf, Encoding.UTF8)));
                foreach (var library in libraries) yield return Path.Combine(library, "steamapps", "common", FolderName);
            }
        }

        static IEnumerable<string> GogPlaces()
        {
            using (var hklm = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry32))
            {
                using (var games = hklm.OpenSubKey(@"SOFTWARE\GOG.com\Games"))
                    foreach (var id in games?.GetSubKeyNames() ?? new string[0])
                        using (var game = games.OpenSubKey(id))
                            if (game?.GetValue("path") is string path) yield return path;
                using (var uninstall = hklm.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Hogs Of War"))
                    if (uninstall?.GetValue("InstallLocation") is string path) yield return path;
            }
            yield return @"C:\GOG Games\Hogs of War";
            yield return @"C:\Program Files (x86)\GOG Galaxy\Games\Hogs of War";
        }

        /// <summary>
        /// The folder the copy of a version belongs into: "Spiel" next to the launcher, or a second one beside it if that
        /// already holds the other version.
        /// </summary>
        public static string Target(string root, GameVersion version)
        {
            string first = Path.Combine(root, "Spiel");
            if (!GameFolder.LooksLikeGame(first) || VersionOf(first) == version) return first;
            return Path.Combine(root, "Spiel-" + (version == GameVersion.Steam ? "Steam" : "GOG"));
        }

        /// <summary>Copies the game and puts HogsFix (from modDir) into the copy. The exe comes last: without it the copy does not count.</summary>
        public static void Copy(string from, string to, string modDir)
        {
            string source = Path.GetFullPath(from).TrimEnd('\\', '/'), target = Path.GetFullPath(to).TrimEnd('\\', '/');
            if ((target + Path.DirectorySeparatorChar).StartsWith(source + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                throw new IOException(Lang.T("Die Kopie kann nicht in den Spielordner selbst gelegt werden.", "The copy cannot be put into the game folder itself."));
            if (!Directory.Exists(modDir) || !File.Exists(Path.Combine(modDir, "HogsFix.asi")))
                throw new IOException(Lang.T("Die Mod-Dateien neben dem Launcher fehlen. Installiere FrontschweinCore neu.", "The mod files next to the launcher are missing. Install FrontschweinCore again."));
            CopyFolder(source, target, true);
            foreach (var file in Directory.GetFiles(modDir))
            {
                string name = Path.GetFileName(file), there = Path.Combine(target, name);
                if (!name.Equals("HogsFix.ini", StringComparison.OrdinalIgnoreCase) || !File.Exists(there)) File.Copy(file, there, true);
            }
            string ini = Path.Combine(target, "warhogs_.ini");
            if (File.Exists(ini))
            {
                var settings = new IniFile(ini);
                settings.Set("Installation", "InitialPath", target);
                settings.Save();
            }
            File.Copy(Path.Combine(source, GameFolder.ExeName), Path.Combine(target, GameFolder.ExeName), true);
        }

        static void CopyFolder(string from, string to, bool top)
        {
            Directory.CreateDirectory(to);
            foreach (var file in Directory.GetFiles(from))
            {
                string name = Path.GetFileName(file);
                // GOG's uninstaller in the copy could remove the original installation
                if (top && (name.Equals(GameFolder.ExeName, StringComparison.OrdinalIgnoreCase)
                    || name.StartsWith("unins", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase))) continue;
                string there = Path.Combine(to, name);
                File.Copy(file, there, true);
                File.SetAttributes(there, FileAttributes.Normal);
            }
            foreach (var dir in Directory.GetDirectories(from)) CopyFolder(dir, Path.Combine(to, Path.GetFileName(dir)), false);
        }
    }
}
