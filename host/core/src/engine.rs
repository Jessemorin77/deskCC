//! The host engine: keeps the device in sync with the PC and turns knob/key/touch input into actions.
//!
//! Runs on its own thread. Backends are created on that thread (COM on Windows needs that).
//! Nothing here creates windows, sends keystrokes or touches the foreground window.

use std::collections::HashMap;
use std::io::{Read, Write};
use std::sync::mpsc::{self, Receiver, RecvTimeoutError, Sender};
use std::sync::{Arc, Mutex};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

use anyhow::Result;
use deskcc_proto as p;
use log::{debug, info, warn};

use crate::art;
use crate::backend::*;
use crate::config::{color_code, icon_code, Binding, Config, Target};
use crate::obs::{Obs, ObsCmd, ObsState};
use crate::transport::{self, Link};

const STATS_EVERY: Duration = Duration::from_millis(500);
const SESSIONS_EVERY: Duration = Duration::from_millis(150);
const MEDIA_EVERY: Duration = Duration::from_millis(250);
/// Input source of a press on the button screen (not a physical control).
const FROM_DECK: u8 = u8::MAX;
/// Album art goes out a few chunks per loop pass so it never holds up volume/media/stats updates.
const ART_CHUNKS_PER_PASS: usize = 2;
const NP_RESYNC: Duration = Duration::from_secs(5);
/// While a knob is turning, polling (sessions, media, stats) waits so it can't hold up the volume.
const TURN_QUIET: Duration = Duration::from_millis(100);
const FOCUS_EVERY: Duration = Duration::from_millis(1000);
const PING_EVERY: Duration = Duration::from_secs(2);
const TIME_EVERY: Duration = Duration::from_secs(30);
const RX_TIMEOUT: Duration = Duration::from_secs(6);

#[derive(Debug, Clone, Default, PartialEq, serde::Serialize)]
pub struct Status {
    pub connected: bool,
    /// Executables with an audio session right now (for knob-target pickers).
    pub apps: Vec<String>,
    pub link: String,
    pub device: String,
    pub profile: String,
    pub foreground: String,
    pub mic_muted: bool,
    pub last_error: Option<String>,
    pub obs: ObsState,
}

pub enum Control {
    Reload(Config),
    Stop,
}

pub struct EngineHandle {
    pub control: Sender<Control>,
    pub status: Arc<Mutex<Status>>,
    thread: Option<JoinHandle<()>>,
}

impl EngineHandle {
    pub fn stop(mut self) {
        let _ = self.control.send(Control::Stop);
        if let Some(t) = self.thread.take() {
            let _ = t.join();
        }
    }
}

/// Start the engine. `make_platform` runs on the engine thread.
pub fn spawn<F>(cfg: Config, make_platform: F) -> EngineHandle
where
    F: FnOnce() -> Platform + Send + 'static,
{
    let (tx, rx) = mpsc::channel();
    let status = Arc::new(Mutex::new(Status::default()));
    let st = status.clone();
    let thread = thread::Builder::new()
        .name("deskcc-engine".into())
        .spawn(move || {
            let platform = make_platform();
            run(cfg, platform, rx, st);
        })
        .expect("spawn engine thread");
    EngineHandle { control: tx, status, thread: Some(thread) }
}

enum Event {
    Dev(p::DevMsg),
    Closed,
}

fn run(mut cfg: Config, mut platform: Platform, control: Receiver<Control>, status: Arc<Mutex<Status>>) {
    let mut sleep_ms = 250;
    let obs = Obs::spawn(cfg.obs.clone());
    loop {
        status.lock().unwrap().obs = obs.state();
        // drain control
        loop {
            match control.try_recv() {
                Ok(Control::Stop) => return,
                Ok(Control::Reload(c)) => {
                    obs.configure(c.obs.clone());
                    cfg = c;
                }
                Err(_) => break,
            }
        }
        match transport::open(&cfg.link) {
            Ok(link) => {
                sleep_ms = 250;
                info!("connected: {}", link.description);
                let mut s = Session::new(link, &mut platform, &obs, status.clone());
                let stop = s.run(&control, &mut cfg);
                s.link.close();
                {
                    let mut st = status.lock().unwrap();
                    st.connected = false;
                }
                info!("disconnected");
                if stop {
                    return;
                }
            }
            Err(e) => {
                let msg = format!("{e:#}");
                debug!("link: {msg}");
                status.lock().unwrap().last_error = Some(msg);
                // back off up to 2 s, still responsive to Stop
                let deadline = Instant::now() + Duration::from_millis(sleep_ms);
                while Instant::now() < deadline {
                    match control.recv_timeout(Duration::from_millis(100)) {
                        Ok(Control::Stop) => return,
                        Ok(Control::Reload(c)) => {
                            obs.configure(c.obs.clone());
                            cfg = c;
                        }
                        Err(_) => {}
                    }
                }
                sleep_ms = (sleep_ms * 2).min(2000);
            }
        }
    }
}

/// Merge back-to-back turns of the same knob, so a fast spin becomes one volume change instead of a queue.
fn coalesce(events: Vec<p::DevMsg>) -> Vec<p::DevMsg> {
    let mut out: Vec<p::DevMsg> = Vec::with_capacity(events.len());
    for e in events {
        if let (Some(p::DevMsg::Input { source: s0, kind: p::kind::ROTATE, delta: d0 }), p::DevMsg::Input { source, kind: p::kind::ROTATE, delta }) =
            (out.last_mut(), &e)
        {
            if s0 == source {
                if let Some(sum) = d0.checked_add(*delta) {
                    *d0 = sum;
                    continue;
                }
            }
        }
        out.push(e);
    }
    out
}

