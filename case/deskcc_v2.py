"""DeskCC case v2: body + bezel plate (carries the screen) + deck plate (knobs, sunk keys) + drop-in base.
Both visible plates print face down (build-plate finish, no bridge over the window, no stair-steps).
All screws are hidden M3x6, straight into plastic:
  board -> bezel posts | bezel: top hooks + 2 screws in tabs hidden behind the deck | deck: 4 from below | base: 4 from below
Same coordinates as deskcc_case (X width, Y depth, Z up; body rim at z=-3 so the base can drop inside). Units mm."""
import math, sys
from build123d import *
import deskcc_case as dc
from deskcc_case import W, WALL, FACE, DECK, DECK_T, CTRL_S, d, f

BEZEL_T = WALL
FACE_LEN = 89.6         # 1.6 taller than v1: room for the board under the steeper top
Z0 = -3.0               # rim of the body
TOP_ANG = 33.0          # back-top slope from horizontal: steep enough to print without support
GAP = 0.3               # plate-to-body clearance inside the walls
BASE_T, BASE_RECESS = 2.5, 0.5
SEAT = Z0 + BASE_T + BASE_RECESS                 # underside of the rails the base screws up against
RAIL_X = 59.5                               # side rails: x 59.5 .. wall
DECK_SCREWS_S = (8.0, 31.0)                 # along the deck slope
SCREW_X = 63.7
BASE_SCREW_Y = 20.5
PILOT, CLEAR, HEAD = 2.7, 3.5, 6.6
TAB_X, TAB_W, TAB_Y = 51.0, 14.0, -15.0     # bezel tabs behind/below the deck edge
TAB_SCREW_Y = -11.0
HOOK = 1.5
SLOT_FRONT = 2.0        # hook slot starts this far ahead of the post back: sets the play at the top edge
TOP_HOOKS, TOP_HOOK_W = (-38.0, 0.0, 38.0), 16.0    # hooks between the corner posts, so the top edge can't bow out
RIB_Y0 = 82.8           # stiffening rib from just above the glass (ends at 82.0) to the top wall
BOSS_D, BOSS_L, BOSS_FIT = 7.0, 5.0, 0.35            # deck screw bosses: thread depth for M3x6 up to M3x10
SEAM, SEAM_RELIEF = 0.6, 0.25                        # groove along the outside seams: hides layer steps
TRAY_X, TRAY_Y = 0.0, 74.0                           # strap-down pad for the button module (any size to 40 x 20)
TIE_AT = ((-40, 52), (0, 50), (40, 52), (-40, 88), (40, 88))   # zip-tie bridges for the wires
BIG = 400

_, B, C, D0, E_, F_ = dc.PTS
A, F_ = (0.0, Z0), (F_[0], Z0)
D = (C[0] + FACE_LEN * math.cos(f), C[1] + FACE_LEN * math.sin(f))
E2 = (E_[0], D[1] - (E_[0] - D[0]) * math.tan(math.radians(TOP_ANG)))
PTS = [A, B, C, D, E2, F_]
DEPTH = F_[0]


def face_slab(d0, d1, y0=-BIG, y1=BIG, x0=-BIG, x1=BIG):
    """Box in face coordinates, depth measured behind the face plane."""
    return FACE.location * Pos((x0 + x1) / 2, (y0 + y1) / 2, -(d0 + d1) / 2) * Box(x1 - x0, y1 - y0, d1 - d0)


def deck_slab(d0, d1):
    return DECK.location * Pos(0, 0, -(d0 + d1) / 2) * Box(BIG, BIG, d1 - d0)


def outer_solid():
    o = extrude(Plane.YZ * Polygon(*PTS, align=None), amount=W / 2, both=True)
    edges = []
    for e in o.edges():
        c = e.center()
        crease = abs(c.Y - C[0]) < .1 and abs(c.Z - C[1]) < .1
        if not crease and c.Z > Z0 + 0.1:
            edges.append(e)
    o = chamfer(edges, length=dc.EDGE_CHAMFER)
    return o


OUTER = outer_solid()
PROF_IN = offset(Plane.YZ * Polygon(*PTS, align=None), amount=-WALL)
_ip = extrude(PROF_IN, amount=W / 2 - WALL, both=True)
INNER = _ip + Pos(0, DEPTH / 2, Z0 + WALL / 2) * Box(W - 2 * WALL, DEPTH - 2 * 2.55, WALL + 4)
WX = dc.BOARD_W / 2 - dc.DISP_CENTER[0]                      # glass centre x (face coords)
WINX, WINY = WX + dc.ACTIVE_OFFSET[0], dc.BOARD_Y0 + dc.DISP_CENTER[1] + dc.ACTIVE_OFFSET[1]


def one(p):
    s = p.solids()
    assert len(s) == 1, f"{len(s)} pieces: {[round(x.volume, 1) for x in s]}"
    return s[0]


