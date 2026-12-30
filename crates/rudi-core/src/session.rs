use std::collections::{HashMap, HashSet};
use std::sync::mpsc::Sender;
use std::thread;
use std::time::{Duration, Instant};

use souvlaki::MediaControlEvent;

use crate::AppEvent;
use crate::api::{self, Channel, Show, Track};
use crate::config::{Config, State};
use crate::data::Catalog;
use crate::i18n::tr;
use crate::nowplaying::{NowPlaying, Publisher, unix_now};
use crate::player::{Player, PlayerEvent};
use crate::remote::{self, Command, Reply};
use crate::stats::{self, Entry, Period, Stats};

const HISTORY_MAX_AGE: Duration = Duration::from_secs(60);
const HISTORY_ALL_INTERVAL: Duration = Duration::from_millis(500);
const SELECT_DEBOUNCE: Duration = Duration::from_millis(350);
const STATUS_TTL: Duration = Duration::from_secs(6);
const MATCH_RETRY: Duration = Duration::from_millis(1500);
const SHOWS_REFRESH: Duration = Duration::from_secs(300);

#[derive(Debug, Clone, PartialEq)]
pub enum Row {
    Header(String),
    Channel(usize),
    /// Index into `Session::shows`; plays the show's channel.
    Show(usize),
}

impl Row {
    pub fn is_item(&self) -> bool {
        !matches!(self, Row::Header(_))
    }
}

/// Local time `HH:MM` of a unix timestamp.
pub fn hm(ts: i64) -> String {
    local(ts).format("%H:%M").to_string()
}

/// Local date `DD.MM.` of a unix timestamp.
pub fn date(ts: i64) -> String {
    local(ts).format("%d.%m.").to_string()
}

/// Short weekday name in the UI language.
pub fn weekday(ts: i64) -> &'static str {
    use chrono::Datelike;
    let w = local(ts).weekday().num_days_from_monday() as usize;
    if crate::i18n::en() { ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"][w] } else { ["Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"][w] }
}

fn local(ts: i64) -> chrono::DateTime<chrono::Local> {
    chrono::DateTime::from_timestamp(ts, 0).unwrap_or_default().with_timezone(&chrono::Local)
}

fn day_label(ts: i64) -> String {
    let days = (local(ts).date_naive() - chrono::Local::now().date_naive()).num_days();
    match days {
        0 => format!("{} · {} {}", tr("Heute", "Today"), weekday(ts), date(ts)),
        1 => format!("{} · {} {}", tr("Morgen", "Tomorrow"), weekday(ts), date(ts)),
        _ => format!("{} {}", weekday(ts), date(ts)),
    }
}

pub struct Playing {
    pub channel: usize,
    urls: Vec<String>,
    url_idx: usize,
    failures: u32,
    retry_at: Option<Instant>,
    /// Audio actually flowing.
    pub audio: bool,
    pub icy: String,
    /// Unix time the current ICY title was first heard.
    pub heard_start: i64,
    /// API track matched to the ICY title (duration, cover, votes).
    pub track: Option<Track>,
    match_retries: u32,
    match_retry_at: Option<Instant>,
    /// First title after connecting: we joined mid-track, so take the start time from the API.
    first_title: bool,
}

impl Playing {
    /// Artist/title as heard: matched API track, else split ICY title.
    pub fn artist_title(&self) -> (String, String) {
        if let Some(t) = &self.track {
            return (t.artist.clone(), t.title.clone());
        }
        match self.icy.split_once(" - ") {
            Some((a, t)) => (a.trim().to_string(), t.trim().to_string()),
            None => (String::new(), self.icy.clone()),
        }
    }
}

/// Open statistics screen.
pub struct StatsView {
    entries: Vec<Entry>,
    pub period: usize,
    /// 0 = Kanäle, 1 = Künstler, 2 = Tracks
    pub page: usize,
    pub data: Stats,
}

impl Default for StatsView {
    fn default() -> Self {
        Self::new()
    }
}

impl StatsView {
    pub fn new() -> Self {
        let mut view = StatsView { entries: stats::load(), period: 0, page: 0, data: Stats::default() };
        view.refresh();
        view
    }

    pub fn period(&self) -> Period {
        Period::ALL[self.period]
    }

    pub fn refresh(&mut self) {
        self.data = stats::aggregate(&self.entries, self.period(), unix_now());
    }
}

pub struct Session {
    pub cfg: Config,
    pub state: State,
    pub catalog: Catalog,
    pub channels: Vec<Channel>,
    pub shows: Vec<Show>,
    shows_at: Instant,
    /// Long show texts by slug, fetched when a show is selected.
    pub show_desc: HashMap<String, String>,
    show_desc_pending: Option<String>,
    pub loading: bool,
    pub shows_loading: bool,
    pub history: HashMap<u64, (Instant, Vec<Track>)>,
    pub history_failed: HashSet<u64>,
    history_pending: Option<u64>,
    history_all_cursor: usize,
    history_all_at: Instant,

