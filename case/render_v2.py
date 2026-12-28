"""Assembled, exploded and underside pictures of the v2 case."""
import sys, glob
from PIL import Image, ImageDraw, ImageFont
from build123d import *
import deskcc_case as dc, deskcc_v2 as v, render as R
body, bez, deck, base = v.build_body(), v.build_bezel(), v.build_deck(), v.build_base()
SIL, BLK, GRY = (0.80, 0.81, 0.83), (0.15, 0.15, 0.17), (0.32, 0.33, 0.36)
fz, dz = v.FACE.z_dir, v.DECK.z_dir
def controls(t=Location()):
    o = []
    for sx in (-1, 1):
        at = t * v.DECK.location * Pos(sx * dc.KNOB_X, dc.CTRL_S, 1)
        o.append((R.mesh_of(at * Cylinder(10, 17, align=(Align.CENTER, Align.CENTER, Align.MIN))), (0.10, 0.10, 0.11), 0.6))
    for i in (-1, 0, 1):
        at = t * v.DECK.location * Pos(i * dc.KEY_PITCH, dc.CTRL_S, -dc.KEY_SINK + 5.6)
        o.append((R.mesh_of(at * extrude(Rectangle(18, 18), amount=8.5, taper=9)), (0.16, 0.16, 0.18), 0.4))
    return o
def screen(t=Location()):
    F = t * v.FACE.location * Pos(v.WX, dc.BOARD_Y0 + dc.DISP_CENTER[1], 0)
    o = [(R.mesh_of(F * Pos(0, 0, -v.BEZEL_T - 0.2 - 2.7) * Box(120.6, 75.7, 5.4)), (0.03, 0.05, 0.08), 0.5),
         (R.mesh_of(t * v.FACE.location * Pos(0, dc.BOARD_Y0 + 40.15, -v.BEZEL_T - 6.5) * Box(132, 80.3, 1.6)), (0.08, 0.35, 0.2), 0.2)]
    A = t * v.FACE.location * Pos(v.WINX, v.WINY, -v.BEZEL_T - 0.1)
    for x, w in ((-36, 32), (0, 32), (36, 32)):
        o.append((R.mesh_of(A * Pos(x, 6, 0) * Box(w, 34, 0.3)), (0.05, 0.30, 0.38), 0.0))
        o.append((R.mesh_of(A * Pos(x, 21, 0.25) * Box(w, 1.6, 0.3)), (0.22, 0.89, 1.0), 0.0))
    o.append((R.mesh_of(A * Pos(0, -22, 0) * Box(104, 10, 0.3)), (0.30, 0.20, 0.06), 0.0))
    return o
P = lambda p, c, t=Location(): (R.mesh_of(t * p), c, 0.25)
plate = GRY if "--silver" not in sys.argv else SIL
asm = [P(body, SIL), P(bez, plate), P(deck, plate), P(base, BLK)] + controls() + screen()
a = R.render(asm, (-190, -300, 190), (0, 48, 42), size=(900, 760), fov=26)
tb, td, ts = Pos(0, -20, 105), Pos(0, -105, 18), Pos(0, 5, 68)
ex = [P(body, SIL), P(bez, plate, tb), P(deck, plate, td), P(base, BLK, Pos(0, 0, -48))] + controls(Pos(*(dz * 24)) * td) + screen(ts)
b = R.render(ex, (-330, -420, 270), (0, 5, 62), size=(1000, 1000), fov=32)
un = [P(body, SIL), P(bez, plate), P(deck, plate), P(base, BLK)]
c = R.render(un, (-150, -190, -260), (0, 50, 25), size=(900, 760), fov=28)
f = ImageFont.truetype(sorted(x for x in glob.glob('/usr/share/fonts/**/*.ttf', recursive=True) if x.endswith(('DejaVuSans-Bold.ttf', 'LiberationSans-Bold.ttf')))[0], 26)
z = R.render(asm, (-150, -40, 60), (-68, 42, 20), size=(600, 600), fov=14)
for im, n in ((a, 'assembled'), (b, 'exploded'), (c, 'underside'), (z, 'zoom')):
    im.save(f'out/v2_{n}.png')
