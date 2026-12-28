"""Key-well coupon: 3 sunk MX keys, solid block, right side up, no supports. Checks the look and the cap clearance."""
import sys
from build123d import *
import deskcc_case as dc
L, D, r = dc.KEY_WELL
T = dc.KEY_SINK + dc.KEY_PLATE_T
m = 4.0
c = extrude(RectangleRounded(L + 2 * m, D + 2 * m, 2.5), amount=T)
c = chamfer(c.faces().sort_by(Axis.Z)[-1].edges(), 0.8)
c -= Pos(0, 0, dc.KEY_PLATE_T) * extrude(RectangleRounded(L, D, r), amount=T)
for i in (-1, 0, 1):
    c -= Pos(i * dc.KEY_PITCH, 0, 0) * Box(14, 14, 10)
if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    export_stl(c, f"{out}/deskcc_fit_keys.stl", tolerance=0.02, angular_tolerance=0.15)
    bb = c.bounding_box().size
    print("keys", round(c.volume / 1000, 1), "cm3", round(bb.X, 1), round(bb.Y, 1), round(bb.Z, 1), "solids", len(c.solids()))