    pub tabs: Vec<String>,
    pub tab: usize,
    pub search: String,
    pub rows: Vec<Row>,
    /// Shows tab: first row after the "live now" section.
    pub plan_start: usize,
    pub selected: Option<usize>,
    selected_at: Instant,
    pub stats: Option<StatsView>,
    /// Heard seconds of the current track, only counted while audio flows.
    listened: f64,
    last_tick: Instant,
    /// Heard seconds per channel key (all time) and today, for favourites order and Discord.
    listen: HashMap<String, u64>,
    today_secs: u64,

    pub playing: Option<Playing>,
    stream_cache: HashMap<String, Vec<String>>,
    player: Player,
    publisher: Publisher,
    last_published: Option<NowPlaying>,
    /// Entfernt den Steuer-Socket beim Beenden.
    _remote: Option<remote::Server>,

    pub discord: Option<bool>,
    pub status: Option<(String, Instant)>,
    tx: Sender<AppEvent>,
    pub quit: bool,
}

fn spawn<F: FnOnce() -> AppEvent + Send + 'static>(tx: &Sender<AppEvent>, f: F) {
    let tx = tx.clone();
    thread::spawn(move || {
        let _ = tx.send(f());
    });
}

fn normalize(s: &str) -> String {
    s.chars().filter(|c| c.is_alphanumeric()).flat_map(char::to_lowercase).collect()
}

impl Session {
    pub fn new(cfg: Config, state: State, tx: Sender<AppEvent>) -> anyhow::Result<Self> {
        let catalog = Catalog::load();
        let player = Player::spawn(state.volume, tx.clone())?;
        let publisher = Publisher::start(cfg.discord_app_id.clone(), cfg.overlay_port, tx.clone());
        let tabs = [tr("Alle", "All"), tr("★ Favoriten", "★ Favorites"), tr("Shows", "Shows")].map(String::from).to_vec();

        let (listen, today_secs) = stats::totals(&stats::load(), unix_now());
        let remote = remote::Server::start(tx.clone());
        let remote_error = remote.as_ref().err().map(|e| format!("{} {e}", tr("Fernsteuerung:", "Remote control:")));
        let mut app = Session {
            cfg,
            state,
            catalog,
            channels: Vec::new(),
            shows: Vec::new(),
            shows_at: Instant::now(),
            show_desc: HashMap::new(),
            show_desc_pending: None,
            loading: true,
            shows_loading: true,
            history: HashMap::new(),
            history_failed: HashSet::new(),
            history_pending: None,
            history_all_cursor: 0,
            history_all_at: Instant::now(),
            tabs,
            tab: 0,
            search: String::new(),
            rows: Vec::new(),
            plan_start: 0,
            selected: None,
            selected_at: Instant::now(),
            stats: None,
            listened: 0.0,
            last_tick: Instant::now(),
            listen,
            today_secs,
            playing: None,
            stream_cache: HashMap::new(),
            player,
            publisher,
            last_published: None,
            _remote: remote.ok(),
            discord: None,
            status: None,
            tx,
            quit: false,
        };
        spawn(&app.tx, || AppEvent::Channels(api::fetch_channels().map_err(|e| e.to_string())));
        spawn(&app.tx, || AppEvent::Shows(api::fetch_shows().map_err(|e| e.to_string())));
        if let Some(error) = remote_error {
            app.set_status(error);
        }
        Ok(app)
    }

    pub fn set_status(&mut self, msg: impl Into<String>) {
        self.status = Some((msg.into(), Instant::now()));
    }

    // ------------------------------------------------------------ lookups

    pub fn info(&self, ch: &Channel) -> Option<&crate::data::ChannelInfo> {
        self.catalog.get(&ch.key)
    }

    /// Curated German text, or the API's English one.
    pub fn desc<'a>(&'a self, ch: &'a Channel) -> &'a str {
        match self.info(ch) {
            Some(i) if !crate::i18n::en() => &i.desc,
            _ => &ch.description,
        }
    }

    pub fn group_of(&self, ch: &Channel) -> String {
        self.info(ch)
            .map(|i| i.group.clone())
            .or_else(|| ch.filters.first().cloned())
            .unwrap_or_else(|| tr("Weitere", "Other").into())
    }

    pub fn selected_channel(&self) -> Option<usize> {
        match self.selected.and_then(|i| self.rows.get(i)) {
            Some(Row::Channel(c)) => Some(*c),
            Some(Row::Show(s)) => self.show_channel(*s),
            _ => None,
        }
    }

