#!/usr/bin/env python3
"""
Parakh Rover: body cover and camera mast. Parametric CadQuery model.

    python3 -m pip install cadquery
    python3 build_parts.py            # writes stl/ and step/ next to this file

All numbers in mm. Change the block below and re-run.

World frame (cover, assembled on the rover):
    x = right when you stand in front of the rover looking at it
    y = rearward, 0 at the lid's front edge
    z = up, 0 at the top of the lid's raised frame

Head frame (side view of the mast head):
    X = forward, 0 on the mast axis
    Z = up, 0 at the underside of the head floor

Board frame (ESP32-CAM):
    w = along the lens axis, 0 at the PCB's camera-side face, + toward the subject
    v = along the board, 0 at the SD-card end (top), + toward the antenna end (bottom)
    x = across the board, same as world x
"""
import math
from pathlib import Path

import cadquery as cq
from cadquery import Plane, Solid, Vector, Wire

# ---------------------------------------------------------------- rover
LID_W = 180.0            # lid width, from your 18 cm
LID_L = 260.0            # lid length, from your 26 cm
LID_THICK = 16.0         # raised frame top to lid underside
LID_PANEL_DROP = 4.0     # recessed lid panel below the raised frame
MAST_Y = 31.0            # mast axis behind the lid's front edge, on the line of the two old bolts
BOLT_SPACING_MIN = 44.6  # plate slots accept M4 bolts this far apart...
BOLT_SPACING_MAX = 59.4  # ...up to this

# ---------------------------------------------------------------- cover
FIT_CLEARANCE = 0.5      # per side, cover inside face to lid edge
WALL = 2.0               # side wall thickness
TOP = 2.4                # top plate thickness
SIDE_DROP = 65.0         # your 6.5 cm, measured down from the top of the lid
CORNER_R_IN = 4.0
WINDOW = 90.0            # your 9 x 9 cm square
WINDOW_Y0 = 8.0          # window front edge, behind the lid's front edge
RIB = 0.35               # how far the crush ribs stand off the wall
RIB_LEN = 14.0
REAR_CORNER_RISE = 17.0  # rear corners trimmed up this far, clear of the link bar
REAR_CORNER_RUN = 45.0   # along the side wall

# XT60 access: an arch in the bottom edge of one side wall
XT60_SIDE = -1           # -1 = the rover's own right (your right, looking from behind). +1 for the other side
XT60_Y = 185.0           # arch centre, behind the lid's front edge. The tray has no side wall this far back
XT60_W = 52.0            # room for a thumb and two fingers
XT60_H = 30.0            # up from the wall's bottom edge
XT60_R = 7.0

# ---------------------------------------------------------------- display (your measurements)
DISP_BODY_W, DISP_BODY_H = 46.0, 26.0
DISP_LIP_W, DISP_LIP_H = 48.0, 28.0
DISP_DEPTH = 20.0
DISP_SLOT_GAP = 0.2      # per side
DISP_LIP_RECESS = 0.6    # lip sinks this far into the wall, leaves a 1.4 mm panel for its clips
DISP_Z = -30.5           # slot centre. As high as it goes: the body clears the lid's underside by 1.5 mm

# ---------------------------------------------------------------- mast
STEM = 16.0              # square mast, outside
BORE = 12.0              # wire channel inside the mast
PLATE_W, PLATE_D, PLATE_T = 70.0, 28.0, 4.0
BOLT_SLOT_W = 5.4        # takes the existing M4 bolts (M5 also fits)
FLOOR_Z = 99.0           # head's underside above the plate's underside: 95 above the lid
COLLAR_FLARE = 7.0       # 45 deg flare under the flange
FLANGE_T = 3.0
FLANGE_HALF_X = 15.0     # across
FLANGE_HALF_Y = 12.5     # fore and aft
HEAD_SCREW_X = 10.4      # the 4 M3 screws holding the head to the flange
HEAD_SCREW_Y = (-8.5, 8.0)   # head-frame X of the rear and front pairs
PAD_Z_REAR, PAD_Z_FRONT = 3.6, 5.0   # tops of the head's screw pads, for M3 x 6

