"""Fit-test coupon: a flat slice of the case v0 deck with the same features.
Print it TOP-FACE-DOWN (the side with the text on the bed) - no supports needed."""
import sys
from build123d import *
import deskcc_case as dc

T = dc.WALL
plate = Pos(0, 0, -T / 2) * Box(100, 46, T)
top = Pos(0, 0, 0)

# encoder + LED ring (same as deck)
k = Pos(-25, 0, 0)
plate -= k * Cylinder(dc.ENC_HOLE_D / 2, 10)
plate -= k * Pos(0, 0, -T + 0.65) * (Cylinder(dc.RING_OD / 2 + 0.6, 1.3) - Cylinder(dc.RING_ID / 2 - 0.3, 1.3))
ring = Cylinder(16.4, 6) - Cylinder(13.8, 6)
for a in (45, 135, 225, 315):
    ring -= Rot(0, 0, a) * Pos(15, 0, 0) * Box(5, 2.5, 8)
plate -= k * ring

# MX switch cutout + thinned plate
s = Pos(14, 6, 0)
plate -= s * Box(14.0, 14.0, 10)
plate -= s * Pos(0, 0, -T + 0.5) * Box(16.0, 16.0, 1.0)

# board standoff with M3 pilot (on the underside)
m = Pos(40, 12, 0)
plate += m * Pos(0, 0, -T - dc.DISP_T / 2 + 0.01) * Cylinder(3.0, dc.DISP_T)
plate -= m * Pos(0, 0, -T - dc.DISP_T / 2 - 0.5) * Cylinder(1.25, dc.DISP_T)

# USB-C opening + overmold recess (as in the side wall)
u = Pos(30, -14, 0)
plate -= u * Box(9.0, 4.0, 10)
plate -= u * Pos(0, 0, -0.5 + 0.01) * Box(13.0, 7.5, 1.0)

# label
plate -= Pos(2, -19.5, -0.4) * extrude(Text("DeskCC fit v0", font_size=4), amount=0.5)

if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    export_stl(plate, f"{out}/deskcc_fit_test.stl", tolerance=0.02, angular_tolerance=0.15)
    export_step(plate, f"{out}/deskcc_fit_test.step")
    bb = plate.bounding_box()
    print("fit test", round(bb.size.X, 1), round(bb.size.Y, 1), round(bb.size.Z, 1), "vol cm3", round(plate.volume / 1000, 1))
