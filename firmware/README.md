# Firmware

| Folder | Portable? | What |
| --- | --- | --- |
| `proto/` | yes | Protocol codec. `test_proto.c` checks it byte-for-byte against the Rust codec's vectors. |
| `app/` | yes | Model, protocol handling, long-press, link timeout, idle/ambient, no-app fallback hook |
| `ui/` | yes | LVGL 9.2 UI: 800×480, RGB565, Montserrat + two generated fonts |
| `sim/` | desktop only | SDL2 window + TCP link (port 7878) + keyboard knobs + `--shots` scripted capture |

## Porting to the CrowPanel Advanced 5" ESP32-P4

The platform layer only has to provide what `sim/main.c` provides. That means implementing
`dcc_app_port_t` and calling five functions:

```c
dcc_app_init(&port);                 // port.send = TinyUSB CDC write, port.now_ms = esp_timer
dcc_app_rx(buf, n);                  // from the CDC RX callback (pass to the LVGL task via a queue)
dcc_app_rotate(DCC_SRC_KNOB_L, d);   // PCNT delta / 4 (four quadrature edges per detent)
dcc_app_button(DCC_SRC_KEY2, down);  // debounced GPIO
dcc_app_tick();                      // every 10 ms, LVGL task
```

Still to write on the board:

1. **Display:** `esp_lcd` RGB panel (timings from Elecrow's P4 example), double framebuffer in PSRAM, GT911 touch.
2. **USB:** TinyUSB composite: CDC-ACM (product string `DeskCC`, so the host finds it) + HID consumer control.
   Request a free PID from Espressif's `usb-pids` repo.
3. **No-app mode:** implement `fallback_input` to send HID consumer keys (volume up/down, mute, play/pause).
4. **Inputs:** PCNT units for both encoders, GPIO + 10 ms debounce for the 5 switches.
5. **LED rings:** RMT driving 2 × 12 SK6812. Show the knob target's volume (from `Sessions`), orange when muted.
6. **Art:** the host sends raw RGB565 today. Switch to JPEG + the P4 hardware decoder if bandwidth matters.