# ---------------------------------------------------------------- head: a plain rounded box
CAM_TILT = 10.0          # degrees the camera looks up from horizontal
FRONT_X = 14.5           # the face, ahead of the mast axis
HEAD_HALF = 25.2         # half width: 45.6 inside for the 45 mm HC-SR04
HEAD_H = 50.0
HEAD_R = 7.0             # outside corner radius, seen from the front
WALL_H = 2.4
FACE_CHAMFER = 1.5

# HC-SR04: low on the face, pins and plugs pointing down into the mast
US_EYE_X = 13.0          # transducers at +/- this
US_EYE_D = 17.0          # hole, for 16 mm cans
US_PCB_Z0 = 9.5          # PCB bottom edge
US_PCB_H = 20.0
US_PCB_T = 1.2
US_GAP = 3.8             # PCB sits this far behind the wall, room for the crystal
US_PIN_OFF = 3.0         # pin row behind the PCB's back
US_PLUG_T = 2.54
US_EYE_Z = US_PCB_Z0 + US_PCB_H / 2

# ESP32-CAM: behind the HC-SR04, SD-card end up, lens above the eyes, held by rails on the back plate
CAM_L = 40.5
CAM_W = 27.0
CAM_PCB_T = 1.2
LENS_V = 9.2             # lens centre from the SD-card end, on the board's centreline
PLUG_GAP = 0.43          # PCB's lower end to the HC-SR04 plugs
PCB_LOW_Z = 4.4          # PCB's lower end, camera-side face
RAIL_IN = 13.75          # 27.5 between the rails for the 27 mm board
RAIL_T = 2.0
LIP_IN = 12.85           # lips grip only the PCB's outer edge, clear of pins and solder joints
GROOVE_F, GROOVE_R = 0.05, -1.75   # groove in the rails, takes a 1.0 to 1.8 mm PCB
LIP_F = 1.4              # front lip stands this far ahead of the PCB
LIP_R = -2.6
SOCKET_D = 18.0          # lens opening on the face, about the same as the eyes
FUNNEL_W0 = 7.6          # funnel's small end, just below the barrel tip
FUNNEL_D0 = 10.4         # barrel is about 7.8; leaves float, the module is only taped on
FUNNEL_T = 1.0

BACK_GAP = 36.5          # face to the back plate's inside: pins, plugs and a wire bend fit in here
BACK_T = 2.4
PILOT_D = 2.6            # M3 thread-forming pilot
SCREW_D = 3.4
BOSS_X = 20.4            # back plate screws at +/- this
BOSS_Z = (5.3, 44.7)
PLUG_SLOT_HALF = 5.7     # slot in the head's floor: the HC-SR04 slides in with its jumpers on

OUT = Path(__file__).resolve().parent

c_t, s_t = math.cos(math.radians(CAM_TILT)), math.sin(math.radians(CAM_TILT))
N3 = Vector(0, -c_t, s_t)   # lens axis
A3 = Vector(0, s_t, c_t)    # along the board toward the SD-card end (up)

X_RIM = FRONT_X - BACK_GAP              # back plate's inside face, and the shell's rear rim
X_OUT = X_RIM - BACK_T                  # back plate's outside face
WALL_IN_X = FRONT_X - WALL_H            # inside of the face
US_FRONT = WALL_IN_X - US_GAP           # HC-SR04 PCB
US_BACK = US_FRONT - US_PCB_T
US_PIN_X = US_BACK - US_PIN_OFF
PCB_LOW_X = US_PIN_X - US_PLUG_T / 2 - PLUG_GAP  # ESP32-CAM PCB's lower end, camera-side face


# ---------------------------------------------------------------- helpers
def P(w, v):
    """Board coordinates to head side-view (X, Z)."""
    d = CAM_L - v
    return (PCB_LOW_X - d * s_t + w * c_t, PCB_LOW_Z + d * c_t + w * s_t)


def P3(w, v, x=0.0):
    """Board coordinates to the mast frame (origin mast axis, plate underside)."""
    X, Z = P(w, v)
    return Vector(x, -X, Z + FLOOR_Z)


def board_plane(w):
    return Plane(origin=P3(w, 0), xDir=(1, 0, 0), normal=(N3.x, N3.y, N3.z))


def side_prism(pts, x0, x1):
    """Side-view polygon in (X, Z) extruded across x0..x1."""
    return (cq.Workplane("YZ", origin=(x0, 0, 0))
            .polyline([(-X, Z + FLOOR_Z) for X, Z in pts]).close().extrude(x1 - x0))


