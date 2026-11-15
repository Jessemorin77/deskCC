"""Place Elecrow's board STEP inside the shell and report collisions."""
import sys
from build123d import *
import deskcc_case as dc

STEP = sys.argv[1]
board = import_step(STEP)
keep = []
for s in board.solids():
    b = s.bounding_box()
    if b.max.Y > 85:          # camera module (we ordered "Without Camera")
        continue
    keep.append(s)
board = Compound(keep).moved(dc.board_location())
shell = dc.build_shell()

bb = board.bounding_box()
print("board placed bbox", [round(v, 1) for v in (bb.min.X, bb.min.Y, bb.min.Z, bb.max.X, bb.max.Y, bb.max.Z)])
hits = 0
for s in board.solids():
    try:
        v = (s & shell).volume
    except Exception:
        v = 0
    if v > 0.05:
        hits += 1
        b = s.bounding_box()
        print(f"  COLLISION {v:.2f} mm3 at ~({b.center().X:.1f},{b.center().Y:.1f},{b.center().Z:.1f}) size {b.size.X:.1f}x{b.size.Y:.1f}x{b.size.Z:.1f}")
print("collisions:", hits)
export_stl(board, "out/board_placed.stl", tolerance=0.1, angular_tolerance=0.3)

# DuPont wires on the J9/J11 socket (prototype wiring): header + plug + bend ~ 20 mm behind the PCB
wires = Pos(108, 67.5, 10) * Box(26, 20, 20)        # board coords: x 95..121, y 57.5..77.5, z 0..20
wires = wires.moved(dc.board_location())
print("wire-clearance overlap mm3:", round((wires & shell).volume, 2))
