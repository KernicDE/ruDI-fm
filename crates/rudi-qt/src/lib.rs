#[cxx_qt::bridge]
pub mod qobject {
    unsafe extern "C++Qt" {
        include!(<QtCore/QAbstractListModel>);
        #[qobject]
        type QAbstractListModel;
        include!(<QtCore/QAbstractTableModel>);
        #[qobject]
        type QAbstractTableModel;
    }

    unsafe extern "C++" {
        include!("cxx-qt-lib/qhash.h");
        type QHash_i32_QByteArray = cxx_qt_lib::QHash<cxx_qt_lib::QHashPair_i32_QByteArray>;

        include!("cxx-qt-lib/qimage.h");
        type QImage = cxx_qt_lib::QImage;

        include!("cxx-qt-lib/qmodelindex.h");
        type QModelIndex = cxx_qt_lib::QModelIndex;

        include!("cxx-qt-lib/qstring.h");
        type QString = cxx_qt_lib::QString;

        include!("cxx-qt-lib/qvariant.h");
        type QVariant = cxx_qt_lib::QVariant;

        include!("cxx-qt-lib/qvector.h");
        type QVector_i32 = cxx_qt_lib::QVector<i32>;
    }

    extern "RustQt" {
        #[qobject]
        #[base = QAbstractListModel]
        type ChannelModel = super::ChannelModelRust;

        #[qobject]
        #[base = QAbstractTableModel]
        type ShowModel = super::ShowModelRust;

        #[qobject]
        #[qproperty(bool, playing)]
        #[qproperty(QString, title)]
        #[qproperty(QString, artist)]
        #[qproperty(QString, cover_url, cxx_name = "coverUrl")]
        #[qproperty(i32, volume, READ, WRITE = set_volume, NOTIFY)]
        #[qproperty(QString, status)]
        #[qproperty(QString, quality)]
        #[qproperty(i64, track_started, cxx_name = "trackStarted")]
        #[qproperty(QString, detail_name, cxx_name = "detailName")]
        #[qproperty(QString, detail_description, cxx_name = "detailDescription")]
        #[qproperty(QString, detail_tempo, cxx_name = "detailTempo")]
        #[qproperty(QString, detail_artists, cxx_name = "detailArtists")]
        #[qproperty(QString, detail_history, cxx_name = "detailHistory")]
        #[qproperty(QString, channel_name, cxx_name = "channelName")]
        #[qproperty(QString, channel_description, cxx_name = "channelDescription")]
        #[qproperty(QString, channel_tempo, cxx_name = "channelTempo")]
        #[qproperty(QString, channel_artists, cxx_name = "channelArtists")]
        type PlayerController = super::PlayerControllerRust;

        #[qobject]
        type CoverService = super::CoverServiceRust;

        #[qinvokable]
        #[cxx_override]
        fn data(self: &ChannelModel, index: &QModelIndex, role: i32) -> QVariant;

        #[qinvokable]
        #[cxx_override]
        #[cxx_name = "roleNames"]
        fn role_names(self: &ChannelModel) -> QHash_i32_QByteArray;

        #[qinvokable]
        #[cxx_override]
        #[cxx_name = "rowCount"]
        fn row_count(self: &ChannelModel, parent: &QModelIndex) -> i32;

        #[qinvokable]
        #[cxx_override]
        fn data(self: &ShowModel, index: &QModelIndex, role: i32) -> QVariant;

        #[qinvokable]
        #[cxx_override]
        #[cxx_name = "roleNames"]
        fn role_names(self: &ShowModel) -> QHash_i32_QByteArray;

        #[qinvokable]
        #[cxx_override]
        #[cxx_name = "rowCount"]
        fn row_count(self: &ShowModel, parent: &QModelIndex) -> i32;

        #[qinvokable]
        #[cxx_override]
        #[cxx_name = "columnCount"]
        fn column_count(self: &ShowModel, parent: &QModelIndex) -> i32;

        #[qinvokable]
        fn play(self: Pin<&mut PlayerController>, row: i32);

        #[qinvokable]
        #[cxx_name = "playShow"]
        fn play_show(self: Pin<&mut PlayerController>, show: i32);

        #[qinvokable]
        fn stop(self: Pin<&mut PlayerController>);

        #[qinvokable]
        fn toggle(self: Pin<&mut PlayerController>);

        #[qinvokable]
        fn next(self: Pin<&mut PlayerController>);

        #[qinvokable]
        fn prev(self: Pin<&mut PlayerController>);

        #[qinvokable]
        fn random(self: Pin<&mut PlayerController>);

        #[qinvokable]
        #[cxx_name = "setVolume"]
        fn set_volume(self: Pin<&mut PlayerController>, volume: i32);

        #[qinvokable]
        #[cxx_name = "toggleFavorite"]
        fn toggle_favorite(self: Pin<&mut PlayerController>, row: i32);

        #[qinvokable]
        fn select(self: Pin<&mut PlayerController>, row: i32);

        #[qinvokable]
        #[cxx_name = "selectShow"]
        fn select_show(self: Pin<&mut PlayerController>, row: i32);

        #[qinvokable]
        fn shutdown(self: Pin<&mut PlayerController>);

        #[qinvokable]
        fn request(self: &CoverService, url: QString, size: i32);
    }

