"""Protected Area (Inside-Plant) Campus Realism Builder for San Onofre (SONGS).

Transforms the inside of the Protected Area (x = -66..+110, y = -148..+148) from empty grade
into an authentic, high-detail nuclear power station industrial campus:
  - Paved concrete yard apron + internal asphalt road network with curbs, lane lines & crosswalks
  - Covered green-striped pedestrian walkway & overhead wayfinding gantries from SAF -> Control Bldg / MCR
  - Overhead steel pipe bridges & tiered cable-tray galleries connecting Control, Radwaste, Tanks & Aux
  - Central Main Step-Up (GSU) Transformer Bay with concrete blast firewalls, bushings & iso-phase bus ducts
  - RCA radiation checkpoints, emergency eyewash/shower stations, pressurized gas bottle cages,
    electric plant utility carts under canopies, fire PIVs/hydrants, concrete cable trenches & floodlight towers.
"""
import math
from lib import *
from kit import *
from kit2 import pipe_rack_run

Z = 10.0


def _road_strip(mb, mrk, x0, y0, x1, y1, w=6.8, z=Z + 0.025, center_yellow=True, edge_white=True):
    """Straight asphalt road segment with concrete curbs and painted lane markings."""
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    if L < 0.2:
        return
    ang = math.atan2(dy, dx)
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    nx, ny = -dy / L, dx / L
    # Asphalt carriageway
    box(mb, mx, my, z - 0.02, L, w, 0.045, 'asphalt', rot=ang)
    # Concrete curbs along both sides
    for sg in (-1.0, 1.0):
        cx = mx + nx * sg * (w * 0.5 + 0.14)
        cy = my + ny * sg * (w * 0.5 + 0.14)
        box(mb, cx, cy, z - 0.01, L, 0.28, 0.11, 'concrete', rot=ang)
    # White edge stripes
    if edge_white:
        for sg in (-1.0, 1.0):
            ex = mx + nx * sg * (w * 0.5 - 0.22)
            ey = my + ny * sg * (w * 0.5 - 0.22)
            box(mrk, ex, ey, z + 0.028, L, 0.11, 0.008, 'road_line_white', rot=ang)
    # Double yellow centerline
    if center_yellow:
        for sg in (-0.09, 0.09):
            cx = mx + nx * sg
            cy = my + ny * sg
            box(mrk, cx, cy, z + 0.028, L, 0.09, 0.008, 'road_line_yellow', rot=ang)


def _crosswalk(mrk, cx, cy, w=3.2, span=6.4, rot=0.0, z=Z + 0.056):
    """High-visibility painted zebra pedestrian crosswalk."""
    c, s = math.cos(rot), math.sin(rot)
    n = max(4, int(span / 0.85))
    for i in range(n):
        off = -span * 0.5 + (i + 0.5) * (span / n)
        px = cx - s * off
        py = cy + c * off
        box(mrk, px, py, z, w, 0.42, 0.008, 'road_line_white', rot=rot)


def _walkway_strip(mb, mrk, x0, y0, x1, y1, w=2.4, z=Z + 0.032, covered=False):
    """Nuclear plant safety-green pedestrian walkway with bright yellow border stripes (+ optional canopy)."""
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    if L < 0.2:
        return
    ang = math.atan2(dy, dx)
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    nx, ny = -dy / L, dx / L
    # Concrete base + green painted non-slip walkway surface + yellow safety edges
    box(mb, mx, my, z - 0.02, L, w + 0.20, 0.04, 'concrete_new', rot=ang)
    box(mrk, mx, my, z + 0.022, L, w - 0.24, 0.008, 'steel_paint_green', rot=ang)
    for sg in (-1.0, 1.0):
        ex = mx + nx * sg * (w * 0.5 - 0.06)
        ey = my + ny * sg * (w * 0.5 - 0.06)
        box(mrk, ex, ey, z + 0.025, L, 0.12, 0.008, 'paint_yellow', rot=ang)
    if covered:
        # Galvanized steel pedestrian canopy with posts every 5 m + recessed LED strip under roof
        n_bays = max(2, int(L / 5.0))
        for i in range(n_bays + 1):
            t = i / n_bays
            px, py = x0 + dx * t, y0 + dy * t
            for sg in (-1.0, 1.0):
                bx = px + nx * sg * (w * 0.5 + 0.12)
                by = py + ny * sg * (w * 0.5 + 0.12)
                box(mb, bx, by, Z, 0.12, 0.12, 3.15, 'steel_dark', rot=ang)
                box(mb, bx, by, Z, 0.24, 0.24, 0.16, 'concrete', rot=ang)
            box(mb, px, py, Z + 3.08, 0.14, w + 0.45, 0.14, 'steel_galv', rot=ang)
        box(mb, mx, my, Z + 3.20, L + 0.4, w + 0.70, 0.12, 'corrugated', rot=ang)
        box(mb, mx, my, Z + 3.15, L - 0.6, 0.22, 0.04, 'lamp', rot=ang)
        for i in range(1, n_bays, 2):
            t = i / n_bays
            light(x0 + dx * t, y0 + dy * t, Z + 2.85, 1100.0, 850.0, (1.0, 0.97, 0.92))


