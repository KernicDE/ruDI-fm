# ruDI.FM

Schlanker Player für DI.FM Premium, geschrieben in Rust (mpv als Backend). Zwei Oberflächen auf demselben Kern: Terminal (ratatui) und Qt6-Fenster für KDE Plasma (Linux).

- Alle 101 aktiven DI.FM-Kanäle, gruppiert nach Stilrichtung, mit deutschen Beschreibungen, Tempo und typischen Artists
- Aktueller Titel aller Kanäle direkt in der Liste, Verlauf pro Kanal
- Cover im Terminal (Kitty-Grafikprotokoll, sonst Halbblöcke)
- Favoriten, Suche, Shows (eine Übersicht: Jetzt live, dann nach Tagen mit lokalen Sendezeiten; Enter spielt den Kanal der Show direkt)
- Automatischer Serverwechsel bei Stream-Abbruch (3 Spiegelserver) und Neuverbindung
- Now-Playing nach außen: MPRIS, Discord Rich Presence, Dateien und Web-Overlay für OBS
- Automatischer Build für Linux, macOS und Windows bei jedem Push auf `master` (Release `latest`); Updater: `rudi-fm update` (Hinweis beim Start, wenn ein neuerer Build vorliegt; nicht in lokal gebauten Versionen)

## Voraussetzungen

- `mpv` (Wiedergabe; ruDI.FM startet mpv ohne Nutzer-Config und ohne Skripte, damit das mpv-mpris-Plugin keinen zweiten Player anmeldet)
- Rust-Toolchain zum Bauen
- Nur für die Qt-Oberfläche (Linux): Qt 6.5 oder neuer (`qt6-base`), CMake, Ninja, `corrosion`; optional `kstatusnotifieritem` (KF6) für den Tray

## Einrichtung

```bash
cp .env.example .env              # DIFM_LISTEN_KEY=<dein Key> eintragen
cargo build --release
install -Dm755 target/release/rudi-fm ~/.local/bin/rudi-fm
install -Dm644 assets/rudi-fm.desktop ~/.local/share/applications/rudi-fm.desktop
```

### Qt-Oberfläche (Linux, optional)

```bash
cmake -B build-gui -G Ninja -S gui -DCMAKE_BUILD_TYPE=Release   # -DWITH_KF6=ON für KStatusNotifierItem
cmake --build build-gui
install -Dm755 build-gui/rudi-fm-gui ~/.local/bin/rudi-fm-gui
install -Dm644 assets/rudi-fm-gui.desktop ~/.local/share/applications/rudi-fm-gui.desktop
install -Dm644 assets/rudi-fm.svg ~/.local/share/icons/hicolor/scalable/apps/rudi-fm.svg
```

Launcher-Einträge: „ruDI.FM TUI“ (`rudi-fm.desktop`, startet das Terminal-Programm in Konsole) und „ruDI.FM Qt“ (`rudi-fm-gui.desktop`). Die GUI nutzt Qt-Widgets mit dem Plasma-Stil (Breeze, Akzentfarbe, Dark Mode und Icon-Theme kommen vom System), ohne Kirigami. Sie bietet Tabs Kanäle und Shows, Stilrichtungen und Favoriten in der Seitenleiste, Detail-Panel mit Titelverlauf, Player-Leiste, Tray (Schließen minimiert) und optionale Titel-Benachrichtigungen. `Strg+1`/`Strg+2` wechselt den Tab, `Strg+F` sucht, `Leertaste` startet/stoppt, `F` setzt Favoriten.

Es läuft immer nur eine Instanz, TUI und GUI zusammen (Sperrdatei `$XDG_RUNTIME_DIR/rudi-fm.lock`). Ein zweiter GUI-Start holt das vorhandene Fenster nach vorn, ein zweiter TUI-Start meldet, dass ruDI.FM bereits läuft. mpv beendet sich mit dem Elternprozess (Linux, `PR_SET_PDEATHSIG`).

Der Listen-Key wird in dieser Reihenfolge gesucht:
1. Umgebungsvariable `DIFM_LISTEN_KEY`
2. `~/.config/rudi-fm/.env` (hier ein Symlink auf die `.env` im Projekt)
3. `./.env`

`.env` steht in `.gitignore` und wird nie committet.