    unsafe extern "RustQt" {
        #[inherit]
        fn index(self: &ChannelModel, row: i32, column: i32, parent: &QModelIndex) -> QModelIndex;

        #[inherit]
        fn index(self: &ShowModel, row: i32, column: i32, parent: &QModelIndex) -> QModelIndex;

        #[inherit]
        #[cxx_name = "beginResetModel"]
        unsafe fn begin_reset_model(self: Pin<&mut ChannelModel>);

        #[inherit]
        #[cxx_name = "endResetModel"]
        unsafe fn end_reset_model(self: Pin<&mut ChannelModel>);

        #[inherit]
        #[cxx_name = "beginResetModel"]
        unsafe fn begin_reset_model(self: Pin<&mut ShowModel>);

        #[inherit]
        #[cxx_name = "endResetModel"]
        unsafe fn end_reset_model(self: Pin<&mut ShowModel>);

        #[inherit]
        #[qsignal]
        #[cxx_name = "dataChanged"]
        fn data_changed(
            self: Pin<&mut ChannelModel>,
            top_left: &QModelIndex,
            bottom_right: &QModelIndex,
            roles: &QVector_i32,
        );

        #[inherit]
        #[qsignal]
        #[cxx_name = "dataChanged"]
        fn data_changed(
            self: Pin<&mut ShowModel>,
            top_left: &QModelIndex,
            bottom_right: &QModelIndex,
            roles: &QVector_i32,
        );

        #[qsignal]
        #[cxx_name = "coverReady"]
        fn cover_ready(self: Pin<&mut CoverService>, url: QString, size: i32, image: &QImage);
    }

    impl cxx_qt::Threading for ChannelModel {}
    impl cxx_qt::Initialize for ChannelModel {}
    impl cxx_qt::Threading for ShowModel {}
    impl cxx_qt::Initialize for ShowModel {}
    impl cxx_qt::Threading for PlayerController {}
    impl cxx_qt::Initialize for PlayerController {}
    impl cxx_qt::Threading for CoverService {}
}

use std::collections::HashSet;
use std::fs;
use std::hash::{Hash, Hasher};
use std::path::PathBuf;
use std::pin::Pin;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{Receiver, RecvTimeoutError, Sender, channel};
use std::sync::{Arc, Mutex, MutexGuard, OnceLock};
use std::time::{Duration, Instant};

use cxx_qt::{CxxQtType, Threading};
use cxx_qt_lib::{
    QByteArray, QHash, QHashPair_i32_QByteArray, QImage, QModelIndex, QString, QVariant, QVector,
};
use image::imageops::FilterType;
use rudi_core::config::{Config, State, cache_dir};
use rudi_core::{AppEvent, Row, Session, api};

const NAME_ROLE: i32 = 256;
const DESCRIPTION_ROLE: i32 = 257;
const TITLE_ROLE: i32 = 258;
const COVER_URL_ROLE: i32 = 259;
const FAVORITE_ROLE: i32 = 260;
const PLAYING_ROLE: i32 = 261;
const HEADER_ROLE: i32 = 262;
const GROUP_ROLE: i32 = 263;
const CHANNEL_INDEX_ROLE: i32 = 264;
const SHOW_NAME_ROLE: i32 = 265;
const SHOW_TIME_ROLE: i32 = 266;
const SHOW_CHANNEL_ROLE: i32 = 267;
const SHOW_LIVE_ROLE: i32 = 268;
const SHOW_HEADER_ROLE: i32 = 269;
const SHOW_INDEX_ROLE: i32 = 270;
const SHOW_CHANNEL_INDEX_ROLE: i32 = 271;
const TITLE_STATE_ROLE: i32 = 272;
const ACCESSIBLE_TEXT_ROLE: i32 = 11;

fn quality_label(quality: &str) -> String {
    match quality {
        "premium_high" => "MP3 320 kbit/s".to_string(),
        "premium" => "AAC 128 kbit/s".to_string(),
        "premium_medium" => "AAC 64 kbit/s".to_string(),
        other => other.to_string(),
    }
}

fn lock<T>(mutex: &Mutex<T>) -> MutexGuard<'_, T> {
    mutex
        .lock()
        .unwrap_or_else(std::sync::PoisonError::into_inner)
}

#[derive(Clone, Debug, Default, PartialEq)]
struct RowSnapshot {
    key: String,
    name: String,
    description: String,
    title: String,
    title_state: i32,
    cover_url: String,
    favorite: bool,
    playing: bool,
    header: bool,
    group: String,
    channel_index: i32,
}

#[derive(Clone, Debug, Default, PartialEq)]
struct ShowRowSnapshot {
    key: String,
    name: String,
    time: String,
    channel: String,
    live: bool,
    header: bool,
    show_index: i32,
    channel_index: i32,
}

#[derive(Clone, Debug, Default, PartialEq)]
struct DetailSnapshot {
    name: String,
    description: String,
    tempo: String,
    artists: String,
    history: String,
}

#[derive(Clone, Debug, Default, PartialEq)]
struct PlayerSnapshot {
    playing: bool,
    title: String,
    artist: String,
    cover_url: String,
    volume: i32,
    status: String,
    quality: String,
    track_started: i64,
    details: DetailSnapshot,
    channel: DetailSnapshot,
}

#[derive(Clone, Debug, Default, PartialEq)]
struct Snapshot {
    rows: Vec<RowSnapshot>,
    shows: Vec<ShowRowSnapshot>,
    player: PlayerSnapshot,
}