    pub fn selected_show(&self) -> Option<&Show> {
        match self.selected.and_then(|i| self.rows.get(i)) {
            Some(Row::Show(s)) => self.shows.get(*s),
            _ => None,
        }
    }

    pub fn request_show_description(&mut self, show: usize) {
        let Some(sh) = self.shows.get(show) else { return };
        if self.show_desc.contains_key(&sh.slug)
            || self.show_desc_pending.as_ref() == Some(&sh.slug)
            || sh.slug.is_empty()
        {
            return;
        }
        let slug = sh.slug.clone();
        self.show_desc_pending = Some(slug.clone());
        spawn(&self.tx, move || {
            let text = api::fetch_show_description(&slug).unwrap_or_default();
            AppEvent::ShowDesc(slug, text)
        });
    }

    pub fn show_channel(&self, show: usize) -> Option<usize> {
        let id = self.shows.get(show)?.channel_id;
        self.channels.iter().position(|c| c.id == id)
    }

    pub fn show_rows(&self) -> (Vec<Row>, usize) {
        self.filtered_show_rows("")
    }

    fn filtered_show_rows(&self, q: &str) -> (Vec<Row>, usize) {
        let now = unix_now();
        let hit = |i: usize| {
            let sh = &self.shows[i];
            let chan = self.show_channel(i).map_or("", |c| self.channels[c].name.as_str());
            let hay = format!("{} {} {chan}", sh.name, sh.tagline).to_lowercase();
            q.split_whitespace().all(|w| hay.contains(w))
        };
        let mut rows = Vec::new();
        if self.shows_loading {
            rows.push(Row::Header(tr("Shows werden geladen …", "Loading shows …").to_string()));
            return (rows, 1);
        }
        let is_live = |show: &Show| show.next_start > 0 && show.next_start <= now && now < show.next_end;
        let mut live: Vec<usize> = (0..self.shows.len()).filter(|&i| is_live(&self.shows[i]) && self.show_channel(i).is_some() && hit(i)).collect();
        live.sort_by_key(|&i| self.shows[i].name.to_lowercase());
        if !live.is_empty() {
            rows.push(Row::Header(tr("Jetzt live", "Live now").to_string()));
            rows.extend(live.into_iter().map(Row::Show));
        } else if !self.shows.is_empty() {
            rows.push(Row::Header(tr("Gerade läuft keine Show", "No show is currently live").to_string()));
        }
        let plan_start = rows.len();
        let mut plan: Vec<usize> = (0..self.shows.len())
            .filter(|&i| self.shows[i].next_start > now && self.shows[i].next_start < now + 7 * 86400 && self.show_channel(i).is_some() && hit(i))
            .collect();
        plan.sort_by_key(|&i| self.shows[i].next_start);
        let mut last_day = String::new();
        for i in plan {
            let day = day_label(self.shows[i].next_start);
            if day != last_day {
                rows.push(Row::Header(day.clone()));
                last_day = day;
            }
            rows.push(Row::Show(i));
        }
        (rows, plan_start)
    }

    fn channel_by_key(&self, key: &str) -> Option<usize> {
        self.channels.iter().position(|c| c.key == key)
    }

    pub fn channel_url(ch: &Channel) -> String {
        format!("https://www.di.fm/{}", ch.key)
    }

    // ------------------------------------------------------------ list building

    pub fn rebuild_rows(&mut self) {
        let keep_show = self.selected.and_then(|i| self.rows.get(i)).and_then(|r| match r {
            Row::Show(i) => self.shows.get(*i).map(|s| (s.name.clone(), s.channel_id)),
            _ => None,
        });
        let keep = self.selected_channel().or(self.playing.as_ref().map(|p| p.channel));
        let mut rows = Vec::new();
        let mut plan_start = 0;
        let q = self.search.to_lowercase();

        if !q.is_empty() && self.tab != 2 {
            for (i, ch) in self.channels.iter().enumerate() {
                let info = self.info(ch);
                let hay = format!(
                    "{} {} {} {} {} {}",
                    ch.name,
                    ch.key,
                    self.desc(ch),
                    info.map(|i| i.group.as_str()).unwrap_or(""),
                    ch.artists.join(" "),
                    ch.filters.join(" ")
                )
                .to_lowercase();
                if q.split_whitespace().all(|w| hay.contains(w)) {
                    rows.push(Row::Channel(i));
                }
            }
        } else if self.tab == 0 {
            let mut last_group = String::new();
            for (i, ch) in self.channels.iter().enumerate() {
                let g = self.group_of(ch);
                if g != last_group {
                    rows.push(Row::Header(g.clone()));
                    last_group = g;
                }
                rows.push(Row::Channel(i));
            }
        } else if self.tab == 1 {
            let mut favs: Vec<usize> = (0..self.channels.len()).filter(|&i| self.state.favorites.contains(&self.channels[i].key)).collect();
            // most listened first (stable: ties keep the list order)
            favs.sort_by_key(|&i| std::cmp::Reverse(self.listen.get(&self.channels[i].key).copied().unwrap_or(0)));
            rows.extend(favs.into_iter().map(Row::Channel));
        } else {
            (rows, plan_start) = self.filtered_show_rows(&q);
        }

        self.rows = rows;
        self.plan_start = plan_start;
        let idx = keep_show
            .and_then(|(n, c)| self.rows.iter().position(|r| matches!(r, Row::Show(i) if self.shows[*i].name == n && self.shows[*i].channel_id == c)))
            .or_else(|| keep.and_then(|c| self.rows.iter().position(|r| *r == Row::Channel(c))))
            .or_else(|| self.rows.iter().position(|r| r.is_item()));
        self.selected = idx;
        self.selected_at = Instant::now();
    }

