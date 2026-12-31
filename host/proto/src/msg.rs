//! Message types and their body encodings. See docs/protocol.md.

pub const PROTO_VERSION: u8 = 1;

pub mod tab {
    pub const HOME: u8 = 0;
    pub const VOLUMES: u8 = 1;
    pub const SYSTEM: u8 = 2;
    pub const MUSIC: u8 = 3;
    pub const WEBVIEW: u8 = 4;
    pub const COUNT: u8 = 5;
}
pub mod source {
    pub const KNOB_L: u8 = 0;
    pub const KNOB_R: u8 = 1;
    pub const KEY1: u8 = 2;
    pub const KEY2: u8 = 3;
    pub const KEY3: u8 = 4;
}
pub mod kind {
    pub const ROTATE: u8 = 0;
    pub const PRESS: u8 = 1;
    pub const RELEASE: u8 = 2;
    pub const LONG: u8 = 3;
}
pub mod sflag {
    pub const MUTED: u8 = 1;
    pub const MASTER: u8 = 2;
    pub const MIC: u8 = 4;
    pub const ACTIVE: u8 = 8;
}
pub mod dflag {
    /// Lit: recording, muted, the live scene...
    pub const ON: u8 = 1;
    /// Can't do anything right now (OBS closed, app not running)
    pub const DIM: u8 = 2;
}
pub mod oflag {
    pub const CONNECTED: u8 = 1;
    pub const RECORDING: u8 = 2;
    pub const PAUSED: u8 = 4;
    pub const STREAMING: u8 = 8;
}
pub const MAX_DECK: usize = 12;
pub mod knob {
    pub const NONE: u8 = 0;
    pub const LEFT: u8 = 1;
    pub const RIGHT: u8 = 2;
}
pub mod media {
    pub const TOGGLE: u8 = 0;
    pub const NEXT: u8 = 1;
    pub const PREV: u8 = 2;
}
pub mod art {
    pub const SLOT_SMALL: u8 = 0;
    pub const SLOT_LARGE: u8 = 1;
    pub const SMALL_PX: u16 = 96;
    pub const LARGE_PX: u16 = 360;
    pub const FMT_RGB565: u8 = 0;
    pub const FMT_JPEG: u8 = 1;
    pub const CHUNK: usize = 4096;
}
pub mod play {
    pub const NONE: u8 = 0;
    pub const PLAYING: u8 = 1;
    pub const PAUSED: u8 = 2;
}
pub const NO_GPU: u8 = 255;
pub const NO_TEMP: i8 = i8::MIN;

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Stats {
    pub cpu_pct: u8,
    pub ram_used_mb: u32,
    pub ram_total_mb: u32,
    pub net_down_kbps: u32,
    pub net_up_kbps: u32,
    pub gpu_pct: u8,
    pub cpu_temp_c: i8,
    pub gpu_temp_c: i8,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Session {
    pub id: u16,
    pub flags: u8,
    pub volume: u8,
    pub knob: u8,
    pub name: String,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct NowPlaying {
    pub state: u8,
    pub pos_s: u16,
    pub dur_s: u16,
    pub art_id: u32,
    pub title: String,
    pub artist: String,
    pub album: String,
    pub source: String,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Shortcut {
    pub id: u8,
    pub flags: u8,
    pub icon: u8,
    pub label: String,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct DeckButton {
    pub id: u8,
    /// `dflag` bits
    pub flags: u8,
    pub icon: u8,
    pub color: u8,
    pub label: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum HostMsg {
    Hello { proto: u8, host: String },
    Stats(Stats),
    Sessions(Vec<Session>),
    NowPlaying(NowPlaying),
    ArtBegin { art_id: u32, slot: u8, width: u16, height: u16, format: u8, total_len: u32 },
    ArtChunk { art_id: u32, slot: u8, offset: u32, data: Vec<u8> },
    Profile { name: String },
    Shortcuts(Vec<Shortcut>),
    Hud { session_id: u16, volume: u8, flags: u8, name: String },
    Mic { muted: bool },
    SetTab { tab: u8 },
    Time { unix: u32, tz_offset_min: i16 },
    Ping { nonce: u32 },
    /// What each knob controls right now (0 = nothing) and the signed volume change per detent, so the
    /// device can move its on-screen volume immediately instead of waiting for the PC's answer.
    Knobs { step: i8, left: u16, right: u16 },
    /// Seconds without touch, knob or key before the screen saver shows; 0 = never.
    Sleep { after_s: u16 },
    /// The button screen. Sent again whenever a button lights up or changes.
    Deck(Vec<DeckButton>),
    /// OBS: `flags` from `oflag`, and how long it has been recording.
    Obs { flags: u8, record_s: u32 },
    /// A short message shown for a few seconds.
    Notice { text: String },
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Action {
    SetVolume { session: u16, volume: u8 },
    ToggleMute { session: u16 },
    Media { cmd: u8 },
    Shortcut { id: u8 },
    MicToggle,
    /// A press on the button screen
    Deck { id: u8 },
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum DevMsg {
    DeviceHello { proto: u8, fw: String, hw: String },
    Input { source: u8, kind: u8, delta: i8 },
    Action(Action),
    Tab { tab: u8 },
    ArtRequest { art_id: u32, slot: u8 },
    Log { text: String },
    Pong { nonce: u32 },
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum DecodeError {
    UnknownType(u8),
    Truncated,
    BadUtf8,
    BadValue,
}

// ---------- writer / reader ----------

#[derive(Default)]
struct W(Vec<u8>);
impl W {
    fn u8(&mut self, v: u8) -> &mut Self { self.0.push(v); self }
    fn i8(&mut self, v: i8) -> &mut Self { self.0.push(v as u8); self }
    fn u16(&mut self, v: u16) -> &mut Self { self.0.extend_from_slice(&v.to_le_bytes()); self }
    fn i16(&mut self, v: i16) -> &mut Self { self.0.extend_from_slice(&v.to_le_bytes()); self }
    fn u32(&mut self, v: u32) -> &mut Self { self.0.extend_from_slice(&v.to_le_bytes()); self }
    fn str(&mut self, s: &str) -> &mut Self {
        let s = truncate_utf8(s, 255);
        self.0.push(s.len() as u8);
        self.0.extend_from_slice(s.as_bytes());
        self
    }
    fn bytes(&mut self, b: &[u8]) -> &mut Self { self.0.extend_from_slice(b); self }
}

/// Truncate to at most `max` bytes without splitting a UTF-8 character.
pub fn truncate_utf8(s: &str, max: usize) -> &str {
    if s.len() <= max {
        return s;
    }
    let mut end = max;
    while !s.is_char_boundary(end) {
        end -= 1;
    }
    &s[..end]
}

struct R<'a> { b: &'a [u8], i: usize }
impl<'a> R<'a> {
    fn new(b: &'a [u8]) -> Self { Self { b, i: 0 } }
    fn take(&mut self, n: usize) -> Result<&'a [u8], DecodeError> {
        if self.i + n > self.b.len() { return Err(DecodeError::Truncated); }
        let s = &self.b[self.i..self.i + n];
        self.i += n;
        Ok(s)
    }
    fn u8(&mut self) -> Result<u8, DecodeError> { Ok(self.take(1)?[0]) }
    fn i8(&mut self) -> Result<i8, DecodeError> { Ok(self.u8()? as i8) }
    fn u16(&mut self) -> Result<u16, DecodeError> { let s = self.take(2)?; Ok(u16::from_le_bytes([s[0], s[1]])) }
    fn i16(&mut self) -> Result<i16, DecodeError> { Ok(self.u16()? as i16) }
    fn u32(&mut self) -> Result<u32, DecodeError> { let s = self.take(4)?; Ok(u32::from_le_bytes([s[0], s[1], s[2], s[3]])) }
    fn str(&mut self) -> Result<String, DecodeError> {
        let n = self.u8()? as usize;
        let s = self.take(n)?;
        String::from_utf8(s.to_vec()).map_err(|_| DecodeError::BadUtf8)
    }
    fn rest(&mut self) -> &'a [u8] { let s = &self.b[self.i..]; self.i = self.b.len(); s }
}

// ---------- host messages ----------

impl HostMsg {
    pub fn type_code(&self) -> u8 {
        match self {
            HostMsg::Hello { .. } => 0x01,
            HostMsg::Stats(_) => 0x02,
            HostMsg::Sessions(_) => 0x03,
            HostMsg::NowPlaying(_) => 0x04,
            HostMsg::ArtBegin { .. } => 0x05,
            HostMsg::ArtChunk { .. } => 0x06,
            HostMsg::Profile { .. } => 0x07,
            HostMsg::Shortcuts(_) => 0x08,
            HostMsg::Hud { .. } => 0x09,
            HostMsg::Mic { .. } => 0x0A,
            HostMsg::SetTab { .. } => 0x0B,
            HostMsg::Time { .. } => 0x0C,
            HostMsg::Ping { .. } => 0x0D,
            HostMsg::Knobs { .. } => 0x0E,
            HostMsg::Sleep { .. } => 0x0F,
            HostMsg::Deck(_) => 0x10,
            HostMsg::Obs { .. } => 0x11,
            HostMsg::Notice { .. } => 0x12,
        }
    }

    pub fn encode_body(&self) -> Vec<u8> {
        let mut w = W::default();
        match self {
            HostMsg::Hello { proto, host } => { w.u8(*proto).str(host); }
            HostMsg::Stats(s) => {
                w.u8(s.cpu_pct).u32(s.ram_used_mb).u32(s.ram_total_mb).u32(s.net_down_kbps)
                    .u32(s.net_up_kbps).u8(s.gpu_pct).i8(s.cpu_temp_c).i8(s.gpu_temp_c);
            }
            HostMsg::Sessions(list) => {
                let n = list.len().min(32);
                w.u8(n as u8);
                for s in &list[..n] {
                    w.u16(s.id).u8(s.flags).u8(s.volume.min(100)).u8(s.knob).str(&s.name);
                }
            }
            HostMsg::NowPlaying(n) => {
                w.u8(n.state).u16(n.pos_s).u16(n.dur_s).u32(n.art_id)
                    .str(&n.title).str(&n.artist).str(&n.album).str(&n.source);
            }
            HostMsg::ArtBegin { art_id, slot, width, height, format, total_len } => {
                w.u32(*art_id).u8(*slot).u16(*width).u16(*height).u8(*format).u32(*total_len);
            }
            HostMsg::ArtChunk { art_id, slot, offset, data } => {
                w.u32(*art_id).u8(*slot).u32(*offset).bytes(data);
            }
            HostMsg::Profile { name } => { w.str(name); }
            HostMsg::Shortcuts(list) => {
                let n = list.len().min(12);
                w.u8(n as u8);
                for s in &list[..n] {
                    w.u8(s.id).u8(s.flags).u8(s.icon).str(&s.label);
                }
            }
            HostMsg::Hud { session_id, volume, flags, name } => {
                w.u16(*session_id).u8((*volume).min(100)).u8(*flags).str(name);
            }
            HostMsg::Mic { muted } => { w.u8(*muted as u8); }
            HostMsg::SetTab { tab } => { w.u8(*tab); }
            HostMsg::Time { unix, tz_offset_min } => { w.u32(*unix).i16(*tz_offset_min); }
            HostMsg::Ping { nonce } => { w.u32(*nonce); }
            HostMsg::Knobs { step, left, right } => { w.i8(*step).u16(*left).u16(*right); }
            HostMsg::Sleep { after_s } => { w.u16(*after_s); }
            HostMsg::Deck(list) => {
                let n = list.len().min(MAX_DECK);
                w.u8(n as u8);
                for b in &list[..n] {
                    w.u8(b.id).u8(b.flags).u8(b.icon).u8(b.color).str(&b.label);
                }
            }
            HostMsg::Obs { flags, record_s } => { w.u8(*flags).u32(*record_s); }
            HostMsg::Notice { text } => { w.str(text); }
        }
        w.0
    }

    pub fn decode(t: u8, body: &[u8]) -> Result<Self, DecodeError> {
        let mut r = R::new(body);
        Ok(match t {
            0x01 => HostMsg::Hello { proto: r.u8()?, host: r.str()? },
            0x02 => HostMsg::Stats(Stats {
                cpu_pct: r.u8()?, ram_used_mb: r.u32()?, ram_total_mb: r.u32()?, net_down_kbps: r.u32()?,
                net_up_kbps: r.u32()?, gpu_pct: r.u8()?, cpu_temp_c: r.i8()?, gpu_temp_c: r.i8()?,
            }),
            0x03 => {
                let n = r.u8()?;
                let mut v = Vec::with_capacity(n as usize);
                for _ in 0..n {
                    v.push(Session { id: r.u16()?, flags: r.u8()?, volume: r.u8()?, knob: r.u8()?, name: r.str()? });
                }
                HostMsg::Sessions(v)
            }
            0x04 => HostMsg::NowPlaying(NowPlaying {
                state: r.u8()?, pos_s: r.u16()?, dur_s: r.u16()?, art_id: r.u32()?,
                title: r.str()?, artist: r.str()?, album: r.str()?, source: r.str()?,
            }),
            0x05 => HostMsg::ArtBegin {
                art_id: r.u32()?, slot: r.u8()?, width: r.u16()?, height: r.u16()?, format: r.u8()?, total_len: r.u32()?,
            },
            0x06 => HostMsg::ArtChunk { art_id: r.u32()?, slot: r.u8()?, offset: r.u32()?, data: r.rest().to_vec() },
            0x07 => HostMsg::Profile { name: r.str()? },
            0x08 => {
                let n = r.u8()?;
                let mut v = Vec::with_capacity(n as usize);
                for _ in 0..n {
                    v.push(Shortcut { id: r.u8()?, flags: r.u8()?, icon: r.u8()?, label: r.str()? });
                }
                HostMsg::Shortcuts(v)
            }
            0x09 => HostMsg::Hud { session_id: r.u16()?, volume: r.u8()?, flags: r.u8()?, name: r.str()? },
            0x0A => HostMsg::Mic { muted: r.u8()? != 0 },
            0x0B => HostMsg::SetTab { tab: r.u8()? },
            0x0C => HostMsg::Time { unix: r.u32()?, tz_offset_min: r.i16()? },
            0x0D => HostMsg::Ping { nonce: r.u32()? },
            0x0E => HostMsg::Knobs { step: r.i8()?, left: r.u16()?, right: r.u16()? },
            0x0F => HostMsg::Sleep { after_s: r.u16()? },
            0x10 => {
                let n = r.u8()?;
                let mut v = Vec::with_capacity(n as usize);
                for _ in 0..n {
                    v.push(DeckButton { id: r.u8()?, flags: r.u8()?, icon: r.u8()?, color: r.u8()?, label: r.str()? });
                }
                HostMsg::Deck(v)
            }
            0x11 => HostMsg::Obs { flags: r.u8()?, record_s: r.u32()? },
            0x12 => HostMsg::Notice { text: r.str()? },
            other => return Err(DecodeError::UnknownType(other)),
        })
    }
}

// ---------- device messages ----------

impl DevMsg {
    pub fn type_code(&self) -> u8 {
        match self {
            DevMsg::DeviceHello { .. } => 0x81,
            DevMsg::Input { .. } => 0x82,
            DevMsg::Action(_) => 0x83,
            DevMsg::Tab { .. } => 0x84,
            DevMsg::ArtRequest { .. } => 0x85,
            DevMsg::Log { .. } => 0x86,
            DevMsg::Pong { .. } => 0x8D,
        }
    }

    pub fn encode_body(&self) -> Vec<u8> {
        let mut w = W::default();
        match self {
            DevMsg::DeviceHello { proto, fw, hw } => { w.u8(*proto).str(fw).str(hw); }
            DevMsg::Input { source, kind, delta } => { w.u8(*source).u8(*kind).i8(*delta); }
            DevMsg::Action(a) => match a {
                Action::SetVolume { session, volume } => { w.u8(1).u16(*session).u8(*volume); }
                Action::ToggleMute { session } => { w.u8(2).u16(*session); }
                Action::Media { cmd } => { w.u8(3).u8(*cmd); }
                Action::Shortcut { id } => { w.u8(4).u8(*id); }
                Action::MicToggle => { w.u8(5); }
                Action::Deck { id } => { w.u8(6).u8(*id); }
            },
            DevMsg::Tab { tab } => { w.u8(*tab); }
            DevMsg::ArtRequest { art_id, slot } => { w.u32(*art_id).u8(*slot); }
            DevMsg::Log { text } => { w.str(text); }
            DevMsg::Pong { nonce } => { w.u32(*nonce); }
        }
        w.0
    }

    pub fn decode(t: u8, body: &[u8]) -> Result<Self, DecodeError> {
        let mut r = R::new(body);
        Ok(match t {
            0x81 => DevMsg::DeviceHello { proto: r.u8()?, fw: r.str()?, hw: r.str()? },
            0x82 => DevMsg::Input { source: r.u8()?, kind: r.u8()?, delta: r.i8()? },
            0x83 => DevMsg::Action(match r.u8()? {
                1 => Action::SetVolume { session: r.u16()?, volume: r.u8()? },
                2 => Action::ToggleMute { session: r.u16()? },
                3 => Action::Media { cmd: r.u8()? },
                4 => Action::Shortcut { id: r.u8()? },
                5 => Action::MicToggle,
                6 => Action::Deck { id: r.u8()? },
                _ => return Err(DecodeError::BadValue),
            }),
            0x84 => DevMsg::Tab { tab: r.u8()? },
            0x85 => DevMsg::ArtRequest { art_id: r.u32()?, slot: r.u8()? },
            0x86 => DevMsg::Log { text: r.str()? },
            0x8D => DevMsg::Pong { nonce: r.u32()? },
            other => return Err(DecodeError::UnknownType(other)),
        })
    }
}