def box(x0, x1, y0, y1, z0, z1):
    return (cq.Workplane("XY", origin=((x0 + x1) / 2, (y0 + y1) / 2, z0))
            .rect(x1 - x0, y1 - y0).extrude(z1 - z0))


def head_box(x0, x1, X0, X1, Z0, Z1):
    return box(x0, x1, -max(X0, X1), -min(X0, X1), Z0 + FLOOR_Z, Z1 + FLOOR_Z)


def board_rect(x0, x1, v0, v1, w0, w1):
    """Box in board coordinates: x0..x1 across, v0..v1 along, w0..w1 up the lens axis."""
    pts = [(x0, -v0), (x1, -v0), (x1, -v1), (x0, -v1)]
    return cq.Workplane(board_plane(w0)).polyline(pts).close().extrude(w1 - w0)


def chamfered_rect(x_half, y0, y1, c):
    """8-point rectangle, so lofted sections line up."""
    x, a, b = x_half, y0, y1
    return [(-x + c, a), (x - c, a), (x, a + c), (x, b - c), (x - c, b), (-x + c, b), (-x, b - c), (-x, a + c)]


def loft8(lower, z0, upper, z1):
    w0 = Wire.makePolygon([Vector(x, y, z0) for x, y in lower], close=True)
    w1 = Wire.makePolygon([Vector(x, y, z1) for x, y in upper], close=True)
    return cq.Workplane().add(Solid.makeLoft([w0, w1], True))


def head_prism(X_back, X_front, inset=0.0):
    """The head's rounded outline from the front, extruded fore and aft."""
    half, z0, z1 = HEAD_HALF - inset, inset, HEAD_H - inset
    return (cq.Workplane("XZ", origin=(0, -X_back, 0)).center(0, FLOOR_Z + (z0 + z1) / 2)
            .rect(2 * half, z1 - z0).extrude(X_front - X_back).edges("|Y").fillet(HEAD_R - inset))


def cyl_x(d, X0, X1, x, Z):
    """Cylinder along the head's fore-and-aft axis."""
    return Solid.makeCylinder(d / 2, abs(X1 - X0), Vector(x, -max(X0, X1), Z + FLOOR_Z), Vector(0, 1, 0))


# ---------------------------------------------------------------- mast: plate, stem, collar
def build_mast():
    half = STEM / 2
    plate = cq.Workplane("XY").rect(PLATE_W, PLATE_D).extrude(PLATE_T).edges("|Z").fillet(3.0)
    slot_c = (BOLT_SPACING_MIN + BOLT_SPACING_MAX) / 4
    slot_len = (BOLT_SPACING_MAX - BOLT_SPACING_MIN) / 2 + BOLT_SLOT_W - 4.0   # centre range for an M4
    for sx in (-1, 1):
        plate = plate.cut(cq.Workplane("XY", origin=(sx * slot_c, 0, -1))
                          .slot2D(slot_len + BOLT_SLOT_W, BOLT_SLOT_W).extrude(PLATE_T + 2))
    stem_sec = chamfered_rect(half, -half, half, 1.5)
    base = loft8(chamfered_rect(13, -11, 11, 1.5), PLATE_T, chamfered_rect(half, -half, half, 1.5), PLATE_T + 5)
    z_flange = FLOOR_Z - FLANGE_T
    z_collar = z_flange - COLLAR_FLARE
    stem = (cq.Workplane("XY", origin=(0, 0, PLATE_T + 5)).polyline(stem_sec).close()
            .extrude(z_collar - PLATE_T - 5))
    flange_sec = chamfered_rect(FLANGE_HALF_X, -FLANGE_HALF_Y, FLANGE_HALF_Y, 2.5)
    collar = loft8(stem_sec, z_collar, flange_sec, z_flange)
    collar = collar.union(cq.Workplane("XY", origin=(0, 0, z_flange)).polyline(flange_sec).close().extrude(FLANGE_T))
    # the head's 4 screws come up from underneath: heads sit in recesses in the flare
    for sx in (-1, 1):
        for X in HEAD_SCREW_Y:
            collar = collar.cut(cq.Workplane("XY", origin=(sx * HEAD_SCREW_X, -X, z_collar - 1))
                                .circle(2.95).extrude(z_flange - z_collar + 1))
            collar = collar.cut(cq.Workplane("XY", origin=(sx * HEAD_SCREW_X, -X, z_flange - 1))
                                .circle(SCREW_D / 2).extrude(FLANGE_T + 2))
    body = plate.union(base).union(stem).union(collar)
    return body.cut(box(-BORE / 2, BORE / 2, -BORE / 2, BORE / 2, -1, FLOOR_Z + 1))


