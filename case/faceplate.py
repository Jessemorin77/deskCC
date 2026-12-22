"""Screen faceplate test: just the screen-face slice of the v1 shell (window, bevel, board standoffs,
USB-C slots, BOOT/RST holes). Tests board fit without printing the whole case.
Printed outside-face down, no supports."""
import sys
from build123d import *
import deskcc_case as dc

DEPTH_BEHIND = 15.0     # how far behind the face to keep (covers standoffs + USB slots at ~-10.9)

def build():
    shell = dc.build_shell()
    slab = dc.FACE.location * Pos(0, 0.6 + (dc.FACE_LEN + 6) / 2, -DEPTH_BEHIND / 2) * \
        Box(dc.W + 10, dc.FACE_LEN + 6, DEPTH_BEHIND)   # top of slab = outer face plane
    plate = shell & slab
    # lay flat: face plane -> XY, outside face down on the bed
    flat = plate.moved(dc.FACE.location.inverse())
    flat = Rot(180, 0, 0) * flat
    bb = flat.bounding_box()
    return Pos(-bb.center().X, -bb.center().Y, -bb.min.Z) * flat, plate


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    flat, plate = build()
    export_stl(flat, f"{out}/deskcc_faceplate.stl", tolerance=0.02, angular_tolerance=0.15)
    bb = flat.bounding_box()
    print("faceplate", round(flat.volume / 1000, 1), "cm3", "size", round(bb.size.X, 1), round(bb.size.Y, 1), round(bb.size.Z, 1))
    # quick test strip: only the USB edge (both slots + the two USB-side posts)
    strip = flat & (Pos(-dc.W / 2 + 10.5 - 5, 0, 0) * Box(31, 200, 100))
    export_stl(strip, f"{out}/deskcc_usb_strip.stl", tolerance=0.02, angular_tolerance=0.15)
    bb = strip.bounding_box()
    print("usb strip", round(strip.volume / 1000, 1), "cm3", "size", round(bb.size.X, 1), round(bb.size.Y, 1), round(bb.size.Z, 1), "solids", len(strip.solids()))
    if len(sys.argv) > 2:   # board collision check against the slice
        board = import_step(sys.argv[2])
        keep = [s for s in board.solids() if s.bounding_box().max.Y <= 85]
        board = Compound(keep).moved(dc.board_location())
        def vol(s):
            try:
                r = s & plate
                return r.volume if r is not None else 0
            except Exception:
                return 0
        hits = sum(1 for s in board.solids() if vol(s) > 0.05)
        print("board collisions:", hits)
