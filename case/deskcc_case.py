"""DeskCC enclosure - parametric (build123d). v1 "sharp": tighter footprint, chamfered edges,
undercut back, beveled bezel, continuous glow halos.

Side profile: low front deck (knobs + keys) rising into a tilted screen face.
Parts: shell (top body), base plate, knob x2. Units: mm.
Coordinates: X = width (user's right +), Y = depth (front 0 -> back +), Z = up.
"""
import math, sys
from build123d import *

# ---------------- parameters ----------------
W = 141.0          # overall width (board 132 + 2 mm gaps + walls)
WALL = 2.5
FRONT_H = 15.0     # height of the front edge
DECK_LEN = 44.0    # length of the control deck along its slope
DECK_ANG = 8.0     # deck slope (deg from horizontal)
FACE_ANG = 64.0    # screen face angle (deg from horizontal)
FACE_LEN = 88.0    # screen face length along slope
TOP_T = 32.0       # thickness of the top cap (perpendicular to face): room for DuPont wires on J9/J11
BACK_UNDERCUT = 12.0  # back wall leans in toward the bottom (floating look, smaller footprint)
EDGE_CHAMFER = 2.0  # crisp chamfer on every outside edge
BASE_T = 2.5

# CrowPanel P4 5" (from Elecrow STEP/brd). Board coords: x 0..132, y 0..80.3,
# display front at z=-7.3, PCB -1.6..0, parts on back z>0.
BOARD_W, BOARD_H = 132.0, 80.3
DISP_T = 5.7                         # display module thickness (front of PCB)
# Screen posts: M3x6 threads straight into the plastic. No heat-set inserts here: the glass edge is only 2.4 mm
# (USB side) / 2.9 mm from the screw centre, so a 4.1 mm insert left a 0.1-0.6 mm wall that burst toward the
# glass and stopped the screen going in (Dec 27 print).
POST_HOLE_D = 2.7
POST_SHIFT = 0.1                     # pilot moved away from the glass; PCB holes are 3.3, so 0.15 slack on M3
POST_W = 8.0
GLASS_GAP = 0.6                      # post face to glass, per side (was 0.3, too tight for a real print)
BOARD_Y0 = 4.0                       # board bottom edge position along face
MOUNT_HOLES = [(3, 3), (3, 77.3), (129, 3), (129, 77.3)]
DISP_CENTER = (66.26, 40.15)         # display module centre (board coords)
WINDOW = (109.3, 65.7)               # measured active area 108.5 x 64.9 + 0.4/side
# measured on the real panel (glass 120.6 x 75.7): black border L(USB side) 5.7, R 6.4, T 3.4, B 7.4
# -> image centre sits 0.35 toward the USB side and 2.0 toward the top of the glass centre
ACTIVE_OFFSET = (-0.35, 2.0)         # face-local (x: - = USB/left side, y: + = top)
# measured: glass front -> back of USB-C metal = 10.7 (shell ~3.3) -> port centre 9.05 behind the glass
# (glass sits 0.2 behind the wall) -> board z 1.97, was 1.11 from the STEP
USB_NATIVE = (30.55, 1.97)           # J16 (board y, board z) -> PC data port. Elecrow's files say 31.55;
                                     # moved 1.0 toward the bottom edge after the test print (Dec 21)
USB_UART = (48.55, 1.97)             # J1 CH340 flash/log port
# Openings to cut (one only, Dec 21: cleaner look). Either port powers the board.
#   USB_UART   = top port, CH340: what the firmware talks over today, and the flashing port
#   USB_NATIVE = bottom port, straight to the P4's high-speed USB pins (480 Mbit/s): needs USB firmware first
USB_OPENINGS = (USB_UART,)
BTN_BOOT_RST = [(27.14, 1.15), (33.64, 1.15)]   # K3/K4 side buttons on x=0 edge

