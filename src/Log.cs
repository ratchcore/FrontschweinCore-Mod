using System;
using System.IO;
using System.Linq;
using System.Text;

namespace FCLauncher
{
    /// <summary>The folder "Protokolle" next to the launcher: its own log and the logs of the last games. Nothing is sent anywhere.</summary>
    static class Log
    {
        public const int Keep = 10;     // games
        public static string Dir = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Protokolle");
        static string Own => Path.Combine(Dir, "FCLauncher.log");

        /// <summary>A log that cannot be written must never stop the launcher.</summary>
        static void Try(Action a) { try { a(); } catch (IOException) { } catch (UnauthorizedAccessException) { } }

        public static void Write(string text) => Try(() =>
        {
            Directory.CreateDirectory(Dir);
            if (File.Exists(Own) && new FileInfo(Own).Length > 500000)
            {
                File.Delete(Own + ".alt"); File.Move(Own, Own + ".alt");
            }
            File.AppendAllText(Own, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss  ") + text + Environment.NewLine, Encoding.UTF8);
        });

        /// <summary>Before a new game: puts the logs of the last one aside, named after the time of their last line.</summary>
        public static void Collect(string gameDir)
        {
            foreach (var name in new[] { "FrontschweinCore", "HogsFix" })
            {
                Try(() =>
                {
                    string from = Path.Combine(gameDir, name + ".log");
                    if (!File.Exists(from)) return;
                    Directory.CreateDirectory(Dir);
                    string to = Path.Combine(Dir, name + "-" + File.GetLastWriteTime(from).ToString("yyyy-MM-dd-HHmmss") + ".log");
                    File.Copy(from, to, true); File.Delete(from);
                });
                Try(() =>
                {
                    if (!Directory.Exists(Dir)) return;
                    foreach (var old in Directory.GetFiles(Dir, name + "-????-??-??-??????.log").OrderByDescending(f => f, StringComparer.Ordinal).Skip(Keep)) File.Delete(old);
                });
            }
        }
    }
}
