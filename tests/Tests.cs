using System;
using System.IO;
using System.Linq;
using System.Text;
using FCLauncher;

static class Tests
{
    static int failed, count;
    static void Is(string name, object got, object want)
    {
        count++;
        if (Equals(got, want)) return;
        failed++; Console.WriteLine($"FAIL {name}: got <{got}>, want <{want}>");
    }

    static void WriteExe(string path, uint timestamp, uint image)
    {
        var b = new byte[0x200]; b[0] = 0x4D; b[1] = 0x5A; b[0x3C] = 0x80;
        BitConverter.GetBytes(0x4550u).CopyTo(b, 0x80); BitConverter.GetBytes(timestamp).CopyTo(b, 0x88); BitConverter.GetBytes(image).CopyTo(b, 0xD0);
        File.WriteAllBytes(path, b);
    }

    static int Main(string[] args)
    {
        string dir = Directory.CreateTempSubdirectory("fcl").FullName, ini = Path.Combine(dir, "HogsFix.ini");
        var latin = Encoding.Latin1;

        // the real HogsFix.ini: only the changed value may differ
        byte[] original = File.ReadAllBytes(args[0]);
        File.WriteAllBytes(ini, original);
        var f = new IniFile(ini);
        Is("read int", f.GetInt("Battle", "FrameHz", -1), 60);
        Is("read same key, right section", f.GetInt("Music", "Volume", -1), 100);
        Is("missing key", f.GetInt("Battle", "Nope", 7), 7);
        f.Save();
        Is("unchanged save", File.ReadAllBytes(ini).SequenceEqual(original), true);
        f.Set("Display", "Windowed", "1"); f.Save();
        Is("only one value changed", File.ReadAllText(ini, latin), latin.GetString(original).Replace("Windowed=0", "Windowed=1"));
        Is("no temp file left", Directory.GetFiles(dir).Length, 1);

        // comments, case, bytes above 127, LF, missing line end, missing key and section
        File.WriteAllBytes(ini, latin.GetBytes("; \u00e4\u00fc\n[a]\n;x=9\nX = 1\n\n[b]\nx=2"));
        f = new IniFile(ini);
        Is("comment ignored", f.Get("A", "x", ""), "1");
        f.Set("a", "x", "5"); f.Set("a", "new", "6"); f.Set("b", "y", "3"); f.Set("c", "z", "4"); f.Save();
        Is("inserts", File.ReadAllText(ini, latin), "; \u00e4\u00fc\n[a]\n;x=9\nX =5\nnew=6\r\n\n[b]\nx=2\r\ny=3\r\n[c]\r\nz=4\r\n");

        // logs of the last games
        Log.Dir = Path.Combine(dir, "Protokolle");
        for (int i = 0; i < Log.Keep + 3; i++)
        {
            string l = Path.Combine(dir, "HogsFix.log"); File.WriteAllText(l, "" + i);
            File.SetLastWriteTime(l, new DateTime(2026, 1, 1).AddMinutes(i)); Log.Collect(dir);
        }
        Is("logs kept", Directory.GetFiles(Log.Dir).Length, Log.Keep);
        Is("newest log kept", File.ReadAllText(Directory.GetFiles(Log.Dir).OrderBy(x => x, StringComparer.Ordinal).Last()), "" + (Log.Keep + 2));
        Is("log moved away", File.Exists(Path.Combine(dir, "HogsFix.log")), false);
        Log.Write("x"); Is("own log", File.Exists(Path.Combine(Log.Dir, "FCLauncher.log")), true);
        Directory.Delete(Log.Dir, true);

        // updates: only a newer version with a checksum from this repository
        Release Rel(string tag, string url, string digest) => new Release { Tag = tag, Assets = new[] { new ReleaseAsset { Name = Updater.Asset, Url = url, Digest = digest } } };
        string good = "https://github.com/" + Updater.Repo + "/releases/download/v1.1.0/" + Updater.Asset, hash = "sha256:" + new string('A', 64);
        var now = new Version(1, 0, 0, 0);
        Is("newer", Updater.Pick(Rel("v1.1.0", good, hash), now)?.Sha256, new string('a', 64));
        Is("same version", Updater.Pick(Rel("v1.0.0", good, hash), now), null);
        Is("older", Updater.Pick(Rel("v0.9.0", good, hash), now), null);
        Is("no checksum", Updater.Pick(Rel("v1.1.0", good, null), now), null);
        Is("foreign address", Updater.Pick(Rel("v1.1.0", "https://example.com/x.exe", hash), now), null);
        Is("odd tag", Updater.Pick(Rel("latest", good, hash), now), null);
        var json = "{\"tag_name\":\"v2.0.0\",\"other\":1,\"assets\":[{\"name\":\"" + Updater.Asset + "\",\"browser_download_url\":\"" + good + "\",\"digest\":\"" + hash + "\"}]}";
        Is("GitHub's answer", Updater.Pick(Updater.Parse(new MemoryStream(Encoding.UTF8.GetBytes(json))), now)?.Version, new Version(2, 0, 0));
        File.WriteAllText(ini, "abc");
        Is("checksum fits", Updater.Matches(ini, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), true);

        // folder checks
        string exe = Path.Combine(dir, "warhogs_.exe"); File.Delete(ini);
        var g = new GameFolder(dir);
        Is("empty folder", g.Verify().Count(c => c.Ok), 0);
        WriteExe(exe, 0x3A069F75, 0x15E000);
        Is("game without HogsFix must not be startable", g.Verify().All(c => c.Ok), false);
        foreach (var n in new[] { "dinput.dll", "HogsFix.asi", "HogsFix.ini" }) File.WriteAllText(Path.Combine(dir, n), "");
        Is("complete", g.Verify().All(c => c.Ok), true);
        // GOG's winmm.dll is put aside, recognised by its content
        string winmm = Path.Combine(dir, "winmm.dll");
        File.WriteAllText(winmm, "gog");
        string gog = Convert.ToHexString(System.Security.Cryptography.SHA256.HashData(File.ReadAllBytes(winmm))).ToLowerInvariant();
        Is("other winmm stays", g.SetWinmmAside(), false);
        Is("gog winmm set aside", g.SetWinmmAside(gog), true);
        Is("kept as .aus", !File.Exists(winmm) && File.ReadAllText(winmm + ".aus") == "gog", true);
        Is("nothing left to do", g.SetWinmmAside(gog), false);
        File.WriteAllText(winmm, "gog");
        Is("copied again", g.SetWinmmAside(gog) && !File.Exists(winmm) && File.Exists(winmm + ".aus"), true);
        File.Delete(winmm + ".aus");
        WriteExe(exe, 0x3A069F76, 0x15E000); Is("other exe", GameFolder.IsKnownExe(exe), false);
        File.WriteAllText(exe, "MZ"); Is("truncated exe", GameFolder.IsKnownExe(exe), false);

        g.InstallPlugin(new byte[] { 1, 2 }); g.InstallPlugin(new byte[] { 3 });
        Is("plugin replaced", File.ReadAllBytes(g.Plugin).Length, 1);

        // launch.bin
        string bin = Path.Combine(dir, "launch.bin");
        Is("no launch.bin", StartOptions.Read(bin).Resolution, new Resolution(640, 480));
        File.WriteAllText(bin, "d0 x0 y0 l0 8 l0 ");     // leftovers of a longer entry, as found on a real PC
        Is("leftovers", StartOptions.Read(bin).Resolution, new Resolution(0, 0));
        new StartOptions { Resolution = new Resolution(1920, 1080), Detail = 2 }.Write(bin);
        Is("written like the game does", File.ReadAllText(bin), "d0 x1920 y1080 l2 ");
        Is("read back", StartOptions.Read(bin).Detail, 2);
        var usable = StartOptions.Usable(new[] { new Resolution(640, 480), new Resolution(2560, 1440), new Resolution(1920, 1080), new Resolution(1920, 1440), new Resolution(1920, 1080), new Resolution(320, 200) });
        Is("usable", string.Join(",", usable.Select(r => r.Width + "x" + r.Height)), "1920x1440,1920x1080,640x480");
        Is("pick wanted", StartOptions.Pick(new Resolution(640, 480), usable, new Resolution(2560, 1440)), new Resolution(640, 480));
        Is("pick by screen shape", StartOptions.Pick(new Resolution(0, 0), usable, new Resolution(2560, 1440)), new Resolution(1920, 1080));
        Is("label", new Resolution(1920, 1080).ToString(), "1920 x 1080  (16:9)");

        // WQHD: args[1] is a folder with the dgVoodoo2 files
        string dg = args[1], fixIni = Path.Combine(dir, "HogsFix.ini");
        File.WriteAllBytes(fixIni, latin.GetBytes(latin.GetString(original).Replace("Windowed=0", "Windowed=1")));
        byte[] before = File.ReadAllBytes(fixIni);
        string[] Extra() => Directory.GetFiles(dir, "*").Select(Path.GetFileName).Where(n => n == "DDraw.dll" || n == "D3DImm.dll").ToArray();
        Is("available", Wqhd.Available(dg, new Resolution(2560, 1440)), true);
        Is("screen too small", Wqhd.Available(dg, new Resolution(1920, 1080)), false);
        Is("no dgVoodoo2", Wqhd.Available(dir, new Resolution(2560, 1440)), false);
        var w = new Wqhd(g, dg);
        Is("off at first", w.On, false);
        w.Prepare(); Is("nothing installed", Extra().Length, 0);
        w.Set(true); w.Set(true); w.Prepare(); w.Prepare();
        f = new IniFile(fixIni);
        Is("wqhd settings", (w.On, f.GetInt("Display", "Windowed", 9), f.GetInt("Display", "Shim16Bit", 9), Extra().Length), (true, 0, 0, 2));
        string[] stock = File.ReadAllLines(Path.Combine(dg, "dgVoodoo.conf"), latin), conf = File.ReadAllLines(Path.Combine(dir, "dgVoodoo.conf"), latin);
        Is("conf lines", conf.Length, stock.Length);
        Is("conf changes", conf.Where((l, i) => l != stock[i]).Count(), 7);
        Is("glide untouched", conf.Count(l => l.StartsWith("Resolution") && l.EndsWith("unforced")), 1);
        f.Set("Display", "Shim16Bit", "1"); f.Save(); w.Prepare();
        Is("settings repaired", new IniFile(fixIni).GetInt("Display", "Shim16Bit", 9), 0);
        w.Set(false); Is("settings back", File.ReadAllBytes(fixIni).SequenceEqual(before), true);
        w.Prepare(); Is("dlls removed", Extra().Length, 0);
        File.WriteAllText(Path.Combine(dir, "DDraw.dll"), "other");
        w.Prepare(); Is("foreign dll kept", Extra().Length, 1);
        w.Set(true); bool refused = false; try { w.Prepare(); } catch (IOException) { refused = true; }
        Is("foreign dll not replaced", (refused, File.ReadAllText(Path.Combine(dir, "DDraw.dll")), Extra().Length), (true, "other", 1));

        // folder search
        string launcher = Path.Combine(dir, "Launcher"), game = Path.Combine(dir, "Spiel");
        Directory.CreateDirectory(launcher); Directory.CreateDirectory(game);
        Is("nothing found", GameFolder.Locate(null, launcher + "/"), null);
        WriteExe(Path.Combine(game, "warhogs_.exe"), 1, 1);
        Is("sibling folder", GameFolder.Locate(null, launcher + "/"), game);
        Is("stale saved folder", GameFolder.Locate("/gone", launcher + "/"), game);
        Is("saved folder wins", GameFolder.Locate(dir, launcher + "/"), dir);

        // language
        string lang = Path.Combine(dir, "sprache.txt");
        var english = System.Globalization.CultureInfo.GetCultureInfo("ru-RU"); var german = System.Globalization.CultureInfo.GetCultureInfo("de-AT");
        Is("windows german", Lang.IsEnglish(lang, german), false);
        Is("windows other", Lang.IsEnglish(lang, english), true);
        File.WriteAllText(lang, "en\r\n"); Is("saved english", Lang.IsEnglish(lang, german), true);
        File.WriteAllText(lang, "de"); Is("saved german", Lang.IsEnglish(lang, english), false);

        // GOG and Steam
        Is("steam libraries", string.Join("|", GameSources.Libraries("\"libraryfolders\"\n{\n \"0\"\n {\n  \"path\"\t\t\"C:\\\\Steam\"\n }\n \"1\" { \"path\" \"E:\\\\Lib\" }\n}")), @"C:\Steam|E:\Lib");
        string root = Path.Combine(dir, "install"), steam = Path.Combine(dir, "steam"), mod = Path.Combine(dir, "Mod");
        Directory.CreateDirectory(Path.Combine(steam, "Maps")); Directory.CreateDirectory(mod);
        WriteExe(Path.Combine(steam, "warhogs_.exe"), 0x3A069F75, 0x15E000);
        foreach (var n in new[] { "steam_api.dll", "unins000.exe", "a.lnk", "Maps/a.map" }) File.WriteAllText(Path.Combine(steam, n), "1");
        File.WriteAllText(Path.Combine(steam, "warhogs_.ini"), "[Installation]\r\nInitialPath   = X:\\old\r\n");
        foreach (var n in new[] { "dinput.dll", "HogsFix.asi", "HogsFix.ini" }) File.WriteAllText(Path.Combine(mod, n), "mod");
        Is("steam version", GameSources.VersionOf(steam), GameVersion.Steam);
        string target = GameSources.Target(root, GameVersion.Steam);
        Is("first copy", target, Path.Combine(root, "Spiel"));
        GameSources.Copy(steam, target, mod);
        Is("copy is complete", new GameFolder(target).Verify().All(c => c.Ok), true);
        Is("files copied", File.Exists(Path.Combine(target, "Maps", "a.map")), true);
        Is("no uninstaller, no link", File.Exists(Path.Combine(target, "unins000.exe")) || File.Exists(Path.Combine(target, "a.lnk")), false);
        Is("points at itself", new IniFile(Path.Combine(target, "warhogs_.ini")).Get("Installation", "InitialPath", "").Trim(), target);
        Is("original untouched", File.ReadAllText(Path.Combine(steam, "warhogs_.ini")).Contains("X:\\old") && !File.Exists(Path.Combine(steam, "dinput.dll")), true);
        Is("other version gets its own folder", GameSources.Target(root, GameVersion.Gog), Path.Combine(root, "Spiel-GOG"));
        bool inside = false; try { GameSources.Copy(steam, Path.Combine(steam, "Spiel"), mod); } catch (IOException) { inside = true; }
        Is("never into the original", inside, true);

        // the news page: rewritten for every version (run from the repository's root)
        Is("news match the version", File.ReadAllText("src/FCLauncher.csproj").Contains("<Version>" + News.Version + "</Version>"), true);
        foreach (bool en in new[] { false, true })
        {
            Lang.English = en;
            Is("news filled " + Lang.Code, News.Greeting.Length > 0 && News.Sections().All(x => x.Title.Length > 0 && x.Items.Length > 0 && x.Items.All(i => i.Length > 0)), true);
        }

        Directory.Delete(dir, true);
        Console.WriteLine($"{count - failed}/{count} ok");
        return failed;
    }
}
