"""Fit checks for the v2 case: board, assembly path, screws, printability."""
import sys, math, numpy as np, trimesh
from build123d import *
import deskcc_case as dc, deskcc_v2 as v
body, bez, deck, base = v.build_body(), v.build_bezel(), v.build_deck(), v.build_base()
vol = lambda r: round(r.volume, 2) if r else 0.0
P = dict(body=body, bezel=bez, deck=deck, base=base)
n = list(P)
print("overlaps:", {f"{a}/{b}": vol(P[a] & P[b]) for i, a in enumerate(n) for b in n[i + 1:]})
if len(sys.argv) > 1:
    brd = import_step(sys.argv[1])
    sol = [s for s in brd.solids() if s.bounding_box().max.Y <= 85]
    L = dc.board_location()
    for nm, q in P.items():
        h = [(vol(s.moved(L) & q), [round(c, 1) for c in s.bounding_box().center()]) for s in sol]
        print("board vs", nm, [x for x in h if x[0] > .05])
    wires = (Pos(108, 67.5, 10) * Box(26, 20, 20)).moved(L)
    print("wire space overlap", vol(wires & body), vol(wires & base))
    big = [s.moved(L) for s in sol if s.volume > 1000] + [Box(1, 1, 1).moved(Location((0, 0, -500)))]
    # assembly: bezel + board tip in with the bottom out, hooks go behind the top lip, then swing closed
    pv = (v.FACE.location * Pos(0, v.FACE_LEN, -v.BEZEL_T)).position
    fz = v.FACE.z_dir
    for ang, out in ((25, 30), (25, 12), (25, 6), (25, 3), (25, 1), (25, 0.3), (20, 0.2), (15, 0.1), (10, 0), (6, 0), (3, 0), (1, 0), (0, 0)):
        t = Pos(*(fz * out)) * Pos(*pv) * Rot(-ang, 0, 0) * Pos(*(pv * -1))
        print("  tilt", ang, "out", out, "bezel hits:", vol(t * bez & body), "board hits:",
              round(sum(vol(t * s & body) for s in big), 2), "bottom edge z", round((t * bez).bounding_box().min.Z, 1))
    print("pull straight out 1 mm with hooks engaged ->", vol(Pos(*(fz * 1.0)) * bez & body), "mm3 blocking (want > 0)")
# every base screw must have solid plastic right against the base around it
for sx in (-1, 1):
    for y in (v.BASE_SCREW_Y, v.DEPTH - 6.4):
        x = sx * (v.SCREW_X if y < 50 else v.W / 2 - v.WALL - 3.8)
        ring = Pos(x, y, v.SEAT + 0.15) * (Cylinder(2.8, 0.2) - Cylinder(1.5, 0.2))
        print(f"base screw ({x:.0f},{y:.0f}) seat backed {vol(ring & body) / ring.volume:.0%}")
# switches, encoders, hardware under the deck
c = v.DECK.location * Pos(0, dc.CTRL_S, 0)
for i in (-1, 0, 1):
    sw = c * Pos(i * dc.KEY_PITCH, 0, -dc.KEY_SINK - 4.15) * Box(13.9, 13.9, 8.3)
    print("switch", i, {k: vol(sw & q) for k, q in P.items()}, "lowest z", round(sw.bounding_box().min.Z, 1))
for sx in (-1, 1):
    en = c * Pos(sx * dc.KNOB_X, 0, -v.DECK_T - 5.05) * Box(14, 15, 10)
    print("encoder", {k: vol(en & q) for k, q in P.items()}, "lowest z", round(en.bounding_box().min.Z, 1))
    hd = v.FACE.location * Pos(sx * v.TAB_X, v.TAB_SCREW_Y, 1.5) * Cylinder(2.9, 3)
    print("tab screw head hits deck:", vol(hd & deck), "encoder:", vol(hd & en))
for k in n:
    m = trimesh.load(f"{sys.argv[2] if len(sys.argv) > 2 else 'out'}/deskcc_v2_{k}.stl")
    nz, z, A = m.face_normals[:, 2], m.triangles_center[:, 2], m.area_faces
    print(k, "watertight", m.is_watertight, "pieces", len(m.split(only_watertight=False)), "size", m.extents.round(1),
          "grams~", round(m.volume / 1000 * 1.3), "bed cm2", round(A[(nz < -.99) & (z < .05)].sum() / 100, 1),
          "overhang<32deg cm2", round(A[(nz < -math.cos(math.radians(32))) & (z > .1)].sum() / 100, 1))