def _wayfinding_gantry(mb, cx, cy, span, rot_deg, line1, line2=None):
    """Overhead galvanized steel wayfinding portal sign spanning a road or walkway."""
    ang = math.radians(rot_deg)
    c, s = math.cos(ang), math.sin(ang)
    nx, ny = -s, c
    h = 4.6
    for sg in (-1.0, 1.0):
        px = cx + nx * sg * (span * 0.5)
        py = cy + ny * sg * (span * 0.5)
        box(mb, px, py, Z, 0.45, 0.45, 0.55, 'concrete', rot=ang)
        box(mb, px, py, Z + 0.55, 0.22, 0.22, h - 0.55, 'steel_galv', rot=ang)
    # Overhead truss beam
    box(mb, cx, cy, Z + h - 0.22, 0.24, span + 0.4, 0.26, 'steel_galv', rot=ang)
    # Dual-sided high-contrast sign board (faces both +local X and -local X)
    box(mb, cx, cy, Z + h - 0.65, 0.14, span - 0.6, 1.15, 'steel_dark', rot=ang)
    sign(mb, line1, cx + c * 0.09, cy + s * 0.09, Z + h - 0.22, span - 0.9, 0.46, rot_deg, bg='paint_black', fg='paint_yellow', border='paint_white')
    sign(mb, line1, cx - c * 0.09, cy - s * 0.09, Z + h - 0.22, span - 0.9, 0.46, rot_deg + 180.0, bg='paint_black', fg='paint_yellow', border='paint_white')
    if line2:
        sign(mb, line2, cx + c * 0.09, cy + s * 0.09, Z + h - 0.68, span - 0.9, 0.34, rot_deg, bg='paint_black', fg='paint_white')
        sign(mb, line2, cx - c * 0.09, cy - s * 0.09, Z + h - 0.68, span - 0.9, 0.34, rot_deg + 180.0, bg='paint_black', fg='paint_white')


def _pipe_bridge(mb, x0, y0, x1, y1, z_deck=Z + 5.8, w=3.4, n_pipes=4, cables=True):
    """Elevated bolted-steel industrial pipe rack & cable-tray bridge with concrete pier footings."""
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    if L < 1.5:
        return
    ang = math.atan2(dy, dx)
    nx, ny = -dy / L, dx / L
    # Portal bents every 6.5 m
    n_bents = max(2, int(L / 6.5) + 1)
    for i in range(n_bents):
        t = i / max(1, n_bents - 1)
        px, py = x0 + dx * t, y0 + dy * t
        for sg in (-1.0, 1.0):
            bx = px + nx * sg * (w * 0.5)
            by = py + ny * sg * (w * 0.5)
            box(mb, bx, by, Z, 0.55, 0.55, 0.45, 'concrete', rot=ang)
            box(mb, bx, by, Z + 0.45, 0.24, 0.24, z_deck - Z + 0.85, 'steel_dark', rot=ang)
        # Crossbeams (lower pipe tier + upper cable-tray tier)
        box(mb, px, py, z_deck - 0.25, 0.24, w + 0.5, 0.26, 'steel_dark', rot=ang)
        box(mb, px, py, z_deck + 0.80, 0.20, w + 0.4, 0.20, 'steel_dark', rot=ang)
        # Diagonal knee braces
        for sg in (-1.0, 1.0):
            strut(mb, (px + nx * sg * (w * 0.5), py + ny * sg * (w * 0.5), z_deck - 1.3),
                  (px + nx * sg * (w * 0.2), py + ny * sg * (w * 0.2), z_deck - 0.25), 0.08, 'steel_dark')
    # Longitudinal side stringers
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    for sg in (-1.0, 1.0):
        box(mb, mx + nx * sg * (w * 0.5), my + ny * sg * (w * 0.5), z_deck - 0.18, L, 0.16, 0.22, 'steel_galv', rot=ang)
    # Process pipes on lower tier
    pipe_rack_run(mb, x0, y0, x1, y1, z_deck + 0.18, n=n_pipes, spacing=(w - 0.6) / max(1, n_pipes), r=0.22,
                  mats=('steel_insulation', 'steel', 'steel_insulation', 'steel_dark'))
    # Galvanized cable-tray ladders on upper tier
    if cables:
        for sg in (-0.75, 0.0, 0.75):
            cx = mx + nx * sg
            cy = my + ny * sg
            box(mb, cx, cy, z_deck + 1.02, L, 0.58, 0.09, 'steel_galv', rot=ang)
            box(mb, cx, cy, z_deck + 1.11, L, 0.46, 0.06, 'paint_black', rot=ang)


