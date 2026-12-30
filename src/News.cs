using System.Collections.Generic;

namespace FCLauncher
{
    public sealed class NewsSection
    {
        public string Title { get; set; }
        public string[] Items { get; set; }
    }

    /// <summary>
    /// What the launcher shows first. It ships inside the launcher, so every update brings its own page: with a new version,
    /// rewrite the greeting and the sections and set Version. The tests fail while Version differs from the project's.
    /// </summary>
    public static class News
    {
        public const string Version = "2.4.0";

        public static string GreetingTitle => Lang.T("Grunz, Kamerad!", "Oink, comrade!");

        public static string Greeting => Lang.T(
            "Schön, dass du wieder im Schlammloch bist. Stell die Stiefel an die Seite und schnapp dir eine Blechtasse, hier kommt der Lagebericht von der Front. "
            + "Wir haben den Schweinerücken umgegraben, neues Wasser eingelassen und am Zielen geschraubt. Viel Spaß beim Lesen und noch mehr beim Ballern!",
            "Good to have you back in the mud. Park your boots, grab a tin mug, here is the report from the front. "
            + "We have dug up the Ridge, let in fresh water and tinkered with the aiming. Enjoy the read, and enjoy the shooting even more!");

        public static List<NewsSection> Sections() => new List<NewsSection>
        {
            Section(Lang.T("NEU IN 2.4: SCHWEINERÜCKEN-REMAKE", "NEW IN 2.4: RIDGE REMAKE"),
                Lang.T("Die Mehrspielerkarte hat neue Böden und neues Wasser, ein weiches Ufer, Licht und Schatten und mehr Bäume.",
                       "The multiplayer map has new ground and water, a soft shore, light and shadows and more trees."),
                Lang.T("Abschaltbar unter „Mods“ bei „Karten“. Deine Spieldateien bleiben unverändert.",
                       "You can switch it off under \"Mods\", \"Maps\". Your game files stay as they are.")),
            Section(Lang.T("NEU IN 2.4: ZIELEN", "NEW IN 2.4: AIMING"),
                Lang.T("Die Zielansicht hat ein neues Visier mit Winkelanzeige. Die Maus wirkt beim Zielen gedämpfter.",
                       "The aiming view has new sights with an angle readout. The mouse is damped while you aim."),
                Lang.T("Letzter Schuss: Kraftleiste und Zielanzeige merken sich Kraft und Winkel für dieselbe Waffe.",
                       "Last shot: the power bar and aim dial remember power and angle for the same weapon.")),
            Section(Lang.T("NEU IN 2.4: ZEITWARNUNG", "NEW IN 2.4: TIME WARNING"),
                Lang.T("In den letzten 5 Sekunden pulsiert die Zeitanzeige rot. Alles Neue ist unter „Mods“ abschaltbar.",
                       "In the last 5 seconds the turn timer pulses red. Everything new can be switched off under \"Mods\".")),
            Section(Lang.T("2.3.1: TEAMBALKEN", "2.3.1: TEAM BAR"),
                Lang.T("Der Balken oben im Kampf hat einen neuen Look: leuchtende Teamfarben und Prozentwerte, das führende Team pulsiert.",
                       "The bar at the top of a battle has a new look: glowing team colours and percentages, the leading team pulses."),
                Lang.T("Abschaltbar unter „Mods“. Die Größe änderst du auch im Kampf über Esc.",
                       "You can switch it off under \"Mods\". Its size can also be changed in battle with Esc.")),
            Section(Lang.T("2.3.1: KAMPFMUSIK", "2.3.1: BATTLE MUSIC"),
                Lang.T("Die Musik deines Teams läuft jetzt auch in deinem eigenen Zug und hört beim Schuss auf.",
                       "Your team's music now plays in your own turn too and stops when you fire."),
                Lang.T("Danach läuft neue Feldmusik bis zum Schuss oder Zugende. Eine eigene MUSIC\\Feld.mp3 im Spielordner ersetzt sie.",
                       "Then new field music plays until you fire or the turn ends. Your own MUSIC\\Feld.mp3 in the game folder replaces it.")),
            Section(Lang.T("2.2: FREIE KAMERA", "2.2: FREE CAMERA"),
                Lang.T("Die Maus dreht die Kamera um dein Schwein, WASD läuft in Blickrichtung und das Mausrad ändert die Entfernung.",
                       "The mouse turns the camera around your pig, WASD walks where you look and the wheel changes the distance."),
                Lang.T("Mit gezogener Waffe zielst du wie gewohnt. Abschaltbar unter „Mods“.",
                       "With a weapon out you aim as usual. You can switch it off under \"Mods\".")),
            Section(Lang.T("2.2: STURMKEILER-TESTKAMPF", "2.2: STURMKEILER TEST BATTLE"),
                Lang.T("Mehrere Spieler mit 2 Spielern und 1 CPU: Unter „Level einrichten“ wartet „Sturmkeiler Gameplay Beta“.",
                       "Multiplayer with 2 players and 1 CPU: \"Sturmkeiler Gameplay Beta\" waits below \"Level setup\"."),
                Lang.T("Ein Klick und du stehst auf Schweinerücken. Jedes Team hat Sturmkeiler, Kampfkeiler, Held, Legende und Chirurg.",
                       "One click and you are in battle. Every team has a Sturmkeiler, Commando, Hero, Legend and Surgeon.")),
            Section(Lang.T("2.1", "2.1"),
                Lang.T("Der Launcher begrüßt dich jetzt mit dieser Seite. Nach jedem Update steht hier, was sich getan hat.",
                       "The launcher now welcomes you with this page. After every update it tells you what has changed."),
                Lang.T("Gespielt wird im neuen Reiter „Spielen“, mit Schnelleinstellungen und dem großen Knopf.",
                       "You play from the new \"Play\" tab, with the quick settings and the big button."),
                Lang.T("Auf Englisch zeigt die Schweineauswahl jetzt auch die nächste Mission.",
                       "In English, the pig selection now shows the next mission too.")),
            Section(Lang.T("DAS GROSSE UPDATE 2.0: MENÜS", "THE BIG 2.0 UPDATE: MENUS"),
                Lang.T("Neues Hauptmenü und neue Fenster mit Maus, von der Kampagne bis zur Auswertung nach Mehrspielerkämpfen.",
                       "New main menu and new screens with mouse support, from the campaign to the multiplayer results."),
                Lang.T("Flüssigere Menüs: 60 statt 25 Bilder pro Sekunde.", "Smoother menus: 60 instead of 25 frames per second."),
                Lang.T("„Ein Spieler“ heißt jetzt „Kampagne“.", "\"Single player\" is now called \"Campaign\".")),
            Section(Lang.T("2.0: MEHRSPIELER", "2.0: MULTIPLAYER"),
                Lang.T("Neue Klasse „Sturmkeiler“: 140 LP, eigene Ausrüstung und eigene Figur in Teamfarbe.",
                       "New \"Sturmkeiler\" class: 140 HP, its own kit and its own figure in team colours."),
                Lang.T("Alle Ränge bis Held, As und Legende wählbar, mit Waffen und Lebenspunkten aus der Kampagne.",
                       "All ranks up to Hero, Ace and Legend, with the weapons and hit points from the campaign."),
                Lang.T("Kampfkeiler, Held, As und Legende schwimmen ohne Lebensverlust, der Spion jetzt überall.",
                       "Commando, Hero, Ace and Legend swim without losing health, the Spy now does so everywhere.")),
            Section(Lang.T("2.0: IM KAMPF", "2.0: IN BATTLE"),
                Lang.T("Boden mit feineren Texturen.", "Ground with finer textures."),
                Lang.T("G halten: Dein Schwein denkt nach. H: Es scharrt mit dem Fuß.", "Hold G: your pig has a think. H: it paws the ground."),
                Lang.T("Behoben: Auf manchen PCs startete die GOG-Version nicht.", "Fixed: on some PCs the GOG version did not start.")),
            Section(Lang.T("GUT ZU WISSEN", "GOOD TO KNOW"),
                Lang.T("RivaTuner oder MSI Afterburner brauchen eine Ausnahme für das Spiel, sonst kann es beim Beenden hängen.",
                       "RivaTuner or MSI Afterburner need an exception for the game, or it can hang on exit."),
                Lang.T("Neue Versionen findest du im Reiter „Updates“.", "You find new versions in the \"Updates\" tab."))
        };

        static NewsSection Section(string title, params string[] items) => new NewsSection { Title = title, Items = items };
    }
}