impl Snapshot {
    fn capture(runtime: &Runtime) -> Self {
        let guard = lock(&runtime.session);
        let Some(session) = guard.as_ref() else {
            return Self {
                rows: Vec::new(),
                shows: Vec::new(),
                player: PlayerSnapshot {
                    status: runtime.startup_error.clone(),
                    quality: quality_label(&runtime.quality),
                    ..PlayerSnapshot::default()
                },
            };
        };

        let playing_channel = session.playing.as_ref().map(|p| p.channel);
        let rows = session
            .rows
            .iter()
            .filter_map(|row| match row {
                Row::Header(name) => Some(RowSnapshot {
                    key: format!("header:{name}"),
                    name: name.clone(),
                    header: true,
                    channel_index: -1,
                    ..RowSnapshot::default()
                }),
                Row::Channel(index) => {
                    let channel = session.channels.get(*index)?;
                    let current = if playing_channel == Some(*index) {
                        session.playing.as_ref().map(|p| {
                            let (artist, title) = p.artist_title();
                            match (artist.is_empty(), title.is_empty()) {
                                (false, false) => format!("{artist} – {title}"),
                                (false, true) => artist,
                                _ => title,
                            }
                        })
                    } else {
                        None
                    };
                    let title = current
                        .filter(|title| !title.is_empty())
                        .or_else(|| {
                            session
                                .history
                                .get(&channel.id)
                                .and_then(|(_, tracks)| tracks.first())
                                .map(|track| track.display())
                        })
                        .unwrap_or_default();
                    let title_state = if !title.is_empty() {
                        1
                    } else if session.history_failed.contains(&channel.id)
                        || session.history.contains_key(&channel.id)
                    {
                        2
                    } else {
                        0
                    };
                    let cover_url = if playing_channel == Some(*index) {
                        session
                            .now_playing()
                            .cover_url
                            .or_else(|| channel.image.clone())
                    } else {
                        channel.image.clone()
                    };
                    Some(RowSnapshot {
                        key: channel.key.clone(),
                        name: channel.name.clone(),
                        description: session.desc(channel).to_string(),
                        title,
                        title_state,
                        cover_url: cover_url.unwrap_or_default(),
                        favorite: session.state.favorites.contains(&channel.key),
                        playing: playing_channel == Some(*index),
                        header: false,
                        group: session.group_of(channel),
                        channel_index: *index as i32,
                    })
                }
                Row::Show(_) => None,
            })
            .collect();

        let now_playing = session.now_playing();
        let (artist, title) = session
            .playing
            .as_ref()
            .map(|p| p.artist_title())
            .unwrap_or_default();
        let cover_url = now_playing
            .cover_url
            .or_else(|| {
                session
                    .selected_channel()
                    .and_then(|index| session.channels.get(index))
                    .and_then(|channel| channel.image.clone())
            })
            .unwrap_or_default();
        let status = session
            .status
            .as_ref()
            .map(|(message, _)| message.clone())
            .unwrap_or_else(|| {
                if session.loading {
                    "Kanäle werden geladen …".to_string()
                } else {
                    String::new()
                }
            });
        let now = rudi_core::nowplaying::unix_now();
        let shows = session
            .show_rows()
            .0
            .iter()
            .filter_map(|row| match row {
                Row::Header(name) => Some(ShowRowSnapshot {
                    key: format!("header:{name}"),
                    name: name.clone(),
                    header: true,
                    show_index: -1,
                    channel_index: -1,
                    ..ShowRowSnapshot::default()
                }),
                Row::Show(show_index) => {
                    let show = session.shows.get(*show_index)?;
                    let channel_index = session.show_channel(*show_index)?;
                    let live = show.next_start > 0 && show.next_start <= now && now < show.next_end;
                    Some(ShowRowSnapshot {
                        key: format!("show:{}:{}", show.slug, show.channel_id),
                        name: show.name.clone(),
                        time: if live {
                            "LIVE".to_string()
                        } else {
                            rudi_core::hm(show.next_start)
                        },
                        channel: session.channels.get(channel_index)?.name.clone(),
                        live,
                        header: false,
                        show_index: *show_index as i32,
                        channel_index: channel_index as i32,
                    })
                }
                Row::Channel(_) => None,
            })
            .collect();
        let detail_show = *lock(&runtime.detail_show);
        let details = if let Some(show_index) = detail_show {
            session
                .shows
                .get(show_index)
                .map(|show| DetailSnapshot {
                    name: show.name.clone(),
                    description: session
                        .show_desc
                        .get(&show.slug)
                        .cloned()
                        .unwrap_or_default(),
                    ..DetailSnapshot::default()
                })
                .unwrap_or_default()
        } else {
            lock(&runtime.detail_channel)
                .or_else(|| session.selected_channel())
                .and_then(|index| {
                    let channel = session.channels.get(index)?;
                    let info = session.info(channel);
                    let history = session
                        .history
                        .get(&channel.id)
                        .map(|(_, tracks)| {
                            tracks
                                .iter()
                                .take(30)
                                .map(|track| {
                                    format!(
                                        "{} {}  {}",
                                        rudi_core::date(track.started),
                                        rudi_core::hm(track.started),
                                        track.display()
                                    )
                                })
                                .collect::<Vec<_>>()
                                .join("\n")
                        })
                        .filter(|history| !history.is_empty())
                        .unwrap_or_else(|| "Lade Titelverlauf …".to_string());
                    Some(DetailSnapshot {
                        name: channel.name.clone(),
                        description: session.desc(channel).to_string(),
                        tempo: info.map(|info| info.tempo.clone()).unwrap_or_default(),
                        artists: info
                            .map(|info| info.artists.clone())
                            .unwrap_or_else(|| channel.artists.join(", ")),
                        history,
                    })
                })
                .unwrap_or_default()
        };
        let channel = playing_channel
            .or_else(|| *lock(&runtime.detail_channel))
            .or_else(|| session.selected_channel())
            .and_then(|index| {
                let channel = session.channels.get(index)?;
                let info = session.info(channel);
                Some(DetailSnapshot {
                    name: channel.name.clone(),
                    description: session.desc(channel).to_string(),
                    tempo: info.map(|info| info.tempo.clone()).unwrap_or_default(),
                    artists: info
                        .map(|info| info.artists.clone())
                        .unwrap_or_else(|| channel.artists.join(", ")),
                    history: String::new(),
                })
            })
            .unwrap_or_default();
        Self {
            rows,
            shows,
            player: PlayerSnapshot {
                playing: session.playing.is_some(),
                title,
                artist,
                cover_url,
                volume: session.state.volume as i32,
                status,
                quality: quality_label(&session.cfg.quality),
                track_started: session
                    .playing
                    .as_ref()
                    .map_or(0, |playing| playing.heard_start),
                details,
                channel,
            },
        }
    }
}

struct ModelRow {
    name: QString,
    description: QString,
    title: QString,
    title_state: i32,
    cover_url: QString,
    favorite: bool,
    playing: bool,
    header: bool,
    group: QString,
    channel_index: i32,
}