    pub fn move_selection(&mut self, delta: isize) {
        if self.rows.is_empty() {
            return;
        }
        let len = self.rows.len() as isize;
        let mut i = self.selected.unwrap_or(0) as isize;
        let step = delta.signum();
        let mut remaining = delta.abs();
        while remaining > 0 {
            let next = i + step;
            if next < 0 || next >= len {
                break;
            }
            i = next;
            if self.rows[i as usize].is_item() {
                remaining -= 1;
            }
        }
        // landed on header at the edge: search the other way
        while matches!(self.rows.get(i as usize), Some(Row::Header(_))) {
            i -= step;
        }
        self.selected = Some(i.clamp(0, len - 1) as usize);
        self.selected_at = Instant::now();
    }

    /// Shows tab: 0 = first upcoming show, ±1 = first show of the next/previous day.
    pub fn jump_day(&mut self, dir: isize) {
        let cur = self.selected.unwrap_or(0);
        let heads = || self.rows.iter().enumerate().skip(self.plan_start).filter(|(_, r)| matches!(r, Row::Header(_))).map(|(i, _)| i);
        let target = match dir {
            1 => heads().find(|&h| h > cur).map(|h| h + 1),
            -1 => heads().rfind(|&h| h + 1 < cur).map(|h| h + 1),
            _ => None,
        };
        let first = || self.rows.iter().enumerate().skip(self.plan_start).find(|(_, r)| r.is_item()).map(|(i, _)| i);
        if let Some(i) = target.or_else(first) {
            self.selected = Some(i);
            self.selected_at = Instant::now();
        }
    }

    pub fn select_edge(&mut self, last: bool) {
        let mut it = self.rows.iter().enumerate().filter(|(_, r)| r.is_item());
        let idx = if last { it.next_back() } else { it.next() }.map(|(i, _)| i);
        self.selected = idx;
        self.selected_at = Instant::now();
    }

    pub fn select_row(&mut self, idx: usize) {
        self.selected = Some(idx);
        self.selected_at = Instant::now();
    }

    pub fn select_channel(&mut self, channel: usize) {
        let Some(ch) = self.channels.get(channel) else { return };
        let id = ch.id;
        if let Some(row) = self.rows.iter().position(|row| *row == Row::Channel(channel)) {
            self.select_row(row);
        }
        self.request_history(id, false);
    }

    /// Channel order used for next/previous: visible list, falling back to all.
    fn neighbour(&self, from: usize, forward: bool) -> Option<usize> {
        let order: Vec<usize> = {
            let v: Vec<usize> = self.rows.iter().filter_map(|r| if let Row::Channel(c) = r { Some(*c) } else { None }).collect();
            if v.contains(&from) { v } else { (0..self.channels.len()).collect() }
        };
        let pos = order.iter().position(|&c| c == from)?;
        let n = order.len();
        Some(order[if forward { (pos + 1) % n } else { (pos + n - 1) % n }])
    }

    // ------------------------------------------------------------ playback

    /// Log the track heard so far (if long enough) and reset the counter.
    fn flush_listen(&mut self) {
        let secs = std::mem::take(&mut self.listened) as u64;
        let Some(p) = &self.playing else { return };
        let (artist, title) = p.artist_title();
        if secs < stats::MIN_SECS || (artist.is_empty() && title.is_empty()) {
            return;
        }
        let ch = &self.channels[p.channel];
        let e = Entry { ts: unix_now() - secs as i64, channel_key: ch.key.clone(), channel: ch.name.clone(), artist, title, secs };
        stats::append(&e);
        *self.listen.entry(e.channel_key).or_default() += secs;
        // ponytail: not reset at midnight, a session running across it shows yesterday's total until restart.
        self.today_secs += secs;
    }

