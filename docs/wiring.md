# Prototype wiring: CrowPanel Advanced 5" ESP32-P4

The 5" board has **no 40-pin GPIO header**. Free pins come from three places: the empty wireless-module socket (J9/J11), the I²C port (J13), and the UART port. These are taken from Elecrow's schematic and their `readme.md` driver guide.

| Signal | P4 GPIO | Where | Pin |
|---|---|---|---|
| Left encoder A | IO26 | J9 (wireless socket, 2.54 mm) | 2 |
| Left encoder B | IO29 | J11 | 5 |
| Right encoder A | IO30 | J11 | 6 |
| Right encoder B | IO47 | J9 | 3 |
| LED ring data (both rings chained) | IO48 | J9 | 4 |
| 3V3 / GND / 5V | — | J9 | 5 / 6 / 7 |
| I²C SCL / SDA / 3V3 / GND | IO46 / IO45 | J13 (HY2.0 4-pin, use the included Crowtail→DuPont cable) | 1 / 2 / 3 / 4 |

**Buttons:** there are 5 in total, the 2 encoder pushes plus keys 1–3. They go on a **PCF8574 I²C expander** on J13 (address 0x20–0x27, which doesn't clash with the touch controller or STC8). Each button wires from an expander pin to GND, using the expander's built-in pull-ups. Firmware polls the expander every 10 ms.

**Encoder C (common) pins** go to GND. The encoder A/B inputs use the internal pull-ups.

**LED rings:**
- Power: 5V and GND from the USB-C supply side (J9 pin 7 for testing at low brightness).
- Data: 3.3 V data from IO48. Add a ~330 Ω series resistor on DIN.

**Notes:**
- **SW1** (slide switch on the board edge) selects where IO47/IO48 go. It must be on the **SPI** side for the J9 socket pins. Firmware logs what the STC8 reads on boot.
- IO47/IO48 pass through the board's SGM3005 UART/SPI switch. Firmware must select the socket/SPI path.
- Fallback if that's a problem: IO27/IO28 on J10 (level-shifted).
- 3.3 V logic only on every signal pin.