def _gsu_transformer_bay(mb, cx, cy):
    """Authentic 3-phase Main Step-Up (GSU) Transformer Bay with concrete blast firewalls,
    crushed-gravel oil containment basins, cooling radiator banks, bushings & iso-phase bus ducts!"""
    # Concrete perimeter curb + gravel oil-containment pad (40 m x 8.4 m between Unit 2 & Unit 3 Turbine Halls)
    box2(mb, cx - 20.0, cy - 4.2, cx + 20.0, cy + 4.2, Z, Z + 0.22, 'concrete')
    box2(mb, cx - 19.4, cy - 3.6, cx + 19.4, cy + 3.6, Z + 0.18, Z + 0.24, 'gravel')
    # 4 Tall precast concrete blast-firewalls separating the 3 single-phase/3-phase GSU units
    for fx in (cx - 19.2, cx - 6.6, cx + 6.6, cx + 19.2):
        box(mb, fx, cy, Z + 0.2, 0.55, 7.6, 5.2, 'concrete')
        box(mb, fx, cy, Z + 5.4, 0.68, 7.8, 0.16, 'concrete_new')
    # 3 Massive GSU Transformers (each in its own fire bay)
    for tx in (cx - 12.9, cx, cx + 12.9):
        # Concrete equipment pedestal
        box(mb, tx, cy, Z + 0.22, 6.2, 4.0, 0.35, 'concrete_new')
        # Main oil-filled steel tank
        box(mb, tx, cy, Z + 0.57, 5.2, 2.8, 3.6, 'steel_dark')
        # Cooling radiator fin banks on both N & S faces
        for sg in (-1.0, 1.0):
            for k in range(6):
                rx = tx - 2.0 + k * 0.80
                box(mb, rx, cy + sg * 1.75, Z + 0.95, 0.18, 0.68, 2.85, 'steel')
            # Header pipes into tank
            tube(mb, [(tx - 2.1, cy + sg * 1.60, Z + 3.65), (tx + 2.1, cy + sg * 1.60, Z + 3.65)], 0.12, 8, 'steel')
        # Overhead cylindrical oil conservator expansion tank + support legs
        tube(mb, [(tx - 2.1, cy + 0.7, Z + 4.95), (tx + 2.1, cy + 0.7, Z + 4.95)], 0.52, 14, 'steel')
        for lx in (-1.4, 1.4):
            box(mb, tx + lx, cy + 0.7, Z + 4.15, 0.14, 0.14, 0.75, 'steel_dark')
        # 3 Inclined High-Voltage Porcelain Bushings (230 kV output)
        for bx in (-1.5, 0.0, 1.5):
            strut(mb, (tx + bx, cy - 0.55, Z + 4.15), (tx + bx, cy - 0.95, Z + 6.45), 0.18, 'paint_white')
            for ring in range(5):
                zz = Z + 4.6 + ring * 0.36
                cyl(mb, tx + bx, cy - 0.65 - ring * 0.06, zz, 0.25, 0.08, 10, 'paint_white', cap_top=True)
        # Iso-phase generator bus ducts connecting North (Unit 3) & South (Unit 2) Turbine Halls!
        for bx in (-1.4, 0.0, 1.4):
            tube(mb, [(tx + bx, cy - 4.8, Z + 3.4), (tx + bx, cy - 1.4, Z + 3.4)], 0.34, 12, 'steel_galv')
            tube(mb, [(tx + bx, cy + 1.4, Z + 3.4), (tx + bx, cy + 4.8, Z + 3.4)], 0.34, 12, 'steel_galv')
    # Steel HV dead-end takeoff gantry over the GSU bay
    for gx in (cx - 16.0, cx, cx + 16.0):
        box(mb, gx, cy - 3.6, Z + 0.2, 0.36, 0.36, 10.5, 'steel_galv')
        box(mb, gx, cy + 3.6, Z + 0.2, 0.36, 0.36, 10.5, 'steel_galv')
        box(mb, gx, cy, Z + 10.4, 0.36, 7.8, 0.36, 'steel_galv')
    box(mb, cx, cy - 3.6, Z + 10.4, 32.8, 0.34, 0.36, 'steel_galv')
    sign(mb, "230 kV MAIN STEP-UP TRANSFORMER BAY  —  HIGH VOLTAGE", cx - 19.55, cy, Z + 3.4, 6.2, 0.48, 180.0, bg='paint_yellow', fg='paint_black', border='paint_red')


