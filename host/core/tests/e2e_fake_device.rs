//! End-to-end engine test against a fake device over TCP, using the mock platform.
//! Exercises: handshake, initial sync, knob -> volume + HUD, knob push -> mute, key 2 -> mic,
//! key 1 -> tab cycle, touch slider action, profile switch on foreground change, reconnect.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::time::{Duration, Instant};

use deskcc_core::{config::Config, mock};
use deskcc_proto::{self as p, DevMsg, HostMsg};

struct FakeDevice {
    s: TcpStream,
    dec: p::FrameDecoder,
    seq: u8,
    log: Vec<HostMsg>,
}

impl FakeDevice {
    fn accept(l: &TcpListener) -> Self {
        let (s, _) = l.accept().unwrap();
        s.set_read_timeout(Some(Duration::from_millis(50))).unwrap();
        Self { s, dec: p::FrameDecoder::new(), seq: 0, log: vec![] }
    }
    fn send(&mut self, m: DevMsg) {
        let b = p::encode_dev(&m, self.seq);
        self.seq = self.seq.wrapping_add(1);
        self.s.write_all(&b).unwrap();
    }
    fn pump(&mut self, dur: Duration) {
        let end = Instant::now() + dur;
        let mut buf = [0u8; 65536];
        while Instant::now() < end {
            match self.s.read(&mut buf) {
                Ok(0) => break,
                Ok(n) => {
                    for f in self.dec.push(&buf[..n]) {
                        let m = HostMsg::decode(f.msg_type, &f.body).expect("host msg decodes");
                        if let HostMsg::Ping { nonce } = m {
                            self.send(DevMsg::Pong { nonce });
                        }
                        self.log.push(m);
                    }
                }
                Err(_) => {}
            }
        }
    }
    /// Pump until a message matching `f` arrives (or panic after 3 s). Clears the log first.
    fn expect<F: Fn(&HostMsg) -> bool>(&mut self, what: &str, f: F) -> HostMsg {
        let end = Instant::now() + Duration::from_secs(3);
        loop {
            if let Some(m) = self.log.iter().find(|m| f(m)).cloned() {
                self.log.clear();
                return m;
            }
            if Instant::now() > end {
                panic!("timed out waiting for {what}; got {:?}", self.log.iter().map(|m| m.type_code()).collect::<Vec<_>>());
            }
            self.pump(Duration::from_millis(50));
        }
    }
    fn latest_sessions(&self) -> Option<Vec<p::Session>> {
        self.log.iter().rev().find_map(|m| if let HostMsg::Sessions(s) = m { Some(s.clone()) } else { None })
    }
}

