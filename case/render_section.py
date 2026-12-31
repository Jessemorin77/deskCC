"""Cutaway through the deck-plate screws."""
import glob, math
from PIL import Image, ImageDraw, ImageFont
from build123d import *
import deskcc_case as dc, deskcc_v2 as v
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.path import Path
from matplotlib.patches import PathPatch, Polygon as MP
X = v.SCREW_X
def faces(p): 
    r = Plane.YZ.offset(X) * Rectangle(600, 600)
    return (p & r).faces()
def draw(ax, p, c, z):
    for fc in faces(p):
        vs, cs = [], []
        for w in [fc.outer_wire()] + list(fc.inner_wires()):
            pts = [w.position_at(t / 600) for t in range(601)]
            vs += [(q.Y, q.Z) for q in pts]; cs += [Path.MOVETO] + [Path.LINETO] * 599 + [Path.CLOSEPOLY]
        ax.add_patch(PathPatch(Path(vs, cs), fc=c, ec="#0c0e11", lw=1.2, zorder=z))
def screw(ax, y, z, ang, c="#39E4FF"):
    ux, uz = -math.sin(ang), math.cos(ang); px, pz = uz, -ux
    P = lambda a, b: (y + ux * a + px * b, z + uz * a + pz * b)
    ax.add_patch(MP([P(0, -1.5), P(6, -1.5), P(6, 1.5), P(0, 1.5)], fc=c, ec="#0c0e11", zorder=6))
    ax.add_patch(MP([P(-1.9, -2.7), P(0, -2.7), P(0, 2.7), P(-1.9, 2.7)], fc=c, ec="#0c0e11", zorder=6))
fig, ax = plt.subplots(figsize=(12, 7.2), facecolor="#121214"); ax.set_facecolor("#121214")
draw(ax, v.build_body(), "#C9CCD2", 2); draw(ax, v.build_deck(), "#5B606B", 3)
draw(ax, v.build_bezel(), "#7C828F", 3); draw(ax, v.build_base(), "#3A3D45", 3)
tips = []
for s in v.DECK_SCREWS_S:
    q = (v.DECK.location * Pos(X, s, -v.DECK_T - v.BOSS_L - v.BOSS_FIT - 1.8)).position
    screw(ax, q.Y, q.Z, v.d); tips.append(q)
screw(ax, v.BASE_SCREW_Y, v.Z0 + v.BASE_RECESS + 1.6, 0, "#FFB23E")
kw = dict(color="#EDEFF2", fontsize=15, ha="left", va="center")
def lab(t, xy, at, c="#EDEFF2"):
    ax.annotate(t, xy=xy, xytext=at, color=c, fontsize=15, va="center", arrowprops=dict(arrowstyle="-", color=c, lw=1.3), zorder=9)
lab("Deck plate", (15, 15.6), (2, 27)); lab("Bezel plate", (46.5, 26), (56, 24)); lab("Body", (2, 6), (-14, 6)); lab("Base covers\nthe deck screws", (36, -1.2), (45, -9))
lab("Deck screws go up from below", (tips[1].Y, tips[1].Z + 0.5), (59, 9), "#39E4FF")
lab("Base screw", (v.BASE_SCREW_Y, -1.5), (8, -9), "#FFB23E")
ax.set_xlim(-15, 96); ax.set_ylim(-14, 32); ax.set_aspect("equal"); ax.axis("off")
plt.tight_layout(); plt.savefig("deskcc_v2_deck_screws.png", dpi=110, facecolor="#121214")
