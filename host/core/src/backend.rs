//! Platform backends. The engine only talks to these traits; Windows and mock implementations live
//! in their own modules so the whole engine can be developed and tested on any OS.

use anyhow::Result;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SessionKind {
    Master,
    Mic,
    App,
}

#[derive(Debug, Clone, PartialEq)]
pub struct AudioSession {
    /// Stable key: "master", "mic", or "app:<exe lowercase>".
    pub key: String,
    pub kind: SessionKind,
    /// Executable file name, e.g. "Discord.exe" (empty for master/mic).
    pub exe: String,
    /// Human name, e.g. "Discord".
    pub display: String,
    /// 0.0 ..= 1.0
    pub volume: f32,
    pub muted: bool,
    /// Currently producing audio.
    pub active: bool,
}

pub trait AudioBackend {
    /// Master output first, then the default microphone, then one entry per app (grouped by exe).
    fn sessions(&mut self) -> Result<Vec<AudioSession>>;
    fn set_volume(&mut self, key: &str, volume: f32) -> Result<()>;
    fn set_mute(&mut self, key: &str, muted: bool) -> Result<()>;
}

#[derive(Debug, Clone, PartialEq)]
pub struct MediaInfo {
    pub title: String,
    pub artist: String,
    pub album: String,
    /// Player name, e.g. "Spotify".
    pub source: String,
    pub playing: bool,
    pub position_s: u32,
    pub duration_s: u32,
    /// Changes whenever the artwork changes (track identity).
    pub art_key: String,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum MediaCmd {
    Toggle,
    Next,
    Prev,
}

pub trait MediaBackend {
    fn now_playing(&mut self) -> Result<Option<MediaInfo>>;
    /// Encoded artwork (PNG/JPEG) for the current track, if any.
    fn artwork(&mut self) -> Result<Option<Vec<u8>>>;
    fn control(&mut self, cmd: MediaCmd) -> Result<()>;
}

#[derive(Debug, Clone, Default, PartialEq)]
pub struct StatsSample {
    pub cpu_pct: f32,
    pub ram_used_mb: u64,
    pub ram_total_mb: u64,
    pub net_down_kbps: u64,
    pub net_up_kbps: u64,
    pub gpu_pct: Option<f32>,
    pub cpu_temp_c: Option<f32>,
    pub gpu_temp_c: Option<f32>,
}

pub trait StatsBackend {
    fn sample(&mut self) -> StatsSample;
}

pub trait FocusBackend {
    /// Executable name of the foreground window's process, e.g. "cs2.exe". Read-only: never changes focus.
    fn foreground_exe(&mut self) -> Option<String>;
}

/// Everything the engine needs from the OS.
pub struct Platform {
    pub audio: Box<dyn AudioBackend>,
    pub media: Box<dyn MediaBackend>,
    pub stats: Box<dyn StatsBackend>,
    pub focus: Box<dyn FocusBackend>,
}

/// Friendly names for common executables.
pub fn pretty_exe(exe: &str) -> String {
    let lower = exe.to_ascii_lowercase();
    let known = [
        ("cs2.exe", "Counter-Strike 2"),
        ("rainbowsix.exe", "Rainbow Six Siege"),
        ("rainbowsix_be.exe", "Rainbow Six Siege"),
        ("rainbowsix_vulkan.exe", "Rainbow Six Siege"),
        ("discord.exe", "Discord"),
        ("spotify.exe", "Spotify"),
        ("chrome.exe", "Chrome"),
        ("msedge.exe", "Edge"),
        ("firefox.exe", "Firefox"),
        ("steam.exe", "Steam"),
        ("steamwebhelper.exe", "Steam"),
        ("obs64.exe", "OBS"),
        ("valorant-win64-shipping.exe", "Valorant"),
        ("teams.exe", "Teams"),
        ("ms-teams.exe", "Teams"),
        ("zoom.exe", "Zoom"),
        ("vlc.exe", "VLC"),
    ];
    for (k, v) in known {
        if lower == k {
            return v.to_string();
        }
    }
    let stem = exe.strip_suffix(".exe").or_else(|| exe.strip_suffix(".EXE")).unwrap_or(exe);
    let mut c = stem.chars();
    match c.next() {
        Some(f) => f.to_uppercase().collect::<String>() + c.as_str(),
        None => String::new(),
    }
}
