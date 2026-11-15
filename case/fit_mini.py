"""Minimal re-test of the knob area with measured parts: 4.5 mm deck, full-depth ring pocket, encoder tab.
Print text-side down, no supports."""
import sys
from build123d import *
import deskcc_case as dc

T = dc.DECK_T
plate = Pos(0, 0, -T / 2) * Box(44, 44, T)
plate -= dc.encoder_cut()
plate -= dc.ring_pocket()

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    export_stl(plate, f"{out}/deskcc_fit_mini.stl", tolerance=0.02, angular_tolerance=0.15)
    print("mini", round(plate.volume / 1000, 2), "cm3")
