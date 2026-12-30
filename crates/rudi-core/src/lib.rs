pub mod api;
pub mod config;
pub mod data;
pub mod i18n;
pub mod instance;
pub mod nowplaying;
pub mod player;
pub mod remote;
mod session;
pub mod stats;
pub mod updater;

pub use session::{Playing, Row, Session, StatsView, date, hm, weekday};

use api::{Channel, Show, Track};
use player::PlayerEvent;

pub enum AppEvent {
    Channels(Result<Vec<Channel>, String>),
    Shows(Result<Vec<Show>, String>),
    ShowDesc(String, String),
    History(u64, Result<Vec<Track>, String>),
    Streams(String, Result<Vec<String>, String>),
    Player(PlayerEvent),
    Media(souvlaki::MediaControlEvent),
    Remote(remote::Command, std::sync::mpsc::Sender<remote::Reply>),
    Discord(bool),
    Status(String),
}