def seam_chamfer(p, plane, depth):
    """Chamfer a plate's outer edge where it meets the body. Faces up when printing, so it comes out crisp."""
    c, e = SEAM, 0.5
    tri = lambda o: Polygon((o + e, -depth - e), (o - c - e, -depth - e), (o + e, -depth + c + e), align=None)
    side = extrude(Plane.XZ * tri(W / 2), amount=BIG / 2, both=True)
    p -= plane.location * side
    p -= plane.location * mirror(side, Plane.YZ)
    if plane is FACE:       # top edge: the outer surface leans in with depth
        end = FACE_LEN - depth * math.tan(f - math.radians(90 - TOP_ANG))
        tri2 = Plane.YZ * tri(end)
    else:                   # front edge: the front wall is vertical, the deck is not
        end = -depth * math.tan(d)
        tri2 = Plane.YZ * mirror(tri(-end), Plane.YZ)
    return p - plane.location * extrude(tri2, amount=BIG / 2, both=True)


def build_bezel():
    # runs down behind the deck plate to the deck's underside, so the two side seams meet in one line
    p = OUTER & (face_slab(0, BEZEL_T, 0, BIG) + (face_slab(0, BEZEL_T, -20, 0.5) & deck_slab(-60, DECK_T - 0.1)))
    lim = W / 2 - WALL - GAP
    p += face_slab(0, BEZEL_T, -4, 0.5, -lim, lim)           # strip hidden behind the deck's rear edge
    for sx in (-1, 1):
        p += face_slab(0, BEZEL_T, TAB_Y, 0.5, sx * TAB_X - TAB_W / 2, sx * TAB_X + TAB_W / 2)
        p -= FACE.location * Pos(sx * TAB_X, TAB_SCREW_Y, 0) * Cylinder(CLEAR / 2, 20)
    at = FACE.location * Pos(WINX, WINY, 0)
    p -= at * Box(dc.WINDOW[0], dc.WINDOW[1], 3 * WALL)
    p -= at * extrude(Rectangle(dc.WINDOW[0] + 3.2, dc.WINDOW[1] + 3.2), amount=-1.6, taper=45)
    y_top = FACE_LEN - WALL - GAP - 1.05       # the top wall slopes down 7 deg relative to the face normal
    for bx, by in dc.MOUNT_HOLES:
        x, y, _ = dc.board_to_face(bx, by, 0)
        sx = math.copysign(1, x)
        x_in = abs(WX + sx * (120.7 / 2 + dc.GLASS_GAP))
        y0, y1 = y - dc.POST_W / 2, (y_top if by > 40 else y + dc.POST_W / 2)
        lo, hi = sorted((sx * x_in, sx * lim))
        d1 = BEZEL_T + dc.DISP_T
        p += face_slab(BEZEL_T - 0.1, d1, y0, y1, lo, hi)
        if by > 40:      # hook: triangular nub that slides up behind the lip in the body's top wall
            # face coords: (y up, depth). 45 deg lead so it prints face-down without support
            tri = [(y_top - 0.2, d1 - 2.4 - 0.2), (y_top + HOOK, d1 - 2.4 + HOOK), (y_top + HOOK, d1), (y_top - 0.2, d1)]
            sk = Plane.YZ * Polygon(*[(yy, -dd) for yy, dd in tri], align=None)     # local: X width, Y up, Z out
            p += FACE.location * Pos((lo + hi) / 2, 0, 0) * extrude(sk, amount=(hi - lo - 1) / 2, both=True)
        p -= FACE.location * Pos(x + sx * dc.POST_SHIFT, y, -(d1 - 5.2 / 2 + 0.01)) * Cylinder(PILOT / 2, 5.2)
    p += face_slab(BEZEL_T - 0.1, BEZEL_T + 3.0, RIB_Y0, y_top, -56, 56)
    d1 = BEZEL_T + dc.DISP_T
    for hx in TOP_HOOKS:
        p += face_slab(BEZEL_T - 0.1, d1, RIB_Y0, y_top, hx - TOP_HOOK_W / 2, hx + TOP_HOOK_W / 2)
        tri = [(y_top - 0.2, d1 - 2.4 - 0.2), (y_top + HOOK, d1 - 2.4 + HOOK), (y_top + HOOK, d1), (y_top - 0.2, d1)]
        sk = Plane.YZ * Polygon(*[(yy, -dd) for yy, dd in tri], align=None)
        p += FACE.location * Pos(hx, 0, 0) * extrude(sk, amount=(TOP_HOOK_W - 1) / 2, both=True)
    return one(seam_chamfer(p, FACE, BEZEL_T))


