//! Simulated backends so the whole system can run (and be tested) without Windows, games or Spotify.

use std::io::Cursor;
use std::sync::{Arc, Mutex};
use std::time::Instant;

use anyhow::{anyhow, Result};
use image::{Rgb, RgbImage};

use crate::backend::*;

/// Shared so tests can inspect what the engine did.
#[derive(Clone)]
pub struct MockAudio(pub Arc<Mutex<Vec<AudioSession>>>);

impl MockAudio {
    pub fn new() -> Self {
        let s = |key: &str, kind, exe: &str, display: &str, vol: f32, active| AudioSession {
            key: key.into(), kind, exe: exe.into(), display: display.into(), volume: vol, muted: false, active,
        };
        Self(Arc::new(Mutex::new(vec![
            s("master", SessionKind::Master, "", "Master", 0.64, true),
            s("mic", SessionKind::Mic, "", "Mic", 0.80, true),
            s("app:cs2.exe", SessionKind::App, "cs2.exe", "Counter-Strike 2", 0.72, true),
            s("app:discord.exe", SessionKind::App, "Discord.exe", "Discord", 0.55, true),
            s("app:spotify.exe", SessionKind::App, "Spotify.exe", "Spotify", 0.30, true),
            s("app:chrome.exe", SessionKind::App, "chrome.exe", "Chrome", 0.45, false),
        ])))
    }
}

impl Default for MockAudio {
    fn default() -> Self {
        Self::new()
    }
}

impl AudioBackend for MockAudio {
    fn sessions(&mut self) -> Result<Vec<AudioSession>> {
        Ok(self.0.lock().unwrap().clone())
    }
    fn set_volume(&mut self, key: &str, volume: f32) -> Result<()> {
        let mut v = self.0.lock().unwrap();
        let s = v.iter_mut().find(|s| s.key == key).ok_or_else(|| anyhow!("no session {key}"))?;
        s.volume = volume.clamp(0.0, 1.0);
        Ok(())
    }
    fn set_mute(&mut self, key: &str, muted: bool) -> Result<()> {
        let mut v = self.0.lock().unwrap();
        let s = v.iter_mut().find(|s| s.key == key).ok_or_else(|| anyhow!("no session {key}"))?;
        s.muted = muted;
        Ok(())
    }
}

struct Track {
    title: &'static str,
    artist: &'static str,
    album: &'static str,
    dur: u32,
    bg: [u8; 3],
    sun: [u8; 3],
}

const TRACKS: [Track; 3] = [
    Track { title: "Midnight Static", artist: "Low Orbit", album: "Signal Lost", dur: 234, bg: [0x22, 0x32, 0x4A], sun: [0x4C, 0xC2, 0xFF] },
    Track { title: "Glass Harbor", artist: "Vale Union", album: "Low Tide", dur: 201, bg: [0x3A, 0x24, 0x14], sun: [0xFF, 0x9F, 0x5A] },
    Track { title: "Northbound", artist: "Paper Kites Club", album: "Long Drive", dur: 187, bg: [0x1E, 0x33, 0x2A], sun: [0x7C, 0xE3, 0x8B] },
];

pub struct MockMedia {
    idx: usize,
    playing: bool,
    pos_at_start: u32,
    started: Instant,
}

impl MockMedia {
    pub fn new() -> Self {
        Self { idx: 0, playing: true, pos_at_start: 98, started: Instant::now() }
    }
    fn pos(&self) -> u32 {
        let p = if self.playing { self.pos_at_start + self.started.elapsed().as_secs() as u32 } else { self.pos_at_start };
        p.min(TRACKS[self.idx].dur)
    }
    fn jump(&mut self, idx: usize) {
        self.idx = idx % TRACKS.len();
        self.pos_at_start = 0;
        self.started = Instant::now();
    }
}

impl Default for MockMedia {
    fn default() -> Self {
        Self::new()
    }
}

impl MediaBackend for MockMedia {
    fn now_playing(&mut self) -> Result<Option<MediaInfo>> {
        if self.playing && self.pos() >= TRACKS[self.idx].dur {
            self.jump(self.idx + 1);
        }
        let t = &TRACKS[self.idx];
        Ok(Some(MediaInfo {
            title: t.title.into(),
            artist: t.artist.into(),
            album: t.album.into(),
            source: "Spotify".into(),
            playing: self.playing,
            position_s: self.pos(),
            duration_s: t.dur,
            art_key: format!("mock-{}", self.idx),
        }))
    }