impl From<RowSnapshot> for ModelRow {
    fn from(row: RowSnapshot) -> Self {
        Self {
            name: QString::from(&row.name),
            description: QString::from(&row.description),
            title: QString::from(&row.title),
            title_state: row.title_state,
            cover_url: QString::from(&row.cover_url),
            favorite: row.favorite,
            playing: row.playing,
            header: row.header,
            group: QString::from(&row.group),
            channel_index: row.channel_index,
        }
    }
}

struct RowChange {
    row: i32,
    data: RowSnapshot,
    roles: Vec<i32>,
}

struct ModelUpdate {
    reset: bool,
    rows: Vec<RowSnapshot>,
    changes: Vec<RowChange>,
}

struct ShowModelRow {
    name: QString,
    time: QString,
    channel: QString,
    live: bool,
    header: bool,
    show_index: i32,
    channel_index: i32,
}

impl From<ShowRowSnapshot> for ShowModelRow {
    fn from(row: ShowRowSnapshot) -> Self {
        Self {
            name: QString::from(&row.name),
            time: QString::from(&row.time),
            channel: QString::from(&row.channel),
            live: row.live,
            header: row.header,
            show_index: row.show_index,
            channel_index: row.channel_index,
        }
    }
}

struct ShowRowChange {
    row: i32,
    data: ShowRowSnapshot,
    roles: Vec<i32>,
}

struct ShowModelUpdate {
    reset: bool,
    rows: Vec<ShowRowSnapshot>,
    changes: Vec<ShowRowChange>,
}

pub struct ChannelModelRust {
    runtime: Arc<Runtime>,
    rows: Vec<ModelRow>,
}

impl Default for ChannelModelRust {
    fn default() -> Self {
        Self {
            runtime: Runtime::shared(),
            rows: Vec::new(),
        }
    }
}

pub struct ShowModelRust {
    runtime: Arc<Runtime>,
    rows: Vec<ShowModelRow>,
}

impl Default for ShowModelRust {
    fn default() -> Self {
        Self {
            runtime: Runtime::shared(),
            rows: Vec::new(),
        }
    }
}

#[derive(Default)]
pub struct PlayerControllerRust {
    runtime: Option<Arc<Runtime>>,
    playing: bool,
    title: QString,
    artist: QString,
    cover_url: QString,
    volume: i32,
    status: QString,
    quality: QString,
    track_started: i64,
    detail_name: QString,
    detail_description: QString,
    detail_tempo: QString,
    detail_artists: QString,
    detail_history: QString,
    channel_name: QString,
    channel_description: QString,
    channel_tempo: QString,
    channel_artists: QString,
}

struct Runtime {
    session: Arc<Mutex<Option<Session>>>,
    startup_error: String,
    quality: String,
    model_thread: Mutex<Option<cxx_qt::CxxQtThread<qobject::ChannelModel>>>,
    show_thread: Mutex<Option<cxx_qt::CxxQtThread<qobject::ShowModel>>>,
    player_thread: Mutex<Option<cxx_qt::CxxQtThread<qobject::PlayerController>>>,
    detail_channel: Mutex<Option<usize>>,
    detail_show: Mutex<Option<usize>>,
    previous: Mutex<Snapshot>,
    stopping: AtomicBool,
}

impl Runtime {
    fn shared() -> Arc<Self> {
        static RUNTIME: OnceLock<Arc<Runtime>> = OnceLock::new();
        RUNTIME.get_or_init(Self::new).clone()
    }

    fn new() -> Arc<Self> {
        let selftest = std::env::args().any(|argument| argument == "--selftest");
        let (mut config, startup_error) = match Config::load() {
            Ok(config) => (config, String::new()),
            Err(error) => (Config::default(), error.to_string()),
        };
        if selftest || config.listen_key.is_empty() {
            config.autoplay = false;
        }
        let quality = config.quality.clone();

        let mut state = State::load();
        if selftest {
            state.favorites.clear();
        }
        let (tx, rx) = channel();
        let session = match Session::new(config, state, tx) {
            Ok(mut session) => {
                if !startup_error.is_empty() {
                    session.set_status(startup_error.clone());
                }
                Some(session)
            }
            Err(error) => {
                return Arc::new(Self {
                    session: Arc::new(Mutex::new(None)),
                    startup_error: error.to_string(),
                    quality,
                    model_thread: Mutex::new(None),
                    show_thread: Mutex::new(None),
                    player_thread: Mutex::new(None),
                    detail_channel: Mutex::new(None),
                    detail_show: Mutex::new(None),
                    previous: Mutex::new(Snapshot::default()),
                    stopping: AtomicBool::new(false),
                });
            }
        };

        let runtime = Arc::new(Self {
            session: Arc::new(Mutex::new(session)),
            startup_error,
            quality,
            model_thread: Mutex::new(None),
            show_thread: Mutex::new(None),
            player_thread: Mutex::new(None),
            detail_channel: Mutex::new(None),
            detail_show: Mutex::new(None),
            previous: Mutex::new(Snapshot::default()),
            stopping: AtomicBool::new(false),
        });
        runtime.spawn_event_thread(rx);
        runtime
    }

    fn spawn_event_thread(self: &Arc<Self>, rx: Receiver<AppEvent>) {
        let runtime = Arc::clone(self);
        std::thread::spawn(move || {
            let mut next_tick = Instant::now() + Duration::from_secs(1);
            while !runtime.stopping.load(Ordering::Relaxed) {
                let timeout = next_tick.saturating_duration_since(Instant::now());
                let event = match rx.recv_timeout(timeout) {
                    Ok(event) => Some(event),
                    Err(RecvTimeoutError::Timeout) => None,
                    Err(RecvTimeoutError::Disconnected) => break,
                };
                {
                    let mut guard = lock(&runtime.session);
                    let Some(session) = guard.as_mut() else { break };
                    if let Some(event) = event {
                        session.handle(event);
                    } else {
                        session.tick();
                        next_tick = Instant::now() + Duration::from_secs(1);
                    }
                }
                runtime.publish_current();
            }
        });
    }