/// Decides when a now-playing reading is worth sending. Players report a wrong length or position for
/// a moment now and then; a reading that contradicts the running song must repeat before it is believed.
#[derive(Default)]
struct NpFilter {
    shown: Option<(p::NowPlaying, Instant)>,
    doubt: Option<(p::NowPlaying, Instant)>,
}

impl NpFilter {
    fn same_track(a: &p::NowPlaying, b: &p::NowPlaying) -> bool {
        a.title == b.title && a.artist == b.artist && a.art_id == b.art_id
    }

    /// Where a reading taken at `at` would be by `now`.
    fn expected_pos(n: &p::NowPlaying, at: Instant, now: Instant) -> u64 {
        let run = if n.state == p::play::PLAYING { now.duration_since(at).as_secs() } else { 0 };
        let pos = n.pos_s as u64 + run;
        if n.dur_s > 0 { pos.min(n.dur_s as u64) } else { pos }
    }

    fn agrees(old: &(p::NowPlaying, Instant), new: &p::NowPlaying, now: Instant) -> bool {
        old.0.state == new.state
            && Self::same_track(&old.0, new)
            && old.0.dur_s.abs_diff(new.dur_s) <= 1
            && Self::expected_pos(&old.0, old.1, now).abs_diff(new.pos_s as u64) <= 2
    }

    /// Returns the message to send, if any.
    fn update(&mut self, mut new: p::NowPlaying, now: Instant, force: bool) -> Option<p::NowPlaying> {
        if let (Some(shown), false) = (&self.shown, force) {
            if Self::agrees(shown, &new, now) {
                self.doubt = None;
                if now.duration_since(shown.1) < NP_RESYNC {
                    return None;
                }
            } else {
                let same = Self::same_track(&shown.0, &new);
                // a new song, or play/pause, shows at once; "nothing playing" and odd timings must repeat
                let instant = new.state != p::play::NONE && (!same || shown.0.state != new.state);
                let repeated = self.doubt.as_ref().map_or(false, |d| Self::agrees(d, &new, now));
                if !instant && !repeated {
                    self.doubt = Some((new, now));
                    return None;
                }
                if same && !repeated && new.dur_s == 0 && shown.0.dur_s > 0 {
                    new.dur_s = shown.0.dur_s;
                    new.pos_s = Self::expected_pos(&shown.0, shown.1, now) as u16;
                }
            }
        }
        self.doubt = None;
        self.shown = Some((new.clone(), now));
        Some(new)
    }
}

struct Session<'a> {
    link: Link,
    platform: &'a mut Platform,
    obs: &'a Obs,
    status: Arc<Mutex<Status>>,
    events: Receiver<Event>,
    seq: u8,
    ids: HashMap<String, u16>,
    next_id: u16,
    sessions: Vec<AudioSession>,
    sent_sessions: Vec<p::Session>,
    profile: String,
    foreground: Option<String>,
    left_key: Option<String>,
    right_key: Option<String>,
    np: NpFilter,
    knobs_sent: Option<(i8, u16, u16)>,
    deck_sent: Vec<p::DeckButton>,
    obs_sent: Option<(ObsState, Instant)>,
    last_turn: Option<Instant>,
    art_key: String,
    device_tab: u8,
    long_fired: [bool; 5],
    last_audio_err: Option<String>,
    last_rx: Instant,
    last_hello: Instant,
    next_media: Instant,
    art_queue: std::collections::VecDeque<p::HostMsg>,
}

impl<'a> Session<'a> {
    fn new(mut link: Link, platform: &'a mut Platform, obs: &'a Obs, status: Arc<Mutex<Status>>) -> Self {
        let (tx, rx) = mpsc::channel();
        let reader = std::mem::replace(&mut link.reader, Box::new(std::io::empty()));
        spawn_reader(reader, tx);
        {
            let mut st = status.lock().unwrap();
            st.link = link.description.clone();
            st.last_error = None;
        }
        let now = Instant::now();
        Self {
            link,
            platform,
            obs,
            status,
            events: rx,
            seq: 0,
            ids: HashMap::new(),
            next_id: 1,
            sessions: vec![],
            sent_sessions: vec![],
            profile: String::new(),
            foreground: None,
            left_key: None,
            right_key: None,
            np: NpFilter::default(),
            knobs_sent: None,
            deck_sent: vec![],
            obs_sent: None,
            last_turn: None,
            art_key: String::new(),
            device_tab: 0,
            long_fired: [false; 5],
            last_audio_err: None,
            last_rx: now,
            last_hello: now.checked_sub(Duration::from_secs(10)).unwrap_or(now),
            next_media: now,
            art_queue: std::collections::VecDeque::new(),
        }
    }

    fn send(&mut self, m: &p::HostMsg) -> Result<()> {
        let bytes = p::encode_host(m, self.seq);
        self.seq = self.seq.wrapping_add(1);
        self.link.writer.write_all(&bytes)?;
        Ok(())
    }