def _utility_cart(mb, cx, cy, z=Z, rot_deg=0.0, body_mat='paint_white'):
    """Detailed 3D electric nuclear-plant utility cart (golf-cart style with flatbed & safety beacon)."""
    loc = MB('cart')
    # Chassis & lower body
    box(loc, 0.0, 0.0, 0.28, 2.55, 1.24, 0.22, 'steel_dark')
    box(loc, 0.72, 0.0, 0.48, 0.95, 1.20, 0.48, body_mat)     # front cowl
    box(loc, -0.58, 0.0, 0.50, 1.25, 1.18, 0.32, 'steel_galv') # rear aluminum utility cargo bed
    # Bench seat & backrest
    box(loc, 0.05, 0.0, 0.52, 0.48, 1.08, 0.16, 'paint_black')
    box(loc, -0.15, 0.0, 0.72, 0.12, 1.08, 0.38, 'paint_black')
    # Steering column & wheel
    strut(loc, (0.58, 0.28, 0.65), (0.34, 0.28, 1.05), 0.03, 'paint_black')
    cyl(loc, 0.33, 0.28, 1.05, 0.16, 0.04, 10, 'paint_black')
    # Canopy roof & struts + clear windshield + amber safety strobe on roof
    for sx in (-0.28, 0.78):
        for sy in (-0.54, 0.54):
            box(loc, sx, sy, 0.92, 0.045, 0.045, 0.88, 'steel_dark')
    box(loc, 0.25, 0.0, 1.80, 1.35, 1.22, 0.07, body_mat)
    box(loc, 0.76, 0.0, 1.05, 0.04, 1.04, 0.68, 'glass')
    cyl(loc, 0.25, 0.0, 1.87, 0.07, 0.14, 10, 'car_amber', cap_top=True)
    # 4 Rubber wheels with steel hubs
    for wx in (-0.82, 0.82):
        for wy in (-0.60, 0.60):
            tube(loc, [(wx, wy - 0.09, 0.24), (wx, wy + 0.09, 0.24)], 0.24, 12, 'rubber')
            tube(loc, [(wx, wy - 0.10, 0.24), (wx, wy + 0.10, 0.24)], 0.12, 8, 'steel_galv')
    mb.merge(loc, cx, cy, z, math.radians(rot_deg))


def _cart_canopy(mb, cx, cy, rot_deg=0.0, n_carts=3):
    """Covered steel charging canopy with parked electric plant utility carts."""
    ang = math.radians(rot_deg)
    w = n_carts * 2.2 + 1.2
    loc = MB('ccan')
    box2(loc, -2.0, -w * 0.5, 2.0, w * 0.5, 0.0, 0.06, 'concrete_new')
    for sx in (-1.6, 1.6):
        for sy in (-w * 0.45, w * 0.45):
            box(loc, sx, sy, 0.06, 0.12, 0.12, 2.70, 'steel_dark')
    box(loc, 0.0, 0.0, 2.76, 3.8, w + 0.4, 0.12, 'corrugated')
    box(loc, 0.0, 0.0, 2.70, 0.28, w - 0.8, 0.04, 'lamp')
    mb.merge(loc, cx, cy, Z, ang)
    c, s = math.cos(ang), math.sin(ang)
    for k in range(n_carts):
        ly = -w * 0.5 + 1.7 + k * 2.2
        wx = cx - s * ly
        wy = cy + c * ly
        _utility_cart(mb, wx, wy, Z + 0.06, rot_deg, 'paint_white' if k % 2 == 0 else 'paint_yellow')


