use std::collections::HashMap;
use std::ops::{Deref, DerefMut};
use std::sync::mpsc::Sender;
use std::thread;
use std::time::{Duration, Instant};

use crossterm::event::{KeyCode, KeyEvent, KeyModifiers, MouseButton, MouseEvent, MouseEventKind};
use image::DynamicImage;
use ratatui::layout::{Position, Rect};
use ratatui::widgets::ListState;
use ratatui_image::picker::Picker;
use ratatui_image::protocol::StatefulProtocol;
use rudi_core::api;
use rudi_core::config::{Config, State};
use rudi_core::stats::Period;
use rudi_core::{AppEvent, Row, Session};

const DOUBLE_CLICK: Duration = Duration::from_millis(400);

/// Clickable areas of the last drawn frame, filled by `ui::draw`.
#[derive(Default)]
pub struct Hits {
    pub tabs: Vec<Rect>,
    pub list: Rect,
    /// Previous, start/stop, next.
    pub ctl: [Rect; 3],
    pub vol: Rect,
    pub now: Rect,
}

pub type CoverEvent = (String, Option<DynamicImage>);

pub struct App {
    pub session: Session,
    pub list: ListState,
    pub hits: Hits,
    pub searching: bool,
    last_click: Option<(Instant, usize)>,
    pub show_help: bool,
    /// One-line player.
    pub mini: bool,
    pub picker: Picker,
    pub cover: Option<StatefulProtocol>,
    cover_url: Option<String>,
    cover_cache: HashMap<String, DynamicImage>,
    cover_tx: Sender<CoverEvent>,
}

impl Deref for App {
    type Target = Session;

    fn deref(&self) -> &Self::Target {
        &self.session
    }
}

impl DerefMut for App {
    fn deref_mut(&mut self) -> &mut Self::Target {
        &mut self.session
    }
}

impl App {
    pub fn new(
        cfg: Config,
        state: State,
        picker: Picker,
        tx: Sender<AppEvent>,
        cover_tx: Sender<CoverEvent>,
    ) -> anyhow::Result<Self> {
        Ok(App {
            session: Session::new(cfg, state, tx)?,
            list: ListState::default(),
            hits: Hits::default(),
            searching: false,
            last_click: None,
            show_help: false,
            mini: false,
            picker,
            cover: None,
            cover_url: None,
            cover_cache: HashMap::new(),
            cover_tx,
        })
    }

    fn sync_list(&mut self) {
        self.list.select(self.session.selected);
    }

    pub fn handle(&mut self, ev: AppEvent) {
        self.session.handle(ev);
        self.sync_list();
    }

    pub fn handle_cover(&mut self, url: String, img: Option<DynamicImage>) {
        if let Some(img) = img {
            self.cover_cache.insert(url.clone(), img);
        }
        if self.cover_url.as_deref() == Some(url.as_str()) {
            self.cover = self.cover_cache.get(&url).map(|i| self.picker.new_resize_protocol(i.clone()));
        }
    }

    /// Periodic work, called every loop iteration.
    pub fn tick(&mut self) {
        self.session.tick();

        // Cover shown in the TUI: playing track, otherwise selected channel.
        let want = if self.playing.is_some() {
            self.now_playing().cover_url
        } else if self.selection_settled() {
            self.selected_channel().and_then(|c| self.channels[c].image.clone())
        } else {
            self.cover_url.clone()
        };
        if want != self.cover_url {
            self.cover_url = want.clone();
            self.cover = None;
            if let Some(url) = want {
                if let Some(img) = self.cover_cache.get(&url) {
                    self.cover = Some(self.picker.new_resize_protocol(img.clone()));
                } else {
                    let tx = self.cover_tx.clone();
                    thread::spawn(move || {
                        let img = api::get_bytes(&url).ok().and_then(|b| image::load_from_memory(&b).ok());
                        let _ = tx.send((url, img));
                    });
                }
            }
        }
    }

