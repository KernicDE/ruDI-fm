//! Fernsteuerung der laufenden Instanz (TUI oder GUI) über einen lokalen Unix-Socket.
//!
//! Protokoll: eine Zeile Befehl hin, eine Zeile Antwort zurück (`ok …` oder `error …`).
//! Der Socket liegt neben der Instanzsperre und ist nur für den eigenen Nutzer lesbar.

use std::sync::mpsc::Sender;

use crate::AppEvent;
use crate::i18n::tr;

#[derive(Clone, Debug, Eq, PartialEq)]
pub enum Command {
    Status,
    Play,
    Stop,
    Toggle,
    Next,
    Previous,
    Random,
    Favorite,
    /// Kanal-Schlüssel oder Name.
    Channel(String),
    /// Prozent, absolut.
    Volume(i64),
    /// Prozentpunkte, relativ.
    VolumeBy(i64),
    Quit,
}

impl Command {
    pub fn parse(line: &str) -> Option<Self> {
        let (word, rest) = line.trim().split_once(char::is_whitespace).unwrap_or((line.trim(), ""));
        let rest = rest.trim();
        Some(match (word, rest) {
            ("status", "") => Self::Status,
            ("play", "") => Self::Play,
            ("stop" | "pause", "") => Self::Stop,
            ("toggle", "") => Self::Toggle,
            ("next", "") => Self::Next,
            ("previous", "") => Self::Previous,
            ("random", "") => Self::Random,
            ("favorite", "") => Self::Favorite,
            ("quit", "") => Self::Quit,
            ("channel", key) if !key.is_empty() => Self::Channel(key.to_string()),
            ("volume", v) if v.starts_with(['+', '-']) => Self::VolumeBy(v.parse().ok()?),
            ("volume", v) => Self::Volume(v.parse().ok().filter(|v| (0..=100).contains(v))?),
            _ => return None,
        })
    }
}

/// `Ok` = Ausgabe (leer oder JSON), `Err` = Meldung für den Nutzer.
pub type Reply = Result<String, String>;

#[derive(Debug)]
pub enum SendError {
    NotRunning,
    Failed(String),
}

#[cfg(unix)]
mod socket {
    use std::io::{self, BufRead, BufReader, Read, Write};
    use std::os::unix::fs::PermissionsExt;
    use std::os::unix::net::{UnixListener, UnixStream};
    use std::path::{Path, PathBuf};
    use std::sync::mpsc;
    use std::thread;
    use std::time::Duration;

    use super::*;

    const MAX_LINE: u64 = 1024;
    const TIMEOUT: Duration = Duration::from_secs(3);

    fn socket_path() -> PathBuf {
        crate::instance::runtime_file("ctl")
    }

    /// Entfernt den Socket beim Beenden.
    pub struct Server {
        path: PathBuf,
    }

    impl Drop for Server {
        fn drop(&mut self) {
            let _ = std::fs::remove_file(&self.path);
        }
    }

    impl Server {
        pub fn start(events: Sender<AppEvent>) -> io::Result<Self> {
            Self::start_at(socket_path(), events)
        }

