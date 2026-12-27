using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;

namespace FCLauncher
{
    [DataContract] public sealed class ReleaseAsset
    {
        [DataMember(Name = "name")] public string Name { get; set; }
        [DataMember(Name = "browser_download_url")] public string Url { get; set; }
        [DataMember(Name = "digest")] public string Digest { get; set; }   // "sha256:...", computed by GitHub
    }

    [DataContract] public sealed class Release
    {
        [DataMember(Name = "tag_name")] public string Tag { get; set; }
        [DataMember(Name = "body")] public string Notes { get; set; }
        [DataMember(Name = "assets")] public ReleaseAsset[] Assets { get; set; }
    }

    public sealed class Update
    {
        public Version Version;
        public string Notes, Url, Sha256;
    }

    /// <summary>
    /// Looks for a newer release of this project on GitHub and installs it. Only a setup file from this repository whose
    /// SHA-256 matches the one GitHub lists for it is ever started. Nothing about the computer or the player is sent.
    /// </summary>
    public static class Updater
    {
        public const string Repo = "ViceCraftStudios/FrontschweinCore-Mod";
        public const string Asset = "FrontschweinCore-Setup.exe";
        static readonly string Api = "https://api.github.com/repos/" + Repo + "/releases/latest";
        static readonly string Downloads = "https://github.com/" + Repo + "/releases/download/";

        /// <summary>The update a release offers over the installed version, or null.</summary>
        public static Update Pick(Release r, Version installed)
        {
            if (r?.Tag == null || r.Assets == null) return null;
            if (!Version.TryParse(r.Tag.TrimStart('v', 'V'), out var v) || v.Build < 0) return null;
            if (v <= new Version(installed.Major, installed.Minor, Math.Max(installed.Build, 0))) return null;
            var a = r.Assets.FirstOrDefault(x => x.Name == Asset);
            if (a?.Url == null || !a.Url.StartsWith(Downloads, StringComparison.Ordinal)) return null;
            if (a.Digest == null || !a.Digest.StartsWith("sha256:", StringComparison.Ordinal) || a.Digest.Length != 71) return null;
            return new Update { Version = v, Notes = r.Notes ?? "", Url = a.Url, Sha256 = a.Digest.Substring(7).ToLowerInvariant() };
        }

        public static Release Parse(Stream json) => (Release)new DataContractJsonSerializer(typeof(Release)).ReadObject(json);

        static WebClient Client()
        {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
            var c = new WebClient { Encoding = Encoding.UTF8 };
            c.Headers.Add("User-Agent", "FCLauncher");
            return c;
        }

        /// <summary>Null if there is nothing newer. Throws WebException if GitHub cannot be reached.</summary>
        public static async Task<Update> Check(Version installed)
        {
            using (var c = Client())
            using (var s = new MemoryStream(await c.DownloadDataTaskAsync(Api)))
                return Pick(Parse(s), installed);
        }

        public static bool Matches(string file, string sha256)
        {
            using (var s = File.OpenRead(file))
            using (var sha = SHA256.Create())
                return string.Concat(sha.ComputeHash(s).Select(b => b.ToString("x2"))) == sha256;
        }

        /// <summary>Downloads and checks the setup. Returns its path.</summary>
        public static async Task<string> Download(Update u)
        {
            string dir = Path.Combine(Path.GetTempPath(), "FrontschweinCore-Update");
            Directory.CreateDirectory(dir);
            string file = Path.Combine(dir, "FrontschweinCore-Setup-" + u.Version + ".exe");
            using (var c = Client()) await c.DownloadFileTaskAsync(u.Url, file);
            if (!Matches(file, u.Sha256))
            {
                File.Delete(file);
                throw new IOException(Lang.T("Die heruntergeladene Datei stimmt nicht mit der Prüfsumme von GitHub überein. Sie wurde gelöscht.",
                    "The downloaded file does not match GitHub's checksum. It has been deleted."));
            }
            return file;
        }

        /// <summary>Starts the setup, which replaces the launcher once it has closed, then starts it again.</summary>
        public static void Install(string setup, string launcherDir)
        {
            string root = Path.GetDirectoryName(launcherDir.TrimEnd('\\', '/'));
            // NSIS wants /D= last and without quotes
            using (Process.Start(new ProcessStartInfo(setup, "/S /UPDATE /D=" + root) { UseShellExecute = false })) { }
        }
    }
}