    pub fn on_key(&mut self, key: KeyEvent) {
        if self.show_help {
            self.show_help = false;
            return;
        }
        if self.stats.is_some() {
            self.on_stats_key(key);
            return;
        }
        if self.searching {
            match key.code {
                KeyCode::Esc => {
                    self.searching = false;
                    self.search.clear();
                    self.rebuild_rows();
                }
                KeyCode::Enter => {
                    self.searching = false;
                    if let Some(c) = self.selected_channel() {
                        self.play_channel(c);
                    }
                }
                KeyCode::Down => self.move_selection(1),
                KeyCode::Up => self.move_selection(-1),
                KeyCode::Backspace => {
                    self.search.pop();
                    self.rebuild_rows();
                }
                KeyCode::Char(c) if !key.modifiers.contains(KeyModifiers::CONTROL) => {
                    self.search.push(c);
                    self.rebuild_rows();
                }
                _ => {}
            }
            self.sync_list();
            return;
        }

        match key.code {
            KeyCode::Char('q') => self.quit = true,
            KeyCode::Char('c') if key.modifiers.contains(KeyModifiers::CONTROL) => self.quit = true,
            KeyCode::Esc if !self.search.is_empty() => {
                self.search.clear();
                self.rebuild_rows();
            }
            KeyCode::Char('?') | KeyCode::F(1) => self.show_help = true,
            KeyCode::Char('m') => self.mini = !self.mini,
            KeyCode::Char('S') => self.open_stats(),
            KeyCode::Down | KeyCode::Char('j') => self.move_selection(1),
            KeyCode::Up | KeyCode::Char('k') => self.move_selection(-1),
            KeyCode::PageDown => self.move_selection(10),
            KeyCode::PageUp => self.move_selection(-10),
            KeyCode::Home | KeyCode::Char('g') => self.select_edge(false),
            KeyCode::End | KeyCode::Char('G') => self.select_edge(true),
            KeyCode::Enter => {
                if let Some(c) = self.selected_channel() {
                    self.play_channel(c);
                }
            }
            KeyCode::Char(' ') => self.toggle(),
            KeyCode::Char('s') => self.stop(),
            KeyCode::Char('n') => self.skip(true),
            KeyCode::Char('p') => self.skip(false),
            KeyCode::Char('+') | KeyCode::Char('=') => self.change_volume(5),
            KeyCode::Char('-') => self.change_volume(-5),
            KeyCode::Char('f') => self.toggle_favorite(),
            KeyCode::Char('/') => {
                self.searching = true;
                self.search.clear();
                self.rebuild_rows();
            }
            KeyCode::Char('r') => self.play_random(),
            KeyCode::Char('o') => self.jump_to_playing(),
            KeyCode::Char('t') if self.tab == 2 => self.jump_day(0),
            KeyCode::Char(']') if self.tab == 2 => self.jump_day(1),
            KeyCode::Char('[') if self.tab == 2 => self.jump_day(-1),
            KeyCode::Tab => {
                let tab = (self.tab + 1) % self.tabs.len();
                self.set_tab(tab);
            }
            KeyCode::BackTab => {
                let tab = (self.tab + self.tabs.len() - 1) % self.tabs.len();
                self.set_tab(tab);
            }
            KeyCode::Char(c @ '1'..='9') => {
                let i = c as usize - '1' as usize;
                if i < self.tabs.len() {
                    self.set_tab(i);
                }
            }
            _ => {}
        }
        self.sync_list();
    }

    pub fn on_mouse(&mut self, m: MouseEvent) {
        if self.show_help {
            if matches!(m.kind, MouseEventKind::Down(_)) {
                self.show_help = false;
            }
            return;
        }
        if self.stats.is_some() {
            return;
        }
        let pos = Position::new(m.column, m.row);
        let h = &self.hits;
        let (list, vol, now) = (h.list, h.vol, h.now);
        match m.kind {
            MouseEventKind::ScrollUp | MouseEventKind::ScrollDown => {
                let dir = if m.kind == MouseEventKind::ScrollUp { -1 } else { 1 };
                if list.contains(pos) {
                    self.move_selection(dir * 3);
                } else if now.contains(pos) {
                    self.change_volume(-dir as i64 * 5);
                }
            }
            MouseEventKind::Down(MouseButton::Left) | MouseEventKind::Drag(MouseButton::Left) => {
                if vol.contains(pos) {
                    let v = (pos.x - vol.x) as i64 * 100 / (vol.width as i64 - 1).max(1);
                    let volume = self.state.volume;
                    self.change_volume(v - volume);
                } else if m.kind == MouseEventKind::Down(MouseButton::Left) {
                    self.on_click(pos);
                }
            }
            _ => {}
        }
        self.sync_list();
    }

    fn on_click(&mut self, pos: Position) {
        let h = &self.hits;
        if let Some(i) = h.tabs.iter().position(|r| r.contains(pos)) {
            self.searching = false;
            self.set_tab(i);
        } else if let Some(i) = h.ctl.iter().position(|r| r.contains(pos)) {
            match i {
                0 => self.skip(false),
                1 => self.toggle(),
                _ => self.skip(true),
            }
        } else if h.list.contains(pos) {
            let idx = self.list.offset() + (pos.y - h.list.y) as usize;
            // Double-click plays channels and live shows; upcoming shows only select (Enter plays).
            let (selectable, play) = match self.rows.get(idx) {
                Some(Row::Channel(c)) => (true, Some(*c)),
                Some(Row::Show(s)) => (true, if idx < self.plan_start { self.show_channel(*s) } else { None }),
                _ => (false, None),
            };
            if selectable {
                self.searching = false;
                self.select_row(idx);
                let double = self.last_click.is_some_and(|(t, i)| i == idx && t.elapsed() < DOUBLE_CLICK);
                self.last_click = if double { None } else { Some((Instant::now(), idx)) };
                if let (true, Some(c)) = (double, play) {
                    self.play_channel(c);
                }
            }
        }
    }

    fn on_stats_key(&mut self, key: KeyEvent) {
        let Some(v) = self.stats.as_mut() else { return };
        let n = Period::ALL.len();
        match key.code {
            KeyCode::Esc | KeyCode::Char('q' | 'S') => self.stats = None,
            KeyCode::Tab => v.page = (v.page + 1) % 3,
            KeyCode::BackTab => v.page = (v.page + 2) % 3,
            KeyCode::Right | KeyCode::Char('l') => {
                v.period = (v.period + 1) % n;
                v.refresh();
            }
            KeyCode::Left | KeyCode::Char('h') => {
                v.period = (v.period + n - 1) % n;
                v.refresh();
            }
            KeyCode::Char(c @ '1'..='5') => {
                v.period = c as usize - '1' as usize;
                v.refresh();
            }
            _ => {}
        }
    }
}
