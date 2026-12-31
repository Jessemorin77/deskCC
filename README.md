# DeskCC: desk command center

A 5" touchscreen with two knobs and three keys that controls game, Discord and music volume, shows
PC stats and now-playing, and **never steals focus from a fullscreen game**. The device is a USB
peripheral, not a monitor.

This repo holds all the software. The hardware isn't needed yet: a desktop **simulator** runs the
real device UI and speaks the exact protocol the USB device will, so everything can be built and
tested first.

```
docs/protocol.md        wire protocol (framing, every message)
host/proto              Rust: protocol codec                      (9 tests)
host/core               Rust: engine, profiles, backends          (6 tests incl. end-to-end)
  src/windows.rs          Core Audio, media session (Spotify), foreground app
  src/mock.rs             simulated audio/media/stats for testing anywhere
host/headless           Rust: console host (no UI), for testing
host/app                Tauri v2 tray app + React settings window
firmware/proto          C: protocol codec for the device         (tested against Rust vectors)
firmware/app            C: device logic (model, inputs, timeouts, no-app mode)
firmware/ui             C: LVGL 9 UI (Home, Volumes, System, Music, Deck, HUD, ambient)
firmware/sim            desktop simulator (SDL2) + scripted screenshot run
```

## Try it on Windows (prebuilt)

Unzip `DeskCC-windows-test.zip`, then:

1. `1-demo-mock.bat` starts the simulator and a host with **fake** data. Nothing on your PC is touched.
2. `2-real-pc.bat` starts the simulator and the host with your **real** audio, Spotify and stats.
3. `DeskCC.exe` is the tray app. Right-click the tray icon, open **Settings**, and set
   **Device link** to *Simulator on this PC*.

Windows will warn that the files are unsigned: click **More info**, then **Run anyway**.

### Simulator controls

| Input | Simulator key |
| --- | --- |
| Left knob turn / push | `Q` / `W`, `A` |
| Right knob turn / push | `O` / `P` (or mouse wheel), `L` |
| Keys 1, 2, 3 (hold = long press) | `1`, `2`, `3` |
| Touchscreen | mouse |
| Toggle ambient mode | `Z` |

### The focus-safety test (do this before buying hardware)

Clicking the simulator window on your gaming PC steals focus (it's a normal window), so test focus
safety with the simulator on a **second computer** (your laptop):

1. On the laptop run `deskcc-sim.exe --bind 0.0.0.0`. On Linux/macOS, build it, see below.
2. On the gaming PC, set the device link to `tcp:<laptop-ip>:7878` (Settings, then *Custom...*).
3. Launch CS2 or Siege in exclusive fullscreen. Use the laptop to turn knobs, mute the mic and skip
   tracks. The game must never minimize or lose focus.

## Build from source

Needs: Rust (stable), Node 20+, CMake, and SDL2 for the simulator.

```bash
# tests
cargo test                                    # protocol + engine (incl. end-to-end)
gcc -std=c11 -O2 -o /tmp/t firmware/proto/*.c && /tmp/t firmware/proto/vectors

# simulator (Linux/macOS/WSL; Windows: cross-compile, see firmware/sim/mingw-toolchain.cmake)
git clone --depth 1 --branch v9.2.2 https://github.com/lvgl/lvgl.git firmware/third_party/lvgl
cmake -S firmware/sim -B firmware/sim/build && cmake --build firmware/sim/build -j
./firmware/sim/build/deskcc-sim

# host engine in a console
cargo run -p deskcc-headless -- --link tcp:127.0.0.1:7878 --mock

# tray app (on Windows: install the Tauri prerequisites first, https://tauri.app/start/prerequisites/)
cd host/app && npm install && npm run tauri dev       # or: npm run tauri build -> installer
```

Scripted end-to-end run with screenshots (Linux):

```bash
./firmware/sim/build/deskcc-sim --headless --shots /tmp/shots &
cargo run -p deskcc-headless -- --link tcp:127.0.0.1:7878 --mock
```

## Configuration

`%APPDATA%\DeskCC\config.toml` (created on first run, edited by the Settings window):

- `link`: `auto` (USB device), `tcp:HOST:PORT` (simulator), or `serial:COM5`
- `profiles`: knob targets (`game_or_master`, `master`, `mic`, `app:Discord.exe`) and key bindings
  (`tab:cycle`, `mic_toggle`, `media:toggle|next|prev`, `mute_target`, `shortcut:N`, `none`).
  A profile activates when one of its `match_exe` programs is in the foreground.
- `shortcuts`: label, icon, what to open, and whether it steals focus

## What's deliberately not here yet

- **OBS:** needs OBS 28 or newer with Tools > WebSocket Server Settings > Enable WebSocket server.
- **ESP32-P4 port:** the UI and app code are portable. Still to write when the board arrives:
  display driver, TinyUSB CDC + HID, encoders (PCNT), LED rings (RMT). See `firmware/README.md`.
- **GPU stats:** shown as "no data" until an NVIDIA/AMD backend is added.