    pub fn play_channel(&mut self, idx: usize) {
        self.flush_listen();
        let Some(ch) = self.channels.get(idx) else { return };
        let key = ch.key.clone();
        self.state.last_channel = Some(key.clone());
        self.state.save();
        let _ = self.player.stop();
        self.playing = Some(Playing {
            channel: idx,
            urls: Vec::new(),
            url_idx: 0,
            failures: 0,
            retry_at: None,
            audio: false,
            icy: String::new(),
            heard_start: 0,
            track: None,
            match_retries: 0,
            match_retry_at: None,
            first_title: true,
        });
        if let Some(urls) = self.stream_cache.get(&key).cloned() {
            self.start_urls(&key, urls);
        } else {
            let (q, lk) = (self.cfg.quality.clone(), self.cfg.listen_key.clone());
            spawn(&self.tx, move || {
                let r = api::fetch_stream_urls(&q, &key, &lk).map_err(|e| e.to_string());
                AppEvent::Streams(key, r)
            });
        }
        self.request_history(self.channels[idx].id, true);
    }

    fn start_urls(&mut self, key: &str, urls: Vec<String>) {
        let Some(p) = self.playing.as_mut() else { return };
        if self.channels[p.channel].key != key {
            return;
        }
        p.urls = urls;
        p.url_idx = 0;
        let url = p.urls[0].clone();
        if let Err(e) = self.player.play(&url) {
            self.set_status(format!("mpv: {e}"));
        }
    }

    pub fn stop(&mut self) {
        self.flush_listen();
        let _ = self.player.stop();
        self.playing = None;
    }

    pub fn toggle(&mut self) {
        if self.loading {
            self.cfg.autoplay = true;
            self.set_status(tr("Kanalliste lädt – Wiedergabe startet gleich", "Loading channels – playback starts soon"));
            return;
        }
        if self.playing.is_some() {
            self.stop();
        } else if let Some(idx) = self.state.last_channel.clone().and_then(|k| self.channel_by_key(&k)).or(self.selected_channel()) {
            self.play_channel(idx);
        }
    }

    pub fn skip(&mut self, forward: bool) {
        let from = self.playing.as_ref().map(|p| p.channel).or(self.selected_channel());
        if let Some(next) = from.and_then(|c| self.neighbour(c, forward)) {
            self.play_channel(next);
            if let Some(i) = self.rows.iter().position(|r| *r == Row::Channel(next)) {
                self.selected = Some(i);
                self.selected_at = Instant::now();
            }
        }
    }

    pub fn change_volume(&mut self, delta: i64) {
        self.state.volume = (self.state.volume + delta).clamp(0, 130);
        let _ = self.player.set_volume(self.state.volume);
        self.state.save();
    }

    fn on_stream_failure(&mut self, reason: String) {
        let Some(p) = self.playing.as_mut() else { return };
        p.audio = false;
        p.failures += 1;
        if p.url_idx + 1 < p.urls.len() {
            p.url_idx += 1;
            let url = p.urls[p.url_idx].clone();
            let n = p.url_idx + 1;
            let _ = self.player.play(&url);
            self.set_status(if crate::i18n::en() { format!("Stream dropped ({reason}) – switching to server {n}") } else { format!("Stream abgebrochen ({reason}) – wechsle auf Server {n}") });
        } else {
            let wait = (p.failures.min(6) * 5) as u64;
            p.url_idx = 0;
            p.retry_at = Some(Instant::now() + Duration::from_secs(wait));
            self.set_status(if crate::i18n::en() { format!("Stream unreachable ({reason}) – retrying in {wait}s") } else { format!("Stream nicht erreichbar ({reason}) – neuer Versuch in {wait}s") });
        }
    }

    // ------------------------------------------------------------ track matching

    fn request_history(&mut self, channel_id: u64, force: bool) {
        if !force && self.history_pending == Some(channel_id) {
            return;
        }
        if !force
            && let Some((at, _)) = self.history.get(&channel_id)
            && at.elapsed() < HISTORY_MAX_AGE
        {
            return;
        }
        self.history_pending = Some(channel_id);
        self.history_failed.remove(&channel_id);
        spawn(&self.tx, move || AppEvent::History(channel_id, api::fetch_history(channel_id).map_err(|e| e.to_string())));
    }

