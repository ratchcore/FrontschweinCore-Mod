using System;
using System.Collections.Generic;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

namespace FCLauncher
{
    /// <summary>
    /// Plays the new intro full screen before the game starts: Intro\*.mp4 next to the launcher, in name order.
    /// The videos hold pictures of the original game, so they are never part of the launcher or a release: they are made
    /// on the player's PC (IntroSetup).
    /// </summary>
    sealed class IntroWindow : Window
    {
        readonly Queue<string> files;
        readonly MediaElement video = new MediaElement { LoadedBehavior = MediaState.Manual, Stretch = Stretch.Uniform };
        readonly DispatcherFrame playing = new DispatcherFrame();
        bool shown;

        IntroWindow(IEnumerable<string> list)
        {
            files = new Queue<string>(list);
            WindowStyle = WindowStyle.None;
            ResizeMode = ResizeMode.NoResize;
            // The game opens on the main monitor, wherever the launcher is: (0, 0) lies on it, and maximising
            // only once the window is there fills that monitor
            WindowStartupLocation = WindowStartupLocation.Manual;
            Left = Top = 0;
            Width = Height = 100;
            SourceInitialized += (s, e) => WindowState = WindowState.Maximized;
            Background = Brushes.Black;
            Cursor = Cursors.None;
            ShowInTaskbar = false;
            Content = video;
            video.MediaOpened += (s, e) => shown = true;
            video.MediaEnded += (s, e) => Next();
            video.MediaFailed += (s, e) => { Log.Write("Intro: " + e.ErrorException?.Message); Over(); };
            KeyDown += (s, e) => Skip();
            MouseDown += (s, e) => Skip();
            Loaded += (s, e) => { Activate(); Next(); };
            Closed += (s, e) => { video.Close(); playing.Continue = false; };
        }

        void Next()
        {
            if (files.Count == 0) { Over(); return; }
            video.Source = new Uri(files.Dequeue());
            video.Play();
        }

        /// <summary>The video is over, the window stays: black until the game is on screen.</summary>
        void Over()
        {
            video.Close();
            Content = null;
            playing.Continue = false;
        }

        // a key or click skips the video; one more closes the black window, should the game never come
        void Skip() { if (playing.Continue) Over(); else Close(); }

        public static string Folder => Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Intro");

        /// <summary>
        /// Plays the intro and returns its window, black by then, if it was on screen (to the end or skipped). Null if
        /// there is none or it cannot be played. The caller starts the game and hands the window to HoldUntil.
        /// </summary>
        public static IntroWindow Play(Window owner)
        {
            var dir = Folder;
            if (!Directory.Exists(dir)) return null;
            var list = Directory.GetFiles(dir, "*.mp4");
            if (list.Length == 0) return null;
            Array.Sort(list, StringComparer.OrdinalIgnoreCase);
            var window = new IntroWindow(list) { Owner = owner };
            owner.IsEnabled = false;
            window.Show();
            Dispatcher.PushFrame(window.playing);
            owner.IsEnabled = true;
            if (window.shown) return window;
            window.Close();
            return null;
        }

        /// <summary>
        /// Keeps the screen black while the game starts, so that neither the desktop nor the game's small first window
        /// shows between intro and logos. Closes once gameReady has held for one second, at the latest after 25.
        /// With cover it lies above all windows and the taskbar; only for a borderless game, an exclusive full screen
        /// would be disturbed by that.
        /// </summary>
        public void HoldUntil(Func<bool> gameReady, bool cover)
        {
            Topmost = cover;
            var began = DateTime.UtcNow;
            int seen = 0;
            var timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(200) };
            timer.Tick += (s, e) =>
            {
                seen = gameReady() ? seen + 1 : 0;
                if (seen >= 5 || (DateTime.UtcNow - began).TotalSeconds > 25) Close();
            };
            Closed += (s, e) => timer.Stop();
            timer.Start();
        }
    }
}