        pub(super) fn start_at(path: PathBuf, events: Sender<AppEvent>) -> io::Result<Self> {
            // Rest eines abgestürzten Laufs. Eine zweite Instanz verhindert `instance::acquire`.
            let _ = std::fs::remove_file(&path);
            let listener = UnixListener::bind(&path)?;
            std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o600))?;
            thread::spawn(move || {
                for stream in listener.incoming().flatten() {
                    let events = events.clone();
                    // Ein Thread je Verbindung: ein hängender Client blockiert die anderen nicht.
                    thread::spawn(move || {
                        let _ = serve(stream, &events);
                    });
                }
            });
            Ok(Self { path })
        }
    }

    fn serve(mut stream: UnixStream, events: &Sender<AppEvent>) -> io::Result<()> {
        stream.set_read_timeout(Some(TIMEOUT))?;
        stream.set_write_timeout(Some(TIMEOUT))?;
        let mut line = String::new();
        BufReader::new(stream.try_clone()?.take(MAX_LINE)).read_line(&mut line)?;
        let reply = match Command::parse(&line) {
            None => Err(tr("Unbekannter Befehl", "Unknown command").to_string()),
            Some(command) => {
                let (tx, rx) = mpsc::channel();
                let _ = events.send(AppEvent::Remote(command, tx));
                rx.recv_timeout(TIMEOUT).unwrap_or_else(|_| Err(tr("ruDI.FM antwortet nicht", "ruDI.FM does not respond").to_string()))
            }
        };
        let (kind, text) = match &reply {
            Ok(text) => ("ok", text),
            Err(text) => ("error", text),
        };
        writeln!(stream, "{kind} {}", text.replace('\n', " "))
    }

    pub fn send(command: &str) -> Result<String, SendError> {
        send_to(&socket_path(), command)
    }

    pub(super) fn send_to(path: &Path, command: &str) -> Result<String, SendError> {
        let mut stream = UnixStream::connect(path).map_err(|_| SendError::NotRunning)?;
        let mut line = String::new();
        let result = (|| {
            stream.set_read_timeout(Some(TIMEOUT * 2))?;
            stream.set_write_timeout(Some(TIMEOUT))?;
            writeln!(stream, "{}", command.replace('\n', " "))?;
            BufReader::new(&stream).read_line(&mut line)
        })();
        if let Err(e) = result {
            return Err(SendError::Failed(e.to_string()));
        }
        match line.trim_end().split_once(' ').unwrap_or((line.trim_end(), "")) {
            ("ok", text) => Ok(text.to_string()),
            (_, text) => Err(SendError::Failed(text.to_string())),
        }
    }
}

#[cfg(unix)]
pub use socket::{Server, send};

#[cfg(not(unix))]
pub struct Server;

#[cfg(not(unix))]
impl Server {
    pub fn start(_events: Sender<AppEvent>) -> std::io::Result<Self> {
        Ok(Self)
    }
}

#[cfg(not(unix))]
pub fn send(_command: &str) -> Result<String, SendError> {
    Err(SendError::Failed(tr("Unter Windows nicht verfügbar", "Not available on Windows").to_string()))
}

#[cfg(all(test, unix))]
mod tests {
    use super::*;
    use std::os::unix::fs::PermissionsExt;
    use std::sync::mpsc;

    #[test]
    fn parses_commands() {
        assert_eq!(Command::parse("status\n"), Some(Command::Status));
        assert_eq!(Command::parse("pause"), Some(Command::Stop));
        assert_eq!(Command::parse("channel  Vocal Trance \n"), Some(Command::Channel("Vocal Trance".into())));
        assert_eq!(Command::parse("volume 40"), Some(Command::Volume(40)));
        assert_eq!(Command::parse("volume +10"), Some(Command::VolumeBy(10)));
        assert_eq!(Command::parse("volume -10"), Some(Command::VolumeBy(-10)));
        for bad in ["", "channel", "volume", "volume 101", "volume laut", "play jetzt", "loadfile /etc/passwd"] {
            assert_eq!(Command::parse(bad), None, "{bad}");
        }
    }

    #[test]
    fn round_trip_errors_and_cleanup() {
        let path = std::env::temp_dir().join(format!("rudi-ctl-test-{}", std::process::id()));
        std::fs::write(&path, "Rest eines alten Laufs").unwrap();
        let (tx, rx) = mpsc::channel();
        let server = Server::start_at(path.clone(), tx).expect("server");
        assert_eq!(std::fs::metadata(&path).unwrap().permissions().mode() & 0o777, 0o600);
        std::thread::spawn(move || {
            for event in rx {
                if let AppEvent::Remote(command, reply) = event {
                    let _ = reply.send(match command {
                        Command::Status => Ok("{\"a\":\n1}".into()),
                        Command::Channel(c) => Err(format!("fehlt: {c}")),
                        _ => Ok(String::new()),
                    });
                }
            }
        });
        assert_eq!(socket::send_to(&path, "status").unwrap(), "{\"a\": 1}");
        assert_eq!(socket::send_to(&path, "next").unwrap(), "");
        assert!(matches!(socket::send_to(&path, "channel x y"), Err(SendError::Failed(m)) if m == "fehlt: x y"));
        assert!(matches!(socket::send_to(&path, "quatsch"), Err(SendError::Failed(_))));
        drop(server);
        assert!(!path.exists());
        assert!(matches!(socket::send_to(&path, "status"), Err(SendError::NotRunning)));
    }
}