    /// Returns true if the engine should stop entirely.
    fn run(&mut self, control: &Receiver<Control>, cfg: &mut Config) -> bool {
        if let Err(e) = self.handshake(cfg) {
            warn!("handshake: {e:#}");
            return false;
        }
        let mut t_stats = Instant::now();
        let mut t_sessions = Instant::now();
        let mut t_focus = Instant::now();
        let mut t_ping = Instant::now();
        let mut t_time = Instant::now();
        let mut nonce = 0u32;
        loop {
            match control.try_recv() {
                Ok(Control::Stop) => return true,
                Ok(Control::Reload(c)) => {
                    if c.obs != cfg.obs {
                        self.obs.configure(c.obs.clone());
                    }
                    *cfg = c;
                    self.profile.clear(); // force resend
                    let _ = self.send_shortcuts(cfg);
                    let _ = self.send(&p::HostMsg::Sleep { after_s: cfg.sleep_after_s() });
                    let _ = self.update_focus(cfg);
                }
                Err(_) => {}
            }
            // while artwork is queued, don't idle: drain it as fast as the link takes it
            let wait = if self.art_queue.is_empty() { Duration::from_millis(20) } else { Duration::from_millis(1) };
            match self.events.recv_timeout(wait) {
                Ok(first) => {
                    let mut msgs = vec![];
                    let mut closed = false;
                    for e in std::iter::once(first).chain(self.events.try_iter()) {
                        match e {
                            Event::Dev(m) => msgs.push(m),
                            Event::Closed => closed = true,
                        }
                    }
                    self.last_rx = Instant::now();
                    for m in coalesce(msgs) {
                        if let Err(e) = self.handle(m, cfg) {
                            warn!("handling device message: {e:#}");
                        }
                    }
                    if closed {
                        return false;
                    }
                }
                Err(RecvTimeoutError::Disconnected) => return false,
                Err(RecvTimeoutError::Timeout) => {}
            }
            let now = Instant::now();
            let turning = self.last_turn.map_or(false, |t| now.duration_since(t) < TURN_QUIET);
            let res: Result<()> = (|| {
                if !turning && now.duration_since(t_stats) >= STATS_EVERY {
                    t_stats = now;
                    self.send_stats()?;
                }
                if !turning && now.duration_since(t_sessions) >= SESSIONS_EVERY {
                    t_sessions = now;
                    self.sync_sessions(cfg, false)?;
                }
                if !turning && now >= self.next_media {
                    self.next_media = now + MEDIA_EVERY;
                    self.sync_media(false)?;
                }
                if !turning && now.duration_since(t_focus) >= FOCUS_EVERY {
                    t_focus = now;
                    self.update_focus(cfg)?;
                }
                self.sync_deck(cfg, false)?;
                for _ in 0..ART_CHUNKS_PER_PASS {
                    match self.art_queue.pop_front() {
                        Some(m) => self.send(&m)?,
                        None => break,
                    }
                }
                if now.duration_since(t_ping) >= PING_EVERY {
                    t_ping = now;
                    nonce = nonce.wrapping_add(1);
                    self.send(&p::HostMsg::Ping { nonce })?;
                }
                if now.duration_since(t_time) >= TIME_EVERY {
                    t_time = now;
                    self.send_time()?;
                }
                Ok(())
            })();
            if let Err(e) = res {
                warn!("link write failed: {e:#}");
                return false;
            }
            if now.duration_since(self.last_rx) > RX_TIMEOUT {
                warn!("device stopped responding");
                return false;
            }
        }
    }

    fn handshake(&mut self, cfg: &Config) -> Result<()> {
        let host = std::env::var("COMPUTERNAME").or_else(|_| std::env::var("HOSTNAME")).unwrap_or_else(|_| "PC".into());
        self.last_hello = Instant::now();
        self.send(&p::HostMsg::Hello { proto: p::PROTO_VERSION, host })?;
        // wait briefly for DeviceHello, keep anything else for later
        let deadline = Instant::now() + Duration::from_secs(2);
        while Instant::now() < deadline {
            match self.events.recv_timeout(Duration::from_millis(50)) {
                Ok(Event::Dev(p::DevMsg::DeviceHello { proto, fw, hw })) => {
                    if proto != p::PROTO_VERSION {
                        warn!("device protocol v{proto}, host v{}", p::PROTO_VERSION);
                    }
                    let mut st = self.status.lock().unwrap();
                    st.device = format!("{hw} (fw {fw})");
                    st.connected = true;
                    break;
                }
                Ok(Event::Dev(_)) => {}
                Ok(Event::Closed) => anyhow::bail!("closed during handshake"),
                Err(_) => {}
            }
        }
        self.last_rx = Instant::now();
        self.status.lock().unwrap().connected = true;
        let t = Instant::now();
        self.send_time()?;
        self.update_focus(cfg)?;
        debug!("handshake: time+focus {:?}", t.elapsed());
        let t = Instant::now();
        self.send_shortcuts(cfg)?;
        self.send(&p::HostMsg::Sleep { after_s: cfg.sleep_after_s() })?;
        self.sync_sessions(cfg, true)?;
        self.send_mic()?;
        self.sync_deck(cfg, true)?;
        debug!("handshake: shortcuts+sessions+mic {:?}", t.elapsed());
        let t = Instant::now();
        self.send_stats()?;
        debug!("handshake: stats {:?}", t.elapsed());
        let t = Instant::now();
        self.sync_media(true)?;
        debug!("handshake: media+art {:?}", t.elapsed());
        Ok(())
    }

