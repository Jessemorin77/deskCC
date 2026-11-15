"""Minimal re-test of only the features changed in fit v1: encoder + tab pocket, LED ring pocket, USB-C slot.
Print text-side down, no supports."""
import sys
from build123d import *
import deskcc_case as dc

T = dc.WALL
plate = Pos(0, 4, -T / 2) * Box(42, 58, T)
plate -= dc.encoder_cut()
plate -= dc.ring_pocket()
plate -= Pos(0, 26, 0) * dc.usb_slot(10)

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    export_stl(plate, f"{out}/deskcc_fit_mini.stl", tolerance=0.02, angular_tolerance=0.15)
    print("mini", round(plate.volume / 1000, 2), "cm3")