# ---------------------------------------------------------------- head shell
def build_head():
    outer = head_prism(X_RIM, FRONT_X).faces("<Y").edges().chamfer(FACE_CHAMFER)
    shell = outer.cut(head_prism(X_RIM - 1, WALL_IN_X, inset=WALL_H))
    side_in = HEAD_HALF - WALL_H

    # lens funnel: keeps the inside of the head out of sight and the wall out of the picture
    X_axis = P(0, LENS_V)[0]
    w_face = (FRONT_X - X_axis) / c_t
    w_far = w_face + 3.0

    def r_funnel(w):
        return FUNNEL_D0 / 2 + (SOCKET_D - FUNNEL_D0) / 2 * (w - FUNNEL_W0) / (w_face - FUNNEL_W0)
    origin = P3(FUNNEL_W0, LENS_V)
    h = w_far - FUNNEL_W0
    funnel_out = Solid.makeCone(r_funnel(FUNNEL_W0) + FUNNEL_T, r_funnel(w_far) + FUNNEL_T, h, origin, N3)
    shell = shell.union(cq.Workplane().add(funnel_out).intersect(outer))

    for sx in (-1, 1):
        x0, x1 = sorted((sx * (side_in - 1.6), sx * (side_in + 0.2)))
        # HC-SR04 lands on ribs at the ends of its PCB, clear of the crystal and cans
        shell = shell.union(head_box(x0, x1, US_FRONT, WALL_IN_X + 0.2, WALL_H - 0.2, US_PCB_Z0 + US_PCB_H + 3))
        # corner columns for the back plate's screws, clear of the HC-SR04's path
        x0, x1 = sorted((sx * 18.0, sx * (side_in + 0.2)))
        shell = shell.union(head_box(x0, x1, X_RIM, WALL_IN_X + 0.2, WALL_H - 0.2, 8.4))
        shell = shell.union(head_box(x0, x1, X_RIM, WALL_IN_X + 0.2, 39.6, HEAD_H - WALL_H + 0.2))
        # pads for the flange's screws. Low at the rear, where the camera board sweeps over as the back plate closes
        x0, x1 = sorted((sx * 8.0, sx * 14.0))
        shell = shell.union(head_box(x0, x1, HEAD_SCREW_Y[1] - 3.5, WALL_IN_X + 0.2, WALL_H - 0.2, PAD_Z_FRONT))
        x0, x1 = sorted((sx * 8.0, sx * 12.6))
        X_s = HEAD_SCREW_Y[0]
        shell = shell.union(head_box(x0, x1, X_s - 3.5, X_s + 3.5, WALL_H - 0.2, PAD_Z_REAR))
        # low rib under the PCB's lower end, so the board can't slide down out of its rails
        shell = shell.union(head_box(x0, x1, -1.0, 3.2, WALL_H - 0.2, P(-CAM_PCB_T, CAM_L)[1] - 0.4))

    # wire channel through the floor, with a slot out to the back for the HC-SR04's plugs
    shell = shell.cut(head_box(-BORE / 2, BORE / 2, -BORE / 2, BORE / 2, -1, WALL_H + 0.5))
    shell = shell.cut(head_box(-PLUG_SLOT_HALF, PLUG_SLOT_HALF, X_RIM - 2, 0, -1, WALL_H + 0.5))

    # eyes
    for sx in (-1, 1):
        shell = shell.cut(cyl_x(US_EYE_D, FRONT_X + 1, US_FRONT, sx * US_EYE_X, US_EYE_Z))

    # lens opening
    funnel_in = Solid.makeCone(r_funnel(FUNNEL_W0), r_funnel(w_far), h, origin, N3)
    shell = shell.cut(funnel_in)

    # pilots: back plate screws, and the flange's screws from below
    for sx in (-1, 1):
        for Z in BOSS_Z:
            shell = shell.cut(cyl_x(PILOT_D, X_RIM - 1, X_RIM + 9.0, sx * BOSS_X, Z))
        for X, z_top in zip(HEAD_SCREW_Y, (PAD_Z_REAR, PAD_Z_FRONT)):
            shell = shell.cut(cq.Workplane("XY", origin=(sx * HEAD_SCREW_X, -X, FLOOR_Z - 1))
                              .circle(PILOT_D / 2).extrude(z_top + 1 - 0.4))
    return shell


