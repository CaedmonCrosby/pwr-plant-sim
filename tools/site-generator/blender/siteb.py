"""Site buildings (non-nuclear island), fences, switchyard, tanks, ISFSI, parking, props."""
import math, random
from lib import *
from kit import *
from kit2 import *

Z = 10.0


def desk(mb, x, y, z, rot=0.0, mat='wood'):
    c, s = math.cos(rot), math.sin(rot)
    box(mb, x, y, z, 1.6, 0.8, 0.74, mat, rot=rot)
    box(mb, x - s * 0.1 + c * 0.0 + 0.0, y + c * 0.1, z + 0.74, 0.5, 0.05, 0.35, 'screen', rot=rot) if False else None
    mx, my = x + c * 0.1 - 0, y + s * 0.1
    box(mb, mx, my, z + 0.74, 0.55, 0.04, 0.34, 'screen', rot=rot)
    cx_, cy_ = x - s * 0.7, y + c * 0.7
    cyl(mb, cx_, cy_, z, 0.25, 0.5, 8, 'paint_black')


def office_building(mb, cx, cy, sx, sy, floors=2, fh=4.0, wall='plaster_white', rot=0.0, kind='office', rng=None, glass_front=True, name=''):
    """Enterable office-type building with open architectural storefront doors, corridor, rooms, switchback stairs, furniture."""
    rng = rng or random.Random(5)
    H = floors * fh
    # Wide-open architectural double doors on S & N (NO blocking glass in doorway!)
    ops = [O('S', 0, 3.2, 2.7), O('N', sx * 0.3, 2.4, 2.5)]
    nwin = max(2, int(sx // 4.0))
    for f in range(floors):
        for k in range(nwin):
            c = -sx / 2 + (k + 0.5) * sx / nwin
            if f == 0 and abs(c) < 2.6:
                continue
            for sd in 'SN':
                if sd == 'N' and f == 0 and abs(c - sx * 0.3) < 2.2:
                    continue
                ops.append(O(sd, c, 2.2, 1.6, sill=f * fh + 1.0, glass=True, mull=1))
    # Build switchback stairwell first into loc so exact slab cut-outs match!
    loc = MB('loc')
    stx0 = -sx / 2 + 1.6
    holes = []
    for f in range(floors - 1):
        zf = Z + f * fh
        hx0, hy0, hx1, hy1 = switchback_stairs(loc, stx0, -2.0, zf, zf + fh, shaft_len=7.2, lane_w=1.45)
        holes.append(((f + 1) * fh, (hx0, hy0, hx1, hy1)))
    shell(mb, cx, cy, sx, sy, Z, H, 0.35, wall, rot, ops=ops, floors=holes, parapet=0.9, floor_mat='carpet' if kind == 'office' else 'tile_floor', roof_mat='concrete')
    # Exterior architectural canopy & propped-open glass double doors on South entry
    box(loc, 0.0, -sy / 2 - 1.1, Z + 3.05, 4.4, 2.2, 0.18, 'mcr_bench_dark')
    for px in (-1.9, 1.9):
        box(loc, px, -sy / 2 - 2.0, Z, 0.14, 0.14, 3.05, 'steel_dark')
    for px in (-1.45, 1.45):
        box(loc, px, -sy / 2 + 0.45, Z + 0.02, 0.06, 1.05, 2.45, 'mcr_trim_alum')
        box(loc, px, -sy / 2 + 0.45, Z + 0.25, 0.03, 0.85, 1.95, 'glass')
    Tw = lambda x, y: toL(cx, cy, rot, x, y)
    for f in range(floors):
        zf = Z + f * fh
        # corridor partitions
        xa, xb = -sx / 2 + 0.5, sx / 2 - 0.5
        ncell = max(2, int((xb - xa - 8.5) // 4.5))
        x_start = xa + 8.5
        for side in (-1, 1):
            yw = side * 1.4
            doors = [((i + 0.5) * (xb - x_start) / ncell, 1.1, 2.15) for i in range(ncell)]
            partition(loc, x_start, yw, xb, yw, zf, fh - 0.3, 0.12, 'plaster_white', doors)
        for i in range(1, ncell):
            xx = x_start + i * (xb - x_start) / ncell
            partition(loc, xx, 1.4, xx, sy / 2 - 0.4, zf, fh - 0.3, 0.12, 'plaster_white')
            partition(loc, xx, -1.4, xx, -sy / 2 + 0.4, zf, fh - 0.3, 0.12, 'plaster_white')
        # office furniture
        for i in range(ncell):
            xx = x_start + (i + 0.5) * (xb - x_start) / ncell
            for side in (-1, 1):
                yy = side * (sy / 2 - 1.8)
                if kind == 'training':
                    desk(loc, xx, side * (sy / 2 - 2.2), zf, math.pi / 2 if side < 0 else -math.pi / 2)
                    desk(loc, xx - 1.2, side * (sy / 2 - 3.6), zf, math.pi / 2 if side < 0 else -math.pi / 2)
                else:
                    desk(loc, xx, yy, zf, math.pi / 2 if side < 0 else -math.pi / 2)
                    box(loc, xx + 1.5, side * (sy / 2 - 0.7), zf, 0.5, 0.9, 1.8, 'steel_paint_green') if rng.random() < 0.5 else None
        for ix in range(max(2, int(sx // 6))):
            for iy in (-1, 0, 1):
                lx = -sx / 2 + 3.0 + ix * 6.0
                if lx > sx / 2 - 1:
                    continue
                box(loc, lx, iy * 3.2, zf + fh - 0.12, 1.2, 0.3, 0.06, 'lamp')
        for ix in range(0, max(2, int(sx // 6)), 2):
            lx = -sx / 2 + 3.0 + ix * 6.0
            wx, wy = Tw(lx, 0)
            light(wx, wy, zf + fh - 0.6, 1500.0, 800.0, (1.0, 0.96, 0.9))
    if kind == 'training':
        for k in range(6):
            box(loc, sx / 2 - 6.0, -3.0 + k * 1.1, Z, 0.9, 1.0, 2.3, 'steel_paint_green')
            box(loc, sx / 2 - 6.5, -3.0 + k * 1.1, Z + 1.3, 0.05, 0.8, 0.4, 'screen')
        sign(loc, "NUCLEAR TRAINING CENTER  &  SIMULATOR", 0.0, -sy / 2 - 2.22, Z + 3.12, 7.6, 0.46, -90.0,
             bg='paint_black', fg='paint_white', border='paint_yellow')
    mb.merge(loc, cx, cy, 0, rot)


def warehouse(mb, cx, cy, sx, sy, rng, rot=0.0, H=10.0, rack=True, vehicles=False):
    ops = [O('S', -sx * 0.25, 4.5, 4.5), O('S', sx * 0.25, 4.5, 4.5), O('N', 0, 4.5, 4.5), O('E', 0, 3.0, 3.2), O('W', 0, 3.0, 3.2)]
    for k in range(int(sx // 8)):
        ops.append(O('N', -sx / 2 + 6 + k * 8, 2.4, 0.8, sill=7.0, glass=True, mull=2))
    shell(mb, cx, cy, sx, sy, Z, H, 0.25, 'corrugated', rot, ops=ops, roof=False, parapet=0.0, floor_mat='concrete_worn')
    # gable roof
    gable(mb, cx, cy, Z + H, sx, sy, 2.6, 'corrugated', rot, over=0.5, gmat='corrugated')
    loc = MB('loc')
    for r_ in range(max(1, int((sy - 10) // 5.0))):
        yy = -sy / 2 + 5.0 + r_ * 5.0
        if abs(yy) < 3.0:
            continue
        for lv in range(4):
            box2(loc, -sx / 2 + 2.0, yy - 0.5, sx / 2 - 2.0, yy + 0.5, 0.4 + lv * 1.9, 0.5 + lv * 1.9, 'paint_blue')
        for k in range(int((sx - 4) // 2.4)):
            box(loc, -sx / 2 + 2.0 + k * 2.4, yy, 0, 0.1, 1.1, 8.0, 'paint_blue')
            for lv in range(4):
                if rng.random() < 0.8:
                    box(loc, -sx / 2 + 3.2 + k * 2.4, yy, 0.5 + lv * 1.9, 1.5, 0.9, 1.2, rng.choice(['cardboard', 'wood', 'paint_blue']))
    for k in range(3):
        px = rng.uniform(-sx / 2 + 6, sx / 2 - 6)
        box(loc, px, 0, 0, 1.2, 2.2, 1.9, 'paint_yellow')   # forklift body
        box(loc, px - 0.9, 0, 0, 0.1, 1.6, 2.2, 'steel_dark')
        box(loc, px, 0, 2.0, 1.1, 1.6, 0.08, 'steel_dark')
    for ix in range(max(2, int(sx // 8))):
        for iy in range(max(1, int(sy // 8))):
            lx = -sx / 2 + 4 + ix * 8.0
            ly = -sy / 2 + 4 + iy * 8.0
            box(loc, lx, ly, H - 0.6, 1.8, 0.4, 0.15, 'lamp')
            if (ix + iy) % 2 == 0:
                wx, wy = toL(cx, cy, rot, lx, ly)
                light(wx, wy, Z + H - 1.2, 2800.0, 1100.0, (1.0, 0.97, 0.9))
    mb.merge(loc, cx, cy, 0, rot)


def _fire_engine(mb, x, cy, z):
    """Detailed 3D pumper fire engine (sloped cab, grille, headlights, lightbar, roll-up bays, ladder, 6 wheels)."""
    # Chassis frame + chrome front & rear bumpers
    box(mb, x, cy - 0.5, z + 0.48, 2.25, 8.6, 0.32, 'steel_dark')
    box(mb, x, cy - 4.92, z + 0.46, 2.48, 0.30, 0.36, 'car_chrome')
    box(mb, x, cy + 3.92, z + 0.46, 2.42, 0.24, 0.32, 'car_chrome')
    # Forward crew cab (y = -4.75 .. -1.95)
    box(mb, x, cy - 3.35, z + 0.78, 2.44, 2.80, 1.05, 'car_red')
    box(mb, x, cy - 3.20, z + 1.83, 2.38, 2.45, 0.88, 'car_red')
    # Windshield + side cab windows + A-pillars
    box(mb, x, cy - 4.44, z + 1.90, 2.16, 0.08, 0.72, 'car_glass')
    for sgn in (-1.0, 1.0):
        box(mb, x + sgn * 1.19, cy - 3.20, z + 1.90, 0.06, 2.05, 0.68, 'car_glass')
        box(mb, x + sgn * 1.24, cy - 3.35, z + 0.48, 0.16, 2.50, 0.08, 'car_chrome')  # running board
        box(mb, x + sgn * 1.32, cy - 4.25, z + 2.15, 0.14, 0.08, 0.34, 'steel_dark')  # side mirror
    # Chrome front radiator grille + twin LED headlights + red/white emergency roof lightbar
    box(mb, x, cy - 4.78, z + 0.92, 1.35, 0.08, 0.76, 'car_chrome')
    for g in range(5):
        box(mb, x, cy - 4.82, z + 1.00 + g * 0.14, 1.22, 0.04, 0.05, 'paint_black')
    for sgn in (-1.0, 1.0):
        box(mb, x + sgn * 0.92, cy - 4.78, z + 1.05, 0.34, 0.08, 0.20, 'car_headlight')
        box(mb, x + sgn * 0.92, cy - 4.78, z + 1.32, 0.28, 0.08, 0.10, 'car_amber')
    # Emergency roof lightbar
    box(mb, x, cy - 3.85, z + 2.71, 1.75, 0.28, 0.14, 'car_chrome')
    for sgn in (-0.65, 0.0, 0.65):
        box(mb, x + sgn, cy - 3.85, z + 2.73, 0.44, 0.24, 0.14, 'car_taillight' if sgn != 0.0 else 'car_headlight')
    # Rear pump & equipment body (y = -1.80 .. +3.80) + aluminum roll-up bay doors
    box(mb, x, cy + 1.00, z + 0.78, 2.42, 5.55, 1.65, 'car_red')
    for sgn in (-1.0, 1.0):
        for by in (-0.85, 1.00, 2.65):
            box(mb, x + sgn * 1.22, cy + by, z + 0.92, 0.05, 1.45, 1.32, 'steel_galv')
    # Aluminum extension ladder rack on roof + rear hose bed & taillights
    for sgn in (-0.28, 0.28):
        box(mb, x + 0.65 + sgn, cy + 1.0, z + 2.48, 0.06, 5.2, 0.12, 'steel_galv')
    for r in range(12):
        box(mb, x + 0.65, cy - 1.3 + r * 0.42, z + 2.52, 0.56, 0.04, 0.04, 'steel_galv')
    box(mb, x - 0.35, cy + 1.2, z + 2.44, 1.15, 4.4, 0.22, 'cloth_khaki')  # folded hose bed
    for sgn in (-1.0, 1.0):
        box(mb, x + sgn * 0.95, cy + 3.80, z + 1.05, 0.24, 0.08, 0.42, 'car_taillight')
    # 6 properly oriented wheels (front axle + dual rear axles) with rubber tires & chrome rims
    for ay in (-3.65, 1.65, 2.95):
        for sgn in (-1.0, 1.0):
            wx = x + sgn * 1.12
            # Wheel cylinder along X axis via tube
            tube(mb, [(wx - 0.18, cy + ay, z + 0.52), (wx + 0.18, cy + ay, z + 0.52)], 0.52, 16, 'rubber')
            tube(mb, [(wx - 0.19, cy + ay, z + 0.52), (wx + 0.19, cy + ay, z + 0.52)], 0.28, 12, 'car_chrome')


def fire_station(mb, cx, cy, rng):
    ops = [O('S', -6, 4.0, 4.0), O('S', 0, 4.0, 4.0), O('S', 6, 4.0, 4.0), O('N', 0, 2.0, 2.4)]
    for k in range(4):
        ops.append(O('N', -10 + k * 6, 2.0, 1.4, sill=1.2, glass=True, mull=1))
    shell(mb, cx, cy, 30.0, 16.0, Z, 6.5, 0.35, 'brick', 0.0, ops=ops, parapet=0.6, floor_mat='concrete_worn')
    # Clean interior painted steel-deck ceiling (fixes brick ceiling!) + recessed LED strips
    box2(mb, cx - 14.6, cy - 7.6, cx + 14.6, cy + 7.6, Z + 6.10, Z + 6.22, 'plaster_white', bottom=True)
    for k in range(3):
        bx = cx - 6.0 + k * 6.0
        box(mb, bx, cy, Z + 6.04, 0.5, 10.0, 0.06, 'lamp')
        light(bx, cy, Z + 5.4, 1800.0, 1200.0, (1.0, 0.97, 0.92))
        # Yellow safety bay boundary lines on floor
        for sg in (-2.2, 2.2):
            box(mb, bx + sg, cy - 0.5, Z + 0.02, 0.12, 11.0, 0.01, 'paint_yellow')
        _fire_engine(mb, bx, cy, Z)
    box(mb, cx - 14.6, cy, Z + 6.5, 0.8, 16.0, 0.5, 'steel')  # roof edge
    sign(mb, "SITE FIRE STATION", cx, cy - 8.05, Z + 5.2, 9.0, 0.72, -90.0, bg='paint_red', fg='paint_white', border='paint_white')
    # hose tower
    box(mb, cx + 17.0, cy + 5.0, Z, 3.0, 3.0, 14.0, 'brick')


def guard_tower(mb, x, y, rot=0.0):
    """Elevated security guard tower with proper grounded steel switchback stair tower (zero floating stairs)."""
    for dx, dy in ((-1.2, -1.2), (1.2, -1.2), (1.2, 1.2), (-1.2, 1.2)):
        box(mb, x + dx, y + dy, Z, 0.35, 0.35, 8.0, 'concrete')
    box(mb, x, y, Z + 8.0, 4.2, 4.2, 0.35, 'concrete')
    shell(mb, x, y, 3.8, 3.8, Z + 8.0, 2.8, 0.2, 'concrete', rot,
          ops=[O('S', 0, 3.0, 1.5, sill=0.9, glass='glass_blue'), O('N', 0, 3.0, 1.5, sill=0.9, glass='glass_blue'),
               O('E', 0, 3.0, 1.5, sill=0.9, glass='glass_blue'), O('W', 0, 1.0, 2.1)], parapet=0.0)
    box(mb, x, y, Z + 10.8, 4.6, 4.6, 0.4, 'concrete')
    box(mb, x, y, Z + 11.2, 1.4, 0.2, 0.2, 'steel')
    box(mb, x + 1.2, y, Z + 11.2, 0.3, 1.8, 0.5, 'steel_dark')
    for sdx, sdy in ((1.5, 0), (-1.5, 0), (0, 1.5), (0, -1.5)):
        box(mb, x + sdx, y + sdy, Z + 11.2, 0.2, 0.2, 0.7, 'steel_dark')

    # Proper grounded switchback steel stair tower flush against the West doorway (x - 2.1)!
    tx0, tx1 = x - 4.3, x - 2.05
    ty0, ty1 = y - 2.2, y + 2.6
    # 4 vertical steel support posts grounded at Z
    for px in (tx0, tx1):
        for py in (ty0, ty1):
            box(mb, px, py, Z, 0.14, 0.14, 8.05, 'steel_dark')
    # Top catwalk landing at Z + 8.0 connecting flush to West tower doorway (x - 1.9, y)
    box2(mb, tx0 - 0.05, ty0, x - 1.90, y + 0.6, Z + 7.90, Z + 8.05, 'steel_dark')
    # Top landing safety yellow handrails
    for (ax, ay, bx, by) in ((tx0, ty0, tx0, y + 0.6), (tx0, ty0, x - 1.9, ty0), (tx0, y + 0.6, tx0 + 1.1, y + 0.6)):
        strut(mb, (ax, ay, Z + 9.05), (bx, by, Z + 9.05), 0.04, 'paint_yellow')
        strut(mb, (ax, ay, Z + 8.55), (bx, by, Z + 8.55), 0.03, 'paint_yellow')
    # Mid-landing at Z + 4.0 on the north end (y + 1.4 .. y + 2.6)
    box2(mb, tx0 - 0.05, y + 1.4, tx1 + 0.05, ty1 + 0.05, Z + 3.92, Z + 4.05, 'steel_dark')
    for (ax, ay, bx, by) in ((tx0, ty1, tx1, ty1), (tx0, y + 1.4, tx0, ty1), (tx1, y + 1.4, tx1, ty1)):
        strut(mb, (ax, ay, Z + 5.05), (bx, by, Z + 5.05), 0.04, 'paint_yellow')
    # Lower flight: ground (x - 3.7, y - 2.2, Z) -> mid-landing (x - 3.7, y + 1.4, Z + 4.0)
    n_steps = 16
    for i in range(n_steps):
        t = (i + 0.5) / n_steps
        sy_s = (y - 2.2) + t * 3.6
        sz_s = Z + t * 4.0
        box(mb, tx0 + 0.58, sy_s, sz_s - 0.06, 0.96, 0.24, 0.06, 'steel')
    for ox in (tx0 + 0.08, tx0 + 1.08):
        strut(mb, (ox, y - 2.2, Z + 1.0), (ox, y + 1.4, Z + 5.0), 0.04, 'paint_yellow')
        strut(mb, (ox, y - 2.2, Z), (ox, y + 1.4, Z + 4.0), 0.06, 'steel_dark')
    # Upper flight: mid-landing (x - 2.6, y + 1.4, Z + 4.0) -> top landing (x - 2.6, y - 1.4, Z + 8.0)
    for i in range(n_steps):
        t = (i + 0.5) / n_steps
        sy_s = (y + 1.4) - t * 2.8
        sz_s = Z + 4.0 + t * 4.0
        box(mb, tx1 - 0.56, sy_s, sz_s - 0.06, 0.96, 0.24, 0.06, 'steel')
    for ox in (tx1 - 1.06, tx1 - 0.06):
        strut(mb, (ox, y + 1.4, Z + 5.0), (ox, y - 1.4, Z + 9.0), 0.04, 'paint_yellow')
        strut(mb, (ox, y + 1.4, Z + 4.0), (ox, y - 1.4, Z + 8.0), 0.06, 'steel_dark')
    # Interior security guard desk & CCTV console inside elevated tower cab (Z+8.0)
    box(mb, x + 0.9, y, Z + 8.18, 0.85, 2.2, 0.82, 'mcr_bench_dark')
    box(mb, x + 1.05, y, Z + 9.02, 0.06, 0.65, 0.36, 'mcr_crt_cyan')
    # Exterior climbable emergency ladder on East tower face (Z -> Z+8.0 roof deck)
    register_ladder(mb, x + 1.98, y, Z, Z + 8.05, 0.0, cage=True)
    light(x, y, Z + 12.5, 2400.0, 1400.0, (1.0, 0.90, 0.72), night=True)


def saf(mb, cx, cy, rng):
    """Authentic, high-detail Nuclear Security Access Facility (CAS/SAF):
    26 m x 16 m architectural screening hall (local -X = North public entry, +X = South Protected Area exit).
    Features exterior canopy + anti-ram bollards, 3D T-bar acoustic ceiling with LED troffers & CCTV domes,
    ballistic-glass security booth, stanchion queues, tray tables, detailed X-ray scanners with steel rollers
    & lead curtains, 4 multi-zone walk-through metal detectors (aligned with APWRSecurityPortal at lx=+3.5),
    biometric badge pedestals, optical glass-wing turnstiles, and exit PPE/dosimeter station."""
    sx, sy, H = 26.0, 16.0, 4.6
    # Wide architectural storefront openings on West (North entry) & East (South PA exit), framed clerestory windows on sides
    ops = [
        O('W', 0, 6.4, 3.0),
        O('E', 0, 6.4, 3.0),
        O('S', -7.0, 3.2, 1.5, sill=1.25, glass='glass_blue', mull=2),
        O('S',  0.0, 3.2, 1.5, sill=1.25, glass='glass_blue', mull=2),
        O('S',  7.0, 3.2, 1.5, sill=1.25, glass='glass_blue', mull=2),
        O('N', -7.0, 3.2, 1.5, sill=1.25, glass='glass_blue', mull=2),
        O('N',  0.0, 3.2, 1.5, sill=1.25, glass='glass_blue', mull=2),
        O('N',  7.0, 3.2, 1.5, sill=1.25, glass='glass_blue', mull=2),
    ]
    shell(mb, cx, cy, sx, sy, Z, H, 0.35, 'plaster_grey', 0.0, ops=ops, parapet=0.65, floor_mat='tile_floor')

    # Exterior architectural details: precast concrete lower wainscot, roof fascia trim & overhanging entry canopies
    box2(mb, cx - sx / 2 - 0.08, cy - sy / 2 - 0.08, cx + sx / 2 + 0.08, cy + sy / 2 + 0.08, Z + H + 0.45, Z + H + 0.72, 'mcr_bench_dark')
    for side_x, sgn in ((cx - sx / 2, -1.0), (cx + sx / 2, 1.0)):
        # Overhanging anodized-aluminum entrance canopy + support columns + recessed downlights
        box(mb, side_x + sgn * 1.4, cy, Z + 3.25, 2.8, 9.2, 0.24, 'mcr_bench_dark')
        box(mb, side_x + sgn * 1.4, cy, Z + 3.12, 2.5, 8.8, 0.04, 'mcr_ceil_tile')
        for py in (-4.1, 4.1):
            box(mb, side_x + sgn * 2.5, cy + py, Z, 0.20, 0.20, 3.25, 'steel_dark')
        for ly in (-2.6, 0.0, 2.6):
            box(mb, side_x + sgn * 1.4, cy + ly, Z + 3.09, 0.9, 0.35, 0.03, 'lamp')
        # Aluminum storefront door frame + propped-open glass double doors (walkable 4.2 m clear opening!)
        box(mb, side_x, cy - 3.15, Z, 0.42, 0.14, 3.0, 'mcr_trim_alum')
        box(mb, side_x, cy + 3.15, Z, 0.42, 0.14, 3.0, 'mcr_trim_alum')
        box(mb, side_x, cy, Z + 2.95, 0.42, 6.45, 0.12, 'mcr_trim_alum')
        for py in (-2.55, 2.55):
            box(mb, side_x - sgn * 0.65, cy + py, Z + 0.02, 1.25, 0.08, 2.70, 'mcr_trim_alum')
            box(mb, side_x - sgn * 0.65, cy + py, Z + 0.25, 1.05, 0.04, 2.20, 'glass')
    # Heavy anti-ram crash bollards outside North entry (lx = -15.4) spaced with a 1.84 m center pedestrian gap (blocks cars, clear for people!)
    for by in (-6.6, -4.8, -3.0, -1.05, 1.05, 3.0, 4.8, 6.6):
        cyl(mb, cx - sx / 2 - 2.4, cy + by, Z, 0.13, 1.02, 10, 'steel_dark', cap_top=True)
        cyl(mb, cx - sx / 2 - 2.4, cy + by, Z + 0.68, 0.135, 0.18, 10, 'paint_yellow', cap_top=True)
    # Flush concrete exterior entrance plaza on North side (bridges road at Z=10.0 smoothly to SAF floor at Z=10.03!)
    box2(mb, cx - sx / 2 - 4.8, cy - 7.8, cx - sx / 2, cy + 7.8, Z - 0.15, Z + 0.03, 'concrete_new', top='concrete_new', bottom=False)
    # South exit concrete apron flush with Protected Area concrete yard deck
    box2(mb, cx + sx / 2, cy - 7.8, cx + sx / 2 + 2.4, cy + 7.8, Z - 0.15, Z + 0.03, 'concrete_new', top='concrete_new', bottom=False)
    # Crisp raised interior tile floor slab (+3 cm) so underlying terrain never pokes through
    box2(mb, cx - sx / 2 + 0.25, cy - sy / 2 + 0.25, cx + sx / 2 - 0.25, cy + sy / 2 - 0.25, Z - 0.02, Z + 0.035, 'tile_floor', top='tile_floor', bottom=False)

    # Interior floor: recessed black rubber walk-off entry mats, dark cove baseboards & brushed aluminum chair-rails
    box2(mb, cx - 12.4, cy - 3.4, cx - 9.8, cy + 3.4, Z + 0.04, Z + 0.055, 'paint_black')
    box2(mb, cx + 9.8,  cy - 3.4, cx + 12.4, cy + 3.4, Z + 0.04, Z + 0.055, 'paint_black')
    # Interior wall wainscot trim & aluminum wall bumper rails along S/N interior walls
    for sy_s, off in ((cy - 7.62, 0.04), (cy + 7.62, -0.04)):
        box(mb, cx, sy_s + off, Z + 0.01, sx - 0.8, 0.05, 0.16, 'mcr_bench_dark')   # cove baseboard
        box(mb, cx, sy_s + off, Z + 1.02, sx - 0.8, 0.05, 0.09, 'mcr_trim_alum')    # waist bumper rail
        # Proper window sills & vertical trim frames around each window
        for wx in (-7.0, 0.0, 7.0):
            box(mb, cx + wx, sy_s + off * 1.5, Z + 1.18, 3.45, 0.18, 0.08, 'mcr_trim_alum')
            box(mb, cx + wx, sy_s + off * 1.5, Z + 2.76, 3.45, 0.18, 0.08, 'mcr_trim_alum')

    # Full 3D T-Bar Suspended Acoustic Ceiling Grid + Recessed 2x4 LED Troffers + CCTV Domes + Even Lights!
    cz = Z + 4.10
    box2(mb, cx - 12.6, cy - 7.6, cx + 12.6, cy + 7.6, cz, cz + 0.12, 'mcr_ceil_tile', bottom=True)
    gx = cx - 11.5
    while gx < cx + 12.0:
        box(mb, gx, cy, cz - 0.03, 0.04, 15.0, 0.04, 'mcr_trim_alum')
        gx += 2.2
    gy = cy - 6.6
    while gy < cy + 7.0:
        box(mb, cx, gy, cz - 0.03, 25.0, 0.04, 0.04, 'mcr_trim_alum')
        gy += 2.2
    for lx in (cx - 8.5, cx - 2.5, cx + 3.5, cx + 9.0):
        for ly in (cy - 4.2, cy, cy + 4.2):
            box(mb, lx, ly, cz - 0.05, 1.40, 0.65, 0.04, 'mcr_bench_dark')
            box(mb, lx, ly, cz - 0.065, 1.28, 0.54, 0.02, 'lamp')
    for lx in (cx - 7.5, cx, cx + 7.5):
        light(lx, cy, cz - 0.45, 1300.0, 1150.0, (1.0, 0.98, 0.94))
    # Ceiling-mounted black security CCTV dome cameras
    for (dx, dy) in ((-8.0, -5.0), (-8.0, 5.0), (4.0, -5.0), (4.0, 5.0)):
        cyl(mb, cx + dx, cy + dy, cz - 0.14, 0.14, 0.10, 12, 'paint_black')
        cyl(mb, cx + dx, cy + dy, cz - 0.22, 0.11, 0.09, 12, 'car_glass')

    # Painted floor safety lines: yellow pre-screening staging line, white lane dividers, green cleared zone
    box(mb, cx - 5.2, cy, Z + 0.044, 0.14, 12.6, 0.008, 'paint_yellow')
    box(mb, cx + 3.5, cy, Z + 0.044, 0.10, 13.0, 0.008, 'road_line_white')
    box(mb, cx + 8.6, cy, Z + 0.044, 0.14, 12.6, 0.008, 'steel_paint_green')

    # Stainless Retractable-Belt Queue Stanchions (North entry lobby, lx = -8.5 .. -5.6)
    for sy_q in (-5.6, -2.6, 0.4, 3.4):
        for sx_q in (-8.4, -6.0):
            cyl(mb, cx + sx_q, cy + sy_q, Z, 0.16, 0.04, 10, 'steel_dark', cap_top=True)
            cyl(mb, cx + sx_q, cy + sy_q, Z + 0.04, 0.035, 0.92, 8, 'car_chrome', cap_top=True)
        box(mb, cx - 7.2, cy + sy_q, Z + 0.86, 2.35, 0.02, 0.055, 'paint_yellow')

    # 4 HIGH-DETAIL SCREENING LANES (ly = -4.5, -1.5, +1.5, +4.5 -> matches APWRSecurityPortal at lx = +3.5!)
    for k in range(4):
        yy = cy - 4.5 + k * 3.0
        # --- (a) Personal-item tray staging table with stacked plastic screening trays (lx = -5.0)
        box(mb, cx - 4.8, yy + 0.95, Z, 1.05, 0.72, 0.76, 'steel_galv')
        box(mb, cx - 4.8, yy + 0.95, Z + 0.76, 1.10, 0.76, 0.04, 'mcr_trim_alum')
        for tr in range(4):
            box(mb, cx - 4.8, yy + 0.95, Z + 0.80 + tr * 0.075, 0.48, 0.36, 0.06, 'plaster_grey')

        # --- (b) Detailed Industrial X-Ray Baggage Scanner (lx = -1.6)
        # Heavy brushed-steel chassis + individual cylindrical metal infeed/outfeed rollers!
        box(mb, cx - 1.6, yy + 0.95, Z, 3.9, 0.86, 0.74, 'steel_dark')
        box(mb, cx - 1.6, yy + 0.95, Z + 0.74, 3.8, 0.74, 0.04, 'paint_black')   # matte rubber conveyor belt
        # Side stainless roller beds (6 rollers on infeed & 6 on outfeed!)
        for r_off in (-1.75, -1.55, -1.35, -1.15, 1.15, 1.35, 1.55, 1.75):
            tube(mb, [(cx - 1.6 + r_off, yy + 0.60, Z + 0.79), (cx - 1.6 + r_off, yy + 1.30, Z + 0.79)], 0.032, 8, 'car_chrome')
        # Sloped lead-shielded X-ray tunnel hood + stainless trim + dark vinyl lead curtains at both ends!
        box(mb, cx - 1.6, yy + 0.95, Z + 0.78, 1.50, 0.94, 0.86, 'steel_galv')
        box(mb, cx - 1.6, yy + 0.95, Z + 1.64, 1.25, 0.86, 0.14, 'mcr_bench_dark')
        for end_x in (-2.34, -0.86):
            for strip in range(5):
                box(mb, cx + end_x, yy + 0.66 + strip * 0.14, Z + 0.86, 0.025, 0.11, 0.68, 'paint_black')
        # Red E-stop button box + status beacon tower on top of X-ray tunnel
        box(mb, cx - 2.38, yy + 0.56, Z + 0.68, 0.08, 0.12, 0.14, 'paint_yellow')
        cyl(mb, cx - 2.43, yy + 0.56, Z + 0.75, 0.035, 0.04, 8, 'paint_red')
        cyl(mb, cx - 1.6, yy + 1.32, Z + 1.64, 0.03, 0.42, 8, 'steel_dark')
        cyl(mb, cx - 1.6, yy + 1.32, Z + 2.06, 0.045, 0.10, 10, 'mcr_led_green', cap_top=True)
        # Articulated operator console arm with slim dark-bezel widescreen X-ray monitor (NOT a floating cyan cube!)
        box(mb, cx - 1.6, yy + 0.44, Z + 0.78, 0.10, 0.10, 0.58, 'steel_dark')
        box(mb, cx - 1.6, yy + 0.40, Z + 1.18, 0.54, 0.05, 0.34, 'paint_black')      # slim dark monitor bezel
        box(mb, cx - 1.6, yy + 0.37, Z + 1.18, 0.48, 0.015, 0.28, 'mcr_crt_cyan')    # recessed X-ray display

        # --- (c) Multi-Zone Walk-Through Metal Detector Arch (lx = +3.5 -> exact C++ APWRSecurityPortal sync!)
        # Chamfered composite side panels + brushed aluminum edge trim + vertical zone LED strips!
        for sy_p in (-0.54, 0.54):
            box(mb, cx + 3.5, yy + sy_p, Z, 0.68, 0.12, 2.24, 'mcr_bench_dark')
            box(mb, cx + 3.5, yy + sy_p, Z + 0.04, 0.70, 0.04, 2.16, 'mcr_trim_alum')
            # Vertical multi-zone LED indicator bar facing incoming person
            box(mb, cx + 3.15, yy + sy_p, Z + 0.35, 0.02, 0.05, 1.65, 'mcr_led_green')
        # Overhead detector electronics header + digital counter + circular status dome beacon
        box(mb, cx + 3.5, yy, Z + 2.22, 0.72, 1.24, 0.26, 'mcr_bench_dark')
        box(mb, cx + 3.5, yy, Z + 2.24, 0.74, 1.26, 0.05, 'mcr_trim_alum')
        box(mb, cx + 3.13, yy, Z + 2.30, 0.02, 0.42, 0.10, 'mcr_crt_cyan')
        cyl(mb, cx + 3.5, yy, Z + 2.48, 0.11, 0.12, 12, 'mcr_led_green', cap_top=True)

        # --- (d) Biometric Badge & Hand-Geometry Pedestal + Optical Glass-Wing Turnstile (lx = +6.8)
        box(mb, cx + 6.8, yy + 0.46, Z, 1.25, 0.32, 0.98, 'steel_galv')
        box(mb, cx + 6.8, yy + 0.46, Z + 0.98, 1.28, 0.34, 0.04, 'mcr_bench_dark')
        # Illuminated badge-swipe pad & green lane arrow on top of turnstile housing
        box(mb, cx + 6.32, yy + 0.46, Z + 1.02, 0.18, 0.16, 0.02, 'paint_black')
        box(mb, cx + 6.32, yy + 0.46, Z + 1.04, 0.10, 0.04, 0.01, 'mcr_led_green')
        # Clear tempered-glass optical barrier wing (retracted slightly open so players walk through smoothly!)
        box(mb, cx + 6.8, yy + 0.08, Z + 0.22, 0.03, 0.44, 0.72, 'glass')

    # --- Glass-Enclosed Security Officer Booth (West/North corner: lx = -8.5..-3.5, ly = +5.8..+7.5)
    bx_m, by_m = cx - 6.0, cy + 6.4
    box(mb, bx_m, by_m, Z, 5.0, 2.0, 0.96, 'mcr_bench_dark')
    box(mb, bx_m, by_m, Z + 0.96, 5.1, 2.1, 0.06, 'mcr_desk_walnut')
    # Full-height ballistic glass booth partition with dark aluminum mullions + stainless pass-through tray
    box(mb, bx_m, by_m - 1.02, Z + 1.02, 5.0, 0.05, 1.75, 'glass')
    for mx in (-2.5, -0.8, 0.8, 2.5):
        box(mb, bx_m + mx, by_m - 1.02, Z + 1.02, 0.08, 0.10, 1.80, 'mcr_bench_dark')
    box(mb, bx_m, by_m - 1.02, Z + 2.78, 5.08, 0.12, 0.12, 'mcr_bench_dark')
    box(mb, bx_m, by_m - 0.96, Z + 1.02, 0.55, 0.30, 0.04, 'steel_galv')    # badge pass-through tray
    # 3 Slim-bezel security CCTV & access-control monitors on desk
    for mx in (-1.4, 0.0, 1.4):
        box(mb, bx_m + mx, by_m + 0.15, Z + 1.02, 0.08, 0.08, 0.22, 'steel_dark')
        box(mb, bx_m + mx, by_m + 0.12, Z + 1.24, 0.58, 0.04, 0.34, 'paint_black')
        box(mb, bx_m + mx, by_m + 0.10, Z + 1.24, 0.52, 0.015, 0.28, 'mcr_crt_cyan')

    # --- Exit PPE, Dosimeter Rack & Radiation Frisker Cabinet (South/East corner: lx = +9.8, ly = -6.4)
    box(mb, cx + 9.6, cy - 6.6, Z, 3.2, 0.70, 2.05, 'steel_galv')
    box(mb, cx + 9.6, cy - 6.24, Z + 1.05, 2.9, 0.05, 0.08, 'paint_yellow')
    for hx in range(5):
        cyl(mb, cx + 8.4 + hx * 0.6, cy - 6.55, Z + 1.30, 0.14, 0.12, 10, 'paint_yellow', cap_top=True)  # spare hard hats
    # Wall-mounted red fire extinguisher cabinet
    box(mb, cx + 11.8, cy + 7.45, Z + 1.15, 0.42, 0.22, 0.78, 'paint_red')
    box(mb, cx + 11.8, cy + 7.33, Z + 1.25, 0.30, 0.02, 0.48, 'glass')

    # Crisp Architectural Signage (Exterior & Interior)
    sign(mb, "SECURITY ACCESS FACILITY  —  PROTECTED AREA ENTRY", cx - 14.42, cy, Z + 3.45, 9.0, 0.52, 180.0, bg='paint_black', fg='paint_white', border='paint_yellow')
    sign(mb, "REMOVE ALL METAL ITEMS  |  EQUIP PLANT BADGE ([1]-[6])", cx + 3.5, cy, Z + 3.42, 10.6, 0.42, 180.0, bg='paint_black', fg='paint_yellow', border='paint_white')
    sign(mb, "PROTECTED AREA  —  CONTROL BUILDING & MCR AHEAD ->", cx + 14.42, cy, Z + 3.45, 9.0, 0.52, 0.0, bg='paint_black', fg='paint_yellow', border='paint_white')


def vehicle_barriers(mb, x0, y0, x1, y1, step=2.2):
    L = math.hypot(x1 - x0, y1 - y0)
    n = max(1, int(L / step))
    for k in range(n + 1):
        f = k / n
        x, y = x0 + (x1 - x0) * f, y0 + (y1 - y0) * f
        z = gz(x, y)
        cyl(mb, x, y, z, 0.13, 1.0, 8, 'steel', cap_top=True)
        cyl(mb, x, y, z + 0.7, 0.14, 0.12, 8, 'paint_yellow', cap_top=True)


def fence_poly(mb, pts, z_fn, h=3.0, razor=True, post_step=3.0, closed=True, double=False, gates=()):
    """Chain-link fence along points with posts, rails, top outriggers + razor wire (cheap geometry)."""
    P = list(pts) + ([pts[0]] if closed else [])
    for i in range(len(P) - 1):
        a, b = P[i], P[i + 1]
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(1, int(L / post_step))
        for k in range(n):
            f0, f1 = k / n, (k + 1) / n
            xa, ya = a[0] + (b[0] - a[0]) * f0, a[1] + (b[1] - a[1]) * f0
            xb, yb = a[0] + (b[0] - a[0]) * f1, a[1] + (b[1] - a[1]) * f1
            za, zb = z_fn(xa, ya), z_fn(xb, yb)
            mb.face([(xa, ya, za), (xb, yb, zb), (xb, yb, zb + h), (xa, ya, za + h)], 'chainlink',
                    uvs=[(0, 0), (L / n / 2.4, 0), (L / n / 2.4, h / 2.4), (0, h / 2.4)])
            mb.face([(xb, yb, zb), (xa, ya, za), (xa, ya, za + h), (xb, yb, zb + h)], 'chainlink',
                    uvs=[(L / n / 2.4, 0), (0, 0), (0, h / 2.4), (L / n / 2.4, h / 2.4)])
            strut(mb, (xa, ya, za + h), (xb, yb, zb + h), 0.05, 'steel')
            strut(mb, (xa, ya, za + 0.1), (xb, yb, zb + 0.1), 0.04, 'steel')
            if razor:
                strut(mb, (xa, ya, za + h + 0.35), (xb, yb, zb + h + 0.35), 0.03, 'razor')
            strut(mb, (xa, ya, za), (xa, ya, za + h + 0.4), 0.08, 'steel')
    return


def lamp_post(h=9.0):
    mb = MB('lamp_post')
    cyl(mb, 0, 0, 0, 0.18, 0.5, 8, 'concrete')
    cyl(mb, 0, 0, 0.5, 0.1, h - 0.5, 8, 'steel_dark', r_top=0.06)
    strut(mb, (0, 0, h), (1.6, 0, h + 0.25), 0.07, 'steel_dark')
    box(mb, 1.8, 0, h + 0.05, 0.9, 0.35, 0.12, 'steel_dark')
    box(mb, 1.8, 0, h - 0.03, 0.8, 0.3, 0.05, 'lamp')
    return mb


def make_props():
    P = PROPS
    P['lamp_post'] = lamp_post(9.0)
    mb = MB('lamp_short')
    cyl(mb, 0, 0, 0, 0.1, 4.5, 8, 'steel_dark', r_top=0.07)
    box(mb, 0, 0, 4.5, 0.5, 0.5, 0.15, 'steel_dark')
    box(mb, 0, 0, 4.42, 0.4, 0.4, 0.06, 'lamp')
    P['lamp_short'] = mb
    mb = MB('bollard')
    cyl(mb, 0, 0, 0, 0.12, 1.0, 8, 'steel')
    cyl(mb, 0, 0, 0.6, 0.125, 0.15, 8, 'paint_yellow')
    P['bollard'] = mb
    mb = MB('jersey')   # K-rail / jersey barrier 3 m
    for s_ in (-1, 1):
        mb.face([(-1.5, s_ * 0.3, 0), (1.5, s_ * 0.3, 0), (1.5, s_ * 0.3, 0.2), (-1.5, s_ * 0.3, 0.2)] if s_ > 0 else [(1.5, s_ * 0.3, 0), (-1.5, s_ * 0.3, 0), (-1.5, s_ * 0.3, 0.2), (1.5, s_ * 0.3, 0.2)], 'concrete')
    box(mb, 0, 0, 0, 3.0, 0.6, 0.2, 'concrete')
    box(mb, 0, 0, 0.2, 3.0, 0.3, 0.6, 'concrete')
    box(mb, 0, 0, 0.8, 3.0, 0.2, 0.0, 'concrete') if False else None
    P['jersey'] = mb
    mb = MB('container')
    box(mb, 0, 0, 0, 6.06, 2.44, 2.6, 'container_blue')
    for k in range(12):
        box(mb, -2.8 + k * 0.5, 1.22, 0.05, 0.06, 0.04, 2.5, 'steel_dark')
        box(mb, -2.8 + k * 0.5, -1.22, 0.05, 0.06, 0.04, 2.5, 'steel_dark')
    P['container_blue'] = mb
    for nm, col in (('container_red', 'container_red'), ('container_green', 'container_green'), ('container_grey', 'container_grey')):
        mb = MB(nm)
        box(mb, 0, 0, 0, 6.06, 2.44, 2.6, col)
        for k in range(12):
            box(mb, -2.8 + k * 0.5, 1.22, 0.05, 0.06, 0.04, 2.5, 'steel_dark')
            box(mb, -2.8 + k * 0.5, -1.22, 0.05, 0.06, 0.04, 2.5, 'steel_dark')
        P[nm] = mb
    mb = MB('cask')   # dry storage cask (HI-STORM style)
    cyl(mb, 0, 0, 0, 1.75, 5.9, 20, 'concrete', cap_top=False)
    cyl(mb, 0, 0, 5.9, 1.75, 0.25, 20, 'steel_dark', cap_top=True)
    for k in range(4):
        a = k * math.pi / 2 + math.pi / 4
        cyl(mb, 1.65 * math.cos(a), 1.65 * math.sin(a), 0.0, 0.22, 0.45, 8, 'steel_dark')
        cyl(mb, 1.55 * math.cos(a), 1.55 * math.sin(a), 5.2, 0.16, 0.5, 8, 'steel_dark')
    P['cask'] = mb
    mb = MB('transformer')     # GSU: tank, radiator banks, HV bushings, conservator, OLTC
    box(mb, 0, 0, 0.0, 9.2, 5.4, 0.55, 'concrete')                         # pad
    box(mb, 0, 0, 0.55, 7.6, 4.2, 5.4, 'steel_paint_green')                 # main tank
    # corrugated radiator banks (both long sides)
    for sy_ in (-1, 1):
        for k in range(14):
            x = -3.4 + k * 0.52
            box(mb, x, sy_ * 2.55, 1.0, 0.08, 0.85, 4.4, 'steel_paint_green')
            box(mb, x, sy_ * 2.95, 1.1, 0.06, 0.08, 4.2, 'steel_dark')
        # header pipes top/bottom of radiators
        tube(mb, [(-3.5, sy_ * 2.55, 1.15), (3.5, sy_ * 2.55, 1.15)], 0.08, 6, 'steel')
        tube(mb, [(-3.5, sy_ * 2.55, 5.2), (3.5, sy_ * 2.55, 5.2)], 0.08, 6, 'steel')
    # HV bushings (3) with petticoat sheds
    for k in range(3):
        bx = -2.0 + k * 2.0
        cyl(mb, bx, 0, 5.95, 0.22, 0.35, 10, 'steel_dark', cap_top=True)
        cyl(mb, bx, 0, 6.3, 0.18, 3.6, 10, 'insulator', r_top=0.12, cap_top=True)
        for q in range(10):
            cyl(mb, bx, 0, 6.45 + q * 0.32, 0.42 - 0.015 * q, 0.08, 12, 'insulator')
        cyl(mb, bx, 0, 9.9, 0.08, 0.25, 8, 'steel', cap_top=True)          # corona ring tip
        tube(mb, [(bx, 0, 10.1), (bx, 0, 10.1), (bx, 0.9, 11.2)], 0.03, 5, 'steel', caps=False)
    # LV bushings on the short end
    for k in range(3):
        by = -1.0 + k * 1.0
        cyl(mb, 3.9, by, 4.8, 0.14, 1.6, 8, 'insulator', r_top=0.1, cap_top=True)
        for q in range(4):
            cyl(mb, 3.9, by, 5.0 + q * 0.28, 0.28 - 0.02 * q, 0.06, 8, 'insulator')
    # conservator tank + breather
    cyl(mb, -2.8, 0, 6.6, 0.55, 3.2, 14, 'steel_paint_green', cap_top=True, cap_bot=True)
    tube(mb, [(-2.8, 0, 6.6), (-1.5, 0, 6.0), (-0.5, 0, 5.95)], 0.08, 6, 'steel')
    box(mb, -4.0, 0, 5.95, 0.35, 0.35, 0.7, 'steel_dark')                  # silica gel breather
    # OLTC cabinet + cooling fans
    box(mb, 4.0, 0, 0.55, 1.4, 2.4, 3.2, 'steel_paint_green')
    for k in range(3):
        cyl(mb, 2.6, -1.4 + k * 1.4, 1.2, 0.55, 0.25, 12, 'steel_dark', cap_top=True)
        box(mb, 2.6, -1.4 + k * 1.4, 1.45, 1.1, 1.1, 0.08, 'steel')
    # bund wall + oil pit
    box2(mb, -5.0, -3.5, 5.0, 3.5, 0.0, 0.55, 'concrete', sides=(True, True, True, True), top=None, bottom=False)
    P['transformer'] = mb
    mb = MB('breaker')   # SF6 dead-tank breaker, 3 poles
    box(mb, 0, 0, 0, 1.6, 5.6, 0.5, 'concrete')
    for k in range(3):
        y = -2.0 + k * 2.0
        cyl(mb, 0, y, 0.5, 0.42, 2.8, 14, 'steel_paint_green', cap_top=True)
        cyl(mb, 0, y, 3.3, 0.22, 1.8, 10, 'insulator', r_top=0.16)
        for q in range(5):
            cyl(mb, 0, y, 3.45 + q * 0.28, 0.36 - 0.02 * q, 0.07, 10, 'insulator')
        cyl(mb, 0, y, 5.1, 0.28, 0.35, 10, 'steel', cap_top=True)
        # CT / support posts
        for dx in (-0.7, 0.7):
            cyl(mb, dx, y, 0.5, 0.12, 2.6, 8, 'insulator')
            strut(mb, (dx, y, 3.1), (0, y, 3.3), 0.06, 'steel')
    box(mb, 0, 0, 2.6, 0.5, 5.0, 0.25, 'steel_dark')
    P['breaker'] = mb
    mb = MB('disconnect')   # vertical-break disconnect, 3 poles
    for k in range(3):
        y = -2.0 + k * 2.0
        for dy in (-0.55, 0.55):
            cyl(mb, 0, y + dy, 0, 0.14, 3.6, 8, 'insulator')
            for q in range(4):
                cyl(mb, 0, y + dy, 0.4 + q * 0.7, 0.26 - 0.02 * q, 0.07, 8, 'insulator')
        strut(mb, (0, y - 0.55, 3.7), (0, y + 0.55, 3.7), 0.08, 'steel')
        # open blade (tilted)
        strut(mb, (0, y - 0.4, 3.7), (0.15, y + 0.5, 5.4), 0.06, 'steel')
    P['disconnect'] = mb
    mb = MB('gantry')   # lattice portal frame with insulator strings
    for s_ in (-1, 1):
        box(mb, 0, s_ * 6.0, 0, 0.55, 0.55, 14.2, 'steel')
        for k in range(6):
            strut(mb, (-0.2, s_ * 6.0, 0.8 + k * 2.2), (0.2, s_ * 6.0, 2.0 + k * 2.2), 0.05, 'steel')
            strut(mb, (0.2, s_ * 6.0, 0.8 + k * 2.2), (-0.2, s_ * 6.0, 2.0 + k * 2.2), 0.05, 'steel')
    strut(mb, (0, -6.0, 13.4), (0, 6.0, 13.4), 0.4, 'steel')
    strut(mb, (0, -6.0, 11.4), (0, 6.0, 11.4), 0.32, 'steel')
    strut(mb, (0, -6.0, 13.4), (0, -6.0, 11.4), 0.12, 'steel')
    strut(mb, (0, 6.0, 13.4), (0, 6.0, 11.4), 0.12, 'steel')
    for k in range(3):
        y = -3.0 + k * 3.0
        tube(mb, [(0, y, 13.4), (0, y, 11.0)], 0.12, 8, 'insulator')
        for q in range(6):
            cyl(mb, 0, y, 11.2 + q * 0.35, 0.28 - 0.015 * q, 0.08, 8, 'insulator')
        cyl(mb, 0, y, 10.9, 0.35, 0.12, 10, 'steel', cap_top=True)         # corona ring
    P['gantry'] = mb
    mb = MB('tank_small')
    tank_v(mb, 0, 0, 0, 3.0, 8.0, 'steel_paint_green', base=True, ladder=True)
    P['tank_small'] = mb
    mb = MB('hydrant')
    cyl(mb, 0, 0, 0, 0.15, 0.7, 8, 'paint_red')
    box(mb, 0.0, 0.0, 0.45, 0.45, 0.14, 0.14, 'paint_red')
    cyl(mb, 0, 0, 0.7, 0.18, 0.08, 8, 'paint_red')
    P['hydrant'] = mb
    mb = MB('camera_pole')
    cyl(mb, 0, 0, 0, 0.12, 7.0, 8, 'steel_dark', r_top=0.08)
    box(mb, 0.2, 0, 6.9, 0.5, 0.2, 0.22, 'steel_dark')
    box(mb, 0.4, 0, 6.9, 0.1, 0.18, 0.18, 'glass')
    P['camera_pole'] = mb
    mb = MB('solar_carport')  # 5 m x 5.4 m bay, tilted panels
    for dx in (-2.2, 2.2):
        cyl(mb, dx, 0, 0, 0.12, 3.2, 8, 'steel_dark')
    mb.face([(-2.9, -2.7, 3.0), (2.9, -2.7, 3.0), (2.9, 2.7, 3.7), (-2.9, 2.7, 3.7)][::-1] if False else [(-2.9, -2.7, 3.0), (2.9, -2.7, 3.0), (2.9, 2.7, 3.7), (-2.9, 2.7, 3.7)], 'solar', uvs=[(0, 0), (2.9, 0), (2.9, 2.7), (0, 2.7)])
    mb.face([(-2.9, 2.7, 3.5), (2.9, 2.7, 3.5), (2.9, -2.7, 2.8), (-2.9, -2.7, 2.8)], 'steel_dark')
    P['solar_carport'] = mb
    mb = MB('bench')
    box(mb, 0, 0, 0.45, 1.6, 0.45, 0.06, 'wood')
    box(mb, 0, -0.2, 0.7, 1.6, 0.06, 0.4, 'wood')
    for dx in (-0.7, 0.7):
        box(mb, dx, 0, 0, 0.08, 0.4, 0.45, 'steel_dark')
    P['bench'] = mb
    mb = MB('dumpster')
    box(mb, 0, 0, 0, 3.0, 1.8, 1.4, 'steel_paint_green')
    box(mb, 0, 0, 1.4, 3.1, 1.9, 0.08, 'paint_black')
    P['dumpster'] = mb
    mb = MB('tetrapod')
    cx_ = 0
    legs = [(0.0, 0.0, 1.0), (0.943, 0.0, -0.333), (-0.471, 0.816, -0.333), (-0.471, -0.816, -0.333)]
    for (lx, ly, lz) in legs:
        n = math.sqrt(lx * lx + ly * ly + lz * lz)
        tube(mb, [(0, 0, 1.7), (lx / n * 2.0, ly / n * 2.0, 1.7 + lz / n * 2.0)], 0.55, 8, 'concrete_rough', caps=True)
    P['tetrapod'] = mb
    mb = MB('boulder')
    r = random.Random(3)
    ico = []
    for i in range(10):
        for j in range(16):
            pass
    cyl(mb, 0, 0, 0, 1.0, 0.1, 8, 'rock')
    P['boulder'] = mb


def tank_farm(mb, cx, cy, rng):
    # two fuel oil tanks + demin water + nitrogen / hydrogen skids inside bund
    box2(mb, cx - 34, cy - 18, cx + 34, cy + 18, Z, Z + 0.9, 'concrete', bottom=False, top='concrete_worn')
    box2(mb, cx - 33.5, cy - 17.5, cx + 33.5, cy + 17.5, Z + 0.1, Z + 0.1001, 'concrete')
    for k, r in enumerate((11.0, 11.0, 7.0)):
        xx = cx - 20 + k * 21
        th = 13.0 if k < 2 else 11.0
        tank_v(mb, xx, cy, Z + 0.9, r, th, 'steel_paint_blue' if k == 0 else 'paint_white', dome_top=(k == 2), seg=28, ladder=False)
        register_ladder(mb, xx, cy - r - 0.14, Z + 0.9, Z + 0.9 + th, -90.0, cage=True)
    for k in range(10):
        cyl(mb, cx + 22 + (k % 5) * 1.0, cy + 10 + (k // 5) * 1.0, Z + 0.9, 0.3, 1.9, 8, 'steel_paint_green')


def isfsi(mb, cx, cy, rng):
    box2(mb, cx - 48, cy - 20, cx + 48, cy + 20, Z, Z + 0.35, 'concrete_new')
    for i in range(14):
        for j in range(5):
            place('cask', cx - 42 + i * 6.2, cy - 14 + j * 7.0, Z + 0.35, 0.0)
    for sgn in (-1, 1):
        for k in range(8):
            place('jersey', cx - 42 + k * 12, cy + sgn * 23.0, Z, 0.0)


def switchyard(mb, cx, cy, sx, sy, rng):
    """500 kV switchyard: gantries, breakers, disconnects, transformers, bus tubes, control house."""
    # Dark crushed basalt/granite substation aggregate (never blows out to white under sodium floods!)
    box2(mb, cx - sx / 2, cy - sy / 2, cx + sx / 2, cy + sy / 2, Z, Z + 0.08, 'gravel', top='gravel')
    # Concrete perimeter curb + central maintenance access lane & precast cable trenches
    box2(mb, cx - sx / 2 - 0.35, cy - sy / 2 - 0.35, cx + sx / 2 + 0.35, cy - sy / 2, Z, Z + 0.16, 'concrete')
    box2(mb, cx - sx / 2 - 0.35, cy + sy / 2, cx + sx / 2 + 0.35, cy + sy / 2 + 0.35, Z, Z + 0.16, 'concrete')
    box2(mb, cx - sx / 2 + 4.0, cy - sy / 2 + 12.0, cx + sx / 2 - 4.0, cy - sy / 2 + 16.2, Z + 0.06, Z + 0.12, 'asphalt', top='asphalt')
    box2(mb, cx - sx / 2 + 4.0, cy + 12.2, cx + sx / 2 - 4.0, cy + 13.4, Z + 0.06, Z + 0.14, 'concrete_new', top='metal_plate')
    bays = int(sx // 14)
    for i in range(bays):
        x = cx - sx / 2 + 8 + i * 14.0
        place('gantry', x, cy, Z, 0.0)
        # Tall lightning-arrestor static masts on gantry legs
        for s_m in (-1, 1):
            cyl(mb, x, cy + s_m * 6.0, Z + 14.2, 0.14, 5.2, 8, 'steel_galv', r_top=0.04, cap_top=True)
        place('breaker', x - 3.5, cy - 8.0, Z, 90.0)
        place('breaker', x - 3.5, cy + 8.0, Z, 90.0)
        place('disconnect', x + 3.5, cy, Z, 0.0)
        # Porcelain post insulators supporting North & South 500 kV rigid tubular aluminum main busbars!
        for bus_s in (-1, 1):
            for k in range(3):
                by_p = cy + bus_s * (11.8 + k * 2.2)
                cyl(mb, x, by_p, Z, 0.22, 3.8, 8, 'steel_galv', cap_top=True)
                cyl(mb, x, by_p, Z + 3.8, 0.14, 2.6, 8, 'insulator', r_top=0.11, cap_top=True)
                for q in range(5):
                    cyl(mb, x, by_p, Z + 4.1 + q * 0.45, 0.26, 0.06, 8, 'insulator')
                if i < bays - 1:
                    tube(mb, [(x, by_p, Z + 6.45), (x + 14.0, by_p, Z + 6.45)], 0.085, 6, 'steel', caps=False)
        # Vertical dropper leads from overhead gantry insulators down to breakers & disconnects
        for k in range(3):
            ky = cy - 3.0 + k * 3.0
            tube(mb, [(x, ky, Z + 10.9), (x + 3.5, ky, Z + 5.2)], 0.045, 5, 'cable', caps=False)
            tube(mb, [(x, ky, Z + 10.9), (x - 3.5, cy - 8.0 + (k - 1) * 2.0, Z + 5.2)], 0.045, 5, 'cable', caps=False)
            tube(mb, [(x, ky, Z + 10.9), (x - 3.5, cy + 8.0 + (k - 1) * 2.0, Z + 5.2)], 0.045, 5, 'cable', caps=False)
            if i < bays - 1:
                # Overhead static shield wire + twin-bundled catenary phase conductors between gantries
                if k in (0, 2):
                    sw_y = cy + (-6.0 if k == 0 else 6.0)
                    tube(mb, [(x, sw_y, Z + 19.3), (x + 14.0, sw_y, Z + 19.3)], 0.035, 4, 'steel_galv', caps=False)
                a = (x, ky, Z + 10.9)
                b = (x + 14.0, ky, Z + 10.9)
                for boff in (-0.18, 0.18):
                    pts = [(a[0] + (b[0] - a[0]) * t, a[1] + boff, a[2] - 1.35 * 4 * t * (1 - t)) for t in [j / 8 for j in range(9)]]
                    tube(mb, pts, 0.052, 5, 'cable', caps=False)
    # control house
    shell(mb, cx - sx / 2 + 10, cy + sy / 2 - 8, 14.0, 7.0, Z, 3.6, 0.25, 'concrete', 0.0, ops=[O('S', 0, 1.2, 2.2)], parapet=0.4, floor_mat='tile_floor')
    sign(mb, "SWITCHYARD CONTROL", cx - sx / 2 + 10, cy + sy / 2 - 8 - 3.55, Z + 2.6, 8.0, 0.55, -90.0, bg='steel_dark', fg='paint_white')
    cabinet_row(mb, cx - sx / 2 + 4.5, cy + sy / 2 - 8, Z, 8, 0.0, 0.9, 0.8, 2.1, 'steel_paint_green', screens=True)
    ceiling_lights(mb, cx - sx / 2 + 4, cy + sy / 2 - 10, cx - sx / 2 + 16, cy + sy / 2 - 6, Z + 3.5, 3, 1, i=1800.0, r=700.0, every=1)
    # 4 Main 230 kV GSU Step-Up Transformers with concrete oil-containment pads & reinforced fire/blast walls!
    for k in range(4):
        tx = cx - sx / 2 + 12 + k * 20
        ty = cy - sy / 2 + 6.0
        # Reinforced concrete oil-catchment foundation pad
        box(mb, tx, ty, Z + 0.06, 11.5, 9.5, 0.28, 'concrete_new')
        place('transformer', tx, ty, Z + 0.28, 90.0)
        # Concrete blast / fire separation wall between adjacent transformers
        if k < 3:
            box(mb, tx + 10.0, ty, Z + 0.08, 0.55, 10.5, 9.2, 'concrete')
        for ph in (-2.0, 0.0, 2.0):
            p_a = (tx, ty + ph, Z + 10.35)
            p_b = (tx, cy - 11.8 - (ph + 2.0) * 1.1, Z + 6.45)
            mid = ((p_a[0] + p_b[0]) * 0.5, (p_a[1] + p_b[1]) * 0.5, max(p_a[2], p_b[2]) + 1.4)
            tube(mb, [p_a, mid, p_b], 0.055, 5, 'cable', caps=False)
    # Concrete equipment foundation pads beneath circuit breakers & disconnect switches
    for i in range(bays):
        x = cx - sx / 2 + 8 + i * 14.0
        box(mb, x - 3.5, cy - 8.0, Z + 0.06, 5.4, 3.8, 0.16, 'concrete_new')
        box(mb, x - 3.5, cy + 8.0, Z + 0.06, 5.4, 3.8, 0.16, 'concrete_new')
        box(mb, x + 3.5, cy, Z + 0.06, 3.2, 6.8, 0.16, 'concrete_new')
    # Perimeter fence with clean vehicle gate opening + high-voltage 230 kV warning signage
    fence_poly(mb, [(cx - sx / 2 - 2, cy - sy / 2 - 2), (cx + sx / 2 + 2, cy - sy / 2 - 2), (cx + sx / 2 + 2, cy + sy / 2 + 2), (cx - sx / 2 - 2, cy + sy / 2 + 2)], lambda x, y: Z, 2.6, razor=True)
    for gy_s in (cy - 60.0, cy, cy + 60.0):
        sign(mb, "DANGER - 230 kV SWITCHYARD - AUTHORIZED ONLY", cx + sx / 2 + 2.18, gy_s, Z + 1.75, 4.4, 0.52, 0.0,
             bg='paint_yellow', fg='paint_black', border='paint_red')
    sign(mb, "SONGS 230 kV SWITCHYARD - HIGH VOLTAGE", cx - sx / 2 - 2.18, cy, Z + 1.75, 5.2, 0.56, 180.0,
         bg='paint_yellow', fg='paint_black', border='paint_red')
