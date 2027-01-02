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
        public const string Version = "3.1.0";

        public static string GreetingTitle => Lang.T("Grunz, Kamerad!", "Oink, comrade!");

        public static string Greeting => Lang.T(
            "Schön, dass du wieder im Schlammloch bist. Stell die Stiefel an die Seite und schnapp dir eine Blechtasse, hier kommt der Lagebericht von der Front. "
            + "Version 3.1 ist da: neues Wasser zum Schwimmen, zwei Kampagnen-Maps im Mehrspieler und ein eigener Regler für die Musik. Viel Spaß beim Lesen und noch mehr beim Ballern!",
            "Good to have you back in the mud. Park your boots, grab a tin mug, here is the report from the front. "
            + "Version 3.1 is here: new water to swim in, two campaign maps in multiplayer and a volume slider for the music. Enjoy the read, and enjoy the shooting even more!");

        public static List<NewsSection> Sections() => new List<NewsSection>
        {
            Section(Lang.T("NEU IN 3.1: WASSER", "NEW IN 3.1: WATER"),
                Lang.T("Klares Wasser wie auf der PlayStation: Die Schweine schwimmen darin und liegen bläulich unter der Oberfläche. Giftwasser ist grün.",
                       "Clear water as on the PlayStation: pigs swim in it and show bluish below the surface. Poisonous water is green."),
                Lang.T("Abschaltbar unter „Mods“.", "You can switch it off under \"Mods\".")),
            Section(Lang.T("NEU IN 3.1: KAMPAGNEN-MAPS", "NEW IN 3.1: CAMPAIGN MAPS"),
                Lang.T("Estu und die letzte Mission (Final) jetzt im Mehrspieler, mit Startplätzen für bis zu vier Teams.",
                       "Estu and the final mission can now be played in multiplayer, with starting places for up to four teams."),
                Lang.T("Zu finden auf der Levelseite über „Erzeugen“.", "Find them on the level page above Generate.")),
            Section(Lang.T("NEU IN 3.1: MUSIK", "NEW IN 3.1: MUSIC"),
                Lang.T("Im Pausenmenü gibt es den Regler „Musik“. Die Kampfmusik hört erst auf, wenn dein Schwein seinen Spruch sagt.",
                       "The pause menu has a \"Music\" slider. The battle music only stops when your pig says its line."),
                Lang.T("Sprinten geht nur noch mit Shift, nicht mehr mit der Leertaste.", "Sprinting is Shift only now, no longer the space bar.")),
            Section(Lang.T("3.0.2: ANZEIGE ÜBER DEN SCHWEINEN", "3.0.2: LABELS ABOVE THE PIGS"),
                Lang.T("Rang und Name stehen groß über jedem Schwein, darunter ein HP-Balken in Teamfarbe. Ab 25 % pulsiert er rot.",
                       "Rank and name stand large above every pig, with an HP bar in team colour below. From 25 % down it pulses red."),
                Lang.T("Die Anzeige erscheint, wenn dein Schwein steht. Abschaltbar unter „Mods“.",
                       "The labels appear when your pig stands still. You can switch them off under \"Mods\".")),
            Section(Lang.T("3.0.1: MINENFELD", "3.0.1: MINEFIELD"),
                Lang.T("Auf dem Remake von Schweinerücken ist das Minenfeld wieder gelb-schwarz markiert.",
                       "On the Ridge remake the minefield is marked in yellow and black again.")),
            Section(Lang.T("NEU IN 3.0: INTRO UND STARTBILDSCHIRM", "NEW IN 3.0: INTRO AND START SCREEN"),
                Lang.T("Das Intro und die Logos laufen in moderner Optik. Der Launcher erzeugt sie einmalig aus deinem eigenen Spiel.",
                       "The intro and logos play with a modern look. The launcher creates them once from your own game."),
                Lang.T("Statt des alten Titelbilds begrüßt dich ein neuer Startbildschirm.",
                       "A new start screen replaces the old title picture.")),
            Section(Lang.T("NEU IN 3.0: DIE SCHWEINE", "NEW IN 3.0: THE PIGS"),
                Lang.T("Alle neun Klassen haben einen neuen Look mit eigenem Outfit in Teamfarbe. Augen und Mimik bleiben.",
                       "All nine classes have a new look with their own outfit in team colours. Eyes and faces stay as they were."),
                Lang.T("Auch die Bombenkiste ist neu. Den Schweine-Look schaltest du unter „Mods“ ab.",
                       "The bomb crate is new too. You can switch off the pig look under \"Mods\".")),
            Section(Lang.T("NEU IN 3.0: SPRINTEN", "NEW IN 3.0: SPRINTING"),
                Lang.T("Halte Shift beim Laufen. Die Ausdauerleiste über der Karte zeigt, wie lange du noch kannst.",
                       "Hold Shift while walking. The stamina bar above the map shows how long you can keep going."),
                Lang.T("Braucht die neue Steuerung, nicht im Netzspiel. Abschaltbar unter „Mods“.",
                       "Needs the new controls, not in network games. You can switch it off under \"Mods\".")),
            Section(Lang.T("2.4: SCHWEINERÜCKEN-REMAKE", "2.4: RIDGE REMAKE"),
                Lang.T("Die Mehrspielerkarte hat neue Böden und neues Wasser, ein weiches Ufer, Licht und Schatten und mehr Bäume.",
                       "The multiplayer map has new ground and water, a soft shore, light and shadows and more trees."),
                Lang.T("Abschaltbar unter „Mods“ bei „Karten“. Deine Spieldateien bleiben unverändert.",
                       "You can switch it off under \"Mods\", \"Maps\". Your game files stay as they are.")),
            Section(Lang.T("2.4: ZIELEN", "2.4: AIMING"),
                Lang.T("Die Zielansicht hat ein neues Visier mit Winkelanzeige. Die Maus wirkt beim Zielen gedämpfter.",
                       "The aiming view has new sights with an angle readout. The mouse is damped while you aim."),
                Lang.T("Letzter Schuss: Kraftleiste und Zielanzeige merken sich Kraft und Winkel für dieselbe Waffe.",
                       "Last shot: the power bar and aim dial remember power and angle for the same weapon.")),
            Section(Lang.T("2.4: ZEITWARNUNG", "2.4: TIME WARNING"),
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