    fn try_match_track(&mut self) {
        let Some(p) = self.playing.as_mut() else { return };
        let ch_id = self.channels[p.channel].id;
        let Some((_, hist)) = self.history.get(&ch_id) else { return };
        if p.icy.is_empty() {
            // No ICY yet: assume the newest API entry is what we hear.
            if p.track.is_none() {
                p.track = hist.first().cloned();
                if let Some(t) = &p.track {
                    p.heard_start = t.started;
                }
            }
            return;
        }
        let icy = normalize(&p.icy);
        let found = hist.iter().find(|t| {
            let full = normalize(&format!("{}{}", t.artist, t.title));
            !full.is_empty() && (full == icy || icy.contains(&normalize(&t.title)) && icy.contains(&normalize(&t.artist)))
        });
        match found {
            Some(t) => {
                if p.first_title && t.started > 0 {
                    p.heard_start = t.started;
                }
                p.track = Some(t.clone());
                p.match_retry_at = None;
            }
            // The API often lists a new track a few seconds after it is heard: retry quickly.
            None if p.match_retries < 20 => {
                p.match_retries += 1;
                p.match_retry_at = Some(Instant::now() + MATCH_RETRY);
            }
            None => p.match_retry_at = None,
        }
    }

    pub fn now_playing(&self) -> NowPlaying {
        let Some(p) = &self.playing else { return NowPlaying::default() };
        let ch = &self.channels[p.channel];
        let (artist, title) = p.artist_title();
        NowPlaying {
            playing: true,
            channel: ch.name.clone(),
            channel_key: ch.key.clone(),
            channel_url: Self::channel_url(ch),
            artist,
            title,
            started: p.heard_start,
            duration: p.track.as_ref().map(|t| t.duration).unwrap_or(0),
            today_secs: self.today_secs,
            cover_url: p.track.as_ref().and_then(|t| t.art_url.clone()).or_else(|| ch.image.clone()),
        }
    }

    // ------------------------------------------------------------ events

    pub fn handle(&mut self, ev: AppEvent) {
        match ev {
            AppEvent::Channels(Ok(mut list)) => {
                list.sort_by_key(|c| {
                    let g = self.catalog.get(&c.key).map(|i| i.group.as_str()).unwrap_or("");
                    (self.catalog.group_rank(g), self.catalog.channel_rank(&c.key), c.name.clone())
                });
                self.channels = list;
                self.loading = false;
                self.rebuild_rows();
                if let Some(idx) = self.state.last_channel.clone().and_then(|k| self.channel_by_key(&k)) {
                    if let Some(i) = self.rows.iter().position(|r| *r == Row::Channel(idx)) {
                        self.selected = Some(i);
                    }
                    if self.cfg.autoplay {
                        self.play_channel(idx);
                    }
                }
            }
            AppEvent::Shows(Ok(list)) => {
                self.shows_loading = false;
                self.shows = list;
                self.shows_at = Instant::now();
                self.rebuild_rows();
            }
            AppEvent::ShowDesc(slug, text) => {
                if self.show_desc_pending.as_ref() == Some(&slug) {
                    self.show_desc_pending = None;
                }
                self.show_desc.insert(slug, text);
            }
            AppEvent::Shows(Err(e)) => {
                self.shows_loading = false;
                self.set_status(format!("{} {e}", tr("Shows nicht ladbar:", "Could not load shows:")));
            }
            AppEvent::Channels(Err(e)) => {
                self.loading = false;
                self.set_status(format!("{} {e}", tr("Kanalliste nicht ladbar:", "Could not load channels:")));
            }
            AppEvent::History(id, result) => {
                if self.history_pending == Some(id) {
                    self.history_pending = None;
                }
                match result {
                    Ok(tracks) => {
                        self.history_failed.remove(&id);
                        self.history.insert(id, (Instant::now(), tracks));
                    }
                    Err(_) => {
                        self.history_failed.insert(id);
                    }
                }
                if self.playing.as_ref().is_some_and(|p| self.channels[p.channel].id == id) {
                    self.try_match_track();
                }
            }
            AppEvent::Streams(key, Ok(urls)) => {
                self.stream_cache.insert(key.clone(), urls.clone());
                self.start_urls(&key, urls);
            }
            AppEvent::Streams(_, Err(e)) => {
                self.set_status(format!("{} {e}", tr("Stream-URLs:", "Stream URLs:")));
                self.listened = 0.0;
                self.playing = None;
            }
            AppEvent::Player(pe) => self.on_player(pe),
            AppEvent::Media(me) => self.on_media(me),
            AppEvent::Remote(command, reply) => {
                let _ = reply.send(self.on_remote(command));
            }
            AppEvent::Discord(ok) => {
                if !ok && self.discord != Some(false) {
                    self.set_status(tr("Discord Rich Presence nicht verbunden", "Discord Rich Presence not connected"));
                }
                self.discord = Some(ok);
            }
            AppEvent::Status(s) => self.set_status(s),
        }
    }