def _safety_shower(mb, cx, cy):
    """Bright safety-green emergency eyewash & deluge shower station on a yellow-striped concrete pad."""
    box(mb, cx, cy, Z, 1.5, 1.5, 0.05, 'paint_yellow')
    box(mb, cx, cy, Z + 0.05, 1.25, 1.25, 0.02, 'concrete_new')
    cyl(mb, cx, cy, Z + 0.07, 0.04, 2.35, 8, 'steel_paint_green')
    tube(mb, [(cx, cy, Z + 2.38), (cx + 0.45, cy, Z + 2.38), (cx + 0.45, cy, Z + 2.18)], 0.035, 8, 'steel_paint_green')
    cyl(mb, cx + 0.45, cy, Z + 2.08, 0.14, 0.10, 10, 'paint_yellow', cap_top=True)  # deluge shower bell
    cyl(mb, cx + 0.30, cy, Z + 1.02, 0.18, 0.10, 10, 'paint_yellow', cap_top=True)  # eyewash bowl
    box(mb, cx, cy, Z + 2.55, 0.06, 0.55, 0.36, 'steel_paint_green')                # green safety sign


def _gas_bottle_cage(mb, cx, cy, rot_deg=0.0):
    """Wire-mesh industrial compressed gas cylinder storage cage (N2, O2, H2 bottles + manifolds)."""
    ang = math.radians(rot_deg)
    loc = MB('gas')
    box2(loc, -2.4, -1.3, 2.4, 1.3, 0.0, 0.12, 'concrete')
    # Corner posts & roof
    for sx in (-2.2, 2.2):
        for sy in (-1.1, 1.1):
            box(loc, sx, sy, 0.12, 0.09, 0.09, 2.30, 'steel_dark')
    box(loc, 0.0, 0.0, 2.42, 4.7, 2.5, 0.10, 'corrugated')
    # Rear & side chainlink mesh panels
    loc.face([(-2.2, 1.1, 0.12), (2.2, 1.1, 0.12), (2.2, 1.1, 2.35), (-2.2, 1.1, 2.35)], 'chainlink', uvs=[(0, 0), (2, 0), (2, 1), (0, 1)])
    loc.face([(-2.2, -1.1, 0.12), (-2.2, 1.1, 0.12), (-2.2, 1.1, 2.35), (-2.2, -1.1, 2.35)], 'chainlink', uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    loc.face([(2.2, 1.1, 0.12), (2.2, -1.1, 0.12), (2.2, -1.1, 2.35), (2.2, 1.1, 2.35)], 'chainlink', uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    # Rows of pressurized steel gas cylinders with valve caps & safety retaining chain bar
    mats = ['steel_paint_green', 'steel', 'paint_red', 'steel_paint_blue']
    for row, ry in enumerate((-0.45, 0.45)):
        for k in range(8):
            bx = -1.75 + k * 0.50
            m = mats[(k // 2 + row) % len(mats)]
            cyl(loc, bx, ry, 0.12, 0.12, 1.38, 10, m, cap_top=True)
            cyl(loc, bx, ry, 1.50, 0.055, 0.16, 8, 'steel_galv', cap_top=True)
    box(loc, 0.0, -0.82, 0.95, 4.3, 0.05, 0.05, 'paint_yellow')
    # Crash bollards in front
    for bx in (-2.0, 0.0, 2.0):
        cyl(loc, bx, -1.65, 0.0, 0.10, 0.95, 8, 'paint_yellow', cap_top=True)
    mb.merge(loc, cx, cy, Z, ang)


def _rca_checkpoint(mb, cx, cy, rot_deg=0.0, label="RADIATION CONTROLLED AREA"):
    """Walk-through radiation portal frisker booth + yellow/black stanchions & dosimeter table."""
    ang = math.radians(rot_deg)
    loc = MB('rca')
    box2(loc, -1.6, -2.4, 1.6, 2.4, 0.0, 0.06, 'paint_yellow')
    box2(loc, -1.45, -2.25, 1.45, 2.25, 0.06, 0.075, 'tile_floor')
    # Dual walk-through whole-body gamma/beta portal monitor (RPM)
    for py in (-0.95, 0.95):
        box(loc, 0.0, py - 0.42, 0.07, 0.52, 0.16, 2.15, 'paint_yellow')
        box(loc, 0.0, py + 0.42, 0.07, 0.52, 0.16, 2.15, 'paint_yellow')
        box(loc, 0.0, py, 2.22, 0.56, 1.00, 0.22, 'mcr_bench_dark')
        box(loc, 0.0, py, 2.44, 0.16, 0.28, 0.10, 'mcr_led_green')
    # Dosimeter & frisker clip-on table on side
    box(loc, -0.85, 1.85, 0.07, 1.10, 0.60, 0.85, 'steel_galv')
    box(loc, -0.85, 1.85, 0.92, 0.36, 0.24, 0.14, 'paint_yellow')
    # Overhead RCA sign
    sign(loc, label, -0.32, 0.0, 2.65, 3.6, 0.38, 180.0, bg='paint_yellow', fg='paint_black', border='paint_black')
    mb.merge(loc, cx, cy, Z, ang)


def _floodlight_tower(mb, cx, cy):
    """15 m Protected Area high-mast quad-LED security floodlight tower."""
    box(mb, cx, cy, Z, 1.1, 1.1, 0.55, 'concrete')
    cyl(mb, cx, cy, Z + 0.55, 0.26, 14.5, 10, 'steel_galv', r_top=0.12)
    box(mb, cx, cy, Z + 15.0, 2.2, 0.35, 0.28, 'steel_dark')
    for ox in (-0.85, -0.28, 0.28, 0.85):
        box(mb, cx + ox, cy, Z + 15.25, 0.42, 0.38, 0.34, 'steel_dark')
        box(mb, cx + ox, cy + 0.18, Z + 15.25, 0.34, 0.06, 0.26, 'lamp')
    light(cx, cy, Z + 14.4, 14000.0, 4200.0, (0.95, 0.97, 1.0))


def _cable_trench(mb, x0, y0, x1, y1, w=1.15):
    """Flush precast concrete utility cable trench with checkered steel covers."""
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    if L < 0.5:
        return
    ang = math.atan2(dy, dx)
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    box(mb, mx, my, Z + 0.015, L, w + 0.24, 0.04, 'concrete', rot=ang)
    box(mb, mx, my, Z + 0.055, L - 0.1, w, 0.02, 'metal_plate', rot=ang)


def build_protected_area_yard(sb, asp, mrk, rng):
    """Build the complete, realistic Protected Area interior campus (roads, walkways, pipe bridges,
    GSU transformer bay, RCA checkpoints, utility carts, gas cages, floodlights, signage)."""
    # ================================================================ 1) CLEAN PAVED PROTECTED AREA CONCRETE YARD DECK
    # Continuous concrete industrial apron across the PA (no raw dirt/sand inside the nuclear fence!)
    box2(asp, -65.5, -147.5, 106.0, 147.5, Z - 0.04, Z + 0.015, 'concrete_worn', top='concrete_worn', bottom=False)

    # ================================================================ 2) INTERNAL PROTECTED AREA ASPHALT ROAD NETWORK
    # Vehicle Sally Port Entry Spur -> North PA Perimeter Avenue (y = -140.5, cleanly north of OSM raw-water tanks!)
    _road_strip(asp, mrk, -43.0, -163.5, -43.0, -93.0, w=6.8)
    _road_strip(asp, mrk, -46.0, -140.5,  -19.0, -140.5, w=6.6)
    _road_strip(asp, mrk,   0.5, -140.5,  101.5, -140.5, w=6.6)
    # West Perimeter Boulevard around Diesel U2 (-57, -112) & Unit 2 Containment (-20, -66)
    _road_strip(asp, mrk, -56.0, -93.0, -40.0, -93.0, w=6.6)
    _road_strip(asp, mrk, -56.0, -96.0, -56.0, -28.0, w=6.6)
    # Central Control Building North Plaza Boulevard (leads right past Control Building North Entrance at (-43, -18)!)
    _road_strip(asp, mrk, -59.2, -28.0, 10.0, -28.0, w=6.8)
    # South Mirror: Control Building South Plaza Boulevard & Unit 3 West Spine
    _road_strip(asp, mrk, -59.2,  28.0, 10.0,  28.0, w=6.8)
    _road_strip(asp, mrk, -56.0,  28.0, -56.0,  96.0, w=6.6)
    _road_strip(asp, mrk, -56.0,  93.0, -40.0,  93.0, w=6.6)
    _road_strip(asp, mrk, -43.0,  93.0, -43.0, 134.0, w=6.6)
    _road_strip(asp, mrk, -56.0, 134.0, 101.5, 134.0, w=6.8)
    # Central North-South Spine between Control Bldg (x=-7) and Radwaste (x=+2)
    _road_strip(asp, mrk, -2.5, -31.0, -2.5, 31.0, w=5.6, center_yellow=False)
    # East Coastal Service Road (x = +101.5, between Turbine Halls x=+95 and East Fence x=+108)
    _road_strip(asp, mrk, 101.5, -143.5, 101.5, 137.0, w=6.4)

    # Zebra crosswalks at key pedestrian crossings
    _crosswalk(mrk, -43.0, -93.0,  w=2.8, span=6.0, rot=0.0)           # North Yard -> West Walkway
    _crosswalk(mrk, -43.0, -28.0,  w=3.2, span=6.2, rot=math.pi / 2)   # Control Building North Entrance!
    _crosswalk(mrk, -43.0,  28.0,  w=3.2, span=6.2, rot=math.pi / 2)   # Control Building South Entrance
    _crosswalk(mrk, -2.5,   0.0,   w=2.8, span=5.0, rot=0.0)           # Control East <-> Radwaste West

    # ================================================================ 3) MARKED NUCLEAR PEDESTRIAN WALKWAYS & WAYFINDING GANTRIES
    # Covered green walkway from SAF South Exit (-10, -135) -> open boulevard (-3.5) between Tanks & Fuel Bldg -> Control Building / MCR!
    _walkway_strip(sb, mrk, -10.0, -135.0,  -3.5, -131.0, w=2.8, covered=False)
    _walkway_strip(sb, mrk,  -3.5, -131.0,  -3.5,  -93.0, w=2.8, covered=True)
    _walkway_strip(sb, mrk,  -3.5,  -93.0, -49.5,  -93.0, w=2.4, covered=False)
    _walkway_strip(sb, mrk, -49.5,  -93.0, -49.5,  -22.0, w=2.4, covered=True)
    _walkway_strip(sb, mrk, -49.5,  -22.0, -43.0,  -18.5, w=2.6, covered=False)
    # Branch walkway along Control Building North facade to Central Spine & Radwaste
    _walkway_strip(sb, mrk, -43.0, -21.5,  -2.5,  -21.5,  w=2.2, covered=False)
    # Unit 3 South covered pedestrian walkway
    _walkway_strip(sb, mrk, -49.5,  22.0,  -49.5,   93.0, w=2.4, covered=True)

    # Overhead Wayfinding Gantry Signs so the player ALWAYS knows where the MCR & plant buildings are!
    _wayfinding_gantry(sb,  -3.5, -124.0, 5.4,  90.0, "PROTECTED AREA  —  HARD HAT & BADGE REQUIRED", "CONTROL BUILDING & MCR (AHEAD RIGHT)   |   FUEL BLDG & TURBINE (LEFT)")
    _wayfinding_gantry(sb, -49.5,  -85.0, 4.8,  90.0, "MAIN CONTROL ROOM (CONTROL BUILDING)  ->", "UNIT 2 CONTAINMENT AIRLOCK (LEFT)   |   AUXILIARY BLDG")
    _wayfinding_gantry(sb, -43.0,  -23.0, 5.6,  90.0, "CONTROL BUILDING  —  MAIN CONTROL ROOM (LEVEL 2)", "ENTER NORTH DOORS & TAKE STAIRS TO LEVEL 2")
    _wayfinding_gantry(sb,  -2.5,  -16.0, 6.2,  90.0, "<- CONTROL BUILDING   |   RADWASTE & HOT SHOP ->", "UNIT 2 AUX (NORTH)   |   UNIT 3 AUX (SOUTH)")

    # ================================================================ 4) OVERHEAD INDUSTRIAL PIPE BRIDGES & CABLE-TRAY GALLERIES
    # Control Building East -> Radwaste West (power/instrument cable gallery)
    _pipe_bridge(sb, -7.0, -6.5, 2.0, -6.5, z_deck=Z + 5.6, w=2.8, n_pipes=3, cables=True)
    _pipe_bridge(sb, -7.0,  6.5, 2.0,  6.5, z_deck=Z + 5.6, w=2.8, n_pipes=3, cables=True)
    # Radwaste -> Condensate/Demin Tanks -> Unit 2 & Unit 3 Aux Buildings
    _pipe_bridge(sb, 12.0, -15.0, 12.0, -40.0, z_deck=Z + 6.0, w=3.2, n_pipes=4, cables=True)
    _pipe_bridge(sb, 12.0,  15.0, 12.0,  40.0, z_deck=Z + 6.0, w=3.2, n_pipes=4, cables=True)
    # East Steam/Service Bridge along x=+48 linking Aux U2/U3 to Radwaste & GSU control room
    _pipe_bridge(sb, 47.5, -40.0, 47.5,  40.0, z_deck=Z + 6.6, w=2.8, n_pipes=4, cables=True)

    # ================================================================ 5) MAIN STEP-UP (GSU) TRANSFORMER BAY (between Turbine Halls)
    _gsu_transformer_bay(sb, 73.0, 0.0)

    # ================================================================ 6) RCA CHECKPOINTS, SAFETY SHOWERS, GAS CAGES, UTILITY CARTS & TRENCHES
    # Radiation Controlled Area (RCA) portal friskers outside Unit 2 & Unit 3 Containment Airlocks + Radwaste
    _rca_checkpoint(sb, -51.5, -67.3,   0.0, "UNIT 2 CONTAINMENT — RCA")
    _rca_checkpoint(sb, -51.5,  64.4,   0.0, "UNIT 3 CONTAINMENT — RCA")
    _rca_checkpoint(sb,  -0.5,   0.0,   0.0, "RADWASTE — RCA ENTRY")

    # Electric Plant Utility Cart Canopies (cleanly clear of all tanks & roads!)
    _cart_canopy(sb, -31.5, -135.5, rot_deg=90.0, n_carts=3)
    _cart_canopy(sb, -26.0,  -21.5, rot_deg=90.0, n_carts=2)
    _cart_canopy(sb, -26.0,   21.5, rot_deg=-90.0, n_carts=2)

    # Emergency Safety Showers & Eyewash Stations
    for (sx, sy) in ((12.5, -26.0), (12.5, 26.0), (-45.0, -45.0), (-45.0, 45.0), (50.0, -96.0), (50.0, 96.0)):
        _safety_shower(sb, sx, sy)

    # Pressurized Industrial Gas Cylinder Cages (N2 / H2 / CO2)
    _gas_bottle_cage(sb,  1.2, -108.0, rot_deg=90.0)
    _gas_bottle_cage(sb, -22.0, 104.0, rot_deg=180.0)
    _gas_bottle_cage(sb,  36.0, -35.0, rot_deg=90.0)
    _gas_bottle_cage(sb,  36.0,   35.0, rot_deg=-90.0)

    # Concrete Cable Trenches with checkered steel covers
    _cable_trench(sb, -44.0, -108.0, -44.0, -19.0)
    _cable_trench(sb, -44.0,   19.0, -44.0, 108.0)
    _cable_trench(sb,  -6.5,  -12.0,  50.0, -12.0)
    _cable_trench(sb,  -6.5,   12.0,  50.0,  12.0)

    # Protected Area High-Mast Quad-LED Security Floodlight Towers (8 balanced towers across the campus!)
    for (fx, fy) in (
        (-46.0, -138.0), (18.0, -138.0), (96.0, -138.0),
        (-61.0,  -46.0), (-61.0,  46.0),
        (98.0,   -42.0), (98.0,   42.0),
        (-46.0,  138.0),
    ):
        _floodlight_tower(sb, fx, fy)

    # Plant speed limit & safety signs along internal roads
    for (sx, sy, yaw, txt) in (
        (-36.2, -138.0, 180.0, "SITE SPEED LIMIT 15 MPH"),
        (-52.2,  -60.0, 180.0, "WATCH FOR PEDESTRIANS"),
        (-52.2,   60.0,   0.0, "WATCH FOR PEDESTRIANS"),
        ( 97.5,    0.0, 180.0, "COASTAL SERVICE ROAD — 15 MPH"),
    ):
        cyl(sb, sx, sy, Z, 0.05, 2.5, 8, 'steel_galv')
        sign(sb, txt, sx, sy, Z + 2.2, 1.9, 0.55, yaw, bg='paint_white', fg='paint_black', border='paint_black')