# ---------------------------------------------------------------- back plate, carries the ESP32-CAM
def build_head_back():
    plate = head_prism(X_OUT, X_RIM)
    base = X_RIM - 0.2

    for sx in (-1, 1):
        # rails for the ESP32-CAM: it slides up in from below, SD-card end first, plugs already on
        P_low, P_up = P(LIP_F, CAM_L + 0.5), P(LIP_F, -1.6)
        x0, x1 = sorted((sx * RAIL_IN, sx * (RAIL_IN + RAIL_T)))
        plate = plate.union(side_prism([P_low, P_up, (base, P_up[1]), (base, P_low[1])], x0, x1))
        x0, x1 = sorted((sx * LIP_IN, sx * (RAIL_IN + 0.1)))
        plate = plate.union(board_rect(x0, x1, -1.6, CAM_L + 0.5, GROOVE_F, LIP_F))
        plate = plate.union(board_rect(x0, x1, -1.6, CAM_L + 0.5, LIP_R, GROOVE_R))
        # low bumps in the groove keep a thinner PCB from rattling
        for v0 in (6.0, 30.0):
            bump = [P(GROOVE_R - 0.05, v0 - 2.5), P(GROOVE_R + 0.4, v0), P(GROOVE_R - 0.05, v0 + 2.5)]
            plate = plate.union(side_prism(bump, x0, x1))
        # stop at the top of the groove
        x0s, x1s = sorted((sx * 11.6, sx * (RAIL_IN + 0.1)))
        plate = plate.union(board_rect(x0s, x1s, -1.6, -0.3, GROOVE_R - 0.05, GROOVE_F + 0.05))
        # ribs press the HC-SR04's PCB onto its landing ribs, outside its transducer pins
        x0, x1 = sorted((sx * 19.0, sx * 21.8))
        plate = plate.union(head_box(x0, x1, base, US_BACK - 0.2, US_EYE_Z - 6.0, US_EYE_Z + 6.0))

    # tab that fills the plug slot in the head's floor
    plate = plate.union(head_box(-PLUG_SLOT_HALF + 0.2, PLUG_SLOT_HALF - 0.2, base, -BORE / 2 - 0.4, 0.2, WALL_H - 0.2))

    # screw clearance holes and a few vents behind the camera
    for sx in (-1, 1):
        for Z in BOSS_Z:
            plate = plate.cut(cyl_x(SCREW_D, X_OUT - 1, X_RIM + 0.5, sx * BOSS_X, Z))
    for Z in (31.0, 34.5, 38.0):
        plate = plate.cut(head_box(-9, 9, X_OUT - 1, X_RIM + 0.1, Z - 0.9, Z + 0.9))
    return plate


# ---------------------------------------------------------------- cover
def cover_extents():
    xi = LID_W / 2 + FIT_CLEARANCE
    return xi, xi + WALL, -FIT_CLEARANCE, LID_L + FIT_CLEARANCE, -FIT_CLEARANCE - WALL, LID_L + FIT_CLEARANCE + WALL


def rear_corner_cut(sx, y_rear, x_wall):
    a = REAR_CORNER_RISE / x_wall
    b = REAR_CORNER_RISE / REAR_CORNER_RUN

    def z(x, y):
        return -SIDE_DROP + a * abs(x) + b * (y - y_rear)
    x_far, y_far = x_wall + 8, y_rear + 8
    plan = [(0, y_rear), (sx * x_far, y_rear - REAR_CORNER_RUN * x_far / x_wall), (sx * x_far, y_far), (0, y_far)]
    bottom = Wire.makePolygon([Vector(x, y, -SIDE_DROP - 6) for x, y in plan], close=True)
    top = Wire.makePolygon([Vector(x, y, z(x, y)) for x, y in plan], close=True)
    return cq.Workplane().add(Solid.makeLoft([bottom, top], True))


