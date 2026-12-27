using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace FCLauncher
{
    public struct Resolution : IEquatable<Resolution>
    {
        public int Width, Height;
        public Resolution(int w, int h) { Width = w; Height = h; }
        public bool Equals(Resolution o) => Width == o.Width && Height == o.Height;
        public override bool Equals(object o) => o is Resolution r && Equals(r);
        public override int GetHashCode() => Width * 65537 ^ Height;
        public override string ToString()
        {
            if (Width == 2560 && Height == 1440) return "2560 x 1440  (WQHD)";
            double r = (double)Width / Height;
            foreach (var (name, value) in new[] { ("4:3", 4 / 3.0), ("5:4", 1.25), ("16:9", 16 / 9.0), ("16:10", 1.6), ("3:2", 1.5) })
                if (Math.Abs(r - value) < 0.012) return Width + " x " + Height + "  (" + name + ")";
            return Width + " x " + Height;
        }
    }

    /// <summary>What the game's own start dialog asks for. The game keeps it as text in launch.bin: "d0 x1920 y1080 l0 ".</summary>
    public sealed class StartOptions
    {
        public const int MaxSize = 2048;    // limit of Windows' Direct3D 7 for 3D rendering
        public Resolution Resolution = new Resolution(640, 480);
        public int Detail;                  // 0 high, 1 medium, 2 low

        public static StartOptions Read(string file)
        {
            var o = new StartOptions();
            if (!File.Exists(file)) return o;
            foreach (var word in File.ReadAllText(file, Encoding.ASCII).Split(new[] { ' ', '\r', '\n', '\0' }, StringSplitOptions.RemoveEmptyEntries))
            {
                if (!int.TryParse(word.Substring(1), out int v)) continue;
                if (word[0] == 'x') o.Resolution.Width = v;
                else if (word[0] == 'y') o.Resolution.Height = v;
                else if (word[0] == 'l' && v >= 0 && v <= 2) o.Detail = v;
            }
            return o;
        }

        public void Write(string file) =>
            File.WriteAllText(file, $"d0 x{Resolution.Width} y{Resolution.Height} l{Detail} ", Encoding.ASCII);

        /// <summary>Sizes the game can use, largest first.</summary>
        public static List<Resolution> Usable(IEnumerable<Resolution> all) =>
            all.Where(r => r.Width >= 640 && r.Height >= 480 && r.Width <= MaxSize && r.Height <= MaxSize)
               .Distinct().OrderByDescending(r => r.Width).ThenByDescending(r => r.Height).ToList();

        /// <summary>The wanted size if it is available, else the largest one with the screen's shape, else the largest.</summary>
        public static Resolution Pick(Resolution wanted, List<Resolution> usable, Resolution screen)
        {
            if (usable.Count == 0) return new Resolution(640, 480);
            if (usable.Contains(wanted)) return wanted;
            double shape = screen.Height > 0 ? (double)screen.Width / screen.Height : 16 / 9.0;
            var fitting = usable.Where(r => Math.Abs((double)r.Width / r.Height - shape) < 0.012).ToList();
            return fitting.Count > 0 ? fitting[0] : usable[0];
        }
    }
}
