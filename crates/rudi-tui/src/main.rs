mod app;
#[cfg(target_os = "macos")]
mod mac;
mod ui;

use std::sync::mpsc;
use std::time::Duration;

use anyhow::Result;
use crossterm::event::{self, DisableMouseCapture, EnableMouseCapture, Event, KeyEventKind};
use ratatui_image::picker::Picker;
use rudi_core::config::{Config, State};
use rudi_core::instance::{self, InstanceKind};
use rudi_core::remote::{self, SendError};
use rudi_core::{AppEvent, i18n, stats, updater};

use app::App;

fn main() -> Result<()> {
    if std::env::args().any(|a| a == "--version" || a == "-V") {
        println!("ruDI.FM {}", env!("CARGO_PKG_VERSION"));
        return Ok(());
    }
    let args: Vec<String> = std::env::args().collect();
    i18n::init("auto");
    if args.iter().skip(1).any(|a| a == "--help" || a == "-h") {
        println!(
            "ruDI.FM {}\n\nAufruf: rudi-fm [update|stats [--csv|--json]|remote <Befehl>]\n\nremote steuert die laufende Instanz:\n  status, play, stop, toggle, next, previous, random, favorite, quit\n  channel <Schlüssel oder Name>, volume <0-100|+N|-N>\n\nOptionen:\n  -h, --help     Hilfe anzeigen\n  -V, --version  Version anzeigen",
            env!("CARGO_PKG_VERSION")
        );
        return Ok(());
    }
    if args.get(1).is_some_and(|a| a == "update") {
        return updater::run();
    }
    if args.get(1).is_some_and(|a| a == "stats") {
        let entries = stats::load();
        match args.get(2).map(String::as_str) {
            Some("--csv") => stats::print_csv(&entries),
            Some("--json") => println!("{}", serde_json::to_string_pretty(&entries)?),
            _ => stats::print_summary(&entries),
        }
        return Ok(());
    }
    if args.get(1).is_some_and(|a| a == "remote") {
        match remote::send(&args[2..].join(" ")) {
            Ok(text) if text.is_empty() => {}
            Ok(text) => println!("{text}"),
            Err(SendError::NotRunning) => {
                eprintln!("{}", i18n::tr("ruDI.FM läuft nicht.", "ruDI.FM is not running."));
                std::process::exit(2);
            }
            Err(SendError::Failed(e)) => {
                eprintln!("ruDI.FM: {e}");
                std::process::exit(1);
            }
        }
        return Ok(());
    }
    let _instance = match instance::acquire() {
        Ok(guard) => guard,
        Err(existing) => {
            if let Some(error) = existing.error {
                eprintln!(
                    "ruDI.FM: {} {error}",
                    i18n::tr(
                        "Instanzsperre konnte nicht erstellt werden:",
                        "could not create the instance lock:"
                    )
                );
            } else {
                match (existing.pid, existing.kind) {
                    (Some(pid), Some(kind)) => {
                        let kind = match kind {
                            InstanceKind::Tui => "TUI",
                            InstanceKind::Gui => "GUI",
                        };
                        eprintln!(
                            "{} (PID {pid}, {kind}).",
                            i18n::tr("ruDI.FM läuft bereits", "ruDI.FM is already running")
                        );
                    }
                    _ => eprintln!(
                        "{}",
                        i18n::tr("ruDI.FM läuft bereits.", "ruDI.FM is already running.")
                    ),
                }
            }
            std::process::exit(1);
        }
    };
    let cfg = match Config::load() {
        Ok(c) => c,
        Err(e) => {
            eprintln!("ruDI.FM: {e:#}");
            std::process::exit(1);
        }
    };
    let state = State::load();
    check_mpv();
    #[cfg(target_os = "macos")]
    mac::init();

    let mut terminal = ratatui::init();
    // Graphics protocol (Kitty, Sixel, …) must be queried after entering the alternate screen.
    let picker = Picker::from_query_stdio().unwrap_or_else(|_| Picker::halfblocks());
    // Late answers to that query would otherwise swallow the first key press.
    while event::poll(Duration::from_millis(80)).unwrap_or(false) {
        let _ = event::read();
    }

    let _ = crossterm::execute!(std::io::stdout(), EnableMouseCapture);
    let result = run(&mut terminal, cfg, state, picker);
    let _ = crossterm::execute!(std::io::stdout(), DisableMouseCapture);
    ratatui::restore();
    result
}

/// Exit with an install hint before the TUI starts if mpv is missing.
fn check_mpv() {
    let ok = std::process::Command::new("mpv")
        .arg("--version")
        .stdout(std::process::Stdio::null())
        .stderr(std::process::Stdio::null())
        .status()
        .is_ok_and(|s| s.success());
    if ok {
        return;
    }
    let hint = if cfg!(target_os = "macos") {
        "brew install mpv"
    } else if cfg!(target_os = "windows") {
        "winget install mpv"
    } else {
        i18n::tr("Paketmanager der Distribution, z. B. `sudo pacman -S mpv` oder `sudo apt install mpv`", "your distribution's package manager, e.g. `sudo pacman -S mpv` or `sudo apt install mpv`")
    };
    eprintln!("{}\n{} {hint}", i18n::tr("ruDI.FM braucht mpv für die Wiedergabe, es wurde aber nicht gefunden (PATH).", "ruDI.FM needs mpv for playback, but it was not found (PATH)."), i18n::tr("Installieren:", "Install:"));
    std::process::exit(1);
}

fn run(terminal: &mut ratatui::DefaultTerminal, cfg: Config, state: State, picker: Picker) -> Result<()> {
    let (tx, rx) = mpsc::channel();
    let (cover_tx, cover_rx) = mpsc::channel();
    let mut app = App::new(cfg, state, picker, tx.clone(), cover_tx)?;
    std::thread::spawn(move || {
        if updater::available() {
            let _ = tx.send(AppEvent::Status(i18n::tr("Update verfügbar: im Terminal `rudi-fm update` ausführen", "Update available: run `rudi-fm update` in a terminal").into()));
        }
    });

    while !app.quit {
        #[cfg(target_os = "macos")]
        mac::pump();
        while let Ok(ev) = rx.try_recv() {
            app.handle(ev);
        }
        while let Ok((url, img)) = cover_rx.try_recv() {
            app.handle_cover(url, img);
        }
        app.tick();
        terminal.draw(|f| ui::draw(f, &mut app))?;

        if event::poll(Duration::from_millis(200))? {
            match event::read()? {
                Event::Key(key) if key.kind == KeyEventKind::Press => app.on_key(key),
                Event::Mouse(m) => app.on_mouse(m),
                _ => {}
            }
        }
    }
    app.stop();
    app.state.save();
    // give the publisher a moment to clear Discord/MPRIS
    app.tick();
    std::thread::sleep(Duration::from_millis(150));
    Ok(())
}
