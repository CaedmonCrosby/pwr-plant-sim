"""Protected Area (Inside-Plant) Campus Realism Builder for San Onofre (SONGS).

Transforms the inside of the Protected Area (x = -66..+110, y = -148..+148) into an authentic,
high-detail nuclear power station industrial campus:
  - Paved concrete yard apron + internal asphalt road network with flush intersection pads
    and trimmed curbs (ZERO curbs cutting across roads or sidewalks!)
  - Covered green-striped pedestrian walkways & overhead wayfinding gantries from SAF -> Control Bldg / MCR
  - Overhead steel pipe bridges & tiered cable-tray galleries connecting Control, Radwaste, Tanks & Aux
  - Central Main Step-Up (GSU) Transformer Bay with concrete blast firewalls, bushings & iso-phase bus ducts
  - Enclosed architectural RCA Access Control Vestibules (concrete/steel roofed enclosures with glass
    storefront doors, interior PCM contamination monitors, turnstiles & HP technician desks — zero street boxes!)
  - Covered EV Utility Cart Charging Canopies (spawns drivable APWRVehicle 'cart' via CART_SPAWNS!)
  - Emergency eyewash/shower stations, gas bottle cages, cable trenches & night-tagged high-mast floodlights.
"""
import math
from lib import *
from kit import *
from kit2 import pipe_rack_run

Z = 10.0

# Populated during build_protected_area_yard() and exported into manifest['cart_spawns']
CART_SPAWNS = []


def _intersection_pad(mb, cx, cy, wx, wy, z=Z + 0.025):
    """Flush asphalt intersection apron box so joining roads meet seamlessly with zero curbs across lanes."""
    box(mb, cx, cy, z - 0.018, wx, wy, 0.048, 'asphalt')