Weitere Einstellungen in `~/.config/rudi-fm/config.toml` (wird beim ersten Start angelegt):

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `quality` | `premium_high` | `premium_high` = MP3 320k, `premium` = AAC 128k, `premium_medium` = AAC 64k |
| `discord_app_id` | leer | Application-ID für Discord Rich Presence, leer = aus |
| `overlay_port` | `8765` | Port des OBS-Overlays, `0` = aus |
| `autoplay` | `false` | Zuletzt gehörten Kanal beim Start abspielen |
| `language` | `"auto"` | Oberfläche: `"auto"` (Systemsprache), `"de"` oder `"en"` |

Favoriten, letzter Kanal und Lautstärke liegen in `~/.local/state/rudi-fm/state.json`.

## Bedienung

| Taste | Aktion |
|---|---|
| `↑/↓`, `j/k`, `PgUp/PgDn`, `g/G` | Kanal wählen |
| `Enter` | Kanal abspielen |
| `Leertaste` | Start/Stop (letzter Kanal) |
| `s` | Stop |
| `n` / `p` | Nächster / vorheriger Kanal der aktuellen Liste |
| `r` | Zufälliger Kanal |
| `o` | Zum laufenden Kanal springen |
| `+` / `-` | Lautstärke |
| `f` | Favorit an/aus |
| `/` | Suche in Name, Beschreibung, Artists, Genres (`Esc` beendet) |
| `Tab`, `1`–`3` | Liste: Alle, Favoriten, Shows |
| `t`, `[`, `]` | Shows: jetzt, voriger bzw. nächster Tag |
| `m` | Mini-Player (eine Zeile) |
| `S` | Hörstatistik (`Tab` Seite, `←/→` oder `1`–`5` Zeitraum, `Esc` zurück) |
| `?` | Hilfe |
| Maus | Klick auf Kanal wählt, Doppelklick spielt (bei Shows nur laufende; kommende mit Enter), Tab, Knöpfe Zurück/Start-Stop/Weiter, Lautstärkebalken (auch ziehen); Mausrad scrollt die Liste bzw. ändert über dem Player die Lautstärke |
| `q` | Beenden |

Pause gibt es bewusst nicht: Bei Live-Radio würde ein pausierter Stream danach zeitversetzt weiterlaufen, deshalb ist es Start/Stop.

## Hörstatistik

Jeder Track, der mindestens 30 s gehört wurde (nur bei laufendem Audio), landet in `~/.local/state/rudi-fm/history.jsonl`.
- `S` öffnet die Auswertung: Kanäle, Künstler, Tracks nach Hörzeit, Zeiträume Heute/7 Tage/30 Tage/Jahr (Rückblick)/Gesamt, längste Session, Serie, Tageszeit-Verteilung, letzte 14 Tage.
- `rudi-fm stats` gibt die Zusammenfassung im Terminal aus, `--csv` / `--json` exportieren das Rohlog.
- Die Favoriten-Liste ist nach Hörzeit sortiert, Discord zeigt die heute gehörte Zeit.

## Now-Playing nach außen

### MPRIS (Plasma, Medientasten, playerctl)
ruDI.FM meldet sich als MPRIS-Player `rudi_fm` mit Titel, Artist, Album (`DI.FM <Kanal>`), Länge und Cover (`mpris:artUrl`, lokale Datei).
Plasma-Medienwidget und Medientasten funktionieren direkt: Play/Pause = Start/Stop, Weiter/Zurück = Kanalwechsel.

```bash
playerctl -p rudi_fm metadata
playerctl -p rudi_fm volume 0.4                  # Lautstärke 40 %
playerctl -p rudi_fm open rudi:channel/goapsy    # Kanal nach Schlüssel (~/.cache/rudi-fm/channels.json)
playerctl -p rudi_fm open rudi:random            # Zufälliger Kanal
playerctl -p rudi_fm open rudi:favorite          # Laufenden Kanal als Favorit an/aus
```

### Fernsteuerung (`rudi-fm remote`, Linux und macOS)
Steuert die laufende Instanz, egal ob TUI oder GUI. Exit-Code 0 = ausgeführt, 1 = Fehler, 2 = ruDI.FM läuft nicht.

```bash
rudi-fm remote status                    # JSON: Kanal, Titel, Artist, Lautstärke, Favorit
rudi-fm remote channel vocaltrance       # Schlüssel oder Name („Vocal Trance“)
rudi-fm remote volume 40                 # auch +10 und -10
rudi-fm remote play                      # stop, toggle, next, previous, random, favorite, quit (nur TUI)
```

Der Socket liegt neben der Instanzsperre (`$XDG_RUNTIME_DIR/rudi-fm.ctl`, macOS: `$TMPDIR/rudi-fm-<uid>.ctl`) und gehört nur dem eigenen Nutzer.