#[test]
fn full_flow_against_fake_device() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let addr = l.local_addr().unwrap();
    let mut cfg = Config::default();
    cfg.link = format!("tcp:{addr}");

    let audio = mock::MockAudio::new();
    let fg = std::sync::Arc::new(std::sync::Mutex::new(Some("cs2.exe".to_string())));
    let (a2, f2) = (audio.clone(), fg.clone());
    let handle = deskcc_core::spawn(cfg, move || mock::platform_with(a2, f2));

    // ---- handshake + initial sync
    let mut d = FakeDevice::accept(&l);
    d.expect("Hello", |m| matches!(m, HostMsg::Hello { .. }));
    d.send(DevMsg::DeviceHello { proto: p::PROTO_VERSION, fw: "test".into(), hw: "fake".into() });
    d.pump(Duration::from_millis(600));
    assert!(d.log.iter().any(|m| matches!(m, HostMsg::Time { .. })));
    assert!(d.log.iter().any(|m| matches!(m, HostMsg::Profile { name } if name == "CS2")), "CS2 profile from foreground");
    assert!(d.log.iter().any(|m| matches!(m, HostMsg::Shortcuts(v) if v.len() == 6)));
    assert!(d.log.iter().any(|m| matches!(m, HostMsg::Stats(_))));
    assert!(d.log.iter().any(|m| matches!(m, HostMsg::NowPlaying(n) if n.title == "Midnight Static")));
    let art_bytes: usize = d.log.iter().map(|m| if let HostMsg::ArtChunk { data, .. } = m { data.len() } else { 0 }).sum();
    assert_eq!(art_bytes, 96 * 96 * 2 + 360 * 360 * 2, "both art slots sent in full");
    let sessions = d.latest_sessions().expect("sessions");
    assert_eq!(sessions[0].name, "Master");
    let left = sessions.iter().find(|s| s.knob == p::knob::LEFT).expect("left knob tag");
    assert!(left.name.starts_with("cs2.exe"), "CS2 profile puts left knob on the game: {}", left.name);
    let right = sessions.iter().find(|s| s.knob == p::knob::RIGHT).expect("right knob tag");
    assert!(right.name.contains("Discord"));
    assert!(sessions.last().unwrap().flags & p::sflag::MIC != 0, "mic listed last");
    assert!(handle.status.lock().unwrap().connected);
    d.log.clear();

    // ---- right knob +3 detents -> Discord 55 -> 61, HUD
    d.send(DevMsg::Input { source: p::source::KNOB_R, kind: p::kind::ROTATE, delta: 3 });
    let hud = d.expect("HUD", |m| matches!(m, HostMsg::Hud { .. }));
    assert!(matches!(&hud, HostMsg::Hud { volume: 61, name, .. } if name == "Discord"), "{hud:?}");
    assert!((audio.0.lock().unwrap().iter().find(|s| s.key == "app:discord.exe").unwrap().volume - 0.61).abs() < 1e-3);

    // ---- button screen: a mute button works and lights up; OBS buttons are dim without OBS
    d.send(DevMsg::Action(p::Action::Deck { id: 5 }));
    d.expect("lit mute button", |m| matches!(m, HostMsg::Deck(b) if b.len() == 12 && b[5].flags == p::dflag::ON && b[0].flags == p::dflag::DIM));
    d.send(DevMsg::Action(p::Action::Deck { id: 5 }));
    d.expect("unlit again", |m| matches!(m, HostMsg::Deck(b) if b[5].flags == 0));
    d.send(DevMsg::Action(p::Action::Deck { id: 0 }));
    d.expect("reason", |m| matches!(m, HostMsg::Notice { text } if text.contains("OBS")));

    // ---- a fast spin lands on the exact total, and the session list follows
    for _ in 0..10 {
        d.send(DevMsg::Input { source: p::source::KNOB_R, kind: p::kind::ROTATE, delta: 1 });
    }
    d.expect("HUD at 81", |m| matches!(m, HostMsg::Hud { volume: 81, .. }));
    d.expect("Sessions at 81", |m| matches!(m, HostMsg::Sessions(v) if v.iter().any(|s| s.knob == p::knob::RIGHT && s.volume == 81)));

    // ---- left knob push -> mute game
    d.send(DevMsg::Input { source: p::source::KNOB_L, kind: p::kind::PRESS, delta: 0 });
    d.send(DevMsg::Input { source: p::source::KNOB_L, kind: p::kind::RELEASE, delta: 0 });
    let hud = d.expect("mute HUD", |m| matches!(m, HostMsg::Hud { .. }));
    assert!(matches!(&hud, HostMsg::Hud { flags, name, .. } if flags & p::sflag::MUTED != 0 && name == "Counter-Strike 2"), "{hud:?}");

    // ---- key 2 -> mic mute
    d.send(DevMsg::Input { source: p::source::KEY2, kind: p::kind::PRESS, delta: 0 });
    d.send(DevMsg::Input { source: p::source::KEY2, kind: p::kind::RELEASE, delta: 0 });
    d.expect("Mic muted", |m| matches!(m, HostMsg::Mic { muted: true }));
    assert!(audio.0.lock().unwrap().iter().find(|s| s.key == "mic").unwrap().muted);

    // ---- key 1 -> tab cycle (Home -> Volumes)
    d.send(DevMsg::Input { source: p::source::KEY1, kind: p::kind::PRESS, delta: 0 });
    d.send(DevMsg::Input { source: p::source::KEY1, kind: p::kind::RELEASE, delta: 0 });
    d.expect("SetTab", |m| matches!(m, HostMsg::SetTab { tab: 1 }));

    // ---- key 3 long press -> next track (and no play/pause on release)
    d.send(DevMsg::Input { source: p::source::KEY3, kind: p::kind::PRESS, delta: 0 });
    d.send(DevMsg::Input { source: p::source::KEY3, kind: p::kind::LONG, delta: 0 });
    d.send(DevMsg::Input { source: p::source::KEY3, kind: p::kind::RELEASE, delta: 0 });
    let np = d.expect("next track", |m| matches!(m, HostMsg::NowPlaying(n) if n.title == "Glass Harbor"));
    assert!(matches!(np, HostMsg::NowPlaying(n) if n.state == p::play::PLAYING));

    // ---- touch slider on Volumes tab -> SetVolume for master
    let master_id = sessions[0].id;
    d.send(DevMsg::Action(p::Action::SetVolume { session: master_id, volume: 20 }));
    d.expect("sessions after slider", |m| matches!(m, HostMsg::Sessions(v) if v[0].volume == 20));

    // ---- foreground changes to notepad -> Default profile, left knob = master (game_or_master)
    *fg.lock().unwrap() = Some("notepad.exe".into());
    d.expect("Default profile", |m| matches!(m, HostMsg::Profile { name } if name == "Default"));
    d.pump(Duration::from_millis(300));

    // ---- device disappears -> engine notices and reconnects
    drop(d);
    let mut d2 = FakeDevice::accept(&l);
    d2.expect("Hello again", |m| matches!(m, HostMsg::Hello { .. }));
    d2.send(DevMsg::DeviceHello { proto: p::PROTO_VERSION, fw: "test".into(), hw: "fake".into() });
    d2.expect("Sessions again", |m| matches!(m, HostMsg::Sessions(_)));

    drop(d2);
    handle.stop();
}