def build_cover():
    xi, xo, yi0, yi1, yo0, yo1 = cover_extents()
    cy = LID_L / 2
    outer = (cq.Workplane("XY", origin=(0, cy, -SIDE_DROP)).rect(2 * xo, yo1 - yo0).extrude(SIDE_DROP + TOP)
             .edges("|Z").fillet(CORNER_R_IN + WALL)
             .faces(">Z").edges().chamfer(1.2))
    inner = (cq.Workplane("XY", origin=(0, cy, -SIDE_DROP - 1)).rect(2 * xi, yi1 - yi0).extrude(SIDE_DROP + 1)
             .edges("|Z").fillet(CORNER_R_IN))
    cover = outer.cut(inner)

    # lead-in chamfer on the inside bottom edge
    sel = cq.selectors.BoxSelector((-xi - 0.1, yi0 - 0.1, -SIDE_DROP - 0.2), (xi + 0.1, yi1 + 0.1, -SIDE_DROP + 0.2),
                                   boundingbox=True)
    cover = cover.edges(sel).chamfer(0.8)

    # the 90 x 90 window
    window = (cq.Workplane("XY", origin=(0, WINDOW_Y0 + WINDOW / 2, -1)).rect(WINDOW, WINDOW).extrude(TOP + 2)
              .edges("|Z").fillet(3.0))
    cover = cover.cut(window)

    # crush ribs where the walls meet the lid's edge: snug fit that's easy to shave
    for y in (50.0, cy, 210.0):
        for sx in (-1, 1):
            pts = [(sx * (xi + 0.2), 0.1), (sx * (xi - RIB), 0.1), (sx * (xi - RIB), -RIB_LEN + 2), (sx * (xi + 0.2), -RIB_LEN)]
            rib = cq.Workplane("XZ", origin=(0, y + 2, 0)).polyline(pts).close().extrude(4.0)
            cover = cover.union(rib)
    for x in (-60.0, 60.0):
        for yw, sy in ((yi0, -1), (yi1, 1)):
            pts = [(yw + sy * 0.2, 0.1), (yw - sy * RIB, 0.1), (yw - sy * RIB, -RIB_LEN + 2), (yw + sy * 0.2, -RIB_LEN)]
            rib = cq.Workplane("YZ", origin=(x - 2, 0, 0)).polyline(pts).close().extrude(4.0)
            cover = cover.union(rib)

    # display slot in the rear wall, viewed from behind the rover
    sw, sh = DISP_BODY_W + 2 * DISP_SLOT_GAP, DISP_BODY_H + 2 * DISP_SLOT_GAP
    lw, lh = DISP_LIP_W + 2 * 0.3, DISP_LIP_H + 2 * 0.3
    cover = cover.cut(box(-sw / 2, sw / 2, yi1 - 1, yo1 + 1, DISP_Z - sh / 2, DISP_Z + sh / 2))
    cover = cover.cut(box(-lw / 2, lw / 2, yo1 - DISP_LIP_RECESS, yo1 + 1, DISP_Z - lh / 2, DISP_Z + lh / 2))

    # rear corners trimmed clear of the link bar's travel
    for sx in (-1, 1):
        cover = cover.cut(rear_corner_cut(sx, yo1, xo))

    # XT60 access arch, open at the wall's bottom edge so it prints without bridging
    x0, x1 = sorted((XT60_SIDE * (xi - 1), XT60_SIDE * (xo + 1)))
    arch = (box(x0, x1, XT60_Y - XT60_W / 2, XT60_Y + XT60_W / 2, -SIDE_DROP - 5, -SIDE_DROP + XT60_H)
            .edges("|X").edges(">Z").fillet(XT60_R))
    return cover.cut(arch)


def split_cover(cover, y=130.0, kerf=0.1):
    """Two halves for printers under 266 mm. The joint is a vertical cut in plan, so both
    halves still print with no supports: dovetails in the top, half-lapped walls."""
    xi, xo, *_ = cover_extents()
    xm = (xi + xo) / 2
    xs = xi - 2.5
    pts = [(-xo - 20, -40), (xo + 20, -40), (xo + 20, y - 12), (xm, y - 12), (xm, y + 12), (xs, y + 12), (xs, y)]
    for c in (55.0, 0.0, -55.0):
        pts += [(c + 6, y), (c + 9, y + 10), (c - 9, y + 10), (c - 6, y)]
    pts += [(-xs, y), (-xs, y + 12), (-xm, y + 12), (-xm, y - 12), (-xo - 20, y - 12)]

    def region(d):
        return (cq.Workplane("XY", origin=(0, 0, -SIDE_DROP - 10)).polyline(pts).close()
                .offset2D(d, "intersection").extrude(SIDE_DROP + TOP + 20))
    return cover.intersect(region(-kerf)), cover.cut(region(kerf))