    fn register_model(&self, qt_thread: cxx_qt::CxxQtThread<qobject::ChannelModel>) {
        *lock(&self.model_thread) = Some(qt_thread);
        let snapshot = Snapshot::capture(self);
        if let Some(qt_thread) = lock(&self.model_thread).as_ref() {
            let update = ModelUpdate {
                reset: true,
                rows: snapshot.rows.clone(),
                changes: Vec::new(),
            };
            let _ = qt_thread.queue(|mut model| model.as_mut().apply_update(update));
        }
        *lock(&self.previous) = snapshot;
    }

    fn register_show_model(&self, qt_thread: cxx_qt::CxxQtThread<qobject::ShowModel>) {
        *lock(&self.show_thread) = Some(qt_thread);
        let snapshot = Snapshot::capture(self);
        if let Some(qt_thread) = lock(&self.show_thread).as_ref() {
            let update = ShowModelUpdate {
                reset: true,
                rows: snapshot.shows.clone(),
                changes: Vec::new(),
            };
            let _ = qt_thread.queue(|mut model| model.as_mut().apply_update(update));
        }
        *lock(&self.previous) = snapshot;
    }

    fn register_player(&self, qt_thread: cxx_qt::CxxQtThread<qobject::PlayerController>) {
        *lock(&self.player_thread) = Some(qt_thread);
        let snapshot = Snapshot::capture(self);
        if let Some(qt_thread) = lock(&self.player_thread).as_ref() {
            let player = snapshot.player.clone();
            let _ = qt_thread.queue(|mut controller| Self::apply_player(&mut controller, player));
        }
        *lock(&self.previous) = snapshot;
    }

    fn publish_current(&self) {
        if self.stopping.load(Ordering::Relaxed) {
            return;
        }
        let snapshot = Snapshot::capture(self);
        let mut previous = lock(&self.previous);
        if *previous == snapshot {
            return;
        }
        self.publish_model(&previous.rows, &snapshot.rows);
        if previous.shows != snapshot.shows {
            self.publish_shows(&previous.shows, &snapshot.shows);
        }
        if previous.player != snapshot.player
            && let Some(qt_thread) = lock(&self.player_thread).as_ref()
        {
            let player = snapshot.player.clone();
            let _ = qt_thread.queue(|mut controller| Self::apply_player(&mut controller, player));
        }
        *previous = snapshot;
    }

    fn publish_model(&self, previous: &[RowSnapshot], next: &[RowSnapshot]) {
        let qt_thread = lock(&self.model_thread).as_ref().cloned();
        let Some(qt_thread) = qt_thread else { return };
        let structure_changed = previous.len() != next.len()
            || previous.iter().zip(next).any(|(old, new)| {
                old.key != new.key || old.header != new.header || old.group != new.group
            });
        let update = if structure_changed {
            ModelUpdate {
                reset: true,
                rows: next.to_vec(),
                changes: Vec::new(),
            }
        } else {
            let changes = previous
                .iter()
                .zip(next)
                .enumerate()
                .filter(|(_, (old, new))| old != new)
                .map(|(row, (old, new))| {
                    let mut roles = Vec::new();
                    if old.name != new.name {
                        roles.extend([0, NAME_ROLE, ACCESSIBLE_TEXT_ROLE]);
                    }
                    if old.description != new.description {
                        roles.push(DESCRIPTION_ROLE);
                    }
                    if old.title != new.title {
                        roles.extend([TITLE_ROLE, ACCESSIBLE_TEXT_ROLE]);
                    }
                    if old.title_state != new.title_state {
                        roles.extend([TITLE_STATE_ROLE, ACCESSIBLE_TEXT_ROLE]);
                    }
                    if old.cover_url != new.cover_url {
                        roles.push(COVER_URL_ROLE);
                    }
                    if old.favorite != new.favorite {
                        roles.extend([FAVORITE_ROLE, ACCESSIBLE_TEXT_ROLE]);
                    }
                    if old.playing != new.playing {
                        roles.extend([PLAYING_ROLE, ACCESSIBLE_TEXT_ROLE]);
                    }
                    if old.channel_index != new.channel_index {
                        roles.push(CHANNEL_INDEX_ROLE);
                    }
                    RowChange {
                        row: row as i32,
                        data: new.clone(),
                        roles,
                    }
                })
                .collect();
            ModelUpdate {
                reset: false,
                rows: Vec::new(),
                changes,
            }
        };
        if update.reset || !update.changes.is_empty() {
            let _ = qt_thread.queue(|mut model| model.as_mut().apply_update(update));
        }
    }

    fn publish_shows(&self, previous: &[ShowRowSnapshot], next: &[ShowRowSnapshot]) {
        let qt_thread = lock(&self.show_thread).as_ref().cloned();
        let Some(qt_thread) = qt_thread else { return };
        let structure_changed = previous.len() != next.len()
            || previous
                .iter()
                .zip(next)
                .any(|(old, new)| old.key != new.key || old.header != new.header);
        let update = if structure_changed {
            ShowModelUpdate {
                reset: true,
                rows: next.to_vec(),
                changes: Vec::new(),
            }
        } else {
            let changes = previous
                .iter()
                .zip(next)
                .enumerate()
                .filter(|(_, (old, new))| old != new)
                .map(|(row, (old, new))| {
                    let mut roles = Vec::new();
                    if old.name != new.name {
                        roles.extend([0, SHOW_NAME_ROLE]);
                    }
                    if old.time != new.time {
                        roles.extend([0, SHOW_TIME_ROLE]);
                    }
                    if old.channel != new.channel {
                        roles.extend([0, SHOW_CHANNEL_ROLE]);
                    }
                    if old.live != new.live {
                        roles.push(SHOW_LIVE_ROLE);
                    }
                    if old.show_index != new.show_index {
                        roles.push(SHOW_INDEX_ROLE);
                    }
                    if old.channel_index != new.channel_index {
                        roles.push(SHOW_CHANNEL_INDEX_ROLE);
                    }
                    ShowRowChange {
                        row: row as i32,
                        data: new.clone(),
                        roles,
                    }
                })
                .collect();
            ShowModelUpdate {
                reset: false,
                rows: Vec::new(),
                changes,
            }
        };
        if update.reset || !update.changes.is_empty() {
            let _ = qt_thread.queue(|mut model| model.as_mut().apply_update(update));
        }
    }

