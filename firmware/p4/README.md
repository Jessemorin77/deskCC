# DeskCC firmware: CrowPanel Advanced 5" ESP32-P4

This is the same UI, app logic and protocol as the simulator. The only new code is the hardware layer in `main/`:

| File | What |
|---|---|
| `display.c` | 800×480 RGB panel (Elecrow's timings), LVGL double framebuffer in PSRAM, GT911 touch |
| `board_i2c.c` | Shared I²C bus and STC8 helper chip (backlight, SW1 position) |
| `inputs.c` | 2 encoders on PCNT, 5 buttons via PCF8574 |
| `leds.c` | 2× 12-LED WS2812 rings on RMT. They show each knob's volume (orange = muted, breathing = no PC). |
| `link_uart.c` | PC link v0: UART0 → on-board CH340 ("USB1" port), 2 Mbaud |
| `board.h` | Pin map and tweak switches: knob direction, touch flip, color byte order |

All 13 source files compile cleanly against ESP-IDF v5.5.6 headers with IDF's full warning set.

## Update a board without ESP-IDF (Windows)

Download **DeskCC-board-update** from a "Board firmware" run on the Actions tab, unzip it, plug the board in and double-click **Update DeskCC board.bat**.

## Build and flash (Windows)

Use ESP-IDF **v5.5.2 or newer** in the 5.5 line (v5.5.6 is what we test). Older ones ignore the 200 MHz PSRAM setting and run it at 20 MHz.

1. Install **ESP-IDF v5.5.x** with Espressif's Windows installer (esp-idf-tools-setup). Then open **"ESP-IDF 5.5 PowerShell"**.
2. If `firmware/third_party/lvgl` isn't there yet, get LVGL:
   `git clone --depth 1 --branch v9.2.2 https://github.com/lvgl/lvgl.git firmware/third_party/lvgl`
3. Build and flash:
   ```
   cd firmware\p4
   idf.py set-target esp32p4
   idf.py build
   idf.py -p COM5 flash        # use the COM port of the board's USB1 (CH340) port
   ```
4. Run the host app. `link = "auto"` finds the CH340 port, or set `serial:COM5`.

## First power-on checklist

- [ ] **SW1** (slide switch on the board edge) is set to the **SPI** side. Otherwise IO47/IO48 don't reach the J9 socket.
- [ ] Image upright and colors right. If red and blue look swapped or noisy, set `LCD_SWAP_BYTES 1`.
- [ ] Touch lands where you tap. If not, flip `TOUCH_MIRROR_X/Y` or `TOUCH_SWAP_XY`.
- [ ] Knobs turn the right way and move one step per click. If not, flip `ENC_*_REVERSE` or change `ENC_EDGES_PER_DETENT` to 2.
- [ ] LED rings: start powered from the USB-C supply. Brightness is capped by `LED_MAX_BRIGHT`.

## Next steps

- **Native USB (J16):** TinyUSB CDC + HID with product string "DeskCC", for the single-cable product and no-app media keys.
- **JPEG album art** using the P4's hardware decoder.