def build_display_coupon():
    """Small test print of the display slot, same wall and orientation as the real cover."""
    w, h = DISP_LIP_W + 16, DISP_LIP_H + 16
    wall = box(-w / 2, w / 2, 0, WALL, 0, h)
    foot = box(-w / 2, w / 2, 0, 18, 0, 3)
    part = wall.union(foot)
    zc = h / 2 + 1.5
    sw, sh = DISP_BODY_W + 2 * DISP_SLOT_GAP, DISP_BODY_H + 2 * DISP_SLOT_GAP
    lw, lh = DISP_LIP_W + 2 * 0.3, DISP_LIP_H + 2 * 0.3
    part = part.cut(box(-sw / 2, sw / 2, -1, WALL + 1, zc - sh / 2, zc + sh / 2))
    part = part.cut(box(-lw / 2, lw / 2, -1, DISP_LIP_RECESS, zc - lh / 2, zc + lh / 2))
    return part


# ---------------------------------------------------------------- poses
def mast_to_world(wp):
    return wp.translate((0, MAST_Y, -LID_PANEL_DROP))


def cover_print_pose(wp):
    """Top face on the bed."""
    return wp.rotate((0, 0, 0), (1, 0, 0), 180).translate((0, 0, TOP))


def head_print_pose(wp):
    """Face on the bed, open back up."""
    return wp.rotate((0, 0, 0), (1, 0, 0), 90).translate((0, 0, FRONT_X))


def head_back_print_pose(wp):
    """Outside face on the bed, rails up."""
    return wp.rotate((0, 0, 0), (1, 0, 0), -90).translate((0, 0, -X_OUT))


def build_all():
    print("building mast ...")
    mast = build_mast()
    print("building head ...")
    head = build_head()
    print("building head back ...")
    head_back = build_head_back()
    print("building cover ...")
    cover = build_cover()
    print("splitting cover ...")
    front, rear = split_cover(cover)
    print("building display test coupon ...")
    coupon = build_display_coupon()
    return dict(mast=mast, head=head, head_back=head_back, cover=cover, cover_front=front, cover_rear=rear,
                coupon=coupon)


def export_all(parts):
    stl, step = OUT / "stl", OUT / "step"
    stl.mkdir(exist_ok=True)
    step.mkdir(exist_ok=True)
    tol = dict(tolerance=0.02, angularTolerance=0.12)
    cq.exporters.export(parts["mast"], str(stl / "mast.stl"), **tol)
    cq.exporters.export(head_print_pose(parts["head"]), str(stl / "head_shell.stl"), **tol)
    cq.exporters.export(head_back_print_pose(parts["head_back"]), str(stl / "head_back.stl"), **tol)
    cq.exporters.export(cover_print_pose(parts["cover"]), str(stl / "body_cover_one_piece.stl"), **tol)
    cq.exporters.export(cover_print_pose(parts["cover_front"]), str(stl / "body_cover_split_front.stl"), **tol)
    cq.exporters.export(cover_print_pose(parts["cover_rear"]), str(stl / "body_cover_split_rear.stl"), **tol)
    cq.exporters.export(parts["coupon"], str(stl / "test_display_slot.stl"), **tol)
    # STEP files stay in the assembled pose, so they line up when imported together
    cq.exporters.export(mast_to_world(parts["mast"]), str(step / "mast.step"))
    cq.exporters.export(mast_to_world(parts["head"]), str(step / "head_shell.step"))
    cq.exporters.export(mast_to_world(parts["head_back"]), str(step / "head_back.step"))
    cq.exporters.export(parts["cover"], str(step / "body_cover.step"))


if __name__ == "__main__":
    all_parts = build_all()
    export_all(all_parts)
    for name, p in all_parts.items():
        s = p.val()
        bb = s.BoundingBox()
        print(f"{name:12s} {len(p.solids().vals())} solid  vol {s.Volume()/1000:7.1f} cm3  "
              f"bbox {bb.xlen:6.1f} x {bb.ylen:6.1f} x {bb.zlen:6.1f}")
