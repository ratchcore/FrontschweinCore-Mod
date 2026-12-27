using System;
using System.Globalization;
using System.IO;
using System.Text;

namespace FCLauncher
{
    /// <summary>
    /// German or English. Both texts stand next to each other where they are used. The choice is kept in sprache.txt, which
    /// the setup writes too; without it, Windows' language decides.
    /// </summary>
    public static class Lang
    {
        public static bool English;
        public static string T(string de, string en) => English ? en : de;
        public static string Code => English ? "en" : "de";

        public static string File => Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FrontschweinCore", "sprache.txt");

        public static bool IsEnglish(string file, CultureInfo windows)
        {
            try
            {
                if (System.IO.File.Exists(file))
                {
                    string saved = System.IO.File.ReadAllText(file, Encoding.UTF8).Trim().ToLowerInvariant();
                    if (saved == "de" || saved == "en") return saved == "en";
                }
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            return windows.TwoLetterISOLanguageName != "de";
        }

        public static void Save()
        {
            Directory.CreateDirectory(Path.GetDirectoryName(File));
            System.IO.File.WriteAllText(File, Code);
        }
    }
}
