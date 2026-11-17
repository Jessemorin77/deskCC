"""Controls coupon v3: Bourns PEC11R encoder (M7 hole + 4 lug slots) (no LED ring in v1), 4.5 mm deck.
Print text-side down, no supports."""
import sys
from build123d import *
import deskcc_case as dc

T = dc.DECK_T
plate = Pos(0, 0, -T / 2) * Box(44, 44, T)
plate -= dc.encoder_cut()
if dc.LED_RING:
    plate -= dc.ring_pocket()

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    export_stl(plate, f"{out}/deskcc_fit_controls.stl", tolerance=0.02, angular_tolerance=0.15)
    print("mini", round(plate.volume / 1000, 2), "cm3")
