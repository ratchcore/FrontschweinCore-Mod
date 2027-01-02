<p align="center"><img src="src/assets/banner.png" alt="FrontschweinCore by RatchCore" width="720"></p>

# FrontschweinCore

Inoffizielle Fan-Mod für **Frontschweine / Hogs of War** (PC, GOG- und Steam-Version) unter Windows 10 und 11, mit
eigenem Launcher auf Deutsch und Englisch.

**English:** an unofficial fan mod for Hogs of War (PC, GOG and Steam versions) on Windows 10 and 11, with its own
launcher in English and German. Install the game, run `FrontschweinCore-Setup.exe`, pick your version and folder, then
press **PLAY** in FC Launcher. Your installed game is not changed: the setup makes its own copy.

## [⬇ FrontschweinCore-Setup.exe herunterladen](https://github.com/ratchcore/FrontschweinCore-Mod/releases/latest/download/FrontschweinCore-Setup.exe)

## Installieren

1. Hogs of War von GOG oder Steam installieren. Ohne das Spiel geht es nicht, hier sind keine Spieldateien enthalten.
2. `FrontschweinCore-Setup.exe` starten, Sprache wählen, GOG oder Steam auswählen: **Weiter → Installieren → Fertigstellen**.
3. Im FC Launcher auf **SPIELEN** klicken.

Windows zeigt beim ersten Start eventuell „Der Computer wurde durch Windows geschützt“, weil die Datei nicht
kostenpflichtig signiert ist. Dann auf **Weitere Informationen → Trotzdem ausführen** klicken.

Dein installiertes Spiel wird nicht verändert. Der Installer legt unter `%LOCALAPPDATA%\FrontschweinCore` eine
eigene Kopie an. Beim Deinstallieren wirst du gefragt, ob die Kopie mit den Spielständen bleiben soll.

Starte das Spiel immer über den FC Launcher, nicht über die alte Verknüpfung.

## Was drin ist

- Start ohne das alte Startfenster, Auflösung bis 2560 x 1440 im randlosen Fenster
- Neues Hauptmenü und neue Auswahlfenster mit Maus
- Mehrspieler: neue Klasse „Sturmkeiler“ und alle Ränge bis Legende
- Feinere Bodentexturen, zur Laufzeit aus den Spieldateien berechnet
- Neues Inventar, Pausenmenü, Karte, Waffen-, Kraft- und Zeitanzeige, einzeln abschaltbar und in der Größe einstellbar
- Neuer Teambalken oben im Kampf
- Neues Visier in der Zielansicht
- Mehrspieler: Remake der Karte Schweinerücken (abschaltbar)
- Letzter Schuss: Kraftleiste und Zielanzeige markieren Kraft und Winkel deines letzten Schusses (abschaltbar)
- Neues Intro und neue Logos, vom Launcher beim ersten Start aus deinem eigenen Spiel erzeugt (lädt dafür einmalig FFmpeg und Real-ESRGAN, braucht Internet)
- Neuer Startbildschirm
- Neuer Look für alle neun Schweineklassen und eine neue Bombenkiste
- Neue Anzeige über den Schweinen mit Rang, Name und HP-Balken (abschaltbar)
- Neues Wasser, in dem die Schweine schwimmen; Giftwasser ist grün (abschaltbar)
- Mehrspieler auf den Kampagnen-Maps Estu und Final
- Eigener Lautstärkeregler für die Musik im Pausenmenü
- Sprinten mit Shift und Ausdauerleiste (abschaltbar)
- Zeitwarnung: In den letzten 5 Sekunden pulsiert die Zeitanzeige rot (abschaltbar)
- Kampfmusik des Teams auch im eigenen Zug, danach Feldmusik (ersetzbar durch eine eigene `MUSIC\Feld.mp3`)
- Steuerung mit Tastatur und Maus (dazu G: nachdenken, H: scharren), FPS-Anzeige

## Updates

Der Launcher sucht beim Start nach einer neuen Version (abschaltbar) und installiert sie auf Knopfdruck.
Einstellungen und Spielstände bleiben erhalten. Die Datei wird nur gestartet, wenn ihre SHA-256-Prüfsumme zu der
passt, die GitHub für sie angibt. Dabei werden keine Daten über dich verschickt.

## Stand

Getestet unter Windows 11 mit der GOG- und der Steam-Version. Andere Ausgaben (CD) werden nicht unterstützt.
RivaTuner/MSI Afterburner braucht eine Ausnahme für das Spiel, sonst kann es beim Beenden hängen.

## Danke

Ohne die Arbeit dieser Leute gäbe es dieses Projekt nicht:

| Projekt | Von | Wofür | Lizenz |
|---|---|---|---|
| [HogsFix](https://github.com/Torisutan/HogsFix) | Torisutan | macht Hogs of War auf heutigen PCs spielbar, die Grundlage dieser Mod | MIT |
| [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) | ThirteenAG | lädt die Plugins | MIT |
| [dgVoodoo2](https://github.com/dege-diosg/dgVoodoo2) | Dege | Auflösungen über 2048 Pixel | [eigene Bedingungen](https://dege.freeweb.hu/dgVoodoo2/ReadmeGeneral/) |
| [stb_vorbis](https://github.com/nothings/stb) | Sean Barrett | spielt in HogsFix die Musik ab | Public Domain / MIT |
| [NSIS](https://nsis.sourceforge.io) | NSIS-Team | Installer | zlib |
| [Barlow](https://github.com/jpt/barlow), [Russo One](https://fonts.google.com/specimen/Russo+One), [Chakra Petch](https://fonts.google.com/specimen/Chakra+Petch) | deren Autoren | Schriften | SIL OFL |

## Rechtliches

Ein inoffizielles Fanprojekt von **RatchCore**. Es steht in keiner Verbindung zu den Rechteinhabern von
*Hogs of War*, zu GOG oder zu Steam. Die Rechte am Spiel liegen bei den jeweiligen Inhabern.

## Lizenz

Code und Grafiken dieses Projekts stehen unter der [MIT-Lizenz](LICENSE). Die oben genannten Projekte und Schriften
behalten ihre eigenen Lizenzen.

## Selbst bauen

| Ordner | Inhalt |
|---|---|
| `src` | FC Launcher (C#, WPF, .NET Framework 4.8) |
| `plugin` | `FrontschweinCore.asi` (C) |
| `installer` | Installer (NSIS) |
| `tests` | Tests und ein Ersatzspiel zum Ausprobieren |

```
sh installer/build.sh     # Linux: .NET 8 SDK, gcc-mingw-w64-i686, nsis, curl, unzip
dotnet run --project tests -- <HogsFix.ini> <Ordner mit DDraw.dll, D3DImm.dll, dgVoodoo.conf>
```

Die fertigen Downloads baut GitHub selbst aus diesem Quellcode (`.github/workflows/release.yml`).