    fn apply_player(
        controller: &mut Pin<&mut qobject::PlayerController>,
        snapshot: PlayerSnapshot,
    ) {
        controller.as_mut().set_playing(snapshot.playing);
        controller
            .as_mut()
            .set_title(QString::from(&snapshot.title));
        controller
            .as_mut()
            .set_artist(QString::from(&snapshot.artist));
        controller
            .as_mut()
            .set_cover_url(QString::from(&snapshot.cover_url));
        controller
            .as_mut()
            .set_status(QString::from(&snapshot.status));
        controller
            .as_mut()
            .set_quality(QString::from(&snapshot.quality));
        controller
            .as_mut()
            .set_track_started(snapshot.track_started);
        controller
            .as_mut()
            .set_detail_name(QString::from(&snapshot.details.name));
        controller
            .as_mut()
            .set_detail_description(QString::from(&snapshot.details.description));
        controller
            .as_mut()
            .set_detail_tempo(QString::from(&snapshot.details.tempo));
        controller
            .as_mut()
            .set_detail_artists(QString::from(&snapshot.details.artists));
        controller
            .as_mut()
            .set_detail_history(QString::from(&snapshot.details.history));
        controller
            .as_mut()
            .set_channel_name(QString::from(&snapshot.channel.name));
        controller
            .as_mut()
            .set_channel_description(QString::from(&snapshot.channel.description));
        controller
            .as_mut()
            .set_channel_tempo(QString::from(&snapshot.channel.tempo));
        controller
            .as_mut()
            .set_channel_artists(QString::from(&snapshot.channel.artists));
        controller.as_mut().rust_mut().volume = snapshot.volume;
        controller.as_mut().volume_changed();
    }

    fn with_session(&self, action: impl FnOnce(&mut Session)) {
        {
            let mut guard = lock(&self.session);
            if let Some(session) = guard.as_mut() {
                action(session);
            }
        }
        self.publish_current();
    }

    fn shutdown(&self) {
        self.stopping.store(true, Ordering::Relaxed);
        lock(&self.session).take();
    }
}

impl qobject::ChannelModel {
    pub fn data(&self, index: &QModelIndex, role: i32) -> QVariant {
        let row = index.row();
        if row < 0 || index.column() != 0 {
            return QVariant::default();
        }
        let Some(channel) = self.rows.get(row as usize) else {
            return QVariant::default();
        };
        match role {
            0 | NAME_ROLE => QVariant::from(&channel.name),
            3 | DESCRIPTION_ROLE => QVariant::from(&channel.description),
            ACCESSIBLE_TEXT_ROLE if !channel.header => {
                let title = if channel.title.is_empty() {
                    match channel.title_state {
                        0 => "Lädt …".to_string(),
                        _ => "Titel nicht verfügbar".to_string(),
                    }
                } else {
                    channel.title.to_string()
                };
                QVariant::from(&QString::from(format!(
                    "{}, {}, {}, {}",
                    channel.name,
                    title,
                    if channel.favorite {
                        "Favorit"
                    } else {
                        "kein Favorit"
                    },
                    if channel.playing {
                        "läuft gerade"
                    } else {
                        "läuft nicht"
                    }
                )))
            }
            TITLE_ROLE => QVariant::from(&channel.title),
            TITLE_STATE_ROLE => QVariant::from(&channel.title_state),
            COVER_URL_ROLE => QVariant::from(&channel.cover_url),
            FAVORITE_ROLE => QVariant::from(&channel.favorite),
            PLAYING_ROLE => QVariant::from(&channel.playing),
            HEADER_ROLE => QVariant::from(&channel.header),
            GROUP_ROLE => QVariant::from(&channel.group),
            CHANNEL_INDEX_ROLE => QVariant::from(&channel.channel_index),
            _ => QVariant::default(),
        }
    }

    pub fn role_names(&self) -> QHash<QHashPair_i32_QByteArray> {
        let mut roles = QHash::default();
        roles.insert(NAME_ROLE, QByteArray::from("name"));
        roles.insert(DESCRIPTION_ROLE, QByteArray::from("description"));
        roles.insert(TITLE_ROLE, QByteArray::from("title"));
        roles.insert(TITLE_STATE_ROLE, QByteArray::from("titleState"));
        roles.insert(COVER_URL_ROLE, QByteArray::from("coverUrl"));
        roles.insert(FAVORITE_ROLE, QByteArray::from("favorite"));
        roles.insert(PLAYING_ROLE, QByteArray::from("playing"));
        roles.insert(HEADER_ROLE, QByteArray::from("header"));
        roles.insert(GROUP_ROLE, QByteArray::from("group"));
        roles.insert(CHANNEL_INDEX_ROLE, QByteArray::from("channelIndex"));
        roles
    }

    pub fn row_count(&self, parent: &QModelIndex) -> i32 {
        if parent.is_valid() {
            0
        } else {
            self.rows.len() as i32
        }
    }