def _road_strip(mb, mrk, x0, y0, x1, y1, w=6.8, z=Z + 0.025,
                center_yellow=True, edge_white=True,
                curb_l=True, curb_r=True, trim0=0.0, trim1=0.0):
    """Straight asphalt road segment with concrete curbs trimmed cleanly back from intersections!
    trim0/trim1 pull back ONLY the curbs & lane markings from intersection aprons while keeping asphalt flush."""
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    if L < 0.2:
        return
    ang = math.atan2(dy, dx)
    ux, uy = dx / L, dy / L
    nx, ny = -uy, ux
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    # Full-length asphalt carriageway
    box(mb, mx, my, z - 0.02, L, w, 0.045, 'asphalt', rot=ang)

    # Trimmed length for curbs & stripes so curbs NEVER cross an intersecting road!
    cL = L - trim0 - trim1
    if cL < 0.4:
        return
    cm_off = 0.5 * (trim0 - trim1)
    cmx, cmy = mx + ux * cm_off, my + uy * cm_off

    # Beveled mountable rolled concrete curbs along left (+n) and right (-n) sides
    # Sloped road-facing lip glides smoothly under tires if a corner is clipped (no harsh 90-deg box snag!)
    for sg, enabled in ((-1.0, curb_r), (1.0, curb_l)):
        if not enabled:
            continue
        p0x, p0y = cmx - ux * (cL * 0.5), cmy - uy * (cL * 0.5)
        p1x, p1y = cmx + ux * (cL * 0.5), cmy + uy * (cL * 0.5)
        d0 = w * 0.5 - 0.02        # gutter toe flush with asphalt
        d1 = w * 0.5 + 0.14        # sloped mountable face top
        d2 = w * 0.5 + 0.30        # back of curb top
        d3 = w * 0.5 + 0.34        # back toe embedded below pad
        z_toe = z + 0.015
        z_top = z + 0.095
        z_bot = z - 0.030
        prof = [(d0, z_toe), (d1, z_top), (d2, z_top), (d3, z_bot)]
        for k in range(len(prof) - 1):
            oa, za = prof[k]
            ob, zb = prof[k + 1]
            a0 = (p0x + nx * sg * oa, p0y + ny * sg * oa, za)
            a1 = (p1x + nx * sg * oa, p1y + ny * sg * oa, za)
            b1 = (p1x + nx * sg * ob, p1y + ny * sg * ob, zb)
            b0 = (p0x + nx * sg * ob, p0y + ny * sg * ob, zb)
            mb.face([a0, a1, b1, b0] if sg > 0 else [a1, a0, b0, b1], 'concrete', smooth=False)
        # End caps (outward normal -u at p0, +u at p1)
        for (px, py, rev) in ((p0x, p0y, sg < 0), (p1x, p1y, sg > 0)):
            cap = [(px + nx * sg * d0, py + ny * sg * d0, z_bot),
                   (px + nx * sg * d0, py + ny * sg * d0, z_toe),
                   (px + nx * sg * d1, py + ny * sg * d1, z_top),
                   (px + nx * sg * d2, py + ny * sg * d2, z_top),
                   (px + nx * sg * d3, py + ny * sg * d3, z_bot)]
            mb.face(list(reversed(cap)) if rev else cap, 'concrete', smooth=False)
    # White edge stripes
    if edge_white:
        for sg, enabled in ((-1.0, curb_r), (1.0, curb_l)):
            if not enabled:
                continue
            ex = cmx + nx * sg * (w * 0.5 - 0.22)
            ey = cmy + ny * sg * (w * 0.5 - 0.22)
            box(mrk, ex, ey, z + 0.028, cL, 0.11, 0.008, 'road_line_white', rot=ang)
    # Double yellow centerline
    if center_yellow:
        for sg in (-0.09, 0.09):
            cx = cmx + nx * sg
            cy = cmy + ny * sg
            box(mrk, cx, cy, z + 0.028, cL, 0.09, 0.008, 'road_line_yellow', rot=ang)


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
    # Flush concrete pad + non-slip green walkway surface + yellow safety edges (no raised tripping curbs!)
    box(mb, mx, my, z - 0.02, L, w + 0.18, 0.035, 'concrete_new', rot=ang)
    box(mrk, mx, my, z + 0.018, L, w - 0.24, 0.008, 'steel_paint_green', rot=ang)
    for sg in (-1.0, 1.0):
        ex = mx + nx * sg * (w * 0.5 - 0.06)
        ey = my + ny * sg * (w * 0.5 - 0.06)
        box(mrk, ex, ey, z + 0.022, L, 0.12, 0.008, 'paint_yellow', rot=ang)
    if covered:
        # Galvanized steel pedestrian canopy with posts every 5.5 m + recessed night LED strip under roof
        n_bays = max(2, int(L / 5.5))
        for i in range(n_bays + 1):
            t = i / n_bays
            px, py = x0 + dx * t, y0 + dy * t
            for sg in (-1.0, 1.0):
                bx = px + nx * sg * (w * 0.5 + 0.16)
                by = py + ny * sg * (w * 0.5 + 0.16)
                box(mb, bx, by, Z, 0.12, 0.12, 3.15, 'steel_dark', rot=ang)
                box(mb, bx, by, Z, 0.24, 0.24, 0.14, 'concrete', rot=ang)
            box(mb, px, py, Z + 3.08, 0.14, w + 0.48, 0.14, 'steel_galv', rot=ang)
        box(mb, mx, my, Z + 3.20, L + 0.4, w + 0.72, 0.12, 'corrugated', rot=ang)
        box(mb, mx, my, Z + 3.15, L - 0.6, 0.20, 0.04, 'lamp', rot=ang)
        for i in range(1, n_bays, 3):
            t = i / n_bays
            light(x0 + dx * t, y0 + dy * t, Z + 2.85, 950.0, 850.0, (0.95, 0.98, 1.0), night=True)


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
    box(mb, cx, cy, Z + h - 0.22, 0.24, span + 0.4, 0.26, 'steel_galv', rot=ang)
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
    n_bents = max(2, int(L / 6.5) + 1)
    for i in range(n_bents):
        t = i / max(1, n_bents - 1)
        px, py = x0 + dx * t, y0 + dy * t
        for sg in (-1.0, 1.0):
            bx = px + nx * sg * (w * 0.5)
            by = py + ny * sg * (w * 0.5)
            box(mb, bx, by, Z, 0.55, 0.55, 0.45, 'concrete', rot=ang)
            box(mb, bx, by, Z + 0.45, 0.24, 0.24, z_deck - Z + 0.85, 'steel_dark', rot=ang)
        box(mb, px, py, z_deck - 0.25, 0.24, w + 0.5, 0.26, 'steel_dark', rot=ang)
        box(mb, px, py, z_deck + 0.80, 0.20, w + 0.4, 0.20, 'steel_dark', rot=ang)
        for sg in (-1.0, 1.0):
            strut(mb, (px + nx * sg * (w * 0.5), py + ny * sg * (w * 0.5), z_deck - 1.3),
                  (px + nx * sg * (w * 0.2), py + ny * sg * (w * 0.2), z_deck - 0.25), 0.08, 'steel_dark')
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    for sg in (-1.0, 1.0):
        box(mb, mx + nx * sg * (w * 0.5), my + ny * sg * (w * 0.5), z_deck - 0.18, L, 0.16, 0.22, 'steel_galv', rot=ang)
    pipe_rack_run(mb, x0, y0, x1, y1, z_deck + 0.18, n=n_pipes, spacing=(w - 0.6) / max(1, n_pipes), r=0.22,
                  mats=('steel_insulation', 'steel', 'steel_insulation', 'steel_dark'))
    if cables:
        for sg in (-0.75, 0.0, 0.75):
            cx = mx + nx * sg
            cy = my + ny * sg
            box(mb, cx, cy, z_deck + 1.02, L, 0.58, 0.09, 'steel_galv', rot=ang)
            box(mb, cx, cy, z_deck + 1.11, L, 0.46, 0.06, 'paint_black', rot=ang)


