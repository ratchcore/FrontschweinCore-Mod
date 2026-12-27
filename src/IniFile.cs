using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace FCLauncher
{
    /// <summary>Changes single values of an INI file. Comments, order, line ends and all other bytes stay as they are.</summary>
    public sealed class IniFile
    {
        // Latin-1 maps every byte to one character and back, so text in any encoding survives a round trip.
        static readonly Encoding Bytes = Encoding.GetEncoding(28591);
        readonly string path;
        readonly List<string> lines = new List<string>();   // each line includes its line end

        public IniFile(string path)
        {
            this.path = path;
            string text = File.Exists(path) ? Bytes.GetString(File.ReadAllBytes(path)) : "";
            for (int start = 0; start < text.Length;)
            {
                int end = text.IndexOf('\n', start);
                end = end < 0 ? text.Length : end + 1;
                lines.Add(text.Substring(start, end - start));
                start = end;
            }
        }

        public string Get(string section, string key, string fallback)
        {
            int i = Find(section, key, out _);
            return i < 0 ? fallback : lines[i].Substring(lines[i].IndexOf('=') + 1).Trim();
        }

        public int GetInt(string section, string key, int fallback) =>
            int.TryParse(Get(section, key, ""), out int v) ? v : fallback;

        public void Set(string section, string key, string value)
        {
            int i = Find(section, key, out int insertAt);
            if (i >= 0)
            {
                string line = lines[i], body = line.TrimEnd('\r', '\n');
                lines[i] = body.Substring(0, body.IndexOf('=') + 1) + value + line.Substring(body.Length);
                return;
            }
            if (insertAt < 0)
            {
                EndLastLine(lines.Count);
                lines.Add("[" + section + "]\r\n");
                insertAt = lines.Count;
            }
            EndLastLine(insertAt);
            lines.Insert(insertAt, key + "=" + value + "\r\n");
        }

        /// <summary>Writes a temporary file first and then swaps it in, so a crash never leaves half a file behind.</summary>
        public void Save()
        {
            string tmp = path + ".fcl-tmp";
            File.WriteAllBytes(tmp, Bytes.GetBytes(string.Concat(lines)));
            if (File.Exists(path)) File.Replace(tmp, path, null);
            else File.Move(tmp, path);
        }

        void EndLastLine(int before)
        {
            if (before > 0 && !lines[before - 1].EndsWith("\n")) lines[before - 1] += "\r\n";
        }

        // insertAt: line after the section's last entry, or -1 if the section does not exist
        int Find(string section, string key, out int insertAt)
        {
            insertAt = -1;
            bool inside = false;
            for (int i = 0; i < lines.Count; i++)
            {
                string t = lines[i].Trim();
                if (t.StartsWith("["))
                {
                    inside = string.Equals(t, "[" + section + "]", StringComparison.OrdinalIgnoreCase);
                    if (inside) insertAt = i + 1;
                    continue;
                }
                if (!inside || t.Length == 0 || t[0] == ';' || t[0] == '#') continue;
                insertAt = i + 1;
                int eq = t.IndexOf('=');
                if (eq > 0 && string.Equals(t.Substring(0, eq).Trim(), key, StringComparison.OrdinalIgnoreCase)) return i;
            }
            return -1;
        }
    }
}
