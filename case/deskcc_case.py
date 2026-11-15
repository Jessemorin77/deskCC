"""DeskCC enclosure v0 - parametric (build123d).

Side profile: low front deck (knobs + keys) rising into a tilted screen face.
Parts: shell (top body), base plate, knob x2. Units: mm.
Coordinates: X = width (user's right +), Y = depth (front 0 -> back +), Z = up.
"""
import math, sys
from build123d import *

# ---------------- parameters ----------------
W = 146.0          # overall width
WALL = 2.5
FRONT_H = 18.0     # height of the front edge
DECK_LEN = 50.0    # length of the control deck along its slope
DECK_ANG = 8.0     # deck slope (deg from horizontal)
FACE_ANG = 62.0    # screen face angle (deg from horizontal)
FACE_LEN = 94.0    # screen face length along slope
TOP_T = 26.0       # thickness of the top cap (perpendicular to face)
BASE_T = 2.5

# CrowPanel P4 5" (from Elecrow STEP/brd). Board coords: x 0..132, y 0..80.3,
# display front at z=-7.3, PCB -1.6..0, parts on back z>0.
BOARD_W, BOARD_H = 132.0, 80.3
DISP_T = 5.7                         # display module thickness (front of PCB)
BOARD_Y0 = 7.0                       # board bottom edge position along face
MOUNT_HOLES = [(3, 3), (3, 77.3), (129, 3), (129, 77.3)]
DISP_CENTER = (66.26, 40.15)         # display module centre (board coords)
WINDOW = (110.0, 67.0)               # bezel opening (active area 108 x 65 + margin)
USB_NATIVE = (31.55, 1.11)           # J16 (board y, board z) -> PC data port
USB_UART = (48.55, 1.11)             # J1 CH340 flash/log port
BTN_BOOT_RST = [(27.14, 1.15), (33.64, 1.15)]   # K3/K4 side buttons on x=0 edge

# Controls
CTRL_S = 25.0                        # control centre along deck
KNOB_X = 50.0
KEY_PITCH = 19.05
RING_OD, RING_ID = 37.0, 23.0        # 12-LED WS2812 ring (nominal)
RING_POCKET_D = 37.4                 # fit test v0: 38.2 pocket left ~1 mm slop -> snug
ENC_HOLE_D = 7.4                     # EC11 M7 bushing
ENC_TAB_R, ENC_TAB_W, ENC_TAB_L, ENC_TAB_DEPTH = 6.0, 2.0, 1.8, 1.6  # v1 was 2.6x2.4: loose  # anti-rotation tab pocket (underside)
USB_SLOT = (13.0, 7.5, 2.4)          # straight rounded slot for the plug overmold (len, height, corner r)

d, f = math.radians(DECK_ANG), math.radians(FACE_ANG)


def profile_pts():
    A = (0.0, 0.0)
    B = (0.0, FRONT_H)
    C = (B[0] + DECK_LEN * math.cos(d), B[1] + DECK_LEN * math.sin(d))
    D = (C[0] + FACE_LEN * math.cos(f), C[1] + FACE_LEN * math.sin(f))
    E = (D[0] + TOP_T * math.sin(f), D[1] - TOP_T * math.cos(f))
    F = (E[0], 0.0)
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
    """LED ring pocket (from the underside, leaves ~1.2 mm skin) + 4 glow windows. Origin = deck top surface."""
    p = Pos(0, 0, -WALL + 0.65) * (Cylinder(RING_POCKET_D / 2, 1.3) - Cylinder(RING_ID / 2 - 0.3, 1.3))
    ring = Cylinder(16.4, 6) - Cylinder(13.8, 6)
    for a in (45, 135, 225, 315):
        ring -= Rot(0, 0, a) * Pos(15, 0, 0) * Box(5, 2.5, 8)
    return p + ring


def ring_collar():
    """Lip under the deck that captures the LED ring PCB when it's mounted LEDs-up (LEDs touch the skin,
    PCB hangs ~1.9 mm below the deck). Origin = deck top surface."""
    h = 2.2
    return Pos(0, 0, -WALL - h / 2 + 0.01) * (Cylinder(RING_POCKET_D / 2 + 1.6, h) - Cylinder(RING_POCKET_D / 2, h))


