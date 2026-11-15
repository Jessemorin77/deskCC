"""DeskCC look-and-feel concepts (massing models, production dimensions: own PCB, no wires).
Renders a comparison sheet. Not print files."""
import math, sys
from build123d import *
from PIL import Image, ImageDraw
sys.argv = ["x"]
import deskcc_case as dc
import render as r

GLASS, UI = (0.03, 0.05, 0.09), [(0.18, 0.50, 0.95), (0.95, 0.45, 0.15), (0.15, 0.75, 0.45)]
GLOW, KNOB, CAP, SW = (0.15, 0.85, 0.95), (0.13, 0.13, 0.15), (0.20, 0.20, 0.22), (0.15, 0.25, 0.60)


def tilt_plane(origin, ang_deg):
    a = math.radians(ang_deg)
    return Plane(origin=origin, x_dir=(1, 0, 0), z_dir=(0, -math.sin(a), math.cos(a)))


def screen(parts, pl, cx, cy, w=110, h=67):
    L = pl.location
    parts.append((r.mesh_of(L * Pos(cx, cy, -0.4) * Box(w + 4, h + 4, 0.6)), GLASS, 0.6))
    for (ox, oy, tw, th), c in zip([(-27, 12, 50, 30), (27, 12, 50, 30), (0, -18, 104, 22)], UI):
        parts.append((r.mesh_of(L * Pos(cx + ox * w / 110, cy + oy * h / 67, -0.05) * Box(tw * w / 110, th * h / 67, 0.2)), c, 0.0))


def knob(parts, pl, x, y, halo=True):
    L = pl.location * Pos(x, y, 0)
    if halo:
        parts.append((r.mesh_of(L * Pos(0, 0, -0.4) * (Cylinder(16.6, 0.8) - Cylinder(13.0, 0.8))), GLOW, 0.0))
    parts.append((r.mesh_of(L * Pos(0, 0, 1.0) * Cylinder(7.05, 16.7, align=(Align.CENTER, Align.CENTER, Align.MIN))), KNOB, 0.6))


def key(parts, pl, x, y):
    L = pl.location * Pos(x, y, 0)
    parts.append((r.mesh_of(L * Pos(0, 0, 3.3) * Box(15.6, 15.6, 6.6)), SW, 0.2))
    parts.append((r.mesh_of(L * Pos(0, 0, 6.6) * extrude(Rectangle(18, 18), amount=7.5, taper=8)), CAP, 0.4))


def controls(parts, pl, cy, kx=46.0):
    for sx in (-kx, kx):
        knob(parts, pl, sx, cy)
    for i in (-1, 0, 1):
        key(parts, pl, i * 19.05, cy)


# ---------------- A: MONOLITH (slim slab + machined stand) ----------------
def monolith():
    parts = []
    ang, Wd, H, T = 66.0, 136.0, 128.0, 15.0
    a = math.radians(ang)
    lift = T * math.cos(a) + 2.0
    pl = tilt_plane((0, 6, lift), ang)
    slab = pl.location * Pos(0, H / 2, -T / 2) * Box(Wd, H, T)
    slab = chamfer(slab.edges(), length=1.6)
    # stand: a solid wedge behind the slab, inset from the edges (reads as a separate machined foot)
    back_y0 = 6 + T * math.sin(a)
    stand = extrude(Plane.YZ * Polygon((back_y0 - 2, 0), (back_y0 + 42, 0), (46, 56), (41, 58), align=None),
                    amount=44, both=True)
    stand = chamfer(stand.edges().filter_by(Axis.X), length=2.0)
    foot = Pos(0, 4 + 18, 1.0) * Box(Wd - 10, 40, 2.0)
    body = slab + stand
    parts += [(r.mesh_of(body), (0.12, 0.12, 0.14), 0.35), (r.mesh_of(foot), (0.08, 0.08, 0.09), 0.1)]
    screen(parts, pl, 0, 82)
    controls(parts, pl, 22, kx=48)
    # thin light line along the bottom edge of the slab
    parts.append((r.mesh_of(pl.location * Pos(0, 3.0, 0.02) * Box(Wd - 20, 0.8, 0.1)), GLOW, 0.0))
    return parts, "A  MONOLITH", ["Slim 15 mm slab on a machined foot,", "everything on one tilted face.", "Premium tablet / Stream Deck+ rival look.",
                                  "~136 x 75 x 120 mm"]