    fn apply_update(self: Pin<&mut Self>, update: ModelUpdate) {
        if update.reset {
            let mut this = self;
            unsafe { this.as_mut().begin_reset_model() };
            this.as_mut().rust_mut().rows = update.rows.into_iter().map(ModelRow::from).collect();
            unsafe { this.as_mut().end_reset_model() };
            return;
        }

        let mut this = self;
        for change in update.changes {
            let row = change.row as usize;
            if row >= this.rows.len() {
                continue;
            }
            this.as_mut().rust_mut().rows[row] = ModelRow::from(change.data);
            let index = this.index(change.row, 0, &QModelIndex::default());
            let mut roles = QVector::<i32>::default();
            for role in change.roles {
                roles.append(role);
            }
            this.as_mut().data_changed(&index, &index, &roles);
        }
    }
}

impl cxx_qt::Initialize for qobject::ChannelModel {
    fn initialize(self: Pin<&mut Self>) {
        let runtime = self.as_ref().runtime.clone();
        runtime.register_model(self.as_ref().qt_thread());
    }
}

impl qobject::ShowModel {
    pub fn data(&self, index: &QModelIndex, role: i32) -> QVariant {
        let row = index.row();
        let column = index.column();
        if row < 0 || !(0..3).contains(&column) {
            return QVariant::default();
        }
        let Some(show) = self.rows.get(row as usize) else {
            return QVariant::default();
        };
        if role == 0 {
            return match column {
                0 => QVariant::from(if show.header { &show.name } else { &show.time }),
                1 if !show.header => QVariant::from(&show.name),
                2 if !show.header => QVariant::from(&show.channel),
                _ => QVariant::default(),
            };
        }
        match role {
            SHOW_NAME_ROLE => QVariant::from(&show.name),
            SHOW_TIME_ROLE => QVariant::from(&show.time),
            SHOW_CHANNEL_ROLE => QVariant::from(&show.channel),
            SHOW_LIVE_ROLE => QVariant::from(&show.live),
            SHOW_HEADER_ROLE => QVariant::from(&show.header),
            SHOW_INDEX_ROLE => QVariant::from(&show.show_index),
            SHOW_CHANNEL_INDEX_ROLE => QVariant::from(&show.channel_index),
            _ => QVariant::default(),
        }
    }

    pub fn role_names(&self) -> QHash<QHashPair_i32_QByteArray> {
        let mut roles = QHash::default();
        roles.insert(SHOW_NAME_ROLE, QByteArray::from("name"));
        roles.insert(SHOW_TIME_ROLE, QByteArray::from("time"));
        roles.insert(SHOW_CHANNEL_ROLE, QByteArray::from("channel"));
        roles.insert(SHOW_LIVE_ROLE, QByteArray::from("live"));
        roles.insert(SHOW_HEADER_ROLE, QByteArray::from("header"));
        roles.insert(SHOW_INDEX_ROLE, QByteArray::from("showIndex"));
        roles.insert(SHOW_CHANNEL_INDEX_ROLE, QByteArray::from("channelIndex"));
        roles
    }

    pub fn row_count(&self, parent: &QModelIndex) -> i32 {
        if parent.is_valid() {
            0
        } else {
            self.rows.len() as i32
        }
    }

    pub fn column_count(&self, parent: &QModelIndex) -> i32 {
        if parent.is_valid() { 0 } else { 3 }
    }

    fn apply_update(self: Pin<&mut Self>, update: ShowModelUpdate) {
        if update.reset {
            let mut this = self;
            unsafe { this.as_mut().begin_reset_model() };
            this.as_mut().rust_mut().rows =
                update.rows.into_iter().map(ShowModelRow::from).collect();
            unsafe { this.as_mut().end_reset_model() };
            return;
        }

        let mut this = self;
        for change in update.changes {
            let row = change.row as usize;
            if row >= this.rows.len() {
                continue;
            }
            this.as_mut().rust_mut().rows[row] = ShowModelRow::from(change.data);
            let top_left = this.index(change.row, 0, &QModelIndex::default());
            let bottom_right = this.index(change.row, 2, &QModelIndex::default());
            let mut roles = QVector::<i32>::default();
            for role in change.roles {
                roles.append(role);
            }
            this.as_mut().data_changed(&top_left, &bottom_right, &roles);
        }
    }
}

impl cxx_qt::Initialize for qobject::ShowModel {
    fn initialize(self: Pin<&mut Self>) {
        let runtime = self.as_ref().runtime.clone();
        runtime.register_show_model(self.as_ref().qt_thread());
    }
}

impl qobject::PlayerController {
    fn runtime(&self) -> Arc<Runtime> {
        self.runtime
            .as_ref()
            .expect("PlayerController initialized")
            .clone()
    }

    pub fn play(self: Pin<&mut Self>, row: i32) {
        self.runtime().with_session(|session| {
            let Ok(channel) = usize::try_from(row) else {
                return;
            };
            if session.channels.get(channel).is_some() {
                session.select_channel(channel);
                session.play_channel(channel);
            }
        });
    }

    pub fn play_show(self: Pin<&mut Self>, show: i32) {
        self.runtime().with_session(|session| {
            let Ok(show) = usize::try_from(show) else {
                return;
            };
            if session.shows.get(show).is_some_and(|show| show.live)
                && let Some(channel) = session.show_channel(show)
            {
                session.select_channel(channel);
                session.play_channel(channel);
            }
        });
    }

    pub fn stop(self: Pin<&mut Self>) {
        self.runtime().with_session(Session::stop);
    }

    pub fn toggle(self: Pin<&mut Self>) {
        self.runtime().with_session(Session::toggle);
    }

    pub fn next(self: Pin<&mut Self>) {
        self.runtime().with_session(|session| session.skip(true));
    }

    pub fn prev(self: Pin<&mut Self>) {
        self.runtime().with_session(|session| session.skip(false));
    }

    pub fn random(self: Pin<&mut Self>) {
        self.runtime().with_session(Session::play_random);
    }

    pub fn set_volume(self: Pin<&mut Self>, volume: i32) {
        self.runtime().with_session(|session| {
            let target = i64::from(volume);
            session.change_volume(target - session.state.volume);
        });
    }