def build_deck():
    p = OUTER & deck_slab(0, DECK_T)
    p -= face_slab(-0.15, BIG)                               # stops at the bezel face, 0.15 gap
    c = DECK.location * Pos(0, CTRL_S, 0)
    L, H, r = dc.KEY_WELL
    p += c * Pos(0, 0, -1) * extrude(RectangleRounded(L + 2 * dc.WELL_WALL, H + 2 * dc.WELL_WALL, r),
                                     amount=-(dc.KEY_SINK + dc.KEY_PLATE_T - 1))
    p -= c * Pos(0, 0, 1) * extrude(RectangleRounded(L, H, r), amount=-(dc.KEY_SINK + 1))
    for i in (-1, 0, 1):
        p -= c * Pos(i * dc.KEY_PITCH, 0, 0) * Box(14, 14, 24)
    for sx in (-1, 1):
        p -= c * Pos(sx * dc.KNOB_X, 0, 0) * dc.encoder_cut()
        for s in DECK_SCREWS_S:
            at = DECK.location * Pos(sx * SCREW_X, s, -DECK_T)
            p += at * Pos(0, 0, -BOSS_L / 2 + 0.05) * Cylinder(BOSS_D / 2, BOSS_L + 0.1)
            depth = 3.4 + BOSS_L
            p -= at * Pos(0, 0, 3.4 - depth / 2 - 0.01) * Cylinder(PILOT / 2, depth)
            p -= at * Pos(0, 0, -BOSS_L + 0.25) * Cone(1.65, PILOT / 2, 0.5)      # lead-in so the screw starts straight
    return one(seam_chamfer(p, DECK, DECK_T))


def build_body():
    b = OUTER - INNER
    under = OUTER & Pos(0, DEPTH / 2, 100 + SEAT) * Box(BIG, BIG, 200)      # everything above the base seat
    wall_in = W / 2 - WALL
    for sx in (-1, 1):
        x0, x1 = sorted((sx * RAIL_X, sx * (wall_in + 0.3)))
        rail = Pos((x0 + x1) / 2, (WALL + 37.5) / 2, 20) * Box(x1 - x0, 37.5 - WALL + 0.3, 40)
        b += rail & under
        # column behind each bezel tab, tied to the side wall
        x0, x1 = sorted((sx * (TAB_X - TAB_W / 2), sx * (wall_in + 0.3)))
        y0 = (FACE.location * Pos(0, TAB_Y, -BEZEL_T)).position.Y
        col = Pos((x0 + x1) / 2, y0 + 7.5 + 0.0, 10) * Box(x1 - x0, 17, 24)
        b += (col & under) - face_slab(-BIG, BEZEL_T) - face_slab(BEZEL_T - 1, BIG, 0.5, BIG)
        # rear base post
        post = Pos(sx * (wall_in - 3.6), DEPTH - 6.4, SEAT + 5) * Box(8, 8.6, 10)
        b += post & under
    b -= deck_slab(-BIG / 4, DECK_T) & face_slab(-BIG, 0)                   # room for the deck plate
    b -= deck_slab(-60, DECK_T) & face_slab(-1, BEZEL_T, -20, 1)
    b -= face_slab(-BIG / 4, BEZEL_T, 0, BIG)                              # room for the bezel plate
    b -= face_slab(-60, BEZEL_T + 0.1, TAB_Y - 1.6, 2, -(TAB_X + TAB_W / 2 + .5), TAB_X + TAB_W / 2 + .5)   # tab path
    b -= face_slab(-60, BEZEL_T, -5.8, 2, -(wall_in - 0.1), wall_in - 0.1)
    for sx in (-1, 1):
        b -= FACE.location * Pos(sx * TAB_X, TAB_SCREW_Y, -BEZEL_T - 2.4) * Cylinder(PILOT / 2, 5.0)
        for s in DECK_SCREWS_S:
            at = DECK.location * Pos(sx * SCREW_X, s, -DECK_T)
            b -= at * Pos(0, 0, 5 - BOSS_L - BOSS_FIT) * Cylinder(BOSS_D / 2 + BOSS_FIT, 10)      # pocket for the deck's boss
            at = at * Pos(0, 0, -BOSS_L - BOSS_FIT)
            b -= at * Cylinder(CLEAR / 2, 12)
            # driver bore from below, coned at 45 deg up to the clearance hole: nothing flat inside, so the
            # slicer never fills it with support; the M3 head seats in the cone ~1.8 below the boss
            cone_h = (HEAD - CLEAR) / 2
            b -= at * Pos(0, 0, -0.8 - cone_h / 2) * Cone(HEAD / 2, CLEAR / 2, cone_h)
            b -= at * Pos(0, 0, -0.8 - cone_h - 15 + 0.01) * Cylinder(HEAD / 2, 30)
        for y in (BASE_SCREW_Y, DEPTH - 6.4):
            x = sx * (SCREW_X if y < 50 else wall_in - 3.8)
            b -= Pos(x, y, SEAT + 3.5) * Cylinder(PILOT / 2, 7.02) + Pos(x, y, SEAT + 7.7) * Cone(PILOT / 2, 0.05, 1.4)
        # slot for the bezel hooks in the top wall
        x_in = 60.0
        lo, hi = sorted((sx * x_in, sx * (wall_in + 0.01)))
        dtop = BEZEL_T + dc.DISP_T
        b -= face_slab(dtop - SLOT_FRONT, dtop + 0.6, FACE_LEN - WALL - 3, FACE_LEN - WALL + 0.45, lo, hi)
    for hx in TOP_HOOKS:
        b -= face_slab(dtop - SLOT_FRONT, dtop + 0.6, FACE_LEN - WALL - 3, FACE_LEN - WALL + 0.45,
                       hx - TOP_HOOK_W / 2 - 0.5, hx + TOP_HOOK_W / 2 + 0.5)
    # the outer 1 mm of the rim stays just clear of the plates: they seat on the rails, not on layer steps
    rim = [(-W, -W / 2 + 1), (W / 2 - 1, W)]
    for x0, x1 in rim:
        b -= deck_slab(0, DECK_T + SEAM_RELIEF) & face_slab(-BIG, 0) & (Pos((x0 + x1) / 2, 0, 0) * Box(x1 - x0, BIG, BIG))
        b -= face_slab(0, BEZEL_T + SEAM_RELIEF, 0, BIG, x0, x1)
    b -= deck_slab(0, DECK_T + SEAM_RELIEF) & (Pos(0, 0.5 - 5, 0) * Box(BIG, 11, BIG))
    b -= face_slab(0, BEZEL_T + SEAM_RELIEF, FACE_LEN - 1.2, BIG)
    for by, bz in dc.USB_OPENINGS:
        x, y, z = dc.board_to_face(132, by, bz)
        b -= FACE.location * Pos(-W / 2, y, z) * Rot(0, 90, 0) * dc.usb_slot(12)
    return one(b)