# Controls
CTRL_S = 22.0                        # control centre along deck
KNOB_X = 47.3
KEY_PITCH = 19.05
KEY_SINK = 6.0                       # switches sit this far below the deck so the housings are hidden (0 = flush plate)
KEY_WELL = (2 * KEY_PITCH + 19.6, 19.6, 1.5)   # well opening: 18.2 caps + 0.7 all round, corner radius
KEY_PLATE_T = 1.5
WELL_WALL = 2.0
# Measured parts (Jesse's caliper, 2026-11-15)
#   DIYmall 12-LED ring: OD 37.1, ID 22.7, 2.6 total height at an LED, LEDs 4.5 sq, LED band dia 25..34
#   EC11 (Zelphvt): body 13.6 x 11.7, threads 6.5 dia x 7.0 tall, tab 1.7 x 0.65,
#                   shaft 13.1 above threads, nut+washer 2.1
#   Aluminum knob: 14.1 dia x 16.7 tall, shaft goes in 9.3
#   USB-C plug housing 10.0 x 6.5
LED_RING = False                     # v1: no ring (cheap 12-LED ring looked bad); custom ring PCB later
DECK_T = 4.5                         # control-deck thickness (walls stay 2.5): hides the ring + most of the threads
SKIN = 1.2                           # plastic left over the LEDs (glow windows cut through it)
RING_OD, RING_ID = 37.1, 22.7
RING_POCKET_D = 37.4                 # snug on the 37.1 board (fit v1 confirmed)
RING_HEIGHT = 2.6
GLOW_R = (13.0, 16.6)                # window band over the LEDs (LED band r 12.5..17.0)
# Bourns PEC11R-4220F-S0024 (datasheet): M7x0.75 bushing 7.0 long, 6.0 D-shaft 20 from mounting
# surface, body 13.4 x 14.0. Hardware nut 2.0 + washer 0.5. Lug position not confirmed -> 4 relief
# slots at the cardinal points so it seats flat in any orientation and still can't rotate.
ENC_HOLE_D = 7.2                     # M7 bushing + 0.2 print clearance
ENC_LUG_R0, ENC_LUG_R1, ENC_LUG_W, ENC_LUG_DEPTH = 5.0, 8.4, 2.4, 1.6
# (old EC11 values: hole 7.0, single tab pocket r 6.3, 2.0 x 1.4 x 1.6)
# Data cable housing 12.1 x 6.2 (Jesse, Dec 21); the older power cable is 10.0 x 6.5. Slot clears both.
USB_SLOT = (13.7, 8.0, 2.8)          # (len, height, corner r): 0.8 mm per side in length

d, f = math.radians(DECK_ANG), math.radians(FACE_ANG)


def profile_pts():
    A = (0.0, 0.0)
    B = (0.0, FRONT_H)
    C = (B[0] + DECK_LEN * math.cos(d), B[1] + DECK_LEN * math.sin(d))
    D = (C[0] + FACE_LEN * math.cos(f), C[1] + FACE_LEN * math.sin(f))
    E = (D[0] + TOP_T * math.sin(f), D[1] - TOP_T * math.cos(f))
    F = (E[0] - BACK_UNDERCUT, 0.0)
    return [A, B, C, D, E, F], C


PTS, C_PT = profile_pts()
DEPTH = PTS[5][0]

# Face plane: origin at deck/face crease, y up the face, z outward.
FACE = Plane(origin=(0, C_PT[0], C_PT[1]), x_dir=(1, 0, 0),
             z_dir=(0, -math.sin(f), math.cos(f)))
# Deck plane: origin at front top edge, y back along deck, z outward.
DECK = Plane(origin=(0, 0, FRONT_H), x_dir=(1, 0, 0),
             z_dir=(0, -math.sin(d), math.cos(d)))


def board_to_face(bx, by, bz):
    """Board coords -> face-local coords (board viewed from the front)."""
    return (BOARD_W / 2 - bx, BOARD_Y0 + by, -WALL - (bz + 7.3))


def board_location():
    return FACE.location * Pos(BOARD_W / 2, BOARD_Y0, -WALL - 7.3) * Rot(0, 180, 0)


def ring_pocket():
    """Ring pocket from the underside of the thick deck: the whole ring (LEDs up, 2.6 mm) sits inside,
    LEDs against the 1.2 mm skin, board edge held by the pocket wall. Plus 4 glow windows.
    Origin = deck top surface."""
    depth = DECK_T - SKIN
    p = Pos(0, 0, -DECK_T + depth / 2) * (Cylinder(RING_POCKET_D / 2, depth) - Cylinder(RING_ID / 2 - 0.25, depth))
    # continuous halo: the centre disc is carried by the full-thickness boss under it (r < ring ID)
    ring = Pos(0, 0, -SKIN / 2 + 0.01) * (Cylinder(GLOW_R[1], SKIN + 0.4) - Cylinder(GLOW_R[0], SKIN + 0.4))
    return p + ring