#[test]
fn reverse_knobs_swaps_direction() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let mut cfg = Config::default();
    cfg.link = format!("tcp:{}", l.local_addr().unwrap());
    cfg.reverse_knobs = true;
    cfg.sleep_minutes = 10;
    let mut changed = cfg.clone();
    let audio = mock::MockAudio::new();
    let fg = std::sync::Arc::new(std::sync::Mutex::new(Some("cs2.exe".to_string())));
    let handle = deskcc_core::spawn(cfg, move || mock::platform_with(audio, fg));

    let mut d = FakeDevice::accept(&l);
    d.expect("Hello", |m| matches!(m, HostMsg::Hello { .. }));
    d.send(DevMsg::DeviceHello { proto: p::PROTO_VERSION, fw: "test".into(), hw: "fake".into() });
    d.pump(Duration::from_millis(600));
    assert!(d.log.iter().any(|m| matches!(m, HostMsg::Sleep { after_s: 600 })));
    d.expect("Knobs", |m| matches!(m, HostMsg::Knobs { step: -2, left, right } if *left != 0 && *right != 0));

    // Discord starts at 55: +3 detents now turns it down
    d.send(DevMsg::Input { source: p::source::KNOB_R, kind: p::kind::ROTATE, delta: 3 });
    let hud = d.expect("HUD", |m| matches!(m, HostMsg::Hud { .. }));

    // sleep switched off in settings reaches the device without a reconnect
    changed.sleep_enabled = false;
    handle.control.send(deskcc_core::engine::Control::Reload(changed)).unwrap();
    d.expect("Sleep off", |m| matches!(m, HostMsg::Sleep { after_s: 0 }));

    assert!(matches!(&hud, HostMsg::Hud { volume: 49, name, .. } if name == "Discord"), "{hud:?}");

    drop(d);
    handle.stop();
}
