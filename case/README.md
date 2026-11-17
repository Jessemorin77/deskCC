# DeskCC case v0

The case is a wedge. The low front deck holds 2 knobs with LED rings and 3 MX keys. Behind the deck, the screen face tilts back at 62°. The board sits behind the screen face.

**Overall size:** 146 W × 117 D × 108 H mm.

The case is built around Elecrow's own 3D model of the CrowPanel P4 5". `check_fit.py` places that model inside the shell and checks for clashes. Current result: **0 collisions**.

| File | What |
|---|---|
| `deskcc_shell.stl/.step` | Top body: screen bezel, deck, side ports, screw bosses |
| `deskcc_base.stl/.step` | Bottom plate: 4× M3 screws, recesses for 10 mm rubber feet |
| `deskcc_knob.stl/.step` | Knob, print ×2. Fits a 6 mm D-shaft. |
| `deskcc_case.py` | Parametric source (build123d). Edit the numbers at the top. |

## Hardware

- **Board:** 4× M3×6 self-tapping screws through the board's corner holes into the 5.7 mm standoffs behind the bezel.
- **Base plate:** 4× M3×10 screws.
- **Encoders:** EC11 encoders mount from below. The M7 nut goes on top of the 2.5 mm deck.
- **LED rings:** the 12-LED ring sits in the pocket under each knob. Hold it with a dot of hot glue. Light shows through the 4 arc windows.
- **Switches:** MX switches snap into the 14 mm cutouts. The deck is thinned to a 1.5 mm plate around each cutout.

## Ports

Both USB-C ports exit the **left** side wall, as seen from the front:

- The lower port (J16) is native USB. This is the cable to the PC.
- The upper port (J1) is USB-UART, for flashing and logs.

The two pinholes on the right wall reach the BOOT and RST buttons.

## Check before printing

- **Screen orientation:** the board mounts in its native orientation. If the image turns out upside down, flip it in firmware.
- **Encoder shaft length:** the knob needs 11 mm of shaft above the nut. Measure your EC11s.

## Test prints (Nov 2026)
- `deskcc_faceplate.stl` — screen-face slice of the v1 shell (window, bevel, standoffs, USB slots, BOOT/RST holes). ~21 cm³, outside face down, no supports. 0 collisions with Elecrow's STEP.
- `deskcc_fit_controls.stl` — controls coupon v3 for the Bourns PEC11R-4220F-S0024: M7 hole (7.2) + 4 lug-relief slots, LED ring pocket. 44×44×4.5, no supports.
- Knob: Same Sky SAK-014 (20 × 17 mm, aluminum shell over PC+ABS core, press-fit D-shaft). Bore depth TBD by caliper; shaft stands 15.5 mm above the 4.5 mm deck.