def encoder_cut():
    """M7 bushing hole + 4 blind lug-relief slots from the underside (PEC11R)."""
    cut = Cylinder(ENC_HOLE_D / 2, 20)
    L = ENC_LUG_R1 - ENC_LUG_R0
    for a in (0, 90, 180, 270):
        cut += Rot(0, 0, a) * Pos(0, (ENC_LUG_R0 + ENC_LUG_R1) / 2, -DECK_T + ENC_LUG_DEPTH / 2 - 0.01) * \
            Box(ENC_LUG_W, L, ENC_LUG_DEPTH)
    return cut


def usb_slot(depth):
    """Rounded slot along local Z (length along Y)."""
    L, H, r = USB_SLOT
    return extrude(RectangleRounded(H, L, r), amount=depth / 2, both=True)


def build_shell():
    prof = Plane.YZ * Polygon(*PTS, align=None)
    outer = extrude(prof, amount=W / 2, both=True)
    try:
        outer = chamfer(outer.edges(), length=EDGE_CHAMFER)
    except Exception as e:
        print("chamfer skipped:", e)
    inner_face = offset(prof, amount=-WALL)
    inner = extrude(inner_face, amount=W / 2 - WALL, both=True)
    shell = outer - inner
    # open bottom
    shell -= Pos(0, DEPTH / 2, WALL / 2) * Box(W - 2 * WALL, DEPTH - 2 * WALL, WALL + 2)

    # --- screen window (chamfered bezel) ---
    wx = BOARD_W / 2 - DISP_CENTER[0] + ACTIVE_OFFSET[0]
    wy = BOARD_Y0 + DISP_CENTER[1] + ACTIVE_OFFSET[1]
    shell -= FACE.location * Pos(wx, wy, 0) * Box(WINDOW[0], WINDOW[1], 3 * WALL)
    shell -= FACE.location * Pos(wx, wy, 0) * extrude(
        Rectangle(WINDOW[0] + 3.2, WINDOW[1] + 3.2), amount=-1.6, taper=45)   # beveled bezel

    # --- board posts: flat-faced blocks backed onto the side walls, M3 straight into plastic ---
    dcx = BOARD_W / 2 - DISP_CENTER[0]
    for bx, by in MOUNT_HOLES:
        x, y, _ = board_to_face(bx, by, 0)
        sx = math.copysign(1, x)
        x_in = dcx + sx * (120.7 / 2 + GLASS_GAP)            # face toward the glass, straight (no corner hook)
        x_out = sx * (W / 2 - WALL + 0.2)
        y_lo = y - POST_W / 2
        y_hi = (FACE_LEN - WALL + 0.2) if by > BOARD_H / 2 else y + POST_W / 2
        zc = -WALL - DISP_T / 2 + 0.01
        shell += FACE.location * Pos((x_in + x_out) / 2, (y_lo + y_hi) / 2, zc) * Box(abs(x_out - x_in), y_hi - y_lo, DISP_T)
        shell -= FACE.location * Pos(x + sx * POST_SHIFT, y, zc - 0.5) * Cylinder(POST_HOLE_D / 2, DISP_T)

    # --- side opening: USB-C (board x=0..132 -> left wall at x=-66) ---
    for by, bz in USB_OPENINGS:
        x, y, z = board_to_face(132, by, bz)
        side = -W / 2
        # one straight slot through the wall, big enough for the plug's overmold
        shell -= FACE.location * Pos(side, y, z) * Rot(0, 90, 0) * usb_slot(12)
    # BOOT/RST are on the back of the board (not the edge) -> no side holes

    # --- control deck: thicken the deck under the controls to DECK_T ---
    extra = DECK_T - WALL
    shell += DECK.location * Pos(0, CTRL_S, -WALL - extra / 2 + 0.01) * Box(W - 2 * WALL + 0.4, 44, extra)
    # --- control deck cuts ---
    for sx in (-KNOB_X, KNOB_X):
        at = DECK.location * Pos(sx, CTRL_S, 0)
        shell -= at * encoder_cut()
        if LED_RING:
            shell -= at * ring_pocket()
    if KEY_SINK:
        at = DECK.location * Pos(0, CTRL_S, 0)
        L, D, r = KEY_WELL
        tub = Pos(0, 0, -1) * extrude(RectangleRounded(L + 2 * WELL_WALL, D + 2 * WELL_WALL, r), amount=-(KEY_SINK + KEY_PLATE_T - 1))
        shell += at * tub
        shell -= at * Pos(0, 0, 1) * extrude(RectangleRounded(L, D, r), amount=-(KEY_SINK + 1))
    for i in (-1, 0, 1):
        at = DECK.location * Pos(i * KEY_PITCH, CTRL_S, 0)
        shell -= at * Box(14.0, 14.0, 24)                      # MX plate cutout
        if not KEY_SINK:
            thin = DECK_T - 1.5                                # clip relief: leaves the 1.5 mm MX plate
            shell -= at * Pos(0, 0, -DECK_T + thin / 2 - 0.01) * Box(16.0, 16.0, thin)

    # --- base screw bosses ---
    for bx in (-(W / 2 - WALL - 3.5), W / 2 - WALL - 3.5):
        for by in (WALL + 3.5, DEPTH - WALL - 3.5):
            # fill from the boss out into both walls (a bare cylinder only touches them along a line
            # and prints as a loose pillar); clipped to the outer skin
            sx, sy = math.copysign(1, bx), (-1 if by < DEPTH / 2 else 1)
            fill = Pos(bx + sx * 4, by, 5) * Box(8, 7, 10) + Pos(bx, by + sy * 4, 5) * Box(7, 8, 10) \
                + Pos(bx + sx * 4, by + sy * 4, 5) * Box(8, 8, 10)
            # fuse cylinder + fill first, then add once: adding them separately to the shell silently dropped
            # the cylinder at the back-right corner (Dec 26 print had a slot there)
            post = (Pos(bx, by, 5) * Cylinder(3.5, 10) + fill) & outer
            shell = shell + post
            # pilot hole with a pointed top, so the slicer doesn't fill the blind hole with support
            shell -= Pos(bx, by, 4.25) * Cylinder(1.25, 9) + Pos(bx, by, 8.75 + 0.7) * Cone(1.25, 0.05, 1.4)
    return shell