    pub fn toggle_favorite(self: Pin<&mut Self>, row: i32) {
        self.runtime().with_session(|session| {
            if let Ok(channel) = usize::try_from(row) {
                session.toggle_favorite_channel(channel);
            }
        });
    }

    pub fn select(self: Pin<&mut Self>, row: i32) {
        let runtime = self.runtime();
        runtime.with_session(|session| {
            let Ok(channel) = usize::try_from(row) else {
                return;
            };
            if session.channels.get(channel).is_some() {
                *lock(&runtime.detail_channel) = Some(channel);
                *lock(&runtime.detail_show) = None;
                session.select_channel(channel);
            }
        });
    }

    pub fn select_show(self: Pin<&mut Self>, row: i32) {
        let runtime = self.runtime();
        runtime.with_session(|session| {
            let Ok(show) = usize::try_from(row) else {
                return;
            };
            if session.shows.get(show).is_some() {
                *lock(&runtime.detail_channel) = None;
                *lock(&runtime.detail_show) = Some(show);
                session.request_show_description(show);
            }
        });
    }

    pub fn shutdown(self: Pin<&mut Self>) {
        self.runtime().shutdown();
    }
}

impl cxx_qt::Initialize for qobject::PlayerController {
    fn initialize(mut self: Pin<&mut Self>) {
        let runtime = Runtime::shared();
        self.as_mut().rust_mut().runtime = Some(Arc::clone(&runtime));
        runtime.register_player(self.as_ref().qt_thread());
    }
}

#[derive(Clone, Debug, Hash, PartialEq, Eq)]
struct CoverKey {
    url: String,
    size: u32,
}

struct CoverJob {
    key: CoverKey,
    qt_thread: cxx_qt::CxxQtThread<qobject::CoverService>,
    pending: Arc<Mutex<HashSet<CoverKey>>>,
}

pub struct CoverServiceRust {
    request_tx: Sender<CoverJob>,
    pending: Arc<Mutex<HashSet<CoverKey>>>,
}

impl Default for CoverServiceRust {
    fn default() -> Self {
        let (request_tx, request_rx) = channel::<CoverJob>();
        let request_rx = Arc::new(Mutex::new(request_rx));
        for _ in 0..4 {
            let request_rx = Arc::clone(&request_rx);
            std::thread::spawn(move || cover_worker(request_rx));
        }
        Self {
            request_tx,
            pending: Arc::new(Mutex::new(HashSet::new())),
        }
    }
}

impl qobject::CoverService {
    pub fn request(&self, url: QString, size: i32) {
        let key = CoverKey {
            url: url.to_string(),
            size: size.clamp(16, 512) as u32,
        };
        if key.url.is_empty() || !lock(&self.pending).insert(key.clone()) {
            return;
        }
        let job = CoverJob {
            key: key.clone(),
            qt_thread: self.qt_thread(),
            pending: self.pending.clone(),
        };
        if self.request_tx.send(job).is_err() {
            lock(&self.pending).remove(&key);
        }
    }
}

fn cover_worker(request_rx: Arc<Mutex<Receiver<CoverJob>>>) {
    loop {
        let job = {
            let result = lock(&request_rx).recv();
            match result {
                Ok(job) => job,
                Err(_) => break,
            }
        };
        let image = load_cover(&job.key);
        let pending = job.pending.clone();
        let key = job.key.clone();
        let queued = job.qt_thread.queue(move |mut service| {
            lock(&job.pending).remove(&job.key);
            let image = image.map(QImage::from).unwrap_or_default();
            service
                .as_mut()
                .cover_ready(QString::from(&job.key.url), job.key.size as i32, &image);
        });
        if queued.is_err() {
            lock(&pending).remove(&key);
        }
    }
}

fn cover_path(key: &CoverKey) -> PathBuf {
    let mut hasher = std::collections::hash_map::DefaultHasher::new();
    key.hash(&mut hasher);
    cache_dir()
        .join("covers")
        .join(format!("{:x}-{}.rgba", hasher.finish(), key.size))
}

fn load_cover(key: &CoverKey) -> Option<image::RgbaImage> {
    let path = cover_path(key);
    let expected = key.size as usize * key.size as usize * 4;
    if let Ok(bytes) = fs::read(&path)
        && bytes.len() == expected
    {
        return image::RgbaImage::from_raw(key.size, key.size, bytes);
    }

    let bytes = api::get_bytes(&key.url).ok()?;
    let image = image::load_from_memory(&bytes)
        .ok()?
        .resize_to_fill(key.size, key.size, FilterType::Lanczos3)
        .to_rgba8();
    if let Some(parent) = path.parent() {
        let _ = fs::create_dir_all(parent);
    }
    let _ = fs::write(path, image.as_raw());
    Some(image)
}

#[repr(C)]
pub struct RudiExisting {
    pub pid: u32,
    pub kind: i32,
    pub error: i32,
}

/// # Safety
/// `existing` must be null or point to writable `RudiExisting` storage.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn rudi_instance_acquire(
    existing: *mut RudiExisting,
) -> *mut rudi_core::instance::InstanceGuard {
    match rudi_core::instance::acquire() {
        Ok(guard) => Box::into_raw(Box::new(guard)),
        Err(error) => {
            if !existing.is_null() {
                let kind = match error.kind {
                    Some(rudi_core::instance::InstanceKind::Tui) => 1,
                    Some(rudi_core::instance::InstanceKind::Gui) => 2,
                    None => 0,
                };
                let info = RudiExisting {
                    pid: error.pid.unwrap_or(0),
                    kind,
                    error: i32::from(error.error.is_some()),
                };
                unsafe { existing.write(info) };
            }
            std::ptr::null_mut()
        }
    }
}

/// # Safety
/// `guard` must be null or a live pointer returned by `rudi_instance_acquire`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn rudi_instance_release(guard: *mut rudi_core::instance::InstanceGuard) {
    if !guard.is_null() {
        unsafe { drop(Box::from_raw(guard)) };
    }
}