def build_base():
    """Drops inside the walls, 0.5 mm shy of the rim, against the rails."""
    y0, y1 = WALL + GAP, DEPTH - 2.55 - GAP
    b = Pos(0, (y0 + y1) / 2, Z0 + BASE_RECESS + BASE_T / 2) * Box(W - 2 * WALL - 2 * GAP, y1 - y0, BASE_T)
    for sx in (-1, 1):
        for y in (BASE_SCREW_Y, DEPTH - 6.4):
            x = sx * (SCREW_X if y < 50 else W / 2 - WALL - 3.8)
            b -= Pos(x, y, Z0) * Cylinder(1.75, 10)
            b -= Pos(x, y, Z0 + BASE_RECESS) * Cylinder(3.2, 3.2)                 # head recess 1.6 deep: M3 pan head stays above the rim
        for y in (33, DEPTH - 20):
            b -= Pos(sx * 50, y, Z0 + BASE_RECESS) * Cylinder(5.2, 2.0)           # rubber feet, 1 mm recess
    top = Z0 + BASE_RECESS + BASE_T
    # module pad: two rails with tunnels for two zip ties, so a module of any length can be strapped down
    for sy in (-1, 1):
        rail = Pos(TRAY_X, TRAY_Y + sy * 6.5, top + 1.95) * Box(44, 4, 4.1)
        for tx in (-10, 10):
            rail -= Pos(TRAY_X + tx, TRAY_Y + sy * 6.5, top + 1.1) * Box(4, 10, 2.2)
        b += rail
    for x, y in TIE_AT:                                                           # bridges, tie runs left-right
        b += Pos(x, y, top + 1.95) * Box(5, 9, 4.1) - Pos(x, y, top + 1.1) * Box(20, 4, 2.2)
    return one(b)


def flat(part, plane):
    q = Rot(180, 0, 0) * part.moved(plane.location.inverse())
    bb = q.bounding_box()
    return Pos(-bb.center().X, -bb.center().Y, -bb.min.Z) * q


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    parts = dict(body=build_body(), bezel=build_bezel(), deck=build_deck(), base=build_base())
    pr = dict(body=parts["body"], bezel=flat(parts["bezel"], FACE), deck=flat(parts["deck"], DECK),
              base=parts["base"])
    for n, p in pr.items():
        bb = p.bounding_box(); p = Pos(-bb.center().X, -bb.center().Y, -bb.min.Z) * p
        export_stl(p, f"{out}/deskcc_v2_{n}.stl", tolerance=0.02, angular_tolerance=0.15)
        print(n, "%.1f cm3" % (p.volume / 1000), [round(v, 1) for v in bb.size])
    names = list(parts)
    vol = lambda r: round(r.volume, 2) if r else 0
    for i, a in enumerate(names):
        for b in names[i + 1:]:
            print("overlap", a, b, vol(parts[a] & parts[b]))
