use std::fmt;
use std::fs::{File, OpenOptions};
use std::io::{self, Seek, Write};
use std::path::{Path, PathBuf};

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum InstanceKind {
    Tui,
    Gui,
}

impl InstanceKind {
    pub fn as_str(self) -> &'static str {
        match self {
            Self::Tui => "tui",
            Self::Gui => "gui",
        }
    }

    fn parse(value: &str) -> Option<Self> {
        match value {
            "tui" => Some(Self::Tui),
            "gui" => Some(Self::Gui),
            _ => None,
        }
    }
}

#[derive(Debug)]
pub struct Existing {
    pub pid: Option<u32>,
    pub kind: Option<InstanceKind>,
    pub error: Option<String>,
}

impl Existing {
    fn from_path(path: &Path) -> Self {
        let contents = std::fs::read_to_string(path).unwrap_or_default();
        Self::from_contents(&contents)
    }

    fn from_contents(contents: &str) -> Self {
        let mut fields = contents.split_whitespace();
        let pid = fields.next().and_then(|value| value.parse().ok());
        let kind = fields.next().and_then(InstanceKind::parse);
        Self {
            pid,
            kind,
            error: None,
        }
    }

    fn io(error: io::Error) -> Self {
        Self {
            pid: None,
            kind: None,
            error: Some(error.to_string()),
        }
    }
}

impl fmt::Display for Existing {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        if let Some(error) = &self.error {
            return formatter.write_str(error);
        }
        match (self.pid, self.kind) {
            (Some(pid), Some(kind)) => write!(formatter, "PID {pid}, {}", kind.as_str()),
            (Some(pid), None) => write!(formatter, "PID {pid}"),
            (None, Some(kind)) => formatter.write_str(kind.as_str()),
            (None, None) => formatter.write_str("unknown instance"),
        }
    }
}

impl std::error::Error for Existing {}

#[derive(Debug)]
pub struct InstanceGuard {
    file: File,
}

impl Drop for InstanceGuard {
    fn drop(&mut self) {
        let _ = self.file.unlock();
    }
}

pub fn acquire() -> Result<InstanceGuard, Existing> {
    acquire_at(lock_path(), current_kind())
}

fn acquire_at(path: PathBuf, kind: InstanceKind) -> Result<InstanceGuard, Existing> {
    let mut options = OpenOptions::new();
    options.read(true).write(true).create(true);
    #[cfg(unix)]
    {
        use std::os::unix::fs::OpenOptionsExt;
        options.mode(0o600);
    }
    let mut file = options.open(&path).map_err(Existing::io)?;

    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        file.set_permissions(std::fs::Permissions::from_mode(0o600))
            .map_err(Existing::io)?;
    }

    match file.try_lock() {
        Ok(()) => {}
        Err(std::fs::TryLockError::WouldBlock) => {
            return Err(Existing::from_path(&path));
        }
        Err(error) => return Err(Existing::io(error.into())),
    }

    if let Err(error) = write_owner(&mut file, kind) {
        let _ = file.unlock();
        return Err(Existing::io(error));
    }
    Ok(InstanceGuard { file })
}

fn write_owner(file: &mut File, kind: InstanceKind) -> io::Result<()> {
    file.set_len(0)?;
    file.seek(io::SeekFrom::Start(0))?;
    writeln!(file, "{} {}", std::process::id(), kind.as_str())?;
    file.flush()
}

fn lock_path() -> PathBuf {
    runtime_file("lock")
}

/// Laufzeitdatei des angemeldeten Nutzers, z. B. Sperre (`lock`) oder Steuer-Socket (`ctl`).
pub(crate) fn runtime_file(extension: &str) -> PathBuf {
    if let Some(directory) = dirs::runtime_dir() {
        return directory.join(format!("rudi-fm.{extension}"));
    }
    #[cfg(unix)]
    {
        let uid = unsafe { libc::getuid() };
        std::env::temp_dir().join(format!("rudi-fm-{uid}.{extension}"))
    }
    #[cfg(not(unix))]
    {
        std::env::temp_dir().join(format!("rudi-fm.{extension}"))
    }
}

pub(crate) fn current_kind() -> InstanceKind {
    let gui = std::env::current_exe()
        .ok()
        .and_then(|path| path.file_stem().map(|name| name.to_ascii_lowercase()))
        .is_some_and(|name| name == "rudi-fm-gui");
    if gui {
        InstanceKind::Gui
    } else {
        InstanceKind::Tui
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::atomic::{AtomicU64, Ordering};

    static NEXT_PATH: AtomicU64 = AtomicU64::new(0);

    fn test_path() -> PathBuf {
        std::env::temp_dir().join(format!(
            "rudi-fm-instance-test-{}-{}.lock",
            std::process::id(),
            NEXT_PATH.fetch_add(1, Ordering::Relaxed)
        ))
    }

    #[test]
    fn second_handle_fails_until_guard_is_dropped() {
        let path = test_path();
        let guard = acquire_at(path.clone(), InstanceKind::Tui).expect("first lock");
        let existing = acquire_at(path.clone(), InstanceKind::Gui).unwrap_err();
        assert_eq!(existing.pid, Some(std::process::id()));
        assert_eq!(existing.kind, Some(InstanceKind::Tui));
        drop(guard);
        let reacquired = acquire_at(path.clone(), InstanceKind::Gui).expect("lock after drop");
        drop(reacquired);
        std::fs::remove_file(path).expect("remove test lock");
    }
}