### Medientasten (macOS)
Play/Pause, Weiter und Zurück sowie das Kontrollzentrum steuern auch die TUI.

### OBS
Drei Wege, je nach Geschmack:

1. **Browserquelle (fertiges Overlay):** URL `http://127.0.0.1:8765/`, z.B. 600×140. Cover, Titel, Artist, Kanal und Fortschrittsbalken, transparenter Hintergrund, blendet bei Stopp aus.
   Parameter: `?pos=right` (rechtsbündig), `?hide=0` (nie ausblenden), `?scale=1.3`.
2. **Text- und Bildquellen aus Dateien** in `~/.local/share/rudi-fm/nowplaying/`:
   `nowplaying.txt` (Artist – Titel), `artist.txt`, `title.txt`, `channel.txt`, `cover.jpg`, `nowplaying.json`.
3. **Now-Playing-Plugins mit MPRIS-Quelle** (z.B. Tuna): Player `rudi_fm` wählen.

JSON-Endpunkte für eigene Overlays: `/nowplaying.json` und `/cover`.

### Discord
Discord liest unter Linux kein MPRIS, deshalb braucht Rich Presence eine eigene Discord-Anwendung:

1. <https://discord.com/developers/applications> → *New Application* → Name z.B. `DI.FM` (der Name erscheint als „Hört DI.FM“)
2. *Application ID* kopieren und in `config.toml` als `discord_app_id` eintragen
3. ruDI.FM neu starten; unten rechts zeigt `Discord ●`, ob die Verbindung steht

Angezeigt werden Titel, Artist, Cover, Kanal, Restzeit und ein Button zum Kanal auf di.fm.

## Aufbau

Cargo-Workspace mit drei Crates; `cargo build --release` im Wurzelverzeichnis baut nur das TUI (`default-members`), die Qt-Brücke braucht Qt und wird über CMake gebaut.

```
crates/
  rudi-core/        Logik ohne Oberfläche
    src/session.rs    Zustand, Filter, Wiedergabe, Titelabgleich ICY ↔ API (Session)
    src/api.rs        AudioAddict-API (Kanäle, Verlauf, Stream-URLs)
    src/config.rs     Pfade, config.toml, Listen-Key, Favoriten/Zustand
    src/player.rs     mpv über JSON-IPC
    src/stats.rs      Hörstatistik (history.jsonl, Auswertung, Export)
    src/nowplaying.rs MPRIS, Discord, OBS-Dateien und -Webserver
    src/instance.rs   Einzelinstanz-Sperre
    src/remote.rs     Fernsteuerung über Unix-Socket
    src/i18n.rs       Sprache (DE/EN), tr(de, en)
    src/data.rs       eingebettete deutsche Kanaldaten
    data/channels_de.json  Gruppen, Tempo, Beschreibungen
    src/overlay.html  OBS-Browserquelle
  rudi-tui/         Binary rudi-fm: Terminal-Setup, Event-Loop, ratatui-Oberfläche
  rudi-qt/          cxx-qt-Brücke (ChannelModel, ShowModel, PlayerController)
gui/                Qt6-Widgets-Oberfläche (C++20, CMake, Corrosion)
assets/             .desktop-Dateien, Icon
```

Titelabgleich: Maßgeblich ist der ICY-Titel aus dem Stream, also das, was gerade tatsächlich zu hören ist. Zu diesem Titel sucht ruDI.FM im API-Verlauf des Kanals Cover, Länge und Votes. Die Kanalliste wird für den Offline-Start in `~/.cache/rudi-fm/` zwischengespeichert.

## Downloads und Updates

Jeder Push auf `master` baut Linux, Windows (je x86_64 und ARM64) und macOS (Intel und Apple Silicon, je als DMG) und aktualisiert das Release [`latest`](https://github.com/KernicDE/ruDI-fm/releases/tag/latest). `rudi-fm update` ersetzt das laufende Programm durch den neuesten Build. Voraussetzung ist ein Download aus diesem Release, lokal gebaute Versionen kennen ihren Commit nicht. Der Windows-Build ist ungetestet (mpv-IPC über Named Pipe). Die Qt-Oberfläche ist nicht Teil des Releases: Der CI-Job `gui` baut sie nur als Prüfung (Linux, Qt 6.8, Selbsttest offscreen), ohne Artefakt; ein Fehler dort blockiert das Release nicht.