# ---------------- B: VISOR (cockpit wedge with a brow over the screen) ----------------
def visor():
    parts = []
    prof = Plane.YZ * Polygon(*dc.PTS, align=None)
    body = extrude(prof, amount=dc.W / 2, both=True)
    # taper the sides in plan: full width at the front, narrower at the back
    taper = extrude(Polygon((-dc.W / 2, -1), (dc.W / 2, -1), (dc.W / 2 - 12, dc.DEPTH + 30), (-dc.W / 2 + 12, dc.DEPTH + 30), align=None),
                    amount=150)
    body = body & taper
    # brow / visor: a sharp wedge over the top of the screen
    D = dc.PTS[3]; E = dc.PTS[4]
    f = math.radians(dc.FACE_ANG)
    P1 = (D[0] - 5 * math.cos(f), D[1] - 5 * math.sin(f))          # just above the screen on the face
    tip = (D[0] - 16, D[1] + 3)                                        # sharp leading edge of the brow
    P3 = (E[0] + 3, E[1] + 9)                                          # brow top rises toward the back
    brow = extrude(Plane.YZ * Polygon(P1, tip, P3, E, align=None), amount=dc.W / 2 - 3, both=True)
    body = body + brow
    try:
        body = chamfer(body.edges(), length=1.2)
    except Exception:
        pass
    # accent: glowing slit along the deck front edge
    parts.append((r.mesh_of(body), (0.10, 0.10, 0.12), 0.4))
    parts.append((r.mesh_of(Pos(0, 0.3, dc.FRONT_H - 3) * Box(dc.W - 16, 0.8, 1.0)), (1.0, 0.25, 0.25), 0.0))
    wx = dc.BOARD_W / 2 - dc.DISP_CENTER[0]; wy = dc.BOARD_Y0 + dc.DISP_CENTER[1]
    screen(parts, dc.FACE, wx, wy)
    controls(parts, dc.DECK, dc.CTRL_S, kx=dc.KNOB_X)
    return parts, "B  VISOR", ["Fighter-cockpit wedge: brow shades the", "screen, sides taper back, red accent slit.",
                               "Most 'gamer'; uses the current layout.", "~141 x 110 x 104 mm"]


# ---------------- C: FLOAT (screen pod hovering over a control base) ----------------
def floater():
    parts = []
    base_h = 14.0
    base = Pos(0, 38, base_h / 2) * Box(140, 76, base_h)
    base = chamfer(base.edges(), length=2.5)
    ang = 68.0
    a = math.radians(ang)
    pod_T, pod_H = 11.0, 92.0
    pl = tilt_plane((0, 66, 34), ang)
    pod = pl.location * Pos(0, pod_H / 2, -pod_T / 2) * Box(136, pod_H, pod_T)
    pod = chamfer(pod.edges(), length=1.6)
    # slim neck blade from the base to the back of the pod
    neck = extrude(Plane.YZ * Polygon((64, base_h - 1), (75, base_h - 1), (88, 46), (80, 46), align=None), amount=18, both=True)
    parts += [(r.mesh_of(base), (0.85, 0.86, 0.88), 0.3), (r.mesh_of(pod), (0.85, 0.86, 0.88), 0.3),
              (r.mesh_of(neck), (0.55, 0.56, 0.6), 0.5)]
    # under-glow on the desk
    parts.append((r.mesh_of(Pos(0, 38, 0.2) * (Box(150, 86, 0.2) - Box(132, 68, 0.4))), (0.10, 0.55, 0.75), 0.0))
    screen(parts, pl, 0, pod_H / 2)
    top = Plane(origin=(0, 0, base_h), x_dir=(1, 0, 0), z_dir=(0, 0, 1))
    controls(parts, top, 26, kx=48)
    return parts, "C  FLOAT", ["Screen pod 'hovers' above a control base", "on a thin blade, with desk under-glow.",
                               "Most futuristic / Tesla-like; 2 printed parts.", "~140 x 95 x 120 mm"]


def baseline():
    parts = r.scene()
    return parts, "v1  SHARP (current)", ["What we have now (prototype, wires inside).", "", "", "141 x 111 x 99 mm"]


if __name__ == "__main__":
    tiles = []
    for fn in (baseline, monolith, visor, floater):
        parts, title, notes = fn()
        img = r.render(parts, (-230, -270, 200), (0, 50, 50), size=(900, 700), fov=30)
        d = ImageDraw.Draw(img)
        d.text((24, 20), title, fill=(255, 255, 255))
        for i, t in enumerate(notes):
            d.text((24, 620 + i * 18 - 54), t, fill=(200, 200, 200))
        tiles.append(img)
        print("rendered", title)
    sheet = Image.new("RGB", (1800, 1400), (18, 18, 20))
    for i, t in enumerate(tiles):
        sheet.paste(t, ((i % 2) * 900, (i // 2) * 700))
    sheet.save("deskcc_concepts.png")
