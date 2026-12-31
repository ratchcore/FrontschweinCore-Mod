using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace FCLauncher
{
    /// <summary>
    /// Makes the new intro from the player's own game: the two intro films are upscaled, framed, subtitled and given our
    /// title and music. Nothing of the original game comes with the launcher. Every finished step stays on disk, so a
    /// cancelled or failed build goes on where it stopped.
    /// </summary>
    public sealed class IntroBuilder
    {
        const int Fps = 25, TitleFrames = 250, ChunkFrames = 250;
        // The German films; other language versions speak other words at other times and get no subtitles
        const long GermanSize1 = 15828064, GermanSize2 = 11102244;

        readonly string gameDir, introDir, work;
        public string Ffmpeg;       // ffmpeg.exe
        public string Upscaler;     // realesrgan-ncnn-vulkan.exe, or null: plain upscaling
        public string TitleVideo, FontFile, Music;
        public bool English;
        public Action<double, string, string> Progress = (done, de, en) => { };
        public Action<string> Note = s => { };

        public IntroBuilder(string gameDir, string introDir)
        {
            this.gameDir = gameDir;
            this.introDir = introDir;
            work = Path.Combine(introDir, "work");
        }

        public static string Film(string gameDir, int n) => Path.Combine(gameDir, "Language", "Streams", "FMV 0" + n + ".bik");

        /// <summary>The logo films before the intro; its name sorts before the intro's, which is the order they play in.</summary>
        public const string LogoVideo = "00-logos.mp4";

        static string Logo(string gameDir, string name) => Path.Combine(gameDir, "Language", "Streams", name + ".bik");

        static bool HasLogoFilms(string gameDir) => File.Exists(Logo(gameDir, "Sheff")) && File.Exists(Logo(gameDir, "InfoLogo"));

        static bool HasIntro(string introDir) => Directory.Exists(introDir)
            && Directory.GetFiles(introDir, "*.mp4").Any(f => !string.Equals(Path.GetFileName(f), LogoVideo, StringComparison.OrdinalIgnoreCase));

        /// <summary>The finished videos lie in the folder. Half-made ones stay in work\ and do not count.</summary>
        public static bool Done(string introDir, string gameDir) =>
            HasIntro(introDir) && (File.Exists(Path.Combine(introDir, LogoVideo)) || !HasLogoFilms(gameDir));

        public static bool CanBuild(string gameDir) => File.Exists(Film(gameDir, 1)) && File.Exists(Film(gameDir, 2));

        public void Build(CancellationToken cancel)
        {
            Directory.CreateDirectory(work);
            if (HasLogoFilms(gameDir) && !File.Exists(Path.Combine(introDir, LogoVideo))) Logos(cancel);
            if (!HasIntro(introDir)) Intro(cancel);
            try { Directory.Delete(work, true); }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            Progress(1, "Fertig.", "Done.");
        }

        /// <summary>
        /// What the game shows before the intro, in its own order: the two Infogrames films and the "Bruno Bonnell
        /// presents" board. The logos stay as they are: only sharper, and their plain background carried out to the
        /// sides of a wide screen.
        /// </summary>
        void Logos(CancellationToken cancel)
        {
            Progress(0, "Logos werden verbessert ...", "Improving the logos ...");
            var args = new StringBuilder("-y ");
            var graph = new StringBuilder();
            var joined = new StringBuilder();
            const double Lead = 0.5;        // black while the player's window opens, so that no film loses its start
            int k = 0, inputs = 0;
            foreach (var name in new[] { "InfoLogo", "Sheff" })
            {
                string dir = "l" + k, full = Path.Combine(work, dir);
                File.Copy(Logo(gameDir, name), Path.Combine(work, dir + ".bik"), true);
                Reset(full);
                Run(Ffmpeg, $"-y -i {dir}.bik -an -start_number 0 {dir}/%05d.png", cancel);
                int n = Directory.GetFiles(full, "*.png").Length;
                if (n == 0) throw new IOException(name + ".bik: no pictures");
                double seconds = n / (double)Fps, lead = k == 0 ? Lead : 0;
                args.Append($"-framerate 25 -start_number 0 -i {Upscale(dir, cancel)} -i {dir}.bik ");
                graph.Append($"[{inputs}:v]scale=1456:1092:flags=lanczos,crop=1440:1080,pad=1920:1080:240:0,format=yuv444p,"
                    + $"fillborders=left=240:right=240:mode=smear,fade=t=in:st=0:d=0.25,fade=t=out:st={N(seconds - 0.3)}:d=0.3,"
                    + $"tpad=start_duration={N(lead)},setsar=1[v{k}];"
                    + $"[{inputs + 1}:a]aresample=48000,aformat=channel_layouts=stereo,apad,atrim=0:{N(seconds)},afade=t=out:st={N(seconds - 0.3)}:d=0.3,"
                    + $"adelay={(int)(lead * 1000)}:all=1[a{k}];");
                joined.Append($"[v{k}][a{k}]");
                inputs += 2;
                k++;
            }
            string board = Path.Combine(gameDir, "Language", "Tims", "title", "Bruno1.BMP");
            if (File.Exists(board))
            {
                File.Copy(board, Path.Combine(work, "board.bmp"), true);
                args.Append("-loop 1 -framerate 25 -t 3 -i board.bmp ");
                graph.Append($"[{inputs}:v]scale=1440:1080:flags=lanczos,pad=1920:1080:240:0:black,format=yuv444p,"
                    + $"fade=t=in:st=0:d=0.4,fade=t=out:st=2.5:d=0.5,setsar=1[v{k}];anullsrc=r=48000:cl=stereo,atrim=0:3[a{k}];");
                joined.Append($"[v{k}][a{k}]");
                k++;
            }
            graph.Append(joined + $"concat=n={k}:v=1:a=1[v][s];[s]loudnorm=I=-15:TP=-1.5,aresample=48000[a]");
            Run(Ffmpeg, args + $"-filter_complex \"{graph}\" -map \"[v]\" -map \"[a]\" -c:v libx264 -preset medium -crf 19 -pix_fmt yuv420p -r 25 -c:a aac -b:a 192k -movflags +faststart logos.mp4", cancel);
            Finish("logos.mp4", LogoVideo);
        }

        void Finish(string made, string name)
        {
            string target = Path.Combine(introDir, name);
            if (File.Exists(target)) File.Delete(target);
            File.Move(Path.Combine(work, made), target);
        }

        void Intro(CancellationToken cancel)
        {
            File.Copy(TitleVideo, Path.Combine(work, "title.webm"), true);
            Directory.CreateDirectory(Path.Combine(work, "fonts"));
            File.Copy(FontFile, Path.Combine(work, "fonts", "Barlow-SemiBold.ttf"), true);
            File.Copy(Music, Path.Combine(work, "music.mp3"), true);
            File.Copy(Film(gameDir, 1), Path.Combine(work, "fmv1.bik"), true);
            File.Copy(Film(gameDir, 2), Path.Combine(work, "fmv2.bik"), true);
            bool german = new FileInfo(Film(gameDir, 1)).Length == GermanSize1 && new FileInfo(Film(gameDir, 2)).Length == GermanSize2;

            Progress(0, "Filme werden gelesen ...", "Reading the films ...");
            int frames1 = Extract(1, cancel), frames2 = Extract(2, cancel);

            var parts = new List<string> { TitleSegment(cancel) };
            var chunks = new List<(int film, int first, int count, int total, int start)>();
            foreach (var (film, begin, total) in new[] { (1, Math.Min(TitleFrames, frames1), frames1), (2, 0, frames2) })
                for (int first = begin; first < total; first += ChunkFrames)
                    chunks.Add((film, first, Math.Min(ChunkFrames, total - first), total, begin));
            for (int i = 0; i < chunks.Count; i++)
            {
                Progress(0.08 + 0.85 * i / chunks.Count, $"Bilder werden verbessert ({i + 1} von {chunks.Count}) ...",
                    $"Improving the pictures ({i + 1} of {chunks.Count}) ...");
                var c = chunks[i];
                parts.Add(Segment(c.film, c.first, c.count, c.start, c.total, german, cancel));
            }

            Progress(0.94, "Ton wird gemischt ...", "Mixing the sound ...");
            Mix(frames1, frames2, cancel);
            Progress(0.98, "Video wird zusammengesetzt ...", "Putting the video together ...");
            File.WriteAllLines(Path.Combine(work, "parts.txt"), parts.Select(p => "file '" + p + "'").ToArray());
            Run(Ffmpeg, "-y -f concat -safe 0 -i parts.txt -i sound.m4a -map 0:v -map 1:a -c copy -movflags +faststart done.mp4", cancel);
            Finish("done.mp4", "intro.mp4");
        }

        /// <summary>All pictures of one film as PNG. Returns how many.</summary>
        int Extract(int film, CancellationToken cancel)
        {
            string dir = "f" + film, full = Path.Combine(work, dir), marker = Path.Combine(work, dir + ".ok");
            if (!File.Exists(marker))
            {
                Directory.CreateDirectory(full);
                Run(Ffmpeg, $"-y -i fmv{film}.bik -an -start_number 0 {dir}/%05d.png", cancel);
                File.WriteAllText(marker, "");
            }
            int n = Directory.GetFiles(full, "*.png").Length;
            if (n == 0) throw new IOException("FMV 0" + film + ".bik: no pictures");
            return n;
        }

        static string Frame(int i) => i.ToString("00000") + ".png";

        /// <summary>Four times the size, with the upscaler if it works on this PC, else plainly.</summary>
        string Upscale(string input, CancellationToken cancel)
        {
            string output = input + "-big";
            Reset(Path.Combine(work, output));
            if (Upscaler != null)
            {
                try
                {
                    Run(Upscaler, $"-i {input} -o {output} -n realesr-animevideov3 -s 4 -f jpg", cancel);
                    if (Directory.GetFiles(Path.Combine(work, output)).Length == Directory.GetFiles(Path.Combine(work, input)).Length)
                        return output + "/%05d.jpg";
                    Note("Intro: Hochrechner ohne Ergebnis, einfache Vergroesserung");
                }
                catch (IOException x) { Note("Intro: Hochrechner geht hier nicht (" + x.Message + "), einfache Vergroesserung"); }
                Upscaler = null;
                Reset(Path.Combine(work, output));
            }
            Run(Ffmpeg, $"-y -start_number 0 -i {input}/%05d.png -vf scale=1280:960:flags=lanczos,unsharp=5:5:0.7 -q:v 2 -start_number 0 {output}/%05d.jpg", cancel);
            return output + "/%05d.jpg";
        }

        static void Reset(string dir)
        {
            if (Directory.Exists(dir)) Directory.Delete(dir, true);
            Directory.CreateDirectory(dir);
        }

        const string Encode = "-c:v libx264 -preset medium -crf 20 -pix_fmt yuv420p -r 25 -an";

        /// <summary>The ten seconds with our title over three darkened pictures of the first film.</summary>
        string TitleSegment(CancellationToken cancel)
        {
            const string name = "title.mp4";
            if (File.Exists(Path.Combine(work, name))) return name;
            Progress(0.04, "Titel wird gebaut ...", "Building the title ...");
            Reset(Path.Combine(work, "stills"));
            int i = 0;
            foreach (int at in new[] { 575, 1525, 1325 })      // 23 s, 61 s, 53 s
            {
                string source = Path.Combine(work, "f1", Frame(at));
                if (!File.Exists(source)) source = Path.Combine(work, "f1", Frame(0));
                File.Copy(source, Path.Combine(work, "stills", Frame(i++)), true);
            }
            string big = Upscale("stills", cancel).Replace("/%05d.jpg", "");
            var args = new StringBuilder("-y -f lavfi -i color=c=0x090a08:s=1920x1080:r=25:d=10 ");
            for (int k = 0; k < 3; k++) args.Append($"-i {big}/{k:00000}.jpg ");
            args.Append("-c:v libvpx-vp9 -i title.webm ");
            var graph = new StringBuilder();
            var spans = new[] { (start: 75, length: 60), (start: 135, length: 55), (start: 190, length: 60) };
            for (int k = 0; k < 3; k++)
            {
                double seconds = spans[k].length / (double)Fps;
                graph.Append($"[{k + 1}:v]scale=2880:2160,zoompan=z='1.05+0.002*on':x='(iw-iw/zoom)/2':y='(ih-ih/zoom)/3':d={spans[k].length}:s=1920x1440:fps=25,"
                    + $"crop=1920:1080,hue=s=0.35,format=rgb24,lutrgb=r=val*0.45:g=val*0.45:b=val*0.45,fade=t=in:st=0:d=0.5,trim=duration={N(seconds)},"
                    + $"setpts=PTS-STARTPTS+{N(spans[k].start / (double)Fps)}/TB[s{k}];");
            }
            graph.Append("[0:v][s0]overlay=eof_action=pass[a];[a][s1]overlay=eof_action=pass[b];[b][s2]overlay=eof_action=pass[c];"
                + "[c][4:v]overlay=format=auto,vignette=angle=PI/5,fade=t=out:st=9.6:d=0.4,format=yuv420p[v]");
            Run(Ffmpeg, args + $"-filter_complex \"{graph}\" -map \"[v]\" -frames:v {TitleFrames} {Encode} new-{name}", cancel);
            File.Move(Path.Combine(work, "new-" + name), Path.Combine(work, name));
            return name;
        }

        /// <summary>Up to ten seconds of one film.</summary>
        string Segment(int film, int first, int count, int start, int total, bool german, CancellationToken cancel)
        {
            string name = $"s{film}-{first:00000}.mp4";
            if (File.Exists(Path.Combine(work, name))) return name;
            Reset(Path.Combine(work, "chunk"));
            for (int i = 0; i < count; i++)
                File.Copy(Path.Combine(work, "f" + film, Frame(first + i)), Path.Combine(work, "chunk", Frame(i)), true);
            string frames = Upscale("chunk", cancel);

            string graph = "[0:v]scale=1440:1080:flags=lanczos,eq=contrast=1.06,format=rgb24,split[a][b];"
                + "[b]scale=160:120,crop=160:90:0:15,gblur=sigma=5,scale=1920:1080:flags=bilinear,format=rgb24,lutrgb=r=val*0.35:g=val*0.35:b=val*0.35[bg];"
                + "[bg][a]overlay=240:0:format=rgb,vignette=angle=PI/5";
            if (first == start) graph += ",fade=t=in:st=0:d=0.3";
            if (first + count == total) graph += $",fade=t=out:st={N((count - (film == 2 ? Fps : 10)) / (double)Fps)}:d={N(film == 2 ? 1 : 0.4)}";
            if (german)
            {
                File.WriteAllText(Path.Combine(work, "sub.ass"), Subtitles(film), new UTF8Encoding(false));
                graph += $",setpts=PTS+{N(first / (double)Fps)}/TB,ass=sub.ass:fontsdir=fonts,setpts=PTS-STARTPTS";
            }
            Run(Ffmpeg, $"-y -framerate 25 -start_number 0 -i {frames} -filter_complex \"{graph},format=yuv420p[v]\" -map \"[v]\" -frames:v {count} {Encode} new-{name}", cancel);
            File.Move(Path.Combine(work, "new-" + name), Path.Combine(work, name));
            return name;
        }

        /// <summary>The films' own sound, cleaned up, with our music ducked under it.</summary>
        void Mix(int frames1, int frames2, CancellationToken cancel)
        {
            long n1 = frames1 * 44100L / Fps, n2 = frames2 * 44100L / Fps;
            double length = (frames1 + frames2) / (double)Fps;
            string graph = $"[0:a]aresample=44100,apad,atrim=end_sample={n1}[x];[1:a]aresample=44100,apad,atrim=end_sample={n2}[y];"
                + "[x][y]concat=n=2:v=0:a=1,highpass=f=75,equalizer=f=220:t=q:w=1:g=1.5,equalizer=f=3200:t=q:w=1:g=2.5,"
                + "acompressor=threshold=-20dB:ratio=2.5:attack=8:release=150:makeup=2,asplit[v][key];"
                + $"[2:a]aresample=44100,aformat=channel_layouts=stereo,atrim=0:{N(length)},volume='if(lt(t,3),0.45,if(lt(t,10),0.75,0.28))':eval=frame,afade=t=in:d=1.5[m];"
                + "[m][key]sidechaincompress=threshold=0.04:ratio=5:attack=20:release=350[md];"
                + "aevalsrc='0.9*sin(2*PI*(55*t-18*t*t))*exp(-4*t)':d=1.2:s=44100,adelay=3040|3040,aformat=channel_layouts=stereo[boom];"
                + $"[v][md][boom]amix=inputs=3:normalize=0:duration=longest,atrim=0:{N(length)},loudnorm=I=-15:TP=-1.5:LRA=9,afade=t=out:st={N(length - 1)}:d=0.9,aresample=48000[o]";
            Run(Ffmpeg, $"-y -i fmv1.bik -i fmv2.bik -stream_loop -1 -i music.mp3 -filter_complex \"{graph}\" -map \"[o]\" -c:a aac -b:a 192k sound.m4a", cancel);
        }

        static string N(double d) => d.ToString("0.###", CultureInfo.InvariantCulture);

        public static string Subtitles(int film)
        {
            (double, double, string)[] lines = film == 1 ? new[]
            {
                (10.6, 13.6, "Noch nie habe ich einen so traurigen Haufen gesehen."), (13.8, 18.2, "Ihr seid nur aus einem Grund hier, und dieser Grund ist der Krieg."),
                (18.4, 21.8, "Ich sag’s euch: der Krieg!"), (22.3, 24.3, "Habe ich was im Gesicht, Rekrut?"), (24.4, 27.0, "Dann schauen Sie nicht so, da kriegt man ja Albträume."),
                (27.1, 27.8, "Licht!"), (28.9, 32.8, "Saustralasien, eine Inselgruppe im Südpigzifik."), (33.0, 37.0, "Unsere Aufklärungseinheiten berichten von großen Schweinefraßvorkommen."),
                (38.2, 39.4, "Schnauze!"), (39.5, 42.3, "Schweinefraß ist das Herzblut jeder Nation."), (42.5, 45.0, "Wer den Schweinefraß hat, hat die Macht."),
                (45.1, 46.5, "Und dafür kämpfen wir."), (46.7, 49.4, "Was genau bedeutet das für uns?"), (49.5, 50.5, "Exakt!"),
                (50.6, 54.4, "Und als Soldaten müssen wir in die Schlacht ziehen, vernichten,"), (54.6, 59.0, "mit MGs, mit Bomben, Messern, mit unseren bloßen Händen."),
                (62.9, 66.0, "Aber bevor der Spaß so richtig losgeht,"), (66.1, 71.0, "erst mal noch ein paar lehrreiche Kurzfilme über alle Eventualitäten des Krieges."),
                (73.2, 74.5, "Film ab!")
            } : new[]
            {
                (7.1, 11.0, "Armeen marschieren auf, die Welt erzittert."), (11.4, 15.0, "Zu Lande, zu Wasser und in der Luft."), (15.3, 17.7, "Magere Zeiten brechen an."),
                (17.9, 20.0, "Während unsere Soldaten in die Schlacht ziehen,"), (20.0, 22.2, "geht es auch an der Heimatfront hoch her."),
                (22.4, 30.0, "Wir bauen große Bomben, Panzerknackerbomben und spezielle Bomben."), (30.1, 32.7, "Maßgeschneidert für jeden Einsatz."),
                (32.9, 34.4, "So ist’s recht."), (34.8, 37.5, "Und denkt dran, Jungs, der Krieg wird auch zu Hause geführt."),
                (37.6, 39.6, "Für Drückeberger ist kein Platz."), (40.1, 43.0, "Mit ein bisschen Glück ist Weihnachten schon alles vorbei.")
            };
            var s = new StringBuilder("[Script Info]\nScriptType: v4.00+\nPlayResX: 1920\nPlayResY: 1080\n\n[V4+ Styles]\n"
                + "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n"
                + "Style: D,Barlow SemiBold,61,&H00FFFFFF,&H00FFFFFF,&H00000000,&H00000000,0,0,0,0,100,100,0,0,1,4,0,2,60,60,50,1\n\n"
                + "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n");
            foreach (var (from, to, text) in lines) s.Append($"Dialogue: 0,{Time(from)},{Time(to)},D,,0,0,0,,{text}\n");
            return s.ToString();
        }

        static string Time(double s) => TimeSpan.FromMilliseconds(Math.Round(s * 1000)).ToString(@"h\:mm\:ss\.ff", CultureInfo.InvariantCulture);

        /// <summary>Runs a tool in the work folder, without a window. Throws IOException if it fails.</summary>
        void Run(string exe, string args, CancellationToken cancel)
        {
            cancel.ThrowIfCancellationRequested();
            var start = new ProcessStartInfo(exe, args) { WorkingDirectory = work, UseShellExecute = false, CreateNoWindow = true, RedirectStandardError = true };
            using (var p = Process.Start(start))
            {
                var tail = new Queue<string>();
                p.ErrorDataReceived += (s, e) => { if (e.Data == null) return; lock (tail) { tail.Enqueue(e.Data); if (tail.Count > 6) tail.Dequeue(); } };
                p.BeginErrorReadLine();
                try { p.PriorityClass = ProcessPriorityClass.BelowNormal; }
                catch (InvalidOperationException) { }
                catch (System.ComponentModel.Win32Exception) { }
                while (!p.WaitForExit(200))
                    if (cancel.IsCancellationRequested)
                    {
                        try { p.Kill(); p.WaitForExit(3000); }
                        catch (InvalidOperationException) { }
                        catch (System.ComponentModel.Win32Exception) { }
                        cancel.ThrowIfCancellationRequested();
                    }
                p.WaitForExit();
                if (p.ExitCode != 0)
                    lock (tail) throw new IOException(Path.GetFileName(exe) + " " + p.ExitCode + ": " + string.Join(" | ", tail.ToArray()));
            }
        }
    }
}