def _gsu_transformer_bay(mb, cx, cy):
    """Authentic 3-phase Main Step-Up (GSU) Transformer Bay with concrete blast firewalls,
    crushed-gravel oil containment basins, cooling radiator banks, bushings & iso-phase bus ducts!"""
    box2(mb, cx - 20.0, cy - 4.2, cx + 20.0, cy + 4.2, Z, Z + 0.22, 'concrete')
    box2(mb, cx - 19.4, cy - 3.6, cx + 19.4, cy + 3.6, Z + 0.18, Z + 0.24, 'gravel')
    for fx in (cx - 19.2, cx - 6.6, cx + 6.6, cx + 19.2):
        box(mb, fx, cy, Z + 0.2, 0.55, 7.6, 5.2, 'concrete')
        box(mb, fx, cy, Z + 5.4, 0.68, 7.8, 0.16, 'concrete_new')
    for tx in (cx - 12.9, cx, cx + 12.9):
        box(mb, tx, cy, Z + 0.22, 6.2, 4.0, 0.35, 'concrete_new')
        box(mb, tx, cy, Z + 0.57, 5.2, 2.8, 3.6, 'steel_dark')
        for sg in (-1.0, 1.0):
            for k in range(6):
                rx = tx - 2.0 + k * 0.80
                box(mb, rx, cy + sg * 1.75, Z + 0.95, 0.18, 0.68, 2.85, 'steel')
            tube(mb, [(tx - 2.1, cy + sg * 1.60, Z + 3.65), (tx + 2.1, cy + sg * 1.60, Z + 3.65)], 0.12, 8, 'steel')
        tube(mb, [(tx - 2.1, cy + 0.7, Z + 4.95), (tx + 2.1, cy + 0.7, Z + 4.95)], 0.52, 14, 'steel')
        for lx in (-1.4, 1.4):
            box(mb, tx + lx, cy + 0.7, Z + 4.15, 0.14, 0.14, 0.75, 'steel_dark')
        for bx in (-1.5, 0.0, 1.5):
            strut(mb, (tx + bx, cy - 0.55, Z + 4.15), (tx + bx, cy - 0.95, Z + 6.45), 0.18, 'paint_white')
            for ring in range(5):
                zz = Z + 4.6 + ring * 0.36
                cyl(mb, tx + bx, cy - 0.65 - ring * 0.06, zz, 0.25, 0.08, 10, 'paint_white', cap_top=True)
        for bx in (-1.4, 0.0, 1.4):
            tube(mb, [(tx + bx, cy - 4.8, Z + 3.4), (tx + bx, cy - 1.4, Z + 3.4)], 0.34, 12, 'steel_galv')
            tube(mb, [(tx + bx, cy + 1.4, Z + 3.4), (tx + bx, cy + 4.8, Z + 3.4)], 0.34, 12, 'steel_galv')
    for gx in (cx - 16.0, cx, cx + 16.0):
        box(mb, gx, cy - 3.6, Z + 0.2, 0.36, 0.36, 10.5, 'steel_galv')
        box(mb, gx, cy + 3.6, Z + 0.2, 0.36, 0.36, 10.5, 'steel_galv')
        box(mb, gx, cy, Z + 10.4, 0.36, 7.8, 0.36, 'steel_galv')
    box(mb, cx, cy - 3.6, Z + 10.4, 32.8, 0.34, 0.36, 'steel_galv')
    sign(mb, "230 kV MAIN STEP-UP TRANSFORMER BAY  —  HIGH VOLTAGE", cx - 19.55, cy, Z + 3.4, 6.2, 0.48, 180.0, bg='paint_yellow', fg='paint_black', border='paint_red')


def _cart_canopy(mb, cx, cy, rot_deg=0.0, n_carts=3):
    """Covered steel EV charging canopy with painted stalls & charging bollards.
    Spawns REAL drivable APWRVehicle(kind='cart') via CART_SPAWNS (zero static fake golf carts!)."""
    ang = math.radians(rot_deg)
    w = n_carts * 2.5 + 1.4
    loc = MB('ccan')
    box2(loc, -2.1, -w * 0.5, 2.1, w * 0.5, 0.0, 0.055, 'concrete_new')
    # Stall striping & rear EV charging pedestals
    for k in range(n_carts + 1):
        ly = -w * 0.5 + 0.7 + k * 2.5
        box(loc, 0.0, ly, 0.058, 3.4, 0.09, 0.008, 'paint_yellow')
    for k in range(n_carts):
        ly = -w * 0.5 + 1.95 + k * 2.5
        # Wall/curb EV charger bollard behind stall
        box(loc, -1.78, ly, 0.055, 0.22, 0.26, 1.15, 'steel_dark')
        box(loc, -1.66, ly, 0.85, 0.04, 0.16, 0.12, 'mcr_led_green')
    for sx in (-1.75, 1.75):
        for sy in (-w * 0.46, w * 0.46):
            box(loc, sx, sy, 0.055, 0.12, 0.12, 2.75, 'steel_dark')
    box(loc, 0.0, 0.0, 2.80, 4.0, w + 0.4, 0.12, 'corrugated')
    box(loc, 0.0, 0.0, 2.74, 0.26, w - 0.8, 0.04, 'lamp')
    sign(loc, "PLANT ELECTRIC UTILITY CARTS  —  CHARGING BAY", 2.02, 0.0, 2.86, min(w, 5.4), 0.34, 0.0,
         bg='paint_black', fg='paint_yellow', border='paint_yellow')
    mb.merge(loc, cx, cy, Z, ang)
    light(cx, cy, Z + 2.55, 850.0, 750.0, (0.95, 0.98, 1.0), night=True)

    # Record exact world spawn coordinates for drivable electric utility carts!
    c, s = math.cos(ang), math.sin(ang)
    for k in range(n_carts):
        ly = -w * 0.5 + 1.95 + k * 2.5
        lx = 0.15
        wx = cx + c * lx - s * ly
        wy = cy + s * lx + c * ly
        CART_SPAWNS.append(dict(
            x=round(wx, 2), y=round(wy, 2), z=round(Z + 0.08, 2),
            rot=round(rot_deg, 1),
            color='car_white' if k % 2 == 0 else 'car_yellow',
            kind='cart',
        ))