    fn on_player(&mut self, ev: PlayerEvent) {
        if let PlayerEvent::IcyTitle(t) = &ev
            && self.playing.as_ref().is_some_and(|p| *t != p.icy && !t.is_empty())
        {
            self.flush_listen();
        }
        let Some(p) = self.playing.as_mut() else { return };
        match ev {
            PlayerEvent::IcyTitle(t) => {
                if t != p.icy && !t.is_empty() {
                    p.first_title = p.icy.is_empty();
                    p.icy = t;
                    p.heard_start = unix_now();
                    p.track = None;
                    p.match_retries = 0;
                    let id = self.channels[p.channel].id;
                    self.try_match_track();
                    if self.playing.as_ref().is_some_and(|p| p.track.is_none()) {
                        self.request_history(id, true);
                    }
                }
            }
            PlayerEvent::Playing(on) => {
                p.audio = on;
                if on {
                    p.failures = 0;
                }
            }
            PlayerEvent::Ended(reason) => self.on_stream_failure(reason),
        }
    }

    fn on_media(&mut self, ev: MediaControlEvent) {
        match ev {
            MediaControlEvent::Play => {
                if self.playing.is_none() {
                    self.toggle();
                }
            }
            MediaControlEvent::Pause | MediaControlEvent::Stop => self.stop(),
            MediaControlEvent::Toggle => self.toggle(),
            MediaControlEvent::Next => self.skip(true),
            MediaControlEvent::Previous => self.skip(false),
            MediaControlEvent::SetVolume(v) => {
                let target = (v * 100.0).round() as i64;
                self.change_volume(target - self.state.volume);
            }
            MediaControlEvent::OpenUri(uri) => self.open_uri(&uri),
            MediaControlEvent::Quit => self.quit = true,
            _ => {}
        }
    }

    /// `rudi-fm remote …`, Befehle siehe `remote::Command`.
    fn on_remote(&mut self, command: Command) -> Reply {
        let loading = || Err(tr("Kanalliste lädt noch", "Channels are still loading").to_string());
        let silent = || Err(tr("Es läuft nichts", "Nothing is playing").to_string());
        match command {
            Command::Status => {
                let np = self.now_playing();
                let favorite = self.state.favorites.contains(&np.channel_key);
                return Ok(serde_json::json!({
                    "loading": self.loading,
                    "playing": np.playing,
                    "audio": self.playing.as_ref().is_some_and(|p| p.audio),
                    "channel": np.channel,
                    "channel_key": np.channel_key,
                    "artist": np.artist,
                    "title": np.title,
                    "favorite": favorite,
                    "volume": self.state.volume,
                })
                .to_string());
            }
            Command::Play => {
                if self.playing.is_none() {
                    self.toggle();
                }
            }
            Command::Stop => self.stop(),
            Command::Toggle => self.toggle(),
            Command::Next | Command::Previous | Command::Random if self.loading => return loading(),
            Command::Next => self.skip(true),
            Command::Previous => self.skip(false),
            Command::Random => self.play_random(),
            Command::Favorite => match self.playing.as_ref().map(|p| p.channel) {
                Some(channel) => self.toggle_favorite_channel(channel),
                None => return silent(),
            },
            Command::Channel(_) if self.loading => return loading(),
            Command::Channel(wanted) => {
                let lower = wanted.to_lowercase();
                let found = self.channel_by_key(&lower).or_else(|| self.channels.iter().position(|c| c.name.to_lowercase() == lower));
                match found {
                    Some(channel) => self.play_channel(channel),
                    None => return Err(format!("{} {wanted}", tr("Unbekannter Kanal:", "Unknown channel:"))),
                }
            }
            Command::Volume(target) => self.change_volume(target - self.state.volume),
            Command::VolumeBy(delta) => {
                let target = self.state.volume.saturating_add(delta).clamp(0, 100);
                self.change_volume(target - self.state.volume);
            }
            Command::Quit => {
                if crate::instance::current_kind() == crate::instance::InstanceKind::Gui {
                    return Err(tr("Die GUI bitte über ihr Fenster beenden", "Please quit the GUI from its window").to_string());
                }
                self.quit = true;
            }
        }
        Ok(String::new())
    }