    // ---------------- outgoing state ----------------

    fn send_time(&mut self) -> Result<()> {
        let utc = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0);
        let off = local_utc_offset_min();
        let local = utc + off as i64 * 60;
        self.send(&p::HostMsg::Time { unix: local.max(0) as u32, tz_offset_min: off })
    }

    fn send_stats(&mut self) -> Result<()> {
        let s = self.platform.stats.sample();
        let t = |v: Option<f32>| v.map_or(p::NO_TEMP, |v| v.round().clamp(-127.0, 127.0) as i8);
        self.send(&p::HostMsg::Stats(p::Stats {
            cpu_pct: s.cpu_pct.round().clamp(0.0, 100.0) as u8,
            ram_used_mb: s.ram_used_mb.min(u32::MAX as u64) as u32,
            ram_total_mb: s.ram_total_mb.min(u32::MAX as u64) as u32,
            net_down_kbps: s.net_down_kbps.min(u32::MAX as u64) as u32,
            net_up_kbps: s.net_up_kbps.min(u32::MAX as u64) as u32,
            gpu_pct: s.gpu_pct.map_or(p::NO_GPU, |v| v.round().clamp(0.0, 100.0) as u8),
            cpu_temp_c: t(s.cpu_temp_c),
            gpu_temp_c: t(s.gpu_temp_c),
        }))
    }

    fn send_shortcuts(&mut self, cfg: &Config) -> Result<()> {
        let list = cfg
            .shortcuts
            .iter()
            .enumerate()
            .take(12)
            .map(|(i, s)| p::Shortcut {
                id: i as u8,
                flags: s.steals_focus as u8,
                icon: icon_code(&s.icon),
                label: s.label.clone(),
            })
            .collect();
        self.send(&p::HostMsg::Shortcuts(list))
    }

    fn send_mic(&mut self) -> Result<()> {
        let muted = self.sessions.iter().find(|s| s.kind == SessionKind::Mic).map_or(false, |s| s.muted);
        self.status.lock().unwrap().mic_muted = muted;
        self.send(&p::HostMsg::Mic { muted })
    }

    /// Keep the button screen and the recording light in step with OBS, mutes and settings.
    fn sync_deck(&mut self, cfg: &Config, force: bool) -> Result<()> {
        let o = self.obs.state();
        let now = Instant::now();
        let stale = self.obs_sent.as_ref().map_or(true, |(s, at)| {
            let flags = |s: &ObsState| (s.connected, s.recording, s.paused, s.streaming);
            // the device counts the seconds itself; correct it when it would be off
            let run = if s.recording && !s.paused { now.duration_since(*at).as_secs() as u32 } else { 0 };
            flags(s) != flags(&o) || (s.record_s + run).abs_diff(o.record_s) > 1
        });
        if force || stale {
            let flags = [
                (o.connected, p::oflag::CONNECTED),
                (o.recording, p::oflag::RECORDING),
                (o.paused, p::oflag::PAUSED),
                (o.streaming, p::oflag::STREAMING),
            ];
            let flags = flags.iter().filter(|(on, _)| *on).fold(0, |f, (_, bit)| f | bit);
            self.send(&p::HostMsg::Obs { flags, record_s: o.record_s })?;
            self.obs_sent = Some((o.clone(), now));
        }
        let deck: Vec<p::DeckButton> = cfg
            .deck
            .iter()
            .take(p::MAX_DECK)
            .enumerate()
            .map(|(i, b)| p::DeckButton { id: i as u8, flags: self.deck_flags(&b.action, &o), icon: icon_code(&b.icon), color: color_code(&b.color), label: b.label.clone() })
            .collect();
        if force || deck != self.deck_sent {
            self.send(&p::HostMsg::Deck(deck.clone()))?;
            self.deck_sent = deck;
        }
        while let Some(text) = self.obs.notice() {
            self.send(&p::HostMsg::Notice { text })?;
        }
        let mut st = self.status.lock().unwrap();
        if st.obs != o {
            st.obs = o;
        }
        Ok(())
    }

    fn deck_flags(&self, action: &str, o: &ObsState) -> u8 {
        let muted = |k: &str| self.session(k).map(|s| s.muted);
        let (on, usable) = match Binding::parse(action) {
            Ok(Binding::Obs(c)) => match c {
                ObsCmd::ToggleRecord => (o.recording, o.connected),
                ObsCmd::TogglePause => (o.paused, o.recording),
                ObsCmd::ToggleStream => (o.streaming, o.connected),
                ObsCmd::SaveReplay => (o.replay, o.connected),
                ObsCmd::Scene(n) => (o.scene == n, o.connected),
            },
            Ok(Binding::MicToggle) => (muted("mic") == Some(true), muted("mic").is_some()),
            Ok(Binding::MuteApp(exe)) => {
                let m = muted(&format!("app:{}", exe.to_ascii_lowercase()));
                (m == Some(true), m.is_some())
            }
            _ => (false, true),
        };
        (if on { p::dflag::ON } else { 0 }) | (if usable { 0 } else { p::dflag::DIM })
    }

    fn id_for(&mut self, key: &str) -> u16 {
        if let Some(id) = self.ids.get(key) {
            return *id;
        }
        let id = self.next_id;
        self.next_id = self.next_id.wrapping_add(1).max(1);
        self.ids.insert(key.to_string(), id);
        id
    }

    fn key_for_id(&self, id: u16) -> Option<String> {
        self.ids.iter().find(|(_, v)| **v == id).map(|(k, _)| k.clone())
    }

    fn resolve(&self, t: &Target) -> Option<String> {
        let has = |k: &str| self.sessions.iter().any(|s| s.key == k);
        match t {
            Target::Master => Some("master".into()),
            Target::Mic => Some("mic".into()),
            Target::App(exe) => {
                let k = format!("app:{}", exe.to_ascii_lowercase());
                has(&k).then_some(k)
            }
            Target::GameOrMaster => {
                let fg = self.foreground.as_ref().map(|e| format!("app:{}", e.to_ascii_lowercase()));
                match fg {
                    Some(k) if has(&k) => Some(k),
                    _ => Some("master".into()),
                }
            }
        }
    }

    fn display_name(s: &AudioSession) -> String {
        match s.kind {
            SessionKind::Master => "Master".into(),
            SessionKind::Mic => "Mic".into(),
            SessionKind::App if !s.exe.is_empty() && !s.display.eq_ignore_ascii_case(&s.exe) => format!("{} - {}", s.exe, s.display),
            SessionKind::App => s.display.clone(),
        }
    }

    /// Volume change per detent, negative when the knobs are set to turn the other way.
    fn step_pct(cfg: &Config) -> i32 {
        let step = cfg.volume_step as i32;
        if cfg.reverse_knobs { -step } else { step }
    }

    /// Re-read audio sessions; send if anything changed (or `force`).
    fn sync_sessions(&mut self, cfg: &Config, force: bool) -> Result<()> {
        match self.platform.audio.sessions() {
            Ok(v) => {
                self.sessions = v;
                self.last_audio_err = None;
            }
            Err(e) => {
                let msg = format!("{e:#}");
                if self.last_audio_err.as_deref() != Some(msg.as_str()) {
                    warn!("audio sessions: {msg}");
                    self.last_audio_err = Some(msg);
                }
                return Ok(());
            }
        }
        {
            let apps: Vec<String> = self.sessions.iter().filter(|s| s.kind == SessionKind::App).map(|s| s.exe.clone()).collect();
            let mut st = self.status.lock().unwrap();
            if st.apps != apps {
                st.apps = apps;
            }
        }
        let prof = cfg.profile_for(self.foreground.as_deref()).clone();
        self.left_key = Target::parse(&prof.left_knob).ok().and_then(|t| self.resolve(&t));
        self.right_key = Target::parse(&prof.right_knob).ok().and_then(|t| self.resolve(&t));

        // order: master, left target, right target, other apps by name, mic last
        let mut list: Vec<AudioSession> = self.sessions.clone();
        let rank = |s: &AudioSession, l: &Option<String>, r: &Option<String>| -> (u8, String) {
            let k = Some(s.key.clone());
            let r0 = match s.kind {
                SessionKind::Master => 0,
                SessionKind::Mic => 9,
                _ if k == *l => 1,
                _ if k == *r => 2,
                _ => 3,
            };
            (r0, s.display.to_ascii_lowercase())
        };
        let (l, r) = (self.left_key.clone(), self.right_key.clone());
        list.sort_by_key(|s| rank(s, &l, &r));

        let mut out = Vec::with_capacity(list.len());
        for s in list.iter().take(32) {
            let id = self.id_for(&s.key);
            let mut flags = 0u8;
            if s.muted { flags |= p::sflag::MUTED; }
            if s.kind == SessionKind::Master { flags |= p::sflag::MASTER; }
            if s.kind == SessionKind::Mic { flags |= p::sflag::MIC; }
            if s.active { flags |= p::sflag::ACTIVE; }
            let knob = if Some(&s.key) == self.left_key.as_ref() {
                p::knob::LEFT
            } else if Some(&s.key) == self.right_key.as_ref() {
                p::knob::RIGHT
            } else {
                p::knob::NONE
            };
            out.push(p::Session { id, flags, volume: (s.volume * 100.0).round().clamp(0.0, 100.0) as u8, knob, name: Self::display_name(s) });
        }
        if force || out != self.sent_sessions {
            let mic_changed = {
                let old = self.sent_sessions.iter().find(|s| s.flags & p::sflag::MIC != 0).map(|s| s.flags & p::sflag::MUTED);
                let new = out.iter().find(|s| s.flags & p::sflag::MIC != 0).map(|s| s.flags & p::sflag::MUTED);
                old != new
            };
            self.send(&p::HostMsg::Sessions(out.clone()))?;
            self.sent_sessions = out;
            if mic_changed && !force {
                self.send_mic()?;
            }
        }
        // tell the device what a turn will do, so it can show it without waiting for us
        let listed = |k: &Option<String>| k.as_ref().filter(|k| self.sessions.iter().any(|s| s.key == **k)).cloned();
        let (l, r) = (listed(&self.left_key), listed(&self.right_key));
        let left = l.map_or(0, |k| self.id_for(&k));
        let right = r.map_or(0, |k| self.id_for(&k));
        let step = Self::step_pct(cfg).clamp(-100, 100) as i8;
        if force || self.knobs_sent != Some((step, left, right)) {
            self.send(&p::HostMsg::Knobs { step, left, right })?;
            self.knobs_sent = Some((step, left, right));
        }
        Ok(())
    }

    fn update_focus(&mut self, cfg: &Config) -> Result<()> {
        let fg = self.platform.focus.foreground_exe();
        let changed_fg = fg != self.foreground;
        self.foreground = fg;
        let name = cfg.profile_for(self.foreground.as_deref()).name.clone();
        if name != self.profile {
            info!("profile -> {name}");
            self.profile = name.clone();
            self.send(&p::HostMsg::Profile { name: name.clone() })?;
            self.sync_sessions(cfg, true)?;
        } else if changed_fg {
            self.sync_sessions(cfg, false)?; // game_or_master target may have moved
        }
        let mut st = self.status.lock().unwrap();
        st.profile = name;
        st.foreground = self.foreground.clone().unwrap_or_default();
        Ok(())
    }

    fn sync_media(&mut self, force: bool) -> Result<()> {
        let info = match self.platform.media.now_playing() {
            Ok(i) => i,
            Err(e) => {
                debug!("media: {e:#}");
                None
            }
        };
        let np = match &info {
            Some(i) => p::NowPlaying {
                state: if i.playing { p::play::PLAYING } else { p::play::PAUSED },
                pos_s: i.position_s.min(u16::MAX as u32) as u16,
                dur_s: i.duration_s.min(u16::MAX as u32) as u16,
                art_id: art::art_id(&i.art_key),
                title: i.title.clone(),
                artist: i.artist.clone(),
                album: i.album.clone(),
                source: i.source.clone(),
            },
            None => p::NowPlaying::default(),
        };
        if let Some(np) = self.np.update(np, Instant::now(), force) {
            self.send(&p::HostMsg::NowPlaying(np))?;
        }
        if let Some(i) = info {
            if force || i.art_key != self.art_key {
                self.art_key = i.art_key.clone();
                self.send_art()?;
            }
        } else {
            self.art_key.clear();
        }
        Ok(())
    }

    /// Queue the current artwork (small slot first, it shows on Home). A newer track replaces
    /// whatever is still queued; the main loop sends it a few chunks at a time.
    fn send_art(&mut self) -> Result<()> {
        let t0 = Instant::now();
        let fetched = self.platform.media.artwork();
        debug!("artwork fetch {:?}", t0.elapsed());
        let bytes = match fetched {
            Ok(Some(b)) => b,
            Ok(None) => return Ok(()),
            Err(e) => {
                debug!("artwork: {e:#}");
                return Ok(());
            }
        };
        let id = art::art_id(&self.art_key);
        self.art_queue.clear();
        for (slot, px) in [(p::art::SLOT_SMALL, p::art::SMALL_PX), (p::art::SLOT_LARGE, p::art::LARGE_PX)] {
            let data = match art::to_rgb565_square(&bytes, px as u32) {
                Ok(d) => d,
                Err(e) => {
                    warn!("artwork decode: {e:#}");
                    return Ok(());
                }
            };
            self.art_queue.push_back(p::HostMsg::ArtBegin { art_id: id, slot, width: px, height: px, format: p::art::FMT_RGB565, total_len: data.len() as u32 });
            for (i, chunk) in data.chunks(p::art::CHUNK).enumerate() {
                self.art_queue.push_back(p::HostMsg::ArtChunk { art_id: id, slot, offset: (i * p::art::CHUNK) as u32, data: chunk.to_vec() });
            }
        }
        debug!("art {id:08x}: {} messages queued", self.art_queue.len());
        Ok(())
    }

    // ---------------- incoming ----------------

    fn handle(&mut self, m: p::DevMsg, cfg: &Config) -> Result<()> {
        debug!("device: {m:?}");
        match m {
            p::DevMsg::DeviceHello { proto, fw, hw } => {
                // The reply to our own hello arrives within milliseconds; a hello seconds later is the
                // device announcing itself after a reset or a lost hello: redo the handshake.
                if self.last_hello.elapsed() > Duration::from_secs(3) {
                    info!("device announced itself ({hw}, fw {fw}, proto v{proto}): resyncing");
                    self.handshake(cfg)?;
                } else {
                    let mut st = self.status.lock().unwrap();
                    st.device = format!("{hw} (fw {fw})");
                }
            }
            p::DevMsg::Pong { .. } => {}
            p::DevMsg::Log { text } => info!("device log: {text}"),
            p::DevMsg::Tab { tab } => self.device_tab = tab,
            p::DevMsg::ArtRequest { .. } => self.send_art()?,
            p::DevMsg::Input { source, kind, delta } => self.input(source, kind, delta, cfg)?,
            p::DevMsg::Action(a) => match a {
                p::Action::SetVolume { session, volume } => {
                    if let Some(k) = self.key_for_id(session) {
                        self.platform.audio.set_volume(&k, volume.min(100) as f32 / 100.0)?;
                        self.sync_sessions(cfg, false)?;
                    }
                }
                p::Action::ToggleMute { session } => {
                    if let Some(k) = self.key_for_id(session) {
                        self.toggle_mute(&k, cfg, false, true)?;
                    }
                }
                p::Action::Media { cmd } => self.media(match cmd {
                    p::media::NEXT => MediaCmd::Next,
                    p::media::PREV => MediaCmd::Prev,
                    _ => MediaCmd::Toggle,
                })?,
                p::Action::Shortcut { id } => self.shortcut(id as usize, cfg),
                p::Action::MicToggle => self.toggle_mute("mic", cfg, true, true)?,
                p::Action::Deck { id } => {
                    if let Some(b) = cfg.deck.get(id as usize) {
                        self.binding(&Binding::parse(&b.action)?, FROM_DECK, cfg)?;
                    }
                }
            },
        }
        Ok(())
    }

    fn input(&mut self, source: u8, kind: u8, delta: i8, cfg: &Config) -> Result<()> {
        let prof = cfg.profile_for(self.foreground.as_deref()).clone();
        let src = source as usize;
        if src >= 5 {
            return Ok(());
        }
        match kind {
            p::kind::ROTATE => {
                let key = if source == p::source::KNOB_L { self.left_key.clone() } else { self.right_key.clone() };
                let target_str = if source == p::source::KNOB_L { &prof.left_knob } else { &prof.right_knob };
                match key {
                    Some(k) => {
                        self.nudge(&k, delta as i32 * Self::step_pct(cfg))?;
                        self.last_turn = Some(Instant::now());
                    }
                    None => {
                        let name = match Target::parse(target_str) {
                            Ok(Target::App(exe)) => format!("{} not running", pretty_exe(&exe)),
                            _ => "Nothing to control".into(),
                        };
                        self.send(&p::HostMsg::Hud { session_id: 0, volume: 0, flags: 0, name })?;
                    }
                }
            }
            p::kind::PRESS => self.long_fired[src] = false,
            p::kind::LONG => {
                self.long_fired[src] = true;
                let b = match source {
                    p::source::KEY1 => &prof.key1_long,
                    p::source::KEY2 => &prof.key2_long,
                    p::source::KEY3 => &prof.key3_long,
                    _ => return Ok(()),
                };
                self.binding(&Binding::parse(b)?, source, cfg)?;
            }
            p::kind::RELEASE if !self.long_fired[src] => {
                let b = match source {
                    p::source::KNOB_L => &prof.left_press,
                    p::source::KNOB_R => &prof.right_press,
                    p::source::KEY1 => &prof.key1,
                    p::source::KEY2 => &prof.key2,
                    _ => &prof.key3,
                };
                self.binding(&Binding::parse(b)?, source, cfg)?;
            }
            _ => {}
        }
        Ok(())
    }

    fn binding(&mut self, b: &Binding, source: u8, cfg: &Config) -> Result<()> {
        let hud = source != FROM_DECK; // the button itself lights up; don't cover the button screen
        match b {
            Binding::None => {}
            Binding::Tab(t) => {
                self.device_tab = *t;
                self.send(&p::HostMsg::SetTab { tab: *t })?;
            }
            Binding::TabCycle => {
                let t = (self.device_tab + 1) % 5; // Home, Volumes, System, Music, Deck
                self.device_tab = t;
                self.send(&p::HostMsg::SetTab { tab: t })?;
            }
            Binding::MicToggle => self.toggle_mute("mic", cfg, true, hud)?,
            Binding::Media(c) => self.media(*c)?,
            Binding::Shortcut(i) => self.shortcut(*i as usize, cfg),
            Binding::Obs(c) => self.obs.send(c.clone()),
            Binding::MuteApp(exe) => {
                let key = format!("app:{}", exe.to_ascii_lowercase());
                if self.session(&key).is_some() {
                    self.toggle_mute(&key, cfg, false, hud)?;
                } else {
                    self.send(&p::HostMsg::Notice { text: format!("{} isn't running", pretty_exe(exe)) })?;
                }
            }
            Binding::Open(what) => open_target(what),
            Binding::MuteTarget if source > p::source::KNOB_R => {}
            Binding::MuteTarget => {
                let key = if source == p::source::KNOB_L { self.left_key.clone() } else { self.right_key.clone() };
                if let Some(k) = key {
                    self.toggle_mute(&k, cfg, false, hud)?;
                }
            }
        }
        Ok(())
    }

    fn session(&self, key: &str) -> Option<&AudioSession> {
        self.sessions.iter().find(|s| s.key == key)
    }

    /// Listing the sessions is slow on Windows, so this works from the last poll (at most 150 ms old)
    /// and leaves the re-read to the main loop, once the knob rests.
    fn nudge(&mut self, key: &str, delta_pct: i32) -> Result<()> {
        let Some(s) = self.sessions.iter_mut().find(|s| s.key == key) else { return Ok(()) };
        let cur = (s.volume * 100.0).round() as i32;
        let new = (cur + delta_pct).clamp(0, 100);
        s.volume = new as f32 / 100.0;
        self.platform.audio.set_volume(key, new as f32 / 100.0)?;
        self.hud(key)
    }

    fn toggle_mute(&mut self, key: &str, cfg: &Config, is_mic: bool, hud: bool) -> Result<()> {
        let Some(s) = self.session(key).cloned() else { return Ok(()) };
        self.platform.audio.set_mute(key, !s.muted)?;
        self.sync_sessions(cfg, false)?;
        if is_mic || s.kind == SessionKind::Mic {
            self.send_mic()?;
        }
        if hud { self.hud(key) } else { Ok(()) }
    }

    fn hud(&mut self, key: &str) -> Result<()> {
        let Some(s) = self.session(key).cloned() else { return Ok(()) };
        let id = self.id_for(key);
        let name = match s.kind {
            SessionKind::Master => "Master volume".to_string(),
            SessionKind::Mic => "Microphone".to_string(),
            SessionKind::App => s.display.clone(),
        };
        self.send(&p::HostMsg::Hud {
            session_id: id,
            volume: (s.volume * 100.0).round() as u8,
            flags: if s.muted { p::sflag::MUTED } else { 0 },
            name,
        })
    }

    fn media(&mut self, c: MediaCmd) -> Result<()> {
        if let Err(e) = self.platform.media.control(c) {
            warn!("media control: {e:#}");
        }
        // players update asynchronously; re-poll shortly
        self.next_media = Instant::now() + Duration::from_millis(250);
        Ok(())
    }

    fn shortcut(&mut self, idx: usize, cfg: &Config) {
        let Some(s) = cfg.shortcuts.get(idx) else { return };
        open_target(&s.open);
    }
}