def _safety_shower(mb, cx, cy):
    """Bright safety-green emergency eyewash & deluge shower station on a yellow-striped concrete pad."""
    box(mb, cx, cy, Z, 1.5, 1.5, 0.05, 'paint_yellow')
    box(mb, cx, cy, Z + 0.05, 1.25, 1.25, 0.02, 'concrete_new')
    cyl(mb, cx, cy, Z + 0.07, 0.04, 2.35, 8, 'steel_paint_green')
    tube(mb, [(cx, cy, Z + 2.38), (cx + 0.45, cy, Z + 2.38), (cx + 0.45, cy, Z + 2.18)], 0.035, 8, 'steel_paint_green')
    cyl(mb, cx + 0.45, cy, Z + 2.08, 0.14, 0.10, 10, 'paint_yellow', cap_top=True)
    cyl(mb, cx + 0.30, cy, Z + 1.02, 0.18, 0.10, 10, 'paint_yellow', cap_top=True)
    box(mb, cx, cy, Z + 2.55, 0.06, 0.55, 0.36, 'steel_paint_green')


def _gas_bottle_cage(mb, cx, cy, rot_deg=0.0):
    """Wire-mesh industrial compressed gas cylinder storage cage (N2, O2, H2 bottles + manifolds)."""
    ang = math.radians(rot_deg)
    loc = MB('gas')
    box2(loc, -2.4, -1.3, 2.4, 1.3, 0.0, 0.12, 'concrete')
    for sx in (-2.2, 2.2):
        for sy in (-1.1, 1.1):
            box(loc, sx, sy, 0.12, 0.09, 0.09, 2.30, 'steel_dark')
    box(loc, 0.0, 0.0, 2.42, 4.7, 2.5, 0.10, 'corrugated')
    loc.face([(-2.2, 1.1, 0.12), (2.2, 1.1, 0.12), (2.2, 1.1, 2.35), (-2.2, 1.1, 2.35)], 'chainlink', uvs=[(0, 0), (2, 0), (2, 1), (0, 1)])
    loc.face([(-2.2, -1.1, 0.12), (-2.2, 1.1, 0.12), (-2.2, 1.1, 2.35), (-2.2, -1.1, 2.35)], 'chainlink', uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    loc.face([(2.2, 1.1, 0.12), (2.2, -1.1, 0.12), (2.2, -1.1, 2.35), (2.2, 1.1, 2.35)], 'chainlink', uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    mats = ['steel_paint_green', 'steel', 'paint_red', 'steel_paint_blue']
    for row, ry in enumerate((-0.45, 0.45)):
        for k in range(8):
            bx = -1.75 + k * 0.50
            m = mats[(k // 2 + row) % len(mats)]
            cyl(loc, bx, ry, 0.12, 0.12, 1.38, 10, m, cap_top=True)
            cyl(loc, bx, ry, 1.50, 0.055, 0.16, 8, 'steel_galv', cap_top=True)
    box(loc, 0.0, -0.82, 0.95, 4.3, 0.05, 0.05, 'paint_yellow')
    for bx in (-2.0, 0.0, 2.0):
        cyl(loc, bx, -1.65, 0.0, 0.10, 0.95, 8, 'paint_yellow', cap_top=True)
    mb.merge(loc, cx, cy, Z, ang)


def _rca_vestibule(mb, cx, cy, rot_deg=0.0, label="UNIT 2 RCA ACCESS CONTROL"):
    """Authentic enclosed architectural Radiation Controlled Area (RCA) Access Control Vestibule!
    Replaces open street-curb yellow boxes with a real roofed concrete/aluminum nuclear security
    vestibule: framed storefront entry & exit doors, acoustic tile ceiling + recessed LEDs,
    Health Physics (RP) technician glass-front check-in booth, twin interior PCM-2 whole-body
    contamination monitors, optical badge turnstile, dosimeter rack & radiation boundary striping.
    Local -X = yard entry, +X = clean interior connection toward Airlock / Radwaste."""
    ang = math.radians(rot_deg)
    loc = MB('rcav')
    sx, sy, H = 6.2, 6.8, 3.55
    # Enclosed precast concrete shell with wide-open architectural double-door entry (W) and exit (E) + side observation windows
    ops = [
        O('W', 0.0, 3.0, 2.6),
        O('E', 0.0, 3.0, 2.6),
        O('N', 0.0, 2.8, 1.3, sill=1.15, glass='glass_blue', mull=1),
        O('S', 0.0, 2.8, 1.3, sill=1.15, glass='glass_blue', mull=1),
    ]
    shell(loc, 0.0, 0.0, sx, sy, 0.0, H, 0.28, 'plaster_grey', 0.0, ops=ops, parapet=0.35, floor_mat='tile_floor')
    # Dark anodized roof fascia trim + exterior entrance overhang canopy on West (-X) entry
    box2(loc, -sx / 2 - 0.08, -sy / 2 - 0.08, sx / 2 + 0.08, sy / 2 + 0.08, H + 0.20, H + 0.42, 'mcr_bench_dark')
    box(loc, -sx / 2 - 0.85, 0.0, 2.95, 1.75, 4.4, 0.18, 'mcr_bench_dark')
    for py in (-1.95, 1.95):
        box(loc, -sx / 2 - 1.55, py, 0.0, 0.14, 0.14, 2.95, 'steel_dark')
    box(loc, -sx / 2 - 0.85, 0.0, 2.84, 0.85, 2.2, 0.03, 'lamp')
    # Brushed aluminum storefront door frames + propped-open glass double doors (wide clear passage!)
    for ex_d, sgn_d in ((-sx / 2, -1.0), (sx / 2, 1.0)):
        box(loc, ex_d, -1.52, 0.0, 0.32, 0.10, 2.62, 'mcr_trim_alum')
        box(loc, ex_d,  1.52, 0.0, 0.32, 0.10, 2.62, 'mcr_trim_alum')
        box(loc, ex_d,  0.0,  2.58, 0.32, 3.12, 0.10, 'mcr_trim_alum')
        for py in (-1.36, 1.36):
            box(loc, ex_d - sgn_d * 0.55, py, 0.02, 1.05, 0.06, 2.40, 'mcr_trim_alum')
            box(loc, ex_d - sgn_d * 0.55, py, 0.22, 0.88, 0.03, 1.95, 'glass')

    # Clean interior floor (+3.5 cm), acoustic ceiling, recessed LEDs & radiation boundary stripes
    box2(loc, -sx / 2 + 0.24, -sy / 2 + 0.24, sx / 2 - 0.24, sy / 2 - 0.24, 0.0, 0.035, 'tile_floor')
    box2(loc, -sx / 2 + 0.24, -sy / 2 + 0.24, sx / 2 - 0.24, sy / 2 - 0.24, H - 0.32, H - 0.22, 'mcr_ceil_tile', bottom=True)
    for lx_l in (-1.4, 1.4):
        box(loc, lx_l, 0.0, H - 0.35, 1.15, 0.45, 0.03, 'lamp')
    # Radiation Controlled Area floor boundary line (yellow & red-magenta industrial warning threshold)
    box(loc, 0.9, 0.0, 0.04, 0.16, sy - 0.8, 0.008, 'paint_yellow')
    box(loc, 1.1, 0.0, 0.04, 0.08, sy - 0.8, 0.008, 'paint_red')

    # Health Physics (RP) Technician Check-in Desk along North interior wall (ly = +2.35)
    box(loc, -0.4, 2.35, 0.035, 2.8, 0.95, 0.92, 'mcr_bench_dark')
    box(loc, -0.4, 2.35, 0.955, 2.9, 1.02, 0.05, 'mcr_desk_walnut')
    # Slim dual RP dosimetry monitors + badge reader pad on desk
    for mx in (-0.9, 0.1):
        box(loc, mx, 2.15, 1.00, 0.50, 0.04, 0.30, 'paint_black')
        box(loc, mx, 2.13, 1.00, 0.44, 0.015, 0.24, 'mcr_crt_cyan')
    # Dosimeter & EPD (Electronic Personal Dosimeter) wall rack on South interior wall (ly = -2.85)
    box(loc, -1.0, -2.85, 0.035, 2.4, 0.42, 1.85, 'steel_galv')
    box(loc, -1.0, -2.62, 1.10, 2.1, 0.04, 0.10, 'paint_yellow')

    # Interior Whole-Body Contamination Monitors (PCM-2 style, sleek brushed steel & dark slate, NOT street yellow cubes!)
    # Placed inside at lx = +0.55 with wide 1.1 m center pass-through lane + side monitor bay!
    for py_m in (-1.25, 1.25):
        box(loc, 0.55, py_m - 0.44, 0.035, 0.62, 0.14, 2.12, 'steel_galv')
        box(loc, 0.55, py_m + 0.44, 0.035, 0.62, 0.14, 2.12, 'steel_galv')
        box(loc, 0.55, py_m, 2.15, 0.66, 1.02, 0.22, 'mcr_bench_dark')
        box(loc, 0.23, py_m, 2.20, 0.02, 0.42, 0.10, 'mcr_crt_cyan')
        box(loc, 0.55, py_m, 2.38, 0.14, 0.22, 0.08, 'mcr_led_green')

    # Clean Architectural Exterior & Interior Signage
    sign(loc, label, -sx / 2 - 1.76, 0.0, 3.05, 4.1, 0.38, 180.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')
    sign(loc, "RADIATION CONTROLLED AREA  —  DOSIMETER & FRISK REQUIRED", 0.0, -sy / 2 + 0.32, 2.55, 4.8, 0.30, 90.0,
         bg='paint_yellow', fg='paint_black', border='paint_black')

    mb.merge(loc, cx, cy, Z, ang)
    light(cx, cy, Z + H - 0.65, 520.0, 750.0, (1.0, 0.98, 0.94))
    # Exterior entry canopy night light
    c, s = math.cos(ang), math.sin(ang)
    light(cx - c * (sx / 2 + 0.85), cy - s * (sx / 2 + 0.85), Z + 2.75, 650.0, 800.0, (0.95, 0.98, 1.0), night=True)


def _floodlight_tower(mb, cx, cy):
    """15 m Protected Area high-mast quad HPS sodium-vapor security floodlight tower (Image #8 warm amber halos!)."""
    box(mb, cx, cy, Z, 1.1, 1.1, 0.55, 'concrete')
    cyl(mb, cx, cy, Z + 0.55, 0.26, 14.5, 10, 'steel_galv', r_top=0.12)
    # Crossarm & twin service ladder rungs near top
    box(mb, cx, cy, Z + 15.0, 2.4, 0.36, 0.28, 'steel_dark')
    # 4 directional sodium-vapor luminaire heads on both faces so they glow from every angle
    for ox in (-0.90, -0.30, 0.30, 0.90):
        box(mb, cx + ox, cy, Z + 15.25, 0.44, 0.42, 0.36, 'steel_dark')
        box(mb, cx + ox, cy + 0.22, Z + 15.24, 0.36, 0.05, 0.28, 'lamp_sodium')
        box(mb, cx + ox, cy - 0.22, Z + 15.24, 0.36, 0.05, 0.28, 'lamp_sodium')
        box(mb, cx + ox, cy, Z + 15.05, 0.36, 0.32, 0.04, 'lamp_sodium')
    # Top red obstruction beacon on high-mast crown
    cyl(mb, cx, cy, Z + 15.55, 0.06, 0.45, 6, 'steel_dark')
    cyl(mb, cx, cy, Z + 16.00, 0.14, 0.22, 10, 'led_red_big', cap_top=True)
    # Warm 2100K industrial sodium-vapor glow matching real nuclear yard dusk/night photography (Image #8)!
    light(cx, cy, Z + 14.4, 15500.0, 5200.0, (1.0, 0.78, 0.44), night=True)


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
    """Build the complete, realistic Protected Area interior campus (flush-curbed roads, walkways,
    pipe bridges, GSU transformer bay, enclosed RCA vestibules, EV cart canopies, gas cages, floodlights)."""
    CART_SPAWNS.clear()

    # ================================================================ 1) CLEAN PAVED PROTECTED AREA CONCRETE YARD DECK
    box2(asp, -65.5, -147.5, 106.0, 147.5, Z - 0.45, Z + 0.015, 'concrete_worn', top='concrete_worn', bottom=False)

    # ================================================================ 2) INTERNAL PROTECTED AREA ASPHALT ROAD NETWORK
    # Every intersection has a flush asphalt pad AND every joining road trims its curbs back so ZERO curbs cut across roads!
    # Flush intersection pads:
    for (ix, iy, wx, wy) in (
        (-43.0, -140.5,  8.4,  8.2),   # Sally Port spur x North PA Ave
        (-43.0,  -93.0,  8.4,  8.2),   # Sally Port spur x U2 North cross
        (-56.0,  -93.0,  8.2,  8.2),   # West Blvd x U2 North cross
        (-56.0,  -28.0,  8.2,  8.4),   # West Blvd x Control North Plaza Blvd
        ( -2.5,  -28.0,  7.4,  8.4),   # Central Spine x Control North Plaza Blvd
        (-56.0,   28.0,  8.2,  8.4),   # West Blvd x Control South Plaza Blvd
        ( -2.5,   28.0,  7.4,  8.4),   # Central Spine x Control South Plaza Blvd
        (-56.0,   93.0,  8.2,  8.2),   # West Blvd x U3 South cross
        (-43.0,   93.0,  8.4,  8.2),   # U3 South cross x South Spur
        (-43.0,  134.0,  8.4,  8.4),   # South Spur x South PA Ave
        (101.5, -140.5,  8.0,  8.2),   # East Coastal Rd x North PA Ave
        (101.5,  134.0,  8.0,  8.4),   # East Coastal Rd x South PA Ave
    ):
        _intersection_pad(asp, ix, iy, wx, wy)

    # Road segments (split at intersections with clean curb trim0/trim1!):
    # Sally Port Entry Spur: South of North PA Ave (-163.5 -> -140.5) & North PA Ave -> U2 cross (-140.5 -> -93.0)
    _road_strip(asp, mrk, -43.0, -163.5, -43.0, -140.5, w=6.8, trim0=3.5, trim1=4.2)
    _road_strip(asp, mrk, -43.0, -140.5, -43.0,  -93.0, w=6.8, trim0=4.2, trim1=4.2)
    # North PA Perimeter Avenue (east & west of Sally Port, cleanly clear of SAF at x=-18..-2)
    _road_strip(asp, mrk, -43.0, -140.5, -19.0, -140.5, w=6.6, trim0=4.3, trim1=0.4)
    _road_strip(asp, mrk,   0.5, -140.5, 101.5, -140.5, w=6.6, trim0=0.4, trim1=4.1)
    # U2 Cross Link (-56..-43 at y=-93) & West Perimeter Blvd (-93..-28)
    _road_strip(asp, mrk, -56.0,  -93.0, -43.0,  -93.0, w=6.6, trim0=4.1, trim1=4.3)
    _road_strip(asp, mrk, -56.0,  -93.0, -56.0,  -28.0, w=6.6, trim0=4.1, trim1=4.3)
    # Control North Plaza Blvd (split at Central Spine x=-2.5)
    _road_strip(asp, mrk, -56.0,  -28.0,  -2.5,  -28.0, w=6.8, trim0=4.2, trim1=3.8)
    _road_strip(asp, mrk,  -2.5,  -28.0,  10.0,  -28.0, w=6.8, trim0=3.8, trim1=0.5)
    # Control South Plaza Blvd (split at Central Spine x=-2.5)
    _road_strip(asp, mrk, -56.0,   28.0,  -2.5,   28.0, w=6.8, trim0=4.2, trim1=3.8)
    _road_strip(asp, mrk,  -2.5,   28.0,  10.0,   28.0, w=6.8, trim0=3.8, trim1=0.5)
    # Central North-South Spine between Control Bldg (x=-7) and Radwaste (x=+2)
    _road_strip(asp, mrk,  -2.5,  -28.0,  -2.5,   28.0, w=5.6, center_yellow=False, trim0=4.3, trim1=4.3)
    # West Perimeter Blvd South (28 -> 93) & U3 Cross Link (-56..-43 at y=+93) & South Spur (93 -> 134)
    _road_strip(asp, mrk, -56.0,   28.0, -56.0,   93.0, w=6.6, trim0=4.3, trim1=4.1)
    _road_strip(asp, mrk, -56.0,   93.0, -43.0,   93.0, w=6.6, trim0=4.1, trim1=4.3)
    _road_strip(asp, mrk, -43.0,   93.0, -43.0,  134.0, w=6.6, trim0=4.2, trim1=4.3)
    # South PA Perimeter Avenue (split cleanly at x=-43)
    _road_strip(asp, mrk, -56.0,  134.0, -43.0,  134.0, w=6.8, trim0=0.4, trim1=4.3)
    _road_strip(asp, mrk, -43.0,  134.0, 101.5,  134.0, w=6.8, trim0=4.3, trim1=4.1)
    # East Coastal Service Road (x=+101.5, -140.5 -> +134.0)
    _road_strip(asp, mrk, 101.5, -140.5, 101.5,  134.0, w=6.4, trim0=4.2, trim1=4.3)

    # Zebra crosswalks at key pedestrian crossings
    _crosswalk(mrk, -43.0, -93.0,  w=2.8, span=6.0, rot=0.0)
    _crosswalk(mrk, -43.0, -28.0,  w=3.2, span=6.2, rot=math.pi / 2)
    _crosswalk(mrk, -43.0,  28.0,  w=3.2, span=6.2, rot=math.pi / 2)
    _crosswalk(mrk,  -2.5,   0.0,  w=2.8, span=5.0, rot=0.0)

    # ================================================================ 3) MARKED NUCLEAR PEDESTRIAN WALKWAYS & WAYFINDING GANTRIES
    # Cleanly positioned away from road curbs and RCA vestibules (ZERO clipping canopy poles!)
    _walkway_strip(sb, mrk, -10.0, -134.8,  -3.5, -131.0, w=2.8, covered=False)
    _walkway_strip(sb, mrk,  -3.5, -131.0,  -3.5,  -96.8, w=2.8, covered=True)
    _walkway_strip(sb, mrk,  -3.5,  -89.2, -39.0,  -89.2, w=2.4, covered=False)
    # West walkway runs north of Unit 2 RCA Vestibule (breaks cleanly around vestibule plaza y=-72..-62!)
    _walkway_strip(sb, mrk, -49.5,  -89.2, -49.5,  -73.0, w=2.4, covered=True)
    _walkway_strip(sb, mrk, -49.5,  -61.0, -49.5,  -32.2, w=2.4, covered=True)
    _walkway_strip(sb, mrk, -49.5,  -23.8, -43.0,  -18.5, w=2.6, covered=False)
    # Branch walkway along Control Building North facade to Central Spine & Radwaste
    _walkway_strip(sb, mrk, -43.0,  -21.5,  -6.0,  -21.5, w=2.2, covered=False)
    # Unit 3 South covered pedestrian walkway (breaks cleanly around Unit 3 RCA Vestibule plaza y=+59..+70!)
    _walkway_strip(sb, mrk, -49.5,   32.2, -49.5,   58.5, w=2.4, covered=True)
    _walkway_strip(sb, mrk, -49.5,   71.0, -49.5,   89.2, w=2.4, covered=True)

    # Overhead Wayfinding Gantry Signs
    _wayfinding_gantry(sb,  -3.5, -124.0, 5.4,  90.0, "PROTECTED AREA  —  HARD HAT & BADGE REQUIRED", "CONTROL BUILDING & MCR (AHEAD RIGHT)   |   FUEL BLDG & TURBINE (LEFT)")
    _wayfinding_gantry(sb, -49.5,  -82.0, 4.8,  90.0, "MAIN CONTROL ROOM (CONTROL BUILDING)  ->", "UNIT 2 CONTAINMENT RCA VESTIBULE (LEFT)")
    _wayfinding_gantry(sb, -43.0,  -23.0, 5.6,  90.0, "CONTROL BUILDING  —  MAIN CONTROL ROOM (LEVEL 2)", "ENTER WEST OR NORTH DOORS  —  STAIRS TO LEVEL 2")
    _wayfinding_gantry(sb,  -2.5,  -16.0, 6.2,  90.0, "<- CONTROL BUILDING   |   RADWASTE & HOT SHOP ->", "UNIT 2 AUX (NORTH)   |   UNIT 3 AUX (SOUTH)")

    # ================================================================ 4) OVERHEAD INDUSTRIAL PIPE BRIDGES & CABLE-TRAY GALLERIES
    _pipe_bridge(sb, -7.0, -6.5, 2.0, -6.5, z_deck=Z + 5.6, w=2.8, n_pipes=3, cables=True)
    _pipe_bridge(sb, -7.0,  6.5, 2.0,  6.5, z_deck=Z + 5.6, w=2.8, n_pipes=3, cables=True)
    _pipe_bridge(sb, 12.0, -15.0, 12.0, -40.0, z_deck=Z + 6.0, w=3.2, n_pipes=4, cables=True)
    _pipe_bridge(sb, 12.0,  15.0, 12.0,  40.0, z_deck=Z + 6.0, w=3.2, n_pipes=4, cables=True)
    _pipe_bridge(sb, 47.5, -40.0, 47.5,  40.0, z_deck=Z + 6.6, w=2.8, n_pipes=4, cables=True)

    # ================================================================ 5) MAIN STEP-UP (GSU) TRANSFORMER BAY
    _gsu_transformer_bay(sb, 73.0, 0.0)

    # ================================================================ 6) ENCLOSED RCA ACCESS VESTIBULES (Replaces ugly street-curb yellow boxes!)
    # Positioned flush against Unit 2 & Unit 3 Containment Personnel Airlocks (airlock west face is at x = -47.7, y = cy - 1.47!)
    _rca_vestibule(sb, -50.6, -67.35, 0.0, "UNIT 2 CONTAINMENT — RCA ACCESS")
    _rca_vestibule(sb, -50.6,  64.41, 0.0, "UNIT 3 CONTAINMENT — RCA ACCESS")
    # Radwaste West RCA Access Vestibule (flush to Radwaste West door at x = +2.0, y = 0.0; clear of road at x = -2.5!)
    _rca_vestibule(sb,   5.1,   0.0,  0.0, "RADWASTE BUILDING — RCA ACCESS")

    # ================================================================ 7) DRIVABLE ELECTRIC UTILITY CART CHARGING CANOPIES
    # Positioned cleanly off-road with wide drive-out aprons!
    _cart_canopy(sb, -31.5, -133.5, rot_deg= 90.0, n_carts=3)
    _cart_canopy(sb, -26.0,  -21.5, rot_deg=-90.0, n_carts=2)
    _cart_canopy(sb, -26.0,   21.5, rot_deg= 90.0, n_carts=2)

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

    # Protected Area High-Mast Security Floodlight Towers (8 night-tagged towers!)
    for (fx, fy) in (
        (-46.0, -135.0), (18.0, -135.0), (96.0, -135.0),
        (-61.5,  -46.0), (-61.5,  46.0),
        ( 97.0,  -42.0), ( 97.0,  42.0),
        (-46.0,  139.0),
    ):
        _floodlight_tower(sb, fx, fy)

    # Plant speed limit & safety signs along internal roads (cleanly behind curbs!)
    for (sx, sy, yaw, txt) in (
        (-36.2, -136.5, 180.0, "SITE SPEED LIMIT 15 MPH"),
        (-52.0,  -55.0, 180.0, "WATCH FOR PEDESTRIANS"),
        (-52.0,   55.0,   0.0, "WATCH FOR PEDESTRIANS"),
        ( 97.5,    0.0, 180.0, "COASTAL SERVICE ROAD — 15 MPH"),
    ):
        cyl(sb, sx, sy, Z, 0.05, 2.5, 8, 'steel_galv')
        sign(sb, txt, sx, sy, Z + 2.2, 1.9, 0.55, yaw, bg='paint_white', fg='paint_black', border='paint_black')

    # ================================================================ 8) INDUSTRIAL LAYDOWN POCKETS, PIPE SPOOLS, CABLE REELS & FIRE CABINETS
    # Cleanly positioned on paved aprons away from all roads, walkways & building doors!
    for (cx_, cy_, rot_, cname) in (
        ( 18.0, -126.0,   0.0, 'container_grey'),
        ( 25.0, -126.0,   0.0, 'container_blue'),
        ( 18.0,  126.0,   0.0, 'container_grey'),
        ( 25.0,  126.0,   0.0, 'container_green'),
        (-36.0,  118.0,  90.0, 'container_blue'),
        ( 52.0,  -22.0,  90.0, 'dumpster'),
        ( 52.0,   22.0,  90.0, 'dumpster'),
    ):
        place(cname, cx_, cy_, Z + 0.015, rot_)

    # Wooden-cribbed stainless pipe-spool laydown racks & heavy HV cable reels
    for (rx, ry, rot_deg) in ((33.0, -126.0, 0.0), (33.0, 126.0, 0.0), (54.0, -34.0, 90.0)):
        ang = math.radians(rot_deg)
        loc = MB('laydn')
        for sx in (-1.6, 1.6):
            box(loc, sx, 0.0, 0.0, 0.22, 2.4, 0.20, 'wood_dark')
        for py in (-0.85, -0.28, 0.28, 0.85):
            tube(loc, [(-2.6, py, 0.36), (2.6, py, 0.36)], 0.16, 10, 'steel_insulation')
        for py in (-0.56, 0.0, 0.56):
            tube(loc, [(-2.5, py, 0.64), (2.5, py, 0.64)], 0.15, 10, 'steel')
        # Adjacent heavy wooden HV cable reel resting flat on cribbing
        cyl(loc, 4.0, 0.0, 0.00, 0.92, 0.09, 16, 'wood', cap_top=True)
        cyl(loc, 4.0, 0.0, 0.09, 0.68, 0.72, 16, 'cable', cap_top=False)
        cyl(loc, 4.0, 0.0, 0.81, 0.92, 0.09, 16, 'wood', cap_top=True)
        cyl(loc, 4.0, 0.0, 0.90, 0.16, 0.04, 10, 'steel_dark', cap_top=True)
        sb.merge(loc, rx, ry, Z + 0.015, ang)

    # Bright red fire-hose & extinguisher cabinets mounted near key PA hydrants/buildings
    for (fx, fy, fyaw) in ((-11.0, -24.0, 0.0), (-11.0, 24.0, 0.0), (38.0, -45.0, 90.0), (38.0, 45.0, -90.0)):
        ang = math.radians(fyaw)
        box(sb, fx, fy, Z + 0.02, 0.42, 0.92, 1.38, 'paint_red', rot=ang)
        box(sb, fx + 0.18 * math.cos(ang), fy + 0.18 * math.sin(ang), Z + 0.72, 0.08, 0.68, 0.44, 'glass', rot=ang)
        box(sb, fx, fy, Z + 1.40, 0.48, 0.98, 0.06, 'steel_dark', rot=ang)