    /// Remote control: `rudi:channel/<key>`, `rudi:random`, `rudi:favorite` (toggles the playing channel).
    fn open_uri(&mut self, uri: &str) {
        match uri.strip_prefix("rudi:") {
            Some("random") => self.play_random(),
            Some("favorite") => {
                if let Some(c) = self.playing.as_ref().map(|p| p.channel) {
                    self.toggle_favorite_channel(c);
                }
            }
            Some(rest) => {
                let Some(key) = rest.strip_prefix("channel/") else { return };
                if self.loading {
                    // same path as toggle(): starts as soon as the channel list is there
                    self.state.last_channel = Some(key.to_string());
                    self.cfg.autoplay = true;
                } else if let Some(idx) = self.channel_by_key(key) {
                    self.play_channel(idx);
                }
            }
            None => {}
        }
    }

    /// Periodic work, called every loop iteration.
    pub fn tick(&mut self) {
        let dt = std::mem::replace(&mut self.last_tick, Instant::now()).elapsed().as_secs_f64();
        if self.playing.as_ref().is_some_and(|p| p.audio) {
            self.listened += dt;
        }
        if self.shows_at.elapsed() > SHOWS_REFRESH {
            self.shows_at = Instant::now();
            spawn(&self.tx, || AppEvent::Shows(api::fetch_shows().map_err(|e| e.to_string())));
        }
        if self.status.as_ref().is_some_and(|(_, at)| at.elapsed() > STATUS_TTL) {
            self.status = None;
        }

        // stream reconnect / track match retries
        let mut replay = None;
        let mut rematch = None;
        if let Some(p) = self.playing.as_mut() {
            if p.retry_at.is_some_and(|t| Instant::now() >= t) {
                p.retry_at = None;
                replay = p.urls.first().cloned();
            }
            if p.match_retry_at.is_some_and(|t| Instant::now() >= t) {
                p.match_retry_at = None;
                rematch = Some(self.channels[p.channel].id);
            }
            // Track should be over but no new ICY title: refresh so progress/cover don't go stale.
            if let Some(t) = &p.track
                && t.duration > 0
                && unix_now() > p.heard_start + t.duration + 30
            {
                rematch = Some(self.channels[p.channel].id);
            }
        }
        if let Some(url) = replay {
            let _ = self.player.play(&url);
        }
        if let Some(id) = rematch {
            self.request_history(id, true);
        }

        // selection-dependent data (debounced)
        if self.selected_at.elapsed() > SELECT_DEBOUNCE
            && self.tab != 2
            && let Some(c) = self.selected_channel()
        {
            let id = self.channels[c].id;
            self.request_history(id, false);
        }

        if !self.loading
            && self.history_pending.is_none()
            && self.history_all_at.elapsed() >= HISTORY_ALL_INTERVAL
        {
            let count = self.channels.len();
            for offset in 0..count {
                let channel = (self.history_all_cursor + offset) % count;
                let id = self.channels[channel].id;
                let stale = self.history.get(&id).is_none_or(|(at, _)| at.elapsed() >= HISTORY_MAX_AGE);
                if stale {
                    self.history_all_cursor = (channel + 1) % count;
                    self.history_all_at = Instant::now();
                    self.request_history(id, false);
                    break;
                }
            }
        }

        if self.selected_at.elapsed() > SELECT_DEBOUNCE {
            let show = match self.selected.and_then(|i| self.rows.get(i)) {
                Some(Row::Show(show)) => Some(*show),
                _ => None,
            };
            if let Some(show) = show {
                self.request_show_description(show);
            }
        }

        let np = self.now_playing();
        if self.last_published.as_ref() != Some(&np) {
            self.publisher.update(np.clone());
            self.last_published = Some(np);
        }
    }

    pub fn toggle_favorite(&mut self) {
        if let Some(c) = self.selected_channel() {
            self.toggle_favorite_channel(c);
        }
    }

    pub fn toggle_favorite_channel(&mut self, channel: usize) {
        let Some(ch) = self.channels.get(channel) else { return };
        let key = ch.key.clone();
        if !self.state.favorites.remove(&key) {
            self.state.favorites.insert(key);
        }
        self.state.save();
        if self.tab == 1 {
            self.rebuild_rows();
        }
    }

    pub fn play_random(&mut self) {
        if !self.channels.is_empty() {
            let idx = (unix_now() as usize).wrapping_mul(2654435761) % self.channels.len();
            self.play_channel(idx);
        }
    }

    pub fn jump_to_playing(&mut self) {
        if let Some(p) = &self.playing
            && let Some(i) = self.rows.iter().position(|r| *r == Row::Channel(p.channel))
        {
            self.select_row(i);
        }
    }

    pub fn set_tab(&mut self, tab: usize) {
        self.tab = tab;
        self.search.clear();
        self.rebuild_rows();
    }

    pub fn open_stats(&mut self) {
        self.stats = Some(StatsView::new());
    }

    pub fn selection_settled(&self) -> bool {
        self.selected_at.elapsed() > SELECT_DEBOUNCE
    }
}