fn open_target(what: &str) {
    if what.is_empty() {
        return;
    }
    info!("open {what}");
    if let Err(e) = open::that_detached(what) {
        warn!("open {what}: {e}");
    }
}

fn spawn_reader(mut r: Box<dyn Read + Send>, tx: Sender<Event>) {
    thread::Builder::new()
        .name("deskcc-link-rx".into())
        .spawn(move || {
            let mut dec = p::FrameDecoder::new();
            let mut buf = [0u8; 4096];
            loop {
                match r.read(&mut buf) {
                    Ok(0) | Err(_) => {
                        let _ = tx.send(Event::Closed);
                        return;
                    }
                    Ok(n) => {
                        for f in dec.push(&buf[..n]) {
                            match p::DevMsg::decode(f.msg_type, &f.body) {
                                Ok(m) => {
                                    if tx.send(Event::Dev(m)).is_err() {
                                        return;
                                    }
                                }
                                Err(e) => debug!("bad device message 0x{:02x}: {e:?}", f.msg_type),
                            }
                        }
                    }
                }
            }
        })
        .expect("spawn reader");
}

/// Local UTC offset in minutes (Windows: from the OS; elsewhere: TZ offset via `date`-free heuristic).
pub fn local_utc_offset_min() -> i16 {
    #[cfg(windows)]
    {
        crate::windows::utc_offset_min()
    }
    #[cfg(not(windows))]
    {
        std::env::var("DESKCC_TZ_OFFSET_MIN").ok().and_then(|v| v.parse().ok()).unwrap_or(0)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn np(state: u8, title: &str, pos_s: u16, dur_s: u16) -> p::NowPlaying {
        p::NowPlaying { state, title: title.into(), pos_s, dur_s, ..Default::default() }
    }
    fn turn(source: u8, delta: i8) -> p::DevMsg {
        p::DevMsg::Input { source, kind: p::kind::ROTATE, delta }
    }

    #[test]
    fn fast_turns_merge_but_keep_order() {
        let press = p::DevMsg::Input { source: 0, kind: p::kind::PRESS, delta: 0 };
        let got = coalesce(vec![turn(0, 1), turn(0, 2), turn(1, -1), press.clone(), turn(0, 1), turn(0, -1)]);
        assert_eq!(got, vec![turn(0, 3), turn(1, -1), press, turn(0, 0)]);
        assert_eq!(coalesce(vec![turn(0, 100), turn(0, 100)]).len(), 2, "never overflows");
    }

    #[test]
    fn flapping_song_length_is_not_sent() {
        let (t0, ms) = (Instant::now(), Duration::from_millis);
        let mut f = NpFilter::default();
        assert!(f.update(np(1, "A", 10, 200), t0, false).is_some());
        // every other poll claims a length of 0, or the very end of the song
        for i in 1..16u64 {
            let r = match i % 4 { 1 => np(1, "A", 0, 0), 3 => np(1, "A", 200, 200), _ => np(1, "A", 10 + (i / 4) as u16, 200) };
            assert!(f.update(r, t0 + ms(250 * i), false).is_none(), "poll {i}");
        }
    }

    #[test]
    fn real_changes_get_through() {
        let (t0, ms) = (Instant::now(), Duration::from_millis);
        let mut f = NpFilter::default();
        f.update(np(1, "A", 10, 200), t0, false);
        assert!(f.update(np(2, "A", 10, 200), t0 + ms(250), false).is_some(), "pause shows at once");
        assert!(f.update(np(1, "A", 10, 200), t0 + ms(500), false).is_some());
        assert!(f.update(np(1, "A", 120, 200), t0 + ms(750), false).is_none());
        assert_eq!(f.update(np(1, "A", 120, 200), t0 + ms(1000), false).unwrap().pos_s, 120, "a seek shows on the second poll");
        assert!(f.update(np(1, "B", 0, 180), t0 + ms(1250), false).is_some(), "next song shows at once");
        assert!(f.update(np(0, "", 0, 0), t0 + ms(1500), false).is_none());
        assert!(f.update(np(0, "", 0, 0), t0 + ms(1750), false).is_some(), "stopped shows on the second poll");
        assert!(f.update(np(1, "B", 5, 180), t0 + ms(2000), false).is_some());
        assert!(f.update(np(1, "B", 10, 180), t0 + ms(7100), false).is_some(), "periodic re-sync");
    }
}
