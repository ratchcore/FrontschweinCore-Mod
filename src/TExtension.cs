using System;
using System.Windows.Markup;

namespace FCLauncher
{
    /// <summary>{l:T 'Deutsch', 'English'} in XAML. Read once: after a change of language the window is made anew.</summary>
    [MarkupExtensionReturnType(typeof(string))]
    public sealed class TExtension : MarkupExtension
    {
        readonly string de, en;
        public TExtension(string de, string en) { this.de = de; this.en = en; }
        public override object ProvideValue(IServiceProvider services) => Lang.T(de, en);
    }
}