def build_base():
    base = Pos(0, DEPTH / 2, -BASE_T / 2) * Box(W, DEPTH, BASE_T)
    for bx in (-(W / 2 - WALL - 3.5), W / 2 - WALL - 3.5):
        for by in (WALL + 3.5, DEPTH - WALL - 3.5):
            base -= Pos(bx, by, -BASE_T / 2) * Cylinder(1.7, BASE_T + 1)
            base -= Pos(bx, by, -BASE_T) * Cylinder(3.2, 1.6)  # screw head counterbore
    for bx in (-(W / 2 - 14), W / 2 - 14):
        for by in (14, DEPTH - 14):
            base -= Pos(bx, by, -BASE_T) * Cylinder(5.2, 2.0)  # rubber feet recesses
    return base


def build_knob():
    k = Cylinder(13.0, 16.0, align=(Align.CENTER, Align.CENTER, Align.MIN))
    k = fillet(k.edges().group_by(Axis.Z)[-1], radius=1.5)
    for i in range(24):  # grip flutes, stop short of the rounded top
        k -= Rot(0, 0, i * 15) * Pos(13.0, 0, 7.0) * Cylinder(0.9, 12)
    # knurled split 6 mm shaft (EC11): 5.9 mm press fit, 11 mm deep
    shaft = Pos(0, 0, 5.5) * Cylinder(2.95, 11)
    k -= shaft
    k -= Pos(0, 9.5, 16) * Box(1.2, 5, 1.2)  # pointer notch
    return k


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    shell = build_shell(); base = build_base(); knob = build_knob()
    for name, part in (("deskcc_shell", shell), ("deskcc_base", base), ("deskcc_knob", knob)):
        export_stl(part, f"{out}/{name}.stl", tolerance=0.02, angular_tolerance=0.15)
        export_step(part, f"{out}/{name}.step")
        bb = part.bounding_box()
        print(name, "volume %.1f cm3" % (part.volume / 1000), "size", round(bb.size.X, 1), round(bb.size.Y, 1), round(bb.size.Z, 1))
    print("footprint W x D x H:", W, round(DEPTH, 1), round(max(p[1] for p in PTS), 1))
