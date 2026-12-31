# DeskCC wire protocol (v1)

One byte stream between the PC ("host") and the device. The same bytes run over
USB CDC on the real hardware and over TCP (port 7878) to the desktop simulator.

## Framing

```
raw   = type:u8  seq:u8  len:u16le  body[len]  crc:u16le
frame = COBS(raw) 0x00
```

- `crc` = CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection, no xorout)
  over `type .. body`.
- `seq` is a wrapping per-sender counter, for logging only.
- Max body: 8192 bytes. Bad CRC or bad length → the frame is dropped.
- All integers little-endian. `str` = `len:u8` + UTF-8 bytes (≤ 255).

## Constants

| Name | Values |
| --- | --- |
| Tab | 0 Home · 1 Volumes · 2 System · 3 Music · 4 Deck (button screen) |
| Input source | 0 left knob · 1 right knob · 2 key 1 · 3 key 2 · 4 key 3 |
| Input kind | 0 rotate (`delta` = detents, signed) · 1 press · 2 release · 3 long-press |
| Session flags | 1 muted · 2 master output · 4 microphone · 8 producing audio |
| Knob tag | 0 none · 1 left · 2 right |
| Media cmd | 0 play/pause · 1 next · 2 previous |
| Art slot | 0 small (96×96) · 1 large (360×360) |
| Art format | 0 RGB565 LE raw · 1 JPEG |
| Play state | 0 nothing · 1 playing · 2 paused |
| Shortcut flags | 1 steals focus (opens an app) |
| Shortcut icon | 0 generic · 1 record · 2 clip · 3 camera · 4 chat · 5 game · 6 globe · 7 music |

## Host → device

| Type | Name | Body |
| --- | --- | --- |
| 0x01 | Hello | proto:u8, host:str |
| 0x02 | Stats | cpu_pct:u8, ram_used_mb:u32, ram_total_mb:u32, net_down_kbps:u32, net_up_kbps:u32, gpu_pct:u8 (255 = none), cpu_temp_c:i8, gpu_temp_c:i8 (−128 = none) |
| 0x03 | Sessions | count:u8, then count × (id:u16, flags:u8, volume:u8, knob:u8, name:str) |
| 0x04 | NowPlaying | state:u8, pos_s:u16, dur_s:u16, art_id:u32, title:str, artist:str, album:str, source:str |
| 0x05 | ArtBegin | art_id:u32, slot:u8, width:u16, height:u16, format:u8, total_len:u32 |
| 0x06 | ArtChunk | art_id:u32, slot:u8, offset:u32, data (rest of body) |
| 0x07 | Profile | name:str |
| 0x08 | Shortcuts | count:u8, then count × (id:u8, flags:u8, icon:u8, label:str) |
| 0x09 | Hud | session_id:u16, volume:u8, flags:u8, name:str |
| 0x0A | Mic | muted:u8 |
| 0x0B | SetTab | tab:u8 |
| 0x0C | Time | unix:u32 (local wall-clock seconds), tz_offset_min:i16 |
| 0x0D | Ping | nonce:u32 |
| 0x0E | Knobs | step:i8 (signed volume % per detent), left:u16, right:u16 (session ids, 0 = none). Lets the device show a turn immediately; older firmware ignores it |
| 0x0F | Sleep | after_s:u16 (idle seconds before the screen saver, 0 = never) |
| 0x10 | Deck | count:u8 (max 12), then count × (id:u8, flags:u8, icon:u8, color:u8, label:str). Flags: 1 lit · 2 can't act now. Icons and colors: `icon_code` / `color_code` in host/core/src/config.rs |
| 0x11 | Obs | flags:u8 (1 connected · 2 recording · 4 paused · 8 streaming), record_s:u32 |
| 0x12 | Notice | text:str, shown for a few seconds |

## Device → host

| Type | Name | Body |
| --- | --- | --- |
| 0x81 | DeviceHello | proto:u8, fw:str, hw:str |
| 0x82 | Input | source:u8, kind:u8, delta:i8 |
| 0x83 | Action | kind:u8 + args: 1 SetVolume(session:u16, volume:u8) · 2 ToggleMute(session:u16) · 3 Media(cmd:u8) · 4 Shortcut(id:u8) · 5 MicToggle · 6 Deck(id:u8) |
| 0x84 | Tab | tab:u8 |
| 0x85 | ArtRequest | art_id:u32, slot:u8 |
| 0x86 | Log | text:str |
| 0x8D | Pong | nonce:u32 |

## Behaviour

1. On connect the host sends `Hello`; the device answers `DeviceHello`.
   The host then sends `Time`, `Profile`, `Shortcuts`, `Sessions`, `Mic`, `NowPlaying` and art.
2. The host is authoritative for every mapping. The device reports raw `Input`
   (knobs and keys) and UI `Action`s (touches); the host applies them and replies
   with `Hud`, `Sessions`, `Mic`, `SetTab` as needed.
3. The host pings every 2 s. No traffic for 5 s on either side = disconnected;
   the device then shows "Waiting for PC" and falls back to no-app mode.