    fn artwork(&mut self) -> Result<Option<Vec<u8>>> {
        let t = &TRACKS[self.idx];
        let n = 300u32;
        let mut img = RgbImage::from_pixel(n, n, Rgb(t.bg));
        let (cx, cy, r) = (198.0f32, 116.0f32, 68.0f32);
        for y in 0..n {
            for x in 0..n {
                let (fx, fy) = (x as f32, y as f32);
                if (fx - cx).powi(2) + (fy - cy).powi(2) <= r * r {
                    img.put_pixel(x, y, Rgb(t.sun));
                }
                if y >= 198 {
                    img.put_pixel(x, y, Rgb([0x0F, 0x16, 0x20]));
                } else if y >= 136 && (fx - 88.0).abs() <= (fy - 136.0) * 1.4 {
                    let c = [t.bg[0].saturating_add(0x11), t.bg[1].saturating_add(0x17), t.bg[2].saturating_add(0x20)];
                    img.put_pixel(x, y, Rgb(c));
                }
            }
        }
        let mut out = Vec::new();
        img.write_to(&mut Cursor::new(&mut out), image::ImageFormat::Png)?;
        Ok(Some(out))
    }

    fn control(&mut self, cmd: MediaCmd) -> Result<()> {
        match cmd {
            MediaCmd::Toggle => {
                self.pos_at_start = self.pos();
                self.started = Instant::now();
                self.playing = !self.playing;
            }
            MediaCmd::Next => self.jump(self.idx + 1),
            MediaCmd::Prev => self.jump(self.idx + TRACKS.len() - 1),
        }
        Ok(())
    }
}

/// Smooth fake stats (sine waves) for repeatable demos and screenshots.
pub struct MockStats {
    t0: Instant,
}

impl MockStats {
    pub fn new() -> Self {
        Self { t0: Instant::now() }
    }
}

impl Default for MockStats {
    fn default() -> Self {
        Self::new()
    }
}

impl StatsBackend for MockStats {
    fn sample(&mut self) -> StatsSample {
        let t = self.t0.elapsed().as_secs_f32();
        let w = |f: f32, p: f32| (t * f + p).sin();
        StatsSample {
            cpu_pct: 34.0 + 12.0 * w(0.9, 0.0) + 6.0 * w(2.3, 1.0),
            ram_used_mb: (12083.0 + 300.0 * w(0.2, 0.5)) as u64,
            ram_total_mb: 32768,
            net_down_kbps: (33600.0 + 26000.0 * w(1.3, 0.3).max(-0.8)) as u64,
            net_up_kbps: (2480.0 + 1200.0 * w(1.7, 2.0)) as u64,
            gpu_pct: Some(78.0 + 8.0 * w(0.7, 2.0)),
            cpu_temp_c: Some(62.0 + 3.0 * w(0.3, 0.0)),
            gpu_temp_c: Some(71.0 + 2.0 * w(0.25, 1.0)),
        }
    }
}

pub struct MockFocus(pub Arc<Mutex<Option<String>>>);

impl FocusBackend for MockFocus {
    fn foreground_exe(&mut self) -> Option<String> {
        self.0.lock().unwrap().clone()
    }
}

/// A full mock platform. Returns handles tests can use to inspect/drive state.
pub fn platform() -> (Platform, MockAudio, Arc<Mutex<Option<String>>>) {
    let audio = MockAudio::new();
    let fg = Arc::new(Mutex::new(std::env::var("DESKCC_MOCK_FOREGROUND").ok().or(Some("cs2.exe".into()))));
    (platform_with(audio.clone(), fg.clone()), audio, fg)
}

/// Build a mock platform around shared handles (handles are Send; build the Platform on the engine thread).
pub fn platform_with(audio: MockAudio, fg: Arc<Mutex<Option<String>>>) -> Platform {
    Platform {
        audio: Box::new(audio),
        media: Box::new(MockMedia::new()),
        stats: Box::new(MockStats::new()),
        focus: Box::new(MockFocus(fg)),
    }
}
