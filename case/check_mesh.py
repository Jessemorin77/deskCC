"""Mesh checks on the shell STL: watertight, one piece, all four base-screw pillars solid around their holes."""
import sys, numpy as np, trimesh
import deskcc_case as dc
m = trimesh.load(sys.argv[1] if len(sys.argv) > 1 else "deskcc_shell.stl")
ok = m.is_watertight and len(m.split(only_watertight=False)) == 1
print("watertight", m.is_watertight, "pieces", len(m.split(only_watertight=False)), "size", m.extents.round(1))
a = np.linspace(0, 2 * np.pi, 72, endpoint=False)
for bx in (-(dc.W / 2 - dc.WALL - 3.5), dc.W / 2 - dc.WALL - 3.5):
    for by in (dc.WALL + 3.5, dc.DEPTH - dc.WALL - 3.5):
        P = np.array([(bx + r * np.cos(t), by + r * np.sin(t), z) for r in (1.6, 2.4, 3.2) for t in a for z in (1, 4, 7)])
        H = np.array([(bx, by, z) for z in (0.5, 3, 6, 8)])
        full, hole = m.contains(P).mean(), m.contains(H).any()
        good = full > 0.99 and not hole; ok &= good
        print(f"pillar ({bx:.0f},{by:.0f}) solid {full:.0%} hole {'BLOCKED' if hole else 'open'} {'ok' if good else 'BAD'}")
sys.exit(0 if ok else 1)
