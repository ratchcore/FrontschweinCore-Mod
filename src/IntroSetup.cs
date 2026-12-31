using System;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace FCLauncher
{
    /// <summary>
    /// The window that makes the new intro on the player's PC (see IntroBuilder): it fetches the two tools from their
    /// publishers, shows the progress, and can be closed and continued later. Only files with these SHA-256 are started.
    /// </summary>
    sealed class IntroSetup : Window
    {
        const string FfmpegUrl = "https://github.com/GyanD/codexffmpeg/releases/download/7.1.1/ffmpeg-7.1.1-essentials_build.zip";
        const string FfmpegHash = "04861d3339c5ebe38b56c19a15cf2c0cc97f5de4fa8910e4d47e5e6404e4a2d4";
        const string UpscalerUrl = "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip";
        const string UpscalerHash = "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d";

        readonly string gameDir, introDir;
        readonly CancellationTokenSource cancel = new CancellationTokenSource();
        readonly TextBlock step = new TextBlock { TextWrapping = TextWrapping.Wrap, Foreground = Brushes.White, FontSize = 15, Margin = new Thickness(0, 14, 0, 8) };
        readonly ProgressBar bar = new ProgressBar { Height = 14, Maximum = 1, Foreground = new SolidColorBrush(Color.FromRgb(232, 170, 60)) };
        readonly Button button = new Button { Padding = new Thickness(18, 6, 18, 6), HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 18, 0, 0) };
        bool running;

        /// <summary>True if there is nothing to make: the intro is there, or this game has no films to make it from.</summary>
        public static bool Ready(string gameDir) => IntroBuilder.Done(IntroWindow.Folder, gameDir) || !IntroBuilder.CanBuild(gameDir);

        public static void Run(Window owner, string gameDir)
        {
            if (!Ready(gameDir)) new IntroSetup(gameDir, IntroWindow.Folder) { Owner = owner }.ShowDialog();
        }

        IntroSetup(string gameDir, string introDir)
        {
            this.gameDir = gameDir;
            this.introDir = introDir;
            Title = "FrontschweinCore";
            Width = 520;
            SizeToContent = SizeToContent.Height;
            ResizeMode = ResizeMode.NoResize;
            WindowStartupLocation = WindowStartupLocation.CenterOwner;
            Background = new SolidColorBrush(Color.FromRgb(22, 24, 18));
            var panel = new StackPanel { Margin = new Thickness(24) };
            panel.Children.Add(new TextBlock { Text = Lang.T("Dein neues Intro wird gebaut", "Building your new intro"), FontSize = 22, FontWeight = FontWeights.Bold, Foreground = Brushes.White });
            panel.Children.Add(new TextBlock
            {
                Text = Lang.T("Einmalig, aus den Filmen deines Spiels. Dafür werden rund 140 MB Werkzeuge geladen. Je nach PC dauert das einige Minuten oder länger. Gespielt werden kann, sobald es fertig ist.",
                    "Once only, from the films of your game. About 140 MB of tools are downloaded for it. Depending on the PC this takes a few minutes or longer. You can play as soon as it is done."),
                TextWrapping = TextWrapping.Wrap, Foreground = Brushes.LightGray, Margin = new Thickness(0, 8, 0, 0)
            });
            panel.Children.Add(step);
            panel.Children.Add(bar);
            panel.Children.Add(button);
            Content = panel;
            button.Click += (s, e) => { if (running) Close(); else Start(); };
            Loaded += (s, e) => Start();
            Closed += (s, e) => cancel.Cancel();
        }

        void Show(double done, string de, string en) => Dispatcher.BeginInvoke(new Action(() => { bar.Value = done; step.Text = Lang.T(de, en); }));

        async void Start()
        {
            running = true;
            button.Content = Lang.T("Abbrechen, später weitermachen", "Cancel and continue later");
            var token = cancel.Token;
            try
            {
                await System.Threading.Tasks.Task.Run(() => Work(token));
                running = false;
                Close();
            }
            catch (OperationCanceledException) { }
            catch (Exception x)
            {
                Log.Write("Intro: " + x);
                running = false;
                step.Text = Lang.T("Das hat nicht geklappt: ", "That did not work: ") + x.Message;
                button.Content = Lang.T("Nochmal versuchen", "Try again");
            }
        }

        void Work(CancellationToken token)
        {
            string tools = Path.Combine(introDir, "tools");
            Directory.CreateDirectory(tools);
            var root = new DriveInfo(Path.GetPathRoot(Path.GetFullPath(introDir)));
            if (root.AvailableFreeSpace < 1L << 30)
                throw new IOException(Lang.T("Es sind weniger als 1 GB auf der Festplatte frei.", "Less than 1 GB is free on the disk."));
            string ffmpeg = Tool(tools, "ffmpeg", FfmpegUrl, FfmpegHash, "ffmpeg.exe", 0, token);
            string upscaler = Tool(tools, "upscaler", UpscalerUrl, UpscalerHash, "realesrgan-ncnn-vulkan.exe", 0.05, token);
            var builder = new IntroBuilder(gameDir, introDir)
            {
                Ffmpeg = ffmpeg,
                Upscaler = upscaler,
                TitleVideo = Extract(tools, "title.webm", Lang.English ? "title-en.webm" : "title-de.webm"),
                FontFile = Extract(tools, "font.ttf", "intro-font.ttf"),
                Music = Extract(tools, "music.mp3", "Feld.mp3"),
                Progress = (done, de, en) => Show(0.1 + 0.9 * done, de, en),
                Note = Log.Write
            };
            builder.Build(token);
            try { Directory.Delete(tools, true); }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            Log.Write("Intro gebaut");
        }

        static string Extract(string dir, string name, string resource)
        {
            string file = Path.Combine(dir, name);
            using (var from = typeof(IntroSetup).Assembly.GetManifestResourceStream(resource))
            using (var to = File.Create(file)) from.CopyTo(to);
            return file;
        }

        /// <summary>Downloads a zip, checks it and unpacks it once. Returns the path of its exe.</summary>
        string Tool(string tools, string name, string url, string hash, string exe, double at, CancellationToken token)
        {
            string dir = Path.Combine(tools, name), marker = dir + ".ok", zip = dir + ".zip";
            if (!File.Exists(marker))
            {
                if (!File.Exists(zip) || !Updater.Matches(zip, hash))
                {
                    ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
                    using (var web = new WebClient())
                    using (token.Register(web.CancelAsync))
                    {
                        web.Headers.Add("User-Agent", "FCLauncher");
                        web.DownloadProgressChanged += (s, e) => Show(at + 0.05 * e.ProgressPercentage / 100,
                            $"Werkzeug wird geladen: {e.BytesReceived >> 20} MB ...", $"Downloading a tool: {e.BytesReceived >> 20} MB ...");
                        try { web.DownloadFileTaskAsync(new Uri(url), zip).GetAwaiter().GetResult(); }
                        catch (WebException) { token.ThrowIfCancellationRequested(); throw; }
                    }
                    if (!Updater.Matches(zip, hash))
                    {
                        File.Delete(zip);
                        throw new IOException(Lang.T("Ein Download war beschädigt und wurde gelöscht.", "A download was damaged and has been deleted."));
                    }
                }
                token.ThrowIfCancellationRequested();
                Show(at + 0.05, "Werkzeug wird entpackt ...", "Unpacking a tool ...");
                if (Directory.Exists(dir)) Directory.Delete(dir, true);
                ZipFile.ExtractToDirectory(zip, dir);
                File.WriteAllText(marker, "");
                File.Delete(zip);
            }
            var found = Directory.GetFiles(dir, exe, SearchOption.AllDirectories);
            if (found.Length == 0) { File.Delete(marker); throw new IOException(exe + " fehlt"); }
            return found[0];
        }
    }
}
