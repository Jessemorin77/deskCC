//! DeskCC wire protocol. See `docs/protocol.md` for the byte-level spec.

pub mod frame;
pub mod msg;

pub use frame::{crc16, encode_frame, FrameDecoder, FrameError, RawFrame, MAX_BODY};
pub use msg::*;

/// Encode a host→device message into on-wire bytes.
pub fn encode_host(msg: &HostMsg, seq: u8) -> Vec<u8> {
    encode_frame(msg.type_code(), seq, &msg.encode_body())
}

/// Encode a device→host message into on-wire bytes.
pub fn encode_dev(msg: &DevMsg, seq: u8) -> Vec<u8> {
    encode_frame(msg.type_code(), seq, &msg.encode_body())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn host_samples() -> Vec<HostMsg> {
        vec![
            HostMsg::Hello { proto: PROTO_VERSION, host: "JESSE-PC".into() },
            HostMsg::Stats(Stats {
                cpu_pct: 34, ram_used_mb: 12083, ram_total_mb: 32768, net_down_kbps: 4200 * 8,
                net_up_kbps: 310 * 8, gpu_pct: 78, cpu_temp_c: 62, gpu_temp_c: NO_TEMP,
            }),
            HostMsg::Sessions(vec![
                Session { id: 1, flags: sflag::MASTER, volume: 64, knob: knob::NONE, name: "Master".into() },
                Session { id: 7, flags: sflag::ACTIVE, volume: 72, knob: knob::LEFT, name: "cs2.exe — Counter-Strike 2".into() },
                Session { id: 9, flags: sflag::MUTED | sflag::MIC, volume: 80, knob: knob::NONE, name: "Mic".into() },
            ]),
            HostMsg::NowPlaying(NowPlaying {
                state: play::PLAYING, pos_s: 98, dur_s: 234, art_id: 0xDEADBEEF,
                title: "Midnight Static".into(), artist: "Low Orbit".into(), album: "Signal Lost".into(), source: "Spotify".into(),
            }),
            HostMsg::ArtBegin { art_id: 5, slot: art::SLOT_LARGE, width: 360, height: 360, format: art::FMT_RGB565, total_len: 360 * 360 * 2 },
            HostMsg::ArtChunk { art_id: 5, slot: 1, offset: 4096, data: (0..4096).map(|i| (i % 251) as u8).collect() },
            HostMsg::Profile { name: "CS2".into() },
            HostMsg::Shortcuts(vec![Shortcut { id: 0, flags: 1, icon: 4, label: "Discord".into() }]),
            HostMsg::Hud { session_id: 7, volume: 62, flags: 0, name: "Discord".into() },
            HostMsg::Mic { muted: true },
            HostMsg::SetTab { tab: tab::MUSIC },
            HostMsg::Time { unix: 1_793_750_000, tz_offset_min: -300 },
            HostMsg::Ping { nonce: 42 },
            HostMsg::Knobs { step: -2, left: 7, right: 300 },
            HostMsg::Sleep { after_s: 600 },
            HostMsg::Deck(vec![
                DeckButton { id: 0, flags: dflag::ON, icon: 8, color: 2, label: "Record".into() },
                DeckButton { id: 1, flags: dflag::DIM, icon: 9, color: 0, label: "Pause".into() },
            ]),
            HostMsg::Obs { flags: oflag::CONNECTED | oflag::RECORDING, record_s: 3725 },
            HostMsg::Notice { text: "Recording saved".into() },
        ]
    }

    fn dev_samples() -> Vec<DevMsg> {
        vec![
            DevMsg::DeviceHello { proto: 1, fw: "0.1.0".into(), hw: "sim".into() },
            DevMsg::Input { source: source::KNOB_R, kind: kind::ROTATE, delta: -3 },
            DevMsg::Action(Action::SetVolume { session: 7, volume: 55 }),
            DevMsg::Action(Action::ToggleMute { session: 7 }),
            DevMsg::Action(Action::Media { cmd: media::NEXT }),
            DevMsg::Action(Action::Shortcut { id: 3 }),
            DevMsg::Action(Action::MicToggle),
            DevMsg::Tab { tab: tab::VOLUMES },
            DevMsg::ArtRequest { art_id: 5, slot: 0 },
            DevMsg::Log { text: "boot ok".into() },
            DevMsg::Pong { nonce: 42 },
            DevMsg::Action(Action::Deck { id: 11 }),
        ]
    }

    #[test]
    fn host_roundtrip_through_frames() {
        let mut stream = Vec::new();
        for (i, m) in host_samples().iter().enumerate() {
            stream.extend(encode_host(m, i as u8));
        }
        let mut d = FrameDecoder::new();
        let frames = d.push(&stream);
        let decoded: Vec<HostMsg> = frames.iter().map(|f| HostMsg::decode(f.msg_type, &f.body).unwrap()).collect();
        assert_eq!(decoded, host_samples());
        assert_eq!(d.errors, 0);
    }

    #[test]
    fn dev_roundtrip_through_frames() {
        let mut stream = Vec::new();
        for (i, m) in dev_samples().iter().enumerate() {
            stream.extend(encode_dev(m, i as u8));
        }
        let mut d = FrameDecoder::new();
        let decoded: Vec<DevMsg> = d.push(&stream).iter().map(|f| DevMsg::decode(f.msg_type, &f.body).unwrap()).collect();
        assert_eq!(decoded, dev_samples());
    }

    #[test]
    fn long_strings_truncate_on_char_boundary() {
        let s = "é".repeat(200); // 400 bytes
        let m = HostMsg::Profile { name: s };
        let body = m.encode_body();
        assert!(body[0] as usize <= 255);
        match HostMsg::decode(0x07, &body).unwrap() {
            HostMsg::Profile { name } => assert!(name.chars().all(|c| c == 'é') && name.len() == 254),
            _ => panic!(),
        }
    }

    #[test]
    fn truncated_bodies_are_errors() {
        for m in host_samples() {
            let body = m.encode_body();
            if body.len() > 1 {
                let r = HostMsg::decode(m.type_code(), &body[..body.len() / 2]);
                if !matches!(m, HostMsg::ArtChunk { .. }) {
                    assert!(r.is_err(), "{:?}", m.type_code());
                }
            }
        }
    }

    /// Writes golden vectors used by the C codec test (firmware/proto/test_proto.c).
    #[test]
    fn write_golden_vectors() {
        let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../firmware/proto/vectors");
        std::fs::create_dir_all(&dir).unwrap();
        let mut host = Vec::new();
        for (i, m) in host_samples().iter().enumerate() {
            host.extend(encode_host(m, i as u8));
        }
        std::fs::write(dir.join("host_stream.bin"), host).unwrap();
        let mut dev = Vec::new();
        for (i, m) in dev_samples().iter().enumerate() {
            dev.extend(encode_dev(m, i as u8));
        }
        std::fs::write(dir.join("dev_stream.bin"), dev).unwrap();
    }
}
