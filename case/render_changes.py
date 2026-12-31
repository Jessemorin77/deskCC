"""Picture of what changed after the first build: top hooks, deck bosses, wire holder."""
import glob
from PIL import Image, ImageDraw, ImageFont
from build123d import *
import deskcc_case as dc, deskcc_v2 as v, render as R
bez, deck, base = v.build_bezel(), v.build_deck(), v.build_base()
G, D, H = (0.62, 0.64, 0.68), (0.27, 0.28, 0.31), (1.0, 0.55, 0.15)
fz, dz = v.FACE.z_dir, v.DECK.z_dir
hot = lambda p, sel: (p & sel)
hk = bez & v.face_slab(v.BEZEL_T + 0.02, 20, v.RIB_Y0 - .1, 100, -57, 57)
bs = Part() + [v.DECK.location * Pos(sx * v.SCREW_X, s, -v.DECK_T - v.BOSS_L / 2) * (Cylinder(3.55, 5.05) - Cylinder(1.35, 6)) for sx in (-1, 1) for s in v.DECK_SCREWS_S]
tr = base & Pos(0, 50, 5) * Box(300, 300, 10 - 0.05)
cx = Vector(0, 63, 60)
mod = [(R.mesh_of(Pos(0, v.TRAY_Y, 5) * Box(36, 17, 1.6)), (0.8, 0.12, 0.12), 0.2)]
mod += [(R.mesh_of(Pos(x, v.TRAY_Y, 5.9) * Box(2.5, 19, 0.8)), (0.95, 0.95, 0.95), 0.2) for x in (-10, 10)]
P = lambda p, c: (R.mesh_of(p), c, 0.25)
eye = lambda c, dv, k: tuple(c[i] + dv[i] * k for i in range(3))
ims = [R.render([P(bez, G), P(hk, H)], (60, 330, 210), (0, 66, 62), size=(900, 700), fov=26),
       R.render([P(deck, G), P(bs, H)], (70, -160, -240), (0, 22, 14), size=(900, 700), fov=28),
       R.render([P(base, D), P(tr, H)] + mod, (90, -170, 230), (0, 52, 0), size=(900, 700), fov=28)]
f = ImageFont.truetype(sorted(x for x in glob.glob('/usr/share/fonts/**/*.ttf', recursive=True) if x.endswith(('DejaVuSans-Bold.ttf', 'LiberationSans-Bold.ttf')))[0], 27)
W = Image.new("RGB", (2700, 780), "#121214"); q = ImageDraw.Draw(W)
for i, (im, s) in enumerate(zip(ims, ("Bezel, from behind: 3 new hooks and a rib", "Deck, from below: longer screw posts", "Base: module pad and wire tie points"))):
    W.paste(im.convert("RGB"), (i * 900, 80)); q.text((i * 900 + 30, 26), s, font=f, fill="#EDEFF2")
W.save("out/v2_changes.png")