def encoder_cut():
    """M7 bushing hole + blind pocket for the EC11 anti-rotation tab (toward +y)."""
    hole = Cylinder(ENC_HOLE_D / 2, 10)
    tab = Pos(0, ENC_TAB_R, -WALL + ENC_TAB_DEPTH / 2 - 0.01) * Box(ENC_TAB_W, ENC_TAB_L, ENC_TAB_DEPTH)
    return hole + tab


def usb_slot(depth):
    """Rounded slot along local Z (length along Y)."""
    L, H, r = USB_SLOT
    return extrude(RectangleRounded(H, L, r), amount=depth / 2, both=True)


def build_shell():
    prof = Plane.YZ * Polygon(*PTS, align=None)
    outer = extrude(prof, amount=W / 2, both=True)
    try:
        outer = fillet(outer.edges().filter_by(Axis.X), radius=3)
    except Exception as e:
        print("fillet(x) skipped:", e)
    inner_face = offset(prof, amount=-WALL)
    inner = extrude(inner_face, amount=W / 2 - WALL, both=True)
    shell = outer - inner
    # open bottom
    shell -= Pos(0, DEPTH / 2, WALL / 2) * Box(W - 2 * WALL, DEPTH - 2 * WALL, WALL + 2)

    # --- screen window (chamfered bezel) ---
    wx = BOARD_W / 2 - DISP_CENTER[0]
    wy = BOARD_Y0 + DISP_CENTER[1]
    shell -= FACE.location * Pos(wx, wy, 0) * Box(WINDOW[0], WINDOW[1], 3 * WALL)
    shell -= FACE.location * Pos(wx, wy, 0) * extrude(
        Rectangle(WINDOW[0] + 2.4, WINDOW[1] + 2.4), amount=-1.2, taper=45)

    # --- board standoffs (M3 self-tap, 2.5 mm pilot) ---
    for bx, by in MOUNT_HOLES:
        x, y, _ = board_to_face(bx, by, 0)
        boss = FACE.location * Pos(x, y, -WALL - DISP_T / 2 + 0.01) * Cylinder(3.0, DISP_T)
        hole = FACE.location * Pos(x, y, -WALL - DISP_T / 2 - 0.5) * Cylinder(1.25, DISP_T)
        shell = shell + boss - hole
    # keep standoffs clear of the display module edge (0.3 mm clearance)
    dcx = BOARD_W / 2 - DISP_CENTER[0]
    shell -= FACE.location * Pos(dcx, BOARD_Y0 + DISP_CENTER[1], -WALL - DISP_T / 2 - 0.01) * Box(120.7 + 0.6, 76.3 + 0.6, DISP_T)

    # --- side openings: USB-C x2, BOOT/RST pinholes (board x=0..132 -> left wall at x=-66) ---
    for by, bz in (USB_NATIVE, USB_UART):
        x, y, z = board_to_face(132, by, bz)
        side = -W / 2
        # one straight slot through the wall, big enough for the plug's overmold
        shell -= FACE.location * Pos(side, y, z) * Rot(0, 90, 0) * usb_slot(12)
    for by, bz in BTN_BOOT_RST:
        x, y, z = board_to_face(0, by, bz)
        shell -= FACE.location * Pos(W / 2, y, z) * Rot(0, 90, 0) * Cylinder(1.3, 12)

    # --- control deck ---
    for sx in (-KNOB_X, KNOB_X):
        at = DECK.location * Pos(sx, CTRL_S, 0)
        shell -= at * encoder_cut()
        shell -= at * ring_pocket()
        shell += at * ring_collar()
    for i in (-1, 0, 1):
        at = DECK.location * Pos(i * KEY_PITCH, CTRL_S, 0)
        shell -= at * Box(14.0, 14.0, 10)                      # MX plate cutout
        shell -= at * Pos(0, 0, -WALL + 0.5) * Box(16.0, 16.0, 1.0)  # thin to 1.5 mm plate

    # --- base screw bosses ---
    for bx in (-(W / 2 - WALL - 3.5), W / 2 - WALL - 3.5):
        for by in (WALL + 3.5, DEPTH - WALL - 3.5):
            shell = shell + Pos(bx, by, 5) * Cylinder(3.5, 10) - Pos(bx, by, 5) * Cylinder(1.25, 10.5)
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
