using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace FCLauncher
{
    public partial class MainWindow : Window
    {
        sealed class Choice
        {
            public string Text; public int Value;
            public override string ToString() => Text;
        }

        static readonly string LauncherDir = AppDomain.CurrentDomain.BaseDirectory;
        static readonly string SavedFolderFile = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FrontschweinCore", "spielordner.txt");

        readonly DispatcherTimer timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(2) };
        GameFolder game;
        List<Check> checks = new List<Check>();
        bool loading;       // controls are being filled from the file, do not write back
        bool running;
        string readError;   // shown in the status line: a message box here would reactivate the window and reload again
        DateTime startedAt; // the game needs a moment to appear in the process list

        readonly List<Resolution> resolutions = StartOptions.Usable(Display.All());
        readonly Resolution screen = Display.Current();
        StartOptions options = new StartOptions();
        static readonly string DgVoodooDir = Path.Combine(LauncherDir, "dgVoodoo");
        readonly bool wqhdAvailable;
        bool wqhd;          // 2560 x 1440 is chosen

        readonly Choice[] Modes = { new Choice { Text = Lang.T("Vollbild", "Fullscreen"), Value = 0 }, new Choice { Text = Lang.T("Fenster", "Window"), Value = 1 } };
        readonly Choice[] WqhdModes = { new Choice { Text = Lang.T("Randloses Vollbild", "Borderless fullscreen"), Value = 0 } };
        static readonly string ModDir = Path.Combine(LauncherDir, "Mod");
        bool copying;       // the game is being copied

        bool Ready => game != null && checks.All(c => c.Ok);

        public MainWindow()
        {
            loading = true;
            InitializeComponent();
            string version = "v" + Assembly.GetExecutingAssembly().GetName().Version.ToString(3);
            VersionTag.Text = version;
            UpdateVersion.Text = Lang.T("INSTALLIERT: ", "INSTALLED: ") + version;
            (Lang.English ? LanguageEnglish : LanguageGerman).IsChecked = true;
            foreach (var box in new[] { FpsBox, QuickFps })
                box.ItemsSource = new List<Choice>
                {
                    new Choice { Text = "25 FPS (Original)", Value = 0 }, new Choice { Text = Lang.T("60 FPS (Standard)", "60 FPS (default)"), Value = 60 },
                    new Choice { Text = "120 FPS", Value = 120 }, new Choice { Text = "144 FPS", Value = 144 }
                };
            if (resolutions.Count == 0) resolutions.Add(new Resolution(640, 480));
            wqhdAvailable = CheckWqhd();
            var shown = wqhdAvailable ? new[] { Wqhd.Size }.Concat(resolutions).ToList() : resolutions;
            QuickRes.ItemsSource = shown; ResBox.ItemsSource = shown;
            ResNote.Text = wqhdAvailable ? Lang.T("WQHD läuft randlos über dgVoodoo2.", "WQHD runs borderless through dgVoodoo2.")
                : Lang.T("WQHD braucht dgVoodoo2 und einen WQHD-Monitor.", "WQHD needs dgVoodoo2 and a WQHD monitor.");
            foreach (var box in new[] { DetailBox, QuickDetail })
                box.ItemsSource = new[] { new Choice { Text = Lang.T("Details hoch", "High detail"), Value = 0 }, new Choice { Text = Lang.T("Details mittel", "Medium detail"), Value = 1 }, new Choice { Text = Lang.T("Details niedrig", "Low detail"), Value = 2 } };
            loading = false;

            GreetingTitle.Text = News.GreetingTitle;
            GreetingText.Text = News.Greeting;
            NewsList.ItemsSource = News.Sections();

            string dir = GameFolder.Locate(ReadSavedFolder(), LauncherDir);
            game = dir == null ? null : new GameFolder(dir);
            NavNews.IsChecked = true;
            var suggested = game != null ? GameSources.VersionOf(game.Dir)
                : GameSources.Find(GameVersion.Gog) == null && GameSources.Find(GameVersion.Steam) != null ? GameVersion.Steam : GameVersion.Gog;
            (suggested == GameVersion.Steam ? SourceSteam : SourceGog).IsChecked = true;
            Reload();
            timer.Tick += (s, e) => UpdateStatus();
            timer.Start();
            Activated += (s, e) => Reload();    // files may have changed while another window was in front
            UpdateAutoBox.IsChecked = !File.Exists(NoUpdateFile);
            UpdateText.Text = Lang.T("Noch nicht nach Updates gesucht.", "Not checked for updates yet.");
            Loaded += async (s, e) =>
            {
                if (UpdateAutoBox.IsChecked == true) await CheckUpdate(false);
                if (IsLoaded && Ready && !running) IntroSetup.Run(this, game.Dir);    // new players get it unasked
            };
        }

        // ---- state ----
        static string ReadSavedFolder()
        {
            try { return File.Exists(SavedFolderFile) ? File.ReadAllText(SavedFolderFile, Encoding.UTF8).Trim() : null; }
            catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

        bool CheckWqhd()
        {
            try { return Wqhd.Available(DgVoodooDir, screen); }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }

        void Reload()
        {
            loading = true;
            readError = null;
            try
            {
                checks = game == null ? new List<Check>() : game.Verify();
                CheckList.ItemsSource = checks;
                var plugins = game == null ? new List<string>() : game.Plugins();
                PluginText.Text = plugins.Count == 0 ? Lang.T("Keine .asi-Plugins gefunden.", "No .asi plugins found.") : string.Join("\n", plugins);
                FolderText.Text = game == null ? Lang.T("Noch kein Spielordner gewählt.", "No game folder chosen yet.") : game.Dir;
                FolderButton.IsEnabled = game != null;

                options = game == null ? new StartOptions() : StartOptions.Read(game.LaunchBin);
                options.Resolution = StartOptions.Pick(options.Resolution, resolutions, screen);
                bool ini = game != null && File.Exists(game.HogsFixIni);
                wqhd = false;
                if (ini)
                {
                    var w = new Wqhd(game, DgVoodooDir);
                    if (!wqhdAvailable) w.Set(false);   // for example another monitor: back to the normal settings
                    wqhd = w.On;
                }
                ResBox.SelectedItem = QuickRes.SelectedItem = wqhd ? Wqhd.Size : options.Resolution;
                Select(DetailBox, options.Detail); Select(QuickDetail, options.Detail);
                QuickRes.IsEnabled = QuickDetail.IsEnabled = game != null;

                ControlSettings.IsEnabled = HudSettings.IsEnabled = MapSettings.IsEnabled = GameSettings.IsEnabled = QuickFps.IsEnabled = ini;
                QuickMode.IsEnabled = ModeBox.IsEnabled = ini && !wqhd;
                ModeBox.ItemsSource = QuickMode.ItemsSource = wqhd ? WqhdModes : Modes;
                if (ini)
                {
                    var f = new IniFile(game.HogsFixIni);
                    int mode = wqhd ? 0 : f.GetInt("Display", "Windowed", 0);
                    Select(ModeBox, mode); Select(QuickMode, mode);
                    Select(FpsBox, f.GetInt("Battle", "FrameHz", 60)); Select(QuickFps, f.GetInt("Battle", "FrameHz", 60));
                    VolumeSlider.Value = f.GetInt("Music", "Volume", 100);
                    VolumeText.Text = (int)VolumeSlider.Value + " %";
                    RemakeBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "Remake", 1) != 0;
                    FpsShowBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "FpsAnzeige", 1) != 0;
                    MapBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeueKarte", 1) != 0;
                    TeamBarBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeuerBalken", 1) != 0;
                    InventoryBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeuesInventar", 1) != 0;
                    MenuBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeuesMenue", 1) != 0;
                    PauseBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeuePause", 1) != 0;
                    WeaponBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeueWaffenanzeige", 1) != 0;
                    PowerBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeueKraftleiste", 1) != 0;
                    ClockBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeueZeitanzeige", 1) != 0;
                    TimeWarnBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "ZeitWarnung", 1) != 0;
                    LastShotBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "LetzterSchuss", 1) != 0;
                    ScopeBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeuesVisier", 1) != 0;
                    ControlsBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "NeueSteuerung", 1) != 0;
                    FreeCamBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "FreieKamera", 1) != 0;
                    SprintBox.IsChecked = new IniFile(game.OwnIni).GetInt("Start", "Sprint", 1) != 0;
                    PigsBox.IsChecked = new IniFile(game.OwnIni).GetInt("Grafik", "NeueSchweine", 1) != 0;
                    WaterBox.IsChecked = new IniFile(game.OwnIni).GetInt("Grafik", "WasserNeu", 1) != 0;
                    TagsBox.IsChecked = new IniFile(game.OwnIni).GetInt("Grafik", "NeueAnzeige", 1) != 0;
                    MouseSlider.Value = OwnValue("MausTempo", 20, 300);
                    MouseText.Text = (int)MouseSlider.Value + " %";
                    ScaleSlider.Value = OwnValue("HudGroesse", 50, 150);
                    ScaleText.Text = (int)ScaleSlider.Value + " %";
                    WideBox.IsChecked = f.GetInt("Widescreen", "Enable", 1) != 0;
                    PadBox.IsChecked = f.GetInt("Gamepad", "Enable", 1) != 0;
                    LogBox.IsChecked = f.GetInt("General", "Log", 0) != 0;
                }
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { readError = Lang.T("Die Einstellungen sind nicht lesbar: ", "The settings cannot be read: ") + e.Message; }
            finally { loading = false; }
            UpdateStatus();
        }

        // A value set by hand in the file gets its own entry instead of being replaced
        static void Select(ComboBox box, int value)
        {
            var items = ((IEnumerable<Choice>)box.ItemsSource).ToList();
            var hit = items.FirstOrDefault(c => c.Value == value);
            if (hit == null)
            {
                hit = new Choice { Text = value + (items.Any(c => c.Value == 60) ? " FPS" : ""), Value = value };
                items.Add(hit);
                box.ItemsSource = items;
            }
            box.SelectedItem = hit;
        }

        void UpdateStatus()
        {
            bool wasRunning = running;
            running = game != null && GameProcess.Find(game.Exe).Count > 0;
            if (wasRunning && !running) Log.Write("Spiel läuft nicht mehr");
            bool starting = !running && !wasRunning && (DateTime.UtcNow - startedAt).TotalSeconds < 6;
            KillButton.Visibility = running ? Visibility.Visible : Visibility.Collapsed;
            PlayButton.IsEnabled = Ready && !running && !starting;
            PlayText.Text = running ? Lang.T("SPIEL LÄUFT", "GAME RUNNING") : starting ? Lang.T("STARTET ...", "STARTING ...") : Lang.T("SPIELEN", "PLAY");
            PlayIcon.Visibility = running || starting ? Visibility.Collapsed : Visibility.Visible;
            SettingsNote.Text = running ? Lang.T("Das Spiel läuft gerade. Änderungen gelten ab dem nächsten Start.", "The game is running. Changes apply from the next start.")
                                        : Lang.T("Änderungen werden sofort gespeichert und gelten ab dem nächsten Start.", "Changes are saved at once and apply from the next start.");

            string text; bool warn = false;
            if (game == null) { text = Lang.T("Richte unter „Einstellungen“ zuerst dein Spiel ein.", "Set up your game under \"Settings\" first."); warn = true; }
            else if (!Ready)
            {
                text = Lang.T("Start gesperrt: ", "Start blocked: ") + checks.First(c => !c.Ok).Name + Lang.T(". Details stehen unter „Mods“.", ". See \"Mods\" for details."); warn = true;
            }
            else if (readError != null) { text = readError; warn = true; }
            else if (GameProcess.RivaTunerRunning())
            {
                text = Lang.T("RivaTuner läuft. Ohne Ausnahme für das Spiel kann es beim Beenden hängen.", "RivaTuner is running. Without an exception for the game it can hang on exit."); warn = true;
            }
            else text = running ? Lang.T("Viel Spaß an der Front!", "Have fun at the front!") : Lang.T("Alles bereit.", "All set.");
            StartStatus.Text = text;
            StartStatus.Foreground = (Brush)FindResource(warn ? "Warn" : "Muted");
            SideStatus.Text = running ? Lang.T("Spiel läuft", "Game running") : Ready ? Lang.T("Bereit", "Ready") : Lang.T("Nicht bereit", "Not ready");
            SideStatus.Foreground = (Brush)FindResource(Ready ? "Olive" : "Warn");
        }

        // ---- settings ----
        void Write(params (string section, string key, int value)[] values)
        {
            if (loading || game == null) return;
            try
            {
                var f = new IniFile(game.HogsFixIni);
                foreach (var v in values) f.Set(v.section, v.key, v.value.ToString());
                f.Save();
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Fail(NotSaved, e); }
            Reload();
        }

        static string NotSaved => Lang.T("Die Einstellung konnte nicht gespeichert werden.", "The setting could not be saved.");

        void WriteOptions()
        {
            if (loading || game == null) return;
            try { options.Write(game.LaunchBin); }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Fail(NotSaved, e); }
            Reload();
        }

        void Resolution_Changed(object s, SelectionChangedEventArgs e)
        {
            if (loading || !(((ComboBox)s).SelectedItem is Resolution r)) return;
            bool want = r.Equals(Wqhd.Size);
            try
            {
                // Without HogsFix.ini the start is blocked anyway, and there is nothing to switch
                if (game != null && File.Exists(game.HogsFixIni)) new Wqhd(game, DgVoodooDir).Set(want);
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException)
            { Fail(NotSaved, x); Reload(); return; }
            if (want) { Reload(); return; }
            options.Resolution = r; WriteOptions();
        }
        void Detail_Changed(object s, SelectionChangedEventArgs e)
        {
            if (loading || !(((ComboBox)s).SelectedItem is Choice c)) return;
            options.Detail = c.Value; WriteOptions();
        }
        void Mode_Changed(object s, SelectionChangedEventArgs e) { if (((ComboBox)s).SelectedItem is Choice c) Write(("Display", "Windowed", c.Value)); }
        void Fps_Changed(object s, SelectionChangedEventArgs e) { if (((ComboBox)s).SelectedItem is Choice c) Write(("Battle", "FrameHz", c.Value)); }
        void Volume_Changed(object s, RoutedPropertyChangedEventArgs<double> e) => Write(("Music", "Volume", (int)e.NewValue));
        void Toggle_Click(object s, RoutedEventArgs e)
        {
            var box = (CheckBox)s; var key = ((string)box.Tag).Split('/');
            Write((key[0], key[1], box.IsChecked == true ? 1 : 0));
        }

        void FpsShow_Click(object s, RoutedEventArgs e) => SaveOwn("FpsAnzeige", FpsShowBox);
        void Remake_Click(object s, RoutedEventArgs e) => SaveOwn("Remake", RemakeBox);
        void Map_Click(object s, RoutedEventArgs e) => SaveOwn("NeueKarte", MapBox);
        void TeamBar_Click(object s, RoutedEventArgs e) => SaveOwn("NeuerBalken", TeamBarBox);
        void Inventory_Click(object s, RoutedEventArgs e) => SaveOwn("NeuesInventar", InventoryBox);

        void Menu_Click(object s, RoutedEventArgs e) => SaveOwn("NeuesMenue", MenuBox);
        void Pause_Click(object s, RoutedEventArgs e) => SaveOwn("NeuePause", PauseBox);
        void Weapon_Click(object s, RoutedEventArgs e) => SaveOwn("NeueWaffenanzeige", WeaponBox);
        void Power_Click(object s, RoutedEventArgs e) => SaveOwn("NeueKraftleiste", PowerBox);
        void Clock_Click(object s, RoutedEventArgs e) => SaveOwn("NeueZeitanzeige", ClockBox);
        void TimeWarn_Click(object s, RoutedEventArgs e) => SaveOwn("ZeitWarnung", TimeWarnBox);
        void LastShot_Click(object s, RoutedEventArgs e) => SaveOwn("LetzterSchuss", LastShotBox);
        void Scope_Click(object s, RoutedEventArgs e) => SaveOwn("NeuesVisier", ScopeBox);
        void FreeCam_Click(object s, RoutedEventArgs e) => SaveOwn("FreieKamera", FreeCamBox);
        void Controls_Click(object s, RoutedEventArgs e) => SaveOwn("NeueSteuerung", ControlsBox);

        // Percentages, 100 = normal
        int OwnValue(string key, int least, int most) => Math.Min(most, Math.Max(least, new IniFile(game.OwnIni).GetInt("Start", key, 100)));
        void Scale_Changed(object s, RoutedPropertyChangedEventArgs<double> e) => SaveValue("HudGroesse", (int)e.NewValue, ScaleText);
        void Mouse_Changed(object s, RoutedPropertyChangedEventArgs<double> e) => SaveValue("MausTempo", (int)e.NewValue, MouseText);
        void SaveValue(string key, int value, TextBlock text)
        {
            if (text != null) text.Text = value + " %";
            if (loading || game == null) return;
            try
            {
                var own = new IniFile(game.OwnIni);
                own.Set("Start", key, value.ToString());
                own.Save();
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException) { Fail(NotSaved, x); }
        }

        void Sprint_Click(object s, RoutedEventArgs e) => SaveOwn("Sprint", SprintBox);
        void Pigs_Click(object s, RoutedEventArgs e) => SaveOwn("NeueSchweine", PigsBox, "Grafik");
        void Water_Click(object s, RoutedEventArgs e) => SaveOwn("WasserNeu", WaterBox, "Grafik");
        void Tags_Click(object s, RoutedEventArgs e) => SaveOwn("NeueAnzeige", TagsBox, "Grafik");

        void SaveOwn(string key, CheckBox box, string section = "Start")
        {
            if (loading || game == null) return;
            try
            {
                var own = new IniFile(game.OwnIni);
                own.Set(section, key, box.IsChecked == true ? "1" : "0");
                own.Save();
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException) { Fail(NotSaved, x); }
            Reload();
        }

        void ChooseFolder_Click(object s, RoutedEventArgs e)
        {
                        string dir = Browse(game?.Dir);
            if (dir != null) UseFolder(dir);
        }

        // Null if cancelled or if there is no game in the chosen folder
        string Browse(string start)
        {
            using (var d = new System.Windows.Forms.FolderBrowserDialog { Description = Lang.T("Ordner mit warhogs_.exe wählen", "Choose the folder with warhogs_.exe"), ShowNewFolderButton = false })
            {
                if (!string.IsNullOrEmpty(start)) d.SelectedPath = start;
                if (d.ShowDialog() != System.Windows.Forms.DialogResult.OK) return null;
                if (GameFolder.LooksLikeGame(d.SelectedPath)) return d.SelectedPath;
                NoGame();
                return null;
            }
        }

        void NoGame() => MessageBox.Show(this, Lang.T("In diesem Ordner liegt keine warhogs_.exe.", "There is no warhogs_.exe in this folder."), "FC Launcher", MessageBoxButton.OK, MessageBoxImage.Warning);

        void UseFolder(string dir)
        {
            game = new GameFolder(dir);
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(SavedFolderFile));
                File.WriteAllText(SavedFolderFile, game.Dir, Encoding.UTF8);
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException) { Fail(Lang.T("Der Spielordner konnte nicht gemerkt werden.", "The game folder could not be remembered."), x); }
            Reload();
        }

        // ---- set up from the player's GOG or Steam game ----
        GameVersion Chosen => SourceSteam.IsChecked == true ? GameVersion.Steam : GameVersion.Gog;

        void Source_Checked(object s, RoutedEventArgs e)
        {
            string found = GameSources.Find(Chosen);
            SourcePath.Text = found ?? "";
            SourceStatus.Text = found != null ? Lang.T("Automatisch gefunden.", "Found automatically.")
                : Lang.T("Nicht automatisch gefunden. Wähle den Ordner über „Durchsuchen“.", "Not found automatically. Choose the folder with \"Browse\".");
        }

        void BrowseSource_Click(object s, RoutedEventArgs e)
        {
            string dir = Browse(SourcePath.Text);
            if (dir == null) return;
            SourcePath.Text = dir;
            SourceStatus.Text = "";
        }

        async void UseSource_Click(object s, RoutedEventArgs e)
        {
            if (running || copying) return;
            string from = SourcePath.Text.Trim().Trim('"');
            if (!GameFolder.LooksLikeGame(from)) { NoGame(); return; }
            if (!GameFolder.IsKnownExe(Path.Combine(from, GameFolder.ExeName)))
            {
                SourceStatus.Text = Lang.T("Diese warhogs_.exe ist eine unbekannte Version. Unterstützt werden die von GOG und Steam.", "This warhogs_.exe is an unknown version. The GOG and Steam ones are supported.");
                return;
            }
            var version = GameSources.VersionOf(from);
            (version == GameVersion.Steam ? SourceSteam : SourceGog).IsChecked = true;
            SourcePath.Text = from;
            // A folder that already has the mod is used as it is
            if (new GameFolder(from).Verify().All(c => c.Ok)) { UseFolder(from); SourceStatus.Text = Lang.T("Ordner übernommen.", "Folder selected."); return; }
            string to = GameSources.Target(Path.GetDirectoryName(LauncherDir.TrimEnd('\\', '/')), version);
            if (GameFolder.LooksLikeGame(to)) { UseFolder(to); SourceStatus.Text = Lang.T("Die Kopie gibt es schon, sie wird verwendet.", "The copy exists already and is used."); return; }
            copying = true;
            UseSourceButton.IsEnabled = false;
            SourceStatus.Text = Lang.T("Das Spiel wird kopiert ...", "Copying the game ...");
            try
            {
                await Task.Run(() => GameSources.Copy(from, to, ModDir));
                Log.Write("Spiel kopiert: " + version + ", " + from + " -> " + to);
                UseFolder(to);
                SourceStatus.Text = Lang.T("Fertig. Dein Original bleibt unverändert.", "Done. Your original stays unchanged.");
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException)
            {
                SourceStatus.Text = "";
                Fail(Lang.T("Das Spiel ließ sich nicht kopieren.", "The game could not be copied."), x);
            }
            copying = false;
            UseSourceButton.IsEnabled = true;
        }

        // ---- language ----
        void Language_Click(object s, RoutedEventArgs e)
        {
            bool english = LanguageEnglish.IsChecked == true;
            if (english == Lang.English) return;
            if (copying) { (Lang.English ? LanguageEnglish : LanguageGerman).IsChecked = true; return; }
            Lang.English = english;
            try { Lang.Save(); }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException) { Fail(NotSaved, x); }
            var next = new MainWindow();
            next.NavSettings.IsChecked = true;
            timer.Stop();
            Application.Current.MainWindow = next;
            next.Show();
            Close();
        }

        // ---- game ----
        void Play_Click(object s, RoutedEventArgs e)
        {
            Reload();
            if (!Ready || running) return;
            IntroSetup.Run(this, game.Dir);
            if (!IntroSetup.Ready(game.Dir)) return;      // the intro is part of the mod: play once it is made
            IntroWindow intro = null;
            try
            {
                // Both are needed for a safe start: the other windows stay usable, and paths point to this folder
                var f = new IniFile(game.HogsFixIni);
                if (f.GetInt("Fixes", "WinFix", 1) != 1 || f.GetInt("Fixes", "Portable", 1) != 1)
                {
                    f.Set("Fixes", "WinFix", "1"); f.Set("Fixes", "Portable", "1");
                    f.Save();
                }
                // HogsFix keeps the menus at 25 pictures a second; an update leaves the player's HogsFix.ini as it is
                if (f.GetInt("Display", "MenuFPS", 0) == 25)
                {
                    f.Set("Display", "MenuFPS", "60");
                    f.Save();
                }
                Log.Collect(game.Dir);
                if (game.SetWinmmAside()) Log.Write("GOGs winmm.dll in winmm.dll.aus umbenannt");
                game.InstallPlugin(PluginBytes());
                using (var music = Assembly.GetExecutingAssembly().GetManifestResourceStream("Feld.mp3")) game.InstallFieldMusic(music);
                new Wqhd(game, DgVoodooDir).Prepare();
                options.Write(game.LaunchBin);
                var size = wqhd ? Wqhd.GameSize : options.Resolution;
                var start = new ProcessStartInfo(game.Exe) { WorkingDirectory = game.Dir, UseShellExecute = false };
                // Read by FrontschweinCore.asi, which then skips the game's own start dialog
                start.EnvironmentVariables["FC_START"] = size.Width + " " + size.Height + " " + options.Detail;
                start.EnvironmentVariables["FC_BORDERLESS"] = wqhd ? "1" : "0";
                start.EnvironmentVariables["FC_LANG"] = Lang.Code;
                // Exclusive fullscreen belongs to the game alone, another window above it would flicker
                bool window = wqhd || new IniFile(game.HogsFixIni).GetInt("Display", "Windowed", 0) != 0;
                // Started even if switched off: it can be switched on during a battle
                start.EnvironmentVariables["FC_OVERLAY"] = window ? VersionTag.Text : "";
                start.EnvironmentVariables["FC_REMAKE"] = RemakeBox.IsChecked == true ? "1" : "0";
                start.EnvironmentVariables["FC_MAP"] = window ? "1" : "0";
                start.EnvironmentVariables["FC_TEAMBAR"] = window ? "1" : "0";
                start.EnvironmentVariables["FC_TAGS"] = window ? "1" : "0";
                start.EnvironmentVariables["FC_INVENTORY"] = window && InventoryBox.IsChecked == true ? "1" : "0";
                start.EnvironmentVariables["FC_MENU"] = window && MenuBox.IsChecked == true ? "1" : "0";
                start.EnvironmentVariables["FC_PAUSE"] = window && PauseBox.IsChecked == true ? "1" : "0";
                int gauges = (WeaponBox.IsChecked == true ? 1 : 0) + (PowerBox.IsChecked == true ? 2 : 0) + (ClockBox.IsChecked == true ? 4 : 0);
                start.EnvironmentVariables["FC_GAUGES"] = (window ? gauges : 0).ToString();
                start.EnvironmentVariables["FC_SCALE"] = ((int)ScaleSlider.Value).ToString();
                start.EnvironmentVariables["FC_FREECAM"] = FreeCamBox.IsChecked == true ? "1" : "0";
                start.EnvironmentVariables["FC_MOUSE"] = ControlsBox.IsChecked == true ? ((int)MouseSlider.Value).ToString() : "0";
                // New intro before the game; only if it really ran does the game leave out its own
                intro = IntroWindow.Play(this);
                // 1: the game leaves out its intro films, 2: its logo films too
                start.EnvironmentVariables["FC_INTRO"] = intro == null ? "0" : File.Exists(Path.Combine(IntroWindow.Folder, IntroBuilder.LogoVideo)) ? "2" : "1";
                using (Process.Start(start)) { }
                var exe = game.Exe;
                intro?.HoldUntil(() => GameProcess.HasWindow(exe, wqhd), wqhd);
                startedAt = DateTime.UtcNow;
                Log.Write($"Spiel gestartet: {VersionTag.Text}, {Environment.OSVersion.Version}, {game.Dir}, {(wqhd ? "WQHD" : options.Resolution.ToString())}, "
                    + $"Detailstufe {options.Detail}, FPS-Anzeige {FpsShowBox.IsChecked}, Karte {MapBox.IsChecked}, Remake {RemakeBox.IsChecked}, Inventar {start.EnvironmentVariables["FC_INVENTORY"]}, Pausenmenü {start.EnvironmentVariables["FC_PAUSE"]}, Hauptmenü {start.EnvironmentVariables["FC_MENU"]}, Anzeigen {start.EnvironmentVariables["FC_GAUGES"]}, HUD {start.EnvironmentVariables["FC_SCALE"]} %, Maus {start.EnvironmentVariables["FC_MOUSE"]} %, freie Kamera {start.EnvironmentVariables["FC_FREECAM"]}, "
                    + $"RivaTuner {GameProcess.RivaTunerRunning()}");
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException || x is System.ComponentModel.Win32Exception)
            { intro?.Close(); Fail(Lang.T("Das Spiel konnte nicht gestartet werden.", "The game could not be started."), x); }
            UpdateStatus();
        }

        static byte[] PluginBytes()
        {
            using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("FrontschweinCore.asi"))
            using (var m = new MemoryStream()) { s.CopyTo(m); return m.ToArray(); }
        }

        void Kill_Click(object s, RoutedEventArgs e)
        {
            if (game == null || MessageBox.Show(this, Lang.T("Das Spiel wird sofort geschlossen. Nicht gespeicherter Fortschritt geht verloren.\n\nTrotzdem beenden?", "The game is closed at once. Unsaved progress is lost.\n\nClose it anyway?"),
                    Lang.T("Spiel beenden", "Close game"), MessageBoxButton.YesNo, MessageBoxImage.Warning, MessageBoxResult.No) != MessageBoxResult.Yes) return;
            string error = GameProcess.Kill(game.Exe);
            Log.Write("Spiel über den Launcher beendet" + (error == null ? "" : ", Fehler: " + error));
            if (error != null) MessageBox.Show(this, Lang.T("Das Spiel ließ sich nicht beenden:", "The game could not be closed:") + "\n" + error, "FC Launcher", MessageBoxButton.OK, MessageBoxImage.Error);
            UpdateStatus();
        }

        void OpenFolder_Click(object s, RoutedEventArgs e)
        {
            if (game == null || !Directory.Exists(game.Dir)) return;
            try { using (Process.Start(new ProcessStartInfo(game.Dir) { UseShellExecute = true })) { } }
            catch (System.ComponentModel.Win32Exception x) { Fail(NotOpened, x); }
        }

        void Recheck_Click(object s, RoutedEventArgs e) => Reload();

        void OpenLogs_Click(object s, RoutedEventArgs e)
        {
            try
            {
                Directory.CreateDirectory(Log.Dir);
                using (Process.Start(new ProcessStartInfo(Log.Dir) { UseShellExecute = true })) { }
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException || x is System.ComponentModel.Win32Exception) { Fail(NotOpened, x); }
        }

        static string NotOpened => Lang.T("Der Ordner konnte nicht geöffnet werden.", "The folder could not be opened.");

        void Fail(string what, Exception e)
        {
            Log.Write("FEHLER: " + what + " " + e);
            if (IsVisible) MessageBox.Show(this, what + "\n\n" + e.Message, "FC Launcher", MessageBoxButton.OK, MessageBoxImage.Error);
            else MessageBox.Show(what + "\n\n" + e.Message, "FC Launcher", MessageBoxButton.OK, MessageBoxImage.Error);
        }

        // ---- updates ----
        static readonly string NoUpdateFile = Path.Combine(Path.GetDirectoryName(SavedFolderFile), "keine-updatesuche.txt");
        static Version Installed => Assembly.GetExecutingAssembly().GetName().Version;
        Update update;

        async Task CheckUpdate(bool asked)
        {
            UpdateCheckButton.IsEnabled = false;
            UpdateText.Text = Lang.T("Suche nach Updates ...", "Checking for updates ...");
            try
            {
                update = await Updater.Check(Installed);
                UpdateText.Text = update == null ? Lang.T("Du hast die neueste Version.", "You have the latest version.") : Available(update);
            }
            catch (Exception x)
            {
                update = null;
                // GitHub answers 404 as long as there is no release
                bool none = x is System.Net.WebException w && w.Response is System.Net.HttpWebResponse h && h.StatusCode == System.Net.HttpStatusCode.NotFound;
                UpdateText.Text = none ? Lang.T("Es gibt noch keine veröffentlichte Version.", "No version has been published yet.")
                    : Lang.T("Die Suche nach Updates hat nicht geklappt. Prüfe deine Internetverbindung.", "Could not check for updates. Check your internet connection.");
                if (asked) Log.Write("Updatesuche: " + x.Message);
            }
            UpdateNotes.Text = update?.Notes ?? "";
            UpdateNotesBox.Visibility = update == null || update.Notes.Length == 0 ? Visibility.Collapsed : Visibility.Visible;
            UpdateInstallButton.Visibility = update == null ? Visibility.Collapsed : Visibility.Visible;
            NavUpdates.Content = update == null ? "Updates" : Lang.T("Updates (neu)", "Updates (new)");
            UpdateCheckButton.IsEnabled = true;
        }

        static string Available(Update u) => Lang.T("Version " + u.Version + " ist verfügbar.", "Version " + u.Version + " is available.");

        async void UpdateCheck_Click(object s, RoutedEventArgs e) => await CheckUpdate(true);

        async void UpdateInstall_Click(object s, RoutedEventArgs e)
        {
            if (update == null) return;
            if (running) { MessageBox.Show(this, Lang.T("Bitte beende zuerst das Spiel.", "Please close the game first."), "FC Launcher"); return; }
            UpdateInstallButton.IsEnabled = UpdateCheckButton.IsEnabled = PlayButton.IsEnabled = false;
            timer.Stop();
            UpdateText.Text = Lang.T("Version " + update.Version + " wird heruntergeladen ...", "Downloading version " + update.Version + " ...");
            try
            {
                string setup = await Updater.Download(update);
                Log.Write("Update auf " + update.Version);
                Updater.Install(setup, LauncherDir);
                Close();
                return;
            }
            catch (Exception x) { Fail(Lang.T("Das Update hat nicht geklappt.", "The update failed."), x); }
            UpdateText.Text = Available(update);
            UpdateInstallButton.IsEnabled = UpdateCheckButton.IsEnabled = true;
            timer.Start();
            UpdateStatus();
        }

        void UpdateAuto_Click(object s, RoutedEventArgs e)
        {
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(NoUpdateFile));
                if (UpdateAutoBox.IsChecked == true) File.Delete(NoUpdateFile);
                else File.WriteAllText(NoUpdateFile, "");
            }
            catch (Exception x) when (x is IOException || x is UnauthorizedAccessException) { Fail(NotSaved, x); }
        }

        // ---- window ----
        void Nav_Checked(object s, RoutedEventArgs e)
        {
            var pages = new (RadioButton nav, UIElement page)[]
            { (NavNews, PageNews), (NavPlay, PagePlay), (NavSettings, PageSettings), (NavMods, PageMods), (NavUpdates, PageUpdates), (NavInfo, PageInfo) };
            foreach (var p in pages) p.page.Visibility = p.nav == s ? Visibility.Visible : Visibility.Collapsed;
        }
        void ToPlay_Click(object s, RoutedEventArgs e) => NavPlay.IsChecked = true;
        void Minimize_Click(object s, RoutedEventArgs e) => WindowState = WindowState.Minimized;
        void Maximize_Click(object s, RoutedEventArgs e) => WindowState = WindowState == WindowState.Maximized ? WindowState.Normal : WindowState.Maximized;
        void Close_Click(object s, RoutedEventArgs e) => Close();
        protected override void OnStateChanged(EventArgs e)
        {
            base.OnStateChanged(e);
            // A maximized window without a system frame reaches past the screen edge by the resize border
            Root.Margin = WindowState == WindowState.Maximized ? new Thickness(7) : new Thickness(0);
        }

        internal void RenderPages(string dir)
        {
            Directory.CreateDirectory(dir);
            ShowInTaskbar = false; ShowActivated = false;
            UpdateAutoBox.IsChecked = false;    // no network for the pictures
            Show();
            var navs = new[] { NavNews, NavPlay, NavSettings, NavMods, NavUpdates, NavInfo };
            for (int i = 0; i < navs.Length; i++)
            {
                navs[i].IsChecked = true;
                Dispatcher.Invoke(() => { }, DispatcherPriority.ApplicationIdle);
                var bmp = new RenderTargetBitmap((int)Root.ActualWidth, (int)Root.ActualHeight, 96, 96, PixelFormats.Pbgra32);
                bmp.Render(Root);
                var png = new PngBitmapEncoder();
                png.Frames.Add(BitmapFrame.Create(bmp));
                using (var f = File.Create(Path.Combine(dir, i + "-" + navs[i].Content + ".png"))) png.Save(f);
            }
            Close();
        }
    }
}
