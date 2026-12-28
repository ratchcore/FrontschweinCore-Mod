using System;
using System.IO;
using System.Windows;

namespace FCLauncher
{
    public partial class App : Application
    {
        protected override void OnStartup(StartupEventArgs e)
        {
            base.OnStartup(e);
            DispatcherUnhandledException += (s, a) =>
            {
                Log.Write("FEHLER im Launcher: " + a.Exception);
                MessageBox.Show(Lang.T("Im Launcher ist ein Fehler aufgetreten:", "The launcher ran into an error:") + "\n\n" + a.Exception.Message, "FC Launcher",
                    MessageBoxButton.OK, MessageBoxImage.Error);
                a.Handled = true;
            };
            AppDomain.CurrentDomain.UnhandledException += (s, a) => Log.Write("ABSTURZ des Launchers: " + a.ExceptionObject);
            Lang.English = Lang.IsEnglish(Lang.File, System.Globalization.CultureInfo.CurrentUICulture);
            bool shot = e.Args.Length >= 2 && e.Args[0] == "--shot";
            if (shot && e.Args.Length >= 3) Lang.English = e.Args[2] == "en";
            var w = new MainWindow();
            MainWindow = w;
            // Developer switch: render every page into PNG files and quit (optional third argument: de or en)
            if (shot) { w.RenderPages(Path.GetFullPath(e.Args[1])); return; }
            w.Show();
        }
    }
}
