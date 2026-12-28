"""Render preview images of the DeskCC case v0 with a small numpy z-buffer rasterizer."""
import sys, numpy as np, trimesh
from PIL import Image
from build123d import *
import deskcc_case as dc

def mesh_of(part, tol=0.12):
    export_stl(part, "/tmp/_p.stl", tolerance=tol, angular_tolerance=0.3)
    return trimesh.load("/tmp/_p.stl")

SHELL = (0.80, 0.81, 0.83)
HALF = Pos(-45, 60, 50) * Box(110, 160, 140)   # keeps x < 10 for the section view
def scene(with_board=None):
    sh, ba = dc.build_shell(), dc.build_base()
    if with_board:
        sh, ba = sh & HALF, ba & HALF
    parts = [(mesh_of(sh), SHELL, 0.25), (mesh_of(ba), (0.25, 0.25, 0.27), 0.2)]
    wx = dc.BOARD_W / 2 - dc.DISP_CENTER[0]; wy = dc.BOARD_Y0 + dc.DISP_CENTER[1]
    F = dc.FACE.location
    parts.append((mesh_of(F * Pos(wx, wy, -dc.WALL - 0.3) * Box(dc.WINDOW[0] + 4, dc.WINDOW[1] + 4, 0.6)), (0.04, 0.06, 0.10), 0.6))
    # mock UI so the screen reads as "on"
    for (ox, oy, w, h, c) in [(-27, 12, 50, 30, (0.18, 0.50, 0.95)), (27, 12, 50, 30, (0.95, 0.45, 0.15)),
                              (0, -18, 104, 22, (0.15, 0.75, 0.45))]:
        parts.append((mesh_of(F * Pos(wx + ox, wy + oy, -dc.WALL + 0.05) * Box(w, h, 0.2)), c, 0.0))
    knob = Cylinder(10.0, 17.0, align=(Align.CENTER, Align.CENTER, Align.MIN))   # the aluminium knobs
    for sx in (-dc.KNOB_X, dc.KNOB_X):
        at = dc.DECK.location * Pos(sx, dc.CTRL_S, 0)
        gr = getattr(dc, "GLOW_R", (14.0, 16.2))
        if getattr(dc, 'LED_RING', True):
            parts.append((mesh_of(at * Pos(0, 0, -0.6) * (Cylinder(gr[1], 1.0) - Cylinder(gr[0], 1.0))), (0.15, 0.85, 0.95), 0.0))
        parts.append((mesh_of(at * Pos(0, 0, 2.8) * knob), (0.13, 0.13, 0.15), 0.6))
    for i in (-1, 0, 1):
        at = dc.DECK.location * Pos(i * dc.KEY_PITCH, dc.CTRL_S, 0)
        k = -dc.KEY_SINK
        parts.append((mesh_of(at * Pos(0, 0, k + 3.0) * Box(15.6, 15.6, 6.0)), (0.88, 0.90, 0.93), 0.2))
        parts.append((mesh_of(at * Pos(0, 0, k + 5.6) * extrude(Rectangle(18, 18), amount=8.5, taper=9)), (0.16, 0.16, 0.18), 0.4))
    if with_board:
        brd = import_step(with_board)
        keep = [x for x in brd.solids() if x.bounding_box().max.Y <= 85]
        brd = Compound(keep).moved(dc.board_location())
        cut = [x & HALF for x in brd.solids() if x.bounding_box().min.X < 10]
        cut = [x for x in cut if x.volume > 0.01]
        parts.append((mesh_of(Compound(cut), 0.2), (0.10, 0.50, 0.28), 0.3))
    return parts

def look_at(eye, target, up=(0, 0, 1)):
    f = np.array(target, float) - eye; f /= np.linalg.norm(f)
    r = np.cross(f, up); r /= np.linalg.norm(r); u = np.cross(r, f)
    return np.stack([r, u, -f])

def render(parts, eye, target, size=(900, 700), fov=28, cut_x=None):
    W, H = size
    R = look_at(np.array(eye, float), target)
    zbuf = np.full((H, W), np.inf); img = np.zeros((H, W, 3)); img[:] = (0.07, 0.07, 0.08)
    fpx = (H / 2) / np.tan(np.radians(fov / 2))
    L = np.array([-0.35, -0.6, 0.75]); L /= np.linalg.norm(L)
    for m, col, spec in parts:
        V = m.vertices; Fc = m.faces; N = m.face_normals
        if cut_x is not None:  # section view: drop triangles with x > cut
            keep = V[Fc].mean(axis=1)[:, 0] < cut_x; Fc = Fc[keep]; N = N[keep]
        cam = (V - eye) @ R.T
        z = -cam[:, 2]
        px = W / 2 + fpx * cam[:, 0] / z; py = H / 2 - fpx * cam[:, 1] / z
        vdir = eye - V[Fc].mean(axis=1); vdir /= np.linalg.norm(vdir, axis=1)[:, None]
        Nf = np.where(((N * vdir).sum(1) < 0)[:, None], -N, N)
        diff = np.clip(Nf @ L, 0, 1)
        h = (L[None, :] + vdir); h /= np.linalg.norm(h, axis=1)[:, None]
        sp = np.clip((Nf * h).sum(1), 0, 1) ** 40 * spec
        shade = 0.30 + 0.75 * diff
        cols = np.clip(np.outer(shade, col) + sp[:, None], 0, 1)
        for t in range(len(Fc)):
            a, b, c = Fc[t]
            xs = np.array([px[a], px[b], px[c]]); ys = np.array([py[a], py[b], py[c]]); zs = np.array([z[a], z[b], z[c]])
            x0, x1 = int(max(xs.min(), 0)), int(min(xs.max() + 1, W)); y0, y1 = int(max(ys.min(), 0)), int(min(ys.max() + 1, H))
            if x0 >= x1 or y0 >= y1: continue
            gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
            d = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
            if abs(d) < 1e-9: continue
            w0 = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / d
            w1 = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / d
            w2 = 1 - w0 - w1
            inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            if not inside.any(): continue
            zz = w0 * zs[0] + w1 * zs[1] + w2 * zs[2]
            sub = zbuf[y0:y1, x0:x1]
            upd = inside & (zz < sub)
            sub[upd] = zz[upd]
            img[y0:y1, x0:x1][upd] = cols[t]
    # silhouette / crease outlines from depth discontinuities
    zb = np.where(np.isinf(zbuf), 1e4, zbuf)
    edge = (np.abs(np.diff(zb, axis=0, prepend=zb[:1])) > 2.5) | (np.abs(np.diff(zb, axis=1, prepend=zb[:, :1])) > 2.5)
    img[edge] *= 0.35
    return Image.fromarray((img * 255).astype(np.uint8))

if __name__ == "__main__":
    board = sys.argv[1] if len(sys.argv) > 1 else None
    parts = scene()
    tgt = (0, 55, 45)
    views = [render(parts, (-230, -260, 210), tgt), render(parts, (0, -330, 120), tgt),
             render(parts, (330, 55, 60), tgt)]
    if board:
        views.append(render(scene(board), (330, 40, 90), tgt))
    W = sum(v.width for v in views[:2]); sheet = Image.new("RGB", (900 * 2, 700 * 2), (18, 18, 20))
    for i, v in enumerate(views):
        sheet.paste(v, ((i % 2) * 900, (i // 2) * 700))
    sheet.save("out/deskcc_case_v0_preview.png")
    views[0].save("out/deskcc_case_v0_hero.png")
    print("ok")
