"""Building / equipment kit. All geometry appended to MB objects; placement + lights are registered globally."""
import math, random
from lib import *
import hf

LIGHTS = []       # dict(x,y,z,i,r,c)
INST = {}         # prop name -> [(x,y,z,rotdeg,scale)]
PROPS = {}        # prop name -> MB (unit mesh at origin)
SPAWNS = []
ZONES = []        # for documentation
LADDERS = []      # dict(x,y,z0,z1,yaw) — Blender metres, yaw deg = direction climber faces INTO ladder


def light(x, y, z, i=2500.0, r=1000.0, c=(1.0, 0.93, 0.8), shadow=False, night=False, spot=None):
    item = dict(x=x, y=y, z=z, i=i, r=r, c=c, s=shadow, n=night)
    if spot is not None:
        item["sp"] = spot
    LIGHTS.append(item)


def register_ladder(mb, x, y, z0, z1, yaw_deg=0.0, cage=False, register=True):
    """Build a detailed 3D industrial steel vertical ladder and register it for climbable APWRLadder."""
    ang = math.radians(yaw_deg)
    c, s = math.cos(ang), math.sin(ang)
    # Local +X = into the wall/ladder, local +Y = along rungs (width 0.50 m)
    nx, ny = -s, c
    h = z1 - z0
    if h < 0.8:
        return
    # Side rails (extend 1.05 m above top landing for safe step-off!)
    for sg in (-0.25, 0.25):
        rx, ry = x + nx * sg, y + ny * sg
        cyl(mb, rx, ry, z0, 0.025, h + 1.05, 8, 'paint_yellow', cap_top=True)
        # Wall standoff brackets every 2.0 m
        zb = z0 + 0.6
        while zb < z1 - 0.2:
            strut(mb, (rx, ry, zb), (rx + c * 0.22, ry + s * 0.22, zb), 0.022, 'steel_dark')
            zb += 2.0
    # Rungs every 0.30 m
    zr = z0 + 0.28
    while zr < z1 + 0.05:
        strut(mb, (x - nx * 0.25, y - ny * 0.25, zr), (x + nx * 0.25, y + ny * 0.25, zr), 0.016, 'steel')
        zr += 0.30
    # Optional OSHA safety cage starting 2.2 m above bottom
    if cage and h > 3.2:
        zc = z0 + 2.3
        while zc < z1 + 0.9:
            pts = []
            for k in range(9):
                a = ang + math.pi * 0.5 + math.pi * (k / 8.0)
                pts.append((x - c * 0.32 + 0.42 * math.cos(a), y - s * 0.32 + 0.42 * math.sin(a), zc))
            tube(mb, pts, 0.016, 6, 'paint_yellow', caps=False)
            zc += 1.25
        for k in (1, 4, 7):
            a = ang + math.pi * 0.5 + math.pi * (k / 8.0)
            vx, vy = x - c * 0.32 + 0.42 * math.cos(a), y - s * 0.32 + 0.42 * math.sin(a)
            strut(mb, (vx, vy, z0 + 2.3), (vx, vy, z1 + 0.9), 0.016, 'paint_yellow')
    if register:
        LADDERS.append(dict(x=x, y=y, z0=z0, z1=z1, yaw=yaw_deg))


def switchback_stairs(mb, x0, cy, z0, z1, shaft_len=8.4, lane_w=2.0, mat='concrete', rmat='paint_yellow', flip_dir=False):
    """Build a rock-solid, zero-clipping two-flight concrete switchback stair with mid-landing & handrails.
    Occupies x in [x0, x0 + shaft_len], y in [cy - lane_w - 0.15, cy + lane_w + 0.15].
    Flight 1 rises along +X on the -Y side (y = cy - lane_w/2 - 0.10) to mid-landing at x = x0 + shaft_len - 1.8..x0 + shaft_len.
    Flight 2 rises along -X on the +Y side (y = cy + lane_w/2 + 0.10) back to x0 at z1.
    Returns (hole_x0, hole_y0, hole_x1, hole_y1) in world coords for an exact ceiling/floor cut-out!
    """
    zm = 0.5 * (z0 + z1)
    dz = zm - z0
    land_len = 1.9
    run_avail = shaft_len - land_len
    n = max(6, int(round(dz / 0.185)))
    step_run = run_avail / n
    step_rise = dz / n
    gap = 0.12
    y_f1 = cy - (lane_w * 0.5 + gap)
    y_f2 = cy + (lane_w * 0.5 + gap)
    if flip_dir:
        y_f1, y_f2 = y_f2, y_f1
    # Flight 1: x0 -> x0 + run_avail, z0 -> zm (solid stepped concrete underside)
    for i in range(n):
        sx = x0 + (i + 0.5) * step_run
        zt = z0 + (i + 1) * step_rise
        zb = max(z0, zt - 0.55)
        box(mb, sx, y_f1, zb, step_run + 0.01, lane_w, zt - zb, mat)
        # Yellow safety nosing strip on each tread edge
        box(mb, sx - step_run * 0.44, y_f1, zt + 0.002, 0.04, lane_w - 0.08, 0.006, 'paint_yellow')
    # Solid support under first 4 steps
    box(mb, x0 + 0.5 * min(1.2, run_avail), y_f1, z0, min(1.2, run_avail), lane_w, min(0.75, dz), mat)
    # Intermediate concrete landing spanning both lanes at zm
    lx0, lx1 = x0 + run_avail, x0 + shaft_len
    ly0, ly1 = cy - (lane_w + gap + 0.08), cy + (lane_w + gap + 0.08)
    box2(mb, lx0, ly0, lx1, ly1, zm - 0.30, zm, mat, bottom=True)
    # Landing concrete support columns down to z0
    for cx_p in (lx0 + 0.25, lx1 - 0.25):
        for cy_p in (ly0 + 0.25, ly1 - 0.25):
            box(mb, cx_p, cy_p, z0, 0.32, 0.32, zm - z0 - 0.30, 'concrete')
    # Flight 2: x0 + run_avail -> x0 (going -X), zm -> z1
    for i in range(n):
        sx = lx0 - (i + 0.5) * step_run
        zt = zm + (i + 1) * step_rise
        zb = max(zm - 0.30, zt - 0.55)
        box(mb, sx, y_f2, zb, step_run + 0.01, lane_w, zt - zb, mat)
        box(mb, sx + step_run * 0.44, y_f2, zt + 0.002, 0.04, lane_w - 0.08, 0.006, 'paint_yellow')
    # Handrails on both flights + landing outer guardrails
    for sd in (-1.0, 1.0):
        ry1 = y_f1 + sd * (lane_w * 0.5 - 0.05)
        strut(mb, (x0, ry1, z0 + 0.98), (lx0, ry1, zm + 0.98), 0.04, rmat)
        strut(mb, (x0, ry1, z0 + 0.50), (lx0, ry1, zm + 0.50), 0.025, rmat)
        for k in range(0, 5):
            f = k / 4.0
            px = x0 + (lx0 - x0) * f
            pz = z0 + (zm - z0) * f
            strut(mb, (px, ry1, pz), (px, ry1, pz + 0.98), 0.032, rmat)
        ry2 = y_f2 + sd * (lane_w * 0.5 - 0.05)
        strut(mb, (lx0, ry2, zm + 0.98), (x0, ry2, z1 + 0.98), 0.04, rmat)
        strut(mb, (lx0, ry2, zm + 0.50), (x0, ry2, z1 + 0.50), 0.025, rmat)
        for k in range(0, 5):
            f = k / 4.0
            px = lx0 - (lx0 - x0) * f
            pz = zm + (z1 - zm) * f
            strut(mb, (px, ry2, pz), (px, ry2, pz + 0.98), 0.032, rmat)
    # Landing back & side railings
    rail_line(mb, [(lx0, ly0 + 0.06), (lx1 - 0.06, ly0 + 0.06), (lx1 - 0.06, ly1 - 0.06), (lx0, ly1 - 0.06)], zm, mat=rmat, h=1.02)
    return (x0, ly0, lx1, ly1)


def fire_cabinet(mb, x, y, z, yaw_deg=0.0):
    """Detailed 3D wall-mounted industrial fire extinguisher cabinet (recessed steel frame, glass, red cylinder + brass valve)."""
    loc = MB('fcab')
    # Outer white/grey enameled steel cabinet box (local +X = outward from wall)
    box(loc, 0.08, 0.0, 0.0, 0.18, 0.42, 0.78, 'steel')
    box(loc, 0.14, 0.0, 0.05, 0.08, 0.34, 0.68, 'paint_black')   # recessed interior cavity
    # Red steel extinguisher cylinder + brass valve + hose inside
    cyl(loc, 0.12, 0.0, 0.08, 0.085, 0.44, 12, 'paint_red', cap_top=True)
    cyl(loc, 0.12, 0.0, 0.52, 0.03, 0.09, 8, 'paint_yellow', cap_top=True)
    box(loc, 0.12, 0.06, 0.58, 0.04, 0.14, 0.03, 'steel_dark')    # squeeze lever
    tube(loc, [(0.14, -0.05, 0.55), (0.16, -0.10, 0.38), (0.15, -0.08, 0.16)], 0.015, 6, 'rubber')
    # Red aluminum door frame border + clear glass pane
    box(loc, 0.175, 0.0, 0.02, 0.02, 0.40, 0.04, 'paint_red')
    box(loc, 0.175, 0.0, 0.72, 0.02, 0.40, 0.04, 'paint_red')
    box(loc, 0.175, -0.18, 0.02, 0.02, 0.04, 0.74, 'paint_red')
    box(loc, 0.175,  0.18, 0.02, 0.02, 0.04, 0.74, 'paint_red')
    box(loc, 0.170, 0.0, 0.06, 0.01, 0.32, 0.66, 'glass')
    mb.merge(loc, x, y, z, math.radians(yaw_deg))


def place(name, x, y, z, rot=0.0, s=1.0):
    INST.setdefault(name, []).append((x, y, z, rot, s))


def gz(x, y):
    return hf.h1(x, y)


# ---------------------------------------------------------------- walls / shells
def O(side, c, w, h, sill=0.0, glass=None, mull=0):
    return dict(side=side, c=c, w=w, h=h, sill=sill, glass=glass, mull=mull)


def _wall(loc, side, x0, y0, x1, y1, t, z0, H, mat, ops, glass_mat='glass', split=None):
    if side in 'SN':
        s0, s1 = x0, x1
        bnd = (y0, y0 + t) if side == 'S' else (y1 - t, y1)
        mid = (x0 + x1) / 2
    else:
        s0, s1 = y0 + t, y1 - t
        bnd = (x0, x0 + t) if side == 'W' else (x1 - t, x1)
        mid = (y0 + y1) / 2

    def piece(sa, sb, za, zb, m=mat, bb=bnd):
        if sb - sa < 1e-3 or zb - za < 1e-3:
            return
        segs = [(za, zb, m)]
        if split and m == mat and za < split[0] < zb:
            segs = [(za, split[0], m), (split[0], zb, split[1])]
        elif split and m == mat and za >= split[0]:
            segs = [(za, zb, split[1])]
        for (a_, b_, mm) in segs:
            if side in 'SN':
                box2(loc, sa, bb[0], sb, bb[1], z0 + a_, z0 + b_, mm)
            else:
                box2(loc, bb[0], sa, bb[1], sb, z0 + a_, z0 + b_, mm)

    ops = [o for o in ops if o['side'] == side]
    rects = []
    for o in ops:
        sa = max(s0, mid + o['c'] - o['w'] / 2)
        sb = min(s1, mid + o['c'] + o['w'] / 2)
        za = max(0.0, o['sill'])
        zb = min(H, o['sill'] + o['h'])
        if sb - sa >= 1e-3 and zb - za >= 1e-3:
            rects.append((sa, sb, za, zb, o))

    # Exact 2D grid cut over all unique s and z boundaries so multi-floor or overlapping
    # openings never produce missing wall strips or coplanar Z-fighting boxes.
    ss = sorted({s0, s1} | {r[0] for r in rects} | {r[1] for r in rects})
    for xa, xb in zip(ss[:-1], ss[1:]):
        if xb - xa < 1e-3:
            continue
        sm = 0.5 * (xa + xb)
        zcuts = sorted((r[2], r[3]) for r in rects if r[0] < sm < r[1])
        merged = []
        for za, zb in zcuts:
            if merged and za <= merged[-1][1] + 1e-3:
                merged[-1] = (merged[-1][0], max(merged[-1][1], zb))
            else:
                merged.append((za, zb))
        cur_z = 0.0
        for za, zb in merged:
            if za > cur_z + 1e-3:
                piece(xa, xb, cur_z, za)
            cur_z = max(cur_z, zb)
        if H > cur_z + 1e-3:
            piece(xa, xb, cur_z, H)

    for sa, sb, za, zb, o in rects:
        if o['glass']:
            gm = o['glass'] if isinstance(o['glass'], str) else glass_mat
            gb = ((bnd[0] + bnd[1]) / 2 - 0.03, (bnd[0] + bnd[1]) / 2 + 0.03)
            piece(sa, sb, za, zb, m=gm, bb=gb)
            for k in range(1, o['mull'] + 1):
                sm = sa + (sb - sa) * k / (o['mull'] + 1)
                piece(sm - 0.04, sm + 0.04, za, zb, m='steel_dark')


def slab(mb, x0, y0, x1, y1, z, th, mat, hole=None, uvs=1.0):
    """Slab with top surface at z. Optional rectangular hole (hx0,hy0,hx1,hy1)."""
    if hole is None:
        box2(mb, x0, y0, x1, y1, z - th, z, mat, bottom=True, uvs=uvs)
        return
    holes = [hole] if isinstance(hole[0], (int, float)) else list(hole)
    ys = sorted(set([y0, y1] + [min(max(h[1], y0), y1) for h in holes] + [min(max(h[3], y0), y1) for h in holes]))
    for ya, yb in zip(ys[:-1], ys[1:]):
        if yb - ya < 1e-3:
            continue
        ym = (ya + yb) / 2
        cuts = sorted([(max(x0, h[0]), min(x1, h[2])) for h in holes if h[1] < ym < h[3]])
        cur = x0
        for (a, b) in cuts:
            if a > cur + 1e-3:
                box2(mb, cur, ya, a, yb, z - th, z, mat, bottom=True)
            cur = max(cur, b)
        if x1 > cur + 1e-3:
            box2(mb, cur, ya, x1, yb, z - th, z, mat, bottom=True)


def shell(mb, cx, cy, sx, sy, z0, h, t, mat, rot=0.0, ops=(), floors=(), roof=True, roof_mat=None,
          floor_mat='concrete_worn', parapet=0.0, slab_t=0.35, ceil_mat=None, split=None):
    """Hollow building. floors = list of (z_rel, hole|None) intermediate slabs (hole in local coords)."""
    loc = MB("loc")
    x0, y0, x1, y1 = -sx / 2, -sy / 2, sx / 2, sy / 2
    box2(loc, x0, y0, x1, y1, z0 - 2.5, z0 + 0.0, floor_mat, bottom=True)  # deep grounded foundation slab
    ground = z0
    H = h + parapet
    for s in 'SENW':
        _wall(loc, s, x0, y0, x1, y1, t, z0, H, mat, list(ops), split=split)
    for (zr, hole) in floors:
        slab(loc, x0 + t, y0 + t, x1 - t, y1 - t, z0 + zr, slab_t, floor_mat, hole)
    if roof:
        slab(loc, x0, y0, x1, y1, z0 + h, slab_t, roof_mat or mat, None)
    mb.merge(loc, cx, cy, 0.0, rot)


def toL(cx, cy, rot, x, y):
    """local -> world for shell-local coords."""
    c, s = math.cos(rot), math.sin(rot)
    return cx + x * c - y * s, cy + x * s + y * c


def stairs(mb, x0, y0, z0, z1, w, ang, mat='concrete', rise=0.18, run=0.28, solid=True, rail=True, rmat='paint_yellow'):
    n = max(1, int(round((z1 - z0) / rise)))
    r = (z1 - z0) / n
    c, s = math.cos(ang), math.sin(ang)
    for i in range(n):
        d0 = i * run
        cxx = x0 + c * (d0 + run / 2)
        cyy = y0 + s * (d0 + run / 2)
        zt = z0 + r * (i + 1)
        if solid:
            box(mb, cxx, cyy, z0 if i == 0 else z0, run, w, zt - z0, mat, rot=ang)
        else:
            box(mb, cxx, cyy, zt - 0.05, run, w, 0.05, 'metal_plate', rot=ang)
    if not solid:
        L = n * run
        for sd in (-1, 1):
            px, py = -s * sd * w / 2, c * sd * w / 2
            strut(mb, (x0 + px, y0 + py, z0), (x0 + px + c * L, y0 + py + s * L, z1), 0.08, 'steel_dark', 0.25)
    if rail:
        L = n * run
        for sd in (-1, 1):
            px, py = -s * sd * w / 2, c * sd * w / 2
            a = (x0 + px, y0 + py, z0 + 1.0)
            b = (x0 + px + c * L, y0 + py + s * L, z1 + 1.0)
            strut(mb, a, b, 0.05, rmat)
            for k in range(0, n + 1, 4):
                f = k / n
                p = (a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f)
                strut(mb, (p[0], p[1], p[2] - 1.0 + 0.0), p, 0.04, rmat)
    return (x0 + c * n * run, y0 + s * n * run)


def rail_line(mb, pts, z, mat='paint_yellow', h=1.05, post=1.8, closed=False):
    """Handrail through XY points at floor height z."""
    P = list(pts) + ([pts[0]] if closed else [])
    for i in range(len(P) - 1):
        a, b = P[i], P[i + 1]
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(1, int(L / post))
        strut(mb, (a[0], a[1], z + h), (b[0], b[1], z + h), 0.05, mat)
        strut(mb, (a[0], a[1], z + h * 0.5), (b[0], b[1], z + h * 0.5), 0.035, mat)
        for k in range(n + 1):
            f = k / n
            x, y = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f
            strut(mb, (x, y, z), (x, y, z + h), 0.04, mat)


def catwalk(mb, x0, y0, x1, y1, z, rail_sides='SNEW', mat='metal_plate'):
    box2(mb, x0, y0, x1, y1, z - 0.08, z, mat, bottom=True)
    pts = {'S': [(x0, y0), (x1, y0)], 'N': [(x0, y1), (x1, y1)], 'W': [(x0, y0), (x0, y1)], 'E': [(x1, y0), (x1, y1)]}
    for s in rail_sides:
        rail_line(mb, pts[s], z)


def ceiling_lights(mb, x0, y0, x1, y1, z, nx=4, ny=3, strip=True, lm=True, i=1800.0, r=900.0, every=1, color=(1.0, 0.95, 0.88)):
    k = 0
    for ix in range(nx):
        for iy in range(ny):
            x = x0 + (x1 - x0) * (ix + 0.5) / nx
            y = y0 + (y1 - y0) * (iy + 0.5) / ny
            if strip:
                box(mb, x, y, z - 0.1, 1.4, 0.22, 0.08, 'lamp')
                box(mb, x, y, z - 0.12, 1.5, 0.30, 0.03, 'steel')
            else:
                cyl(mb, x, y, z - 0.25, 0.35, 0.25, 8, 'lamp')
            if lm and (k % every == 0):
                light(x, y, z - 0.6, i, r, color)
            k += 1


def door_frame(mb, x, y, z, w, h, along='x', mat='steel_dark'):
    if along == 'x':
        box(mb, x - w / 2, y, z, 0.1, 0.3, h, mat)
        box(mb, x + w / 2, y, z, 0.1, 0.3, h, mat)
        box(mb, x, y, z + h, w + 0.2, 0.3, 0.1, mat)
    else:
        box(mb, x, y - w / 2, z, 0.3, 0.1, h, mat)
        box(mb, x, y + w / 2, z, 0.3, 0.1, h, mat)
        box(mb, x, y, z + h, 0.3, w + 0.2, 0.1, mat)


def wall_stripe(mb, x0, y0, x1, y1, z, h, mat):
    """Thin painted band on a vertical wall segment (offset 2cm)."""
    d = math.hypot(x1 - x0, y1 - y0)
    nx, ny = -(y1 - y0) / d, (x1 - x0) / d
    o = 0.02
    mb.face([(x0 + nx * o, y0 + ny * o, z), (x1 + nx * o, y1 + ny * o, z), (x1 + nx * o, y1 + ny * o, z + h), (x0 + nx * o, y0 + ny * o, z + h)], mat)


# ----------------------------------------------------------------- equipment
def pump_h(mb, x, y, z, rot=0.0, scale=1.0, body='steel', motor='steel_dark', L=2.6):
    s = scale
    c, sn = math.cos(rot), math.sin(rot)
    P = lambda dx, dy: (x + dx * c - dy * sn, y + dx * sn + dy * c)
    box(mb, x, y, z, L * s + 0.6, 1.0 * s, 0.25, 'steel_dark', rot=rot)
    px, py = P(-0.5 * s, 0)
    cyl(mb, px, py, z + 0.25, 0.45 * s, 0.9 * s, 12, body)
    # horizontal motor
    a, b = P(0.4 * s, 0), P(1.6 * s, 0)
    tube(mb, [(a[0], a[1], z + 0.7 * s), (b[0], b[1], z + 0.7 * s)], 0.42 * s, 14, motor, caps=True)
    # suction/discharge
    a, b = P(-0.5 * s, 0), P(-0.5 * s, 0)
    tube(mb, [(a[0], a[1], z + 1.15 * s), (a[0], a[1], z + 1.9 * s)], 0.14 * s, 8, 'steel')
    p2 = P(-0.5 * s, 0.8 * s)
    tube(mb, [(a[0], a[1], z + 0.6 * s), (p2[0], p2[1], z + 0.6 * s)], 0.16 * s, 8, 'steel')


def tank_v(mb, x, y, z, r, h, mat='steel', dome_top=True, seg=20, ladder=True, base=True):
    if base:
        cyl(mb, x, y, z, r + 0.3, 0.3, seg, 'concrete', cap_top=True)
        z += 0.3
    cyl(mb, x, y, z, r, h, seg, mat, cap_top=not dome_top)
    if dome_top:
        dome(mb, x, y, z + h, r, seg, 3, mat, squash=0.25)
    if ladder:
        for k in range(int(h / 0.3)):
            strut(mb, (x + r + 0.08, y - 0.3, z + 0.3 + k * 0.3), (x + r + 0.08, y + 0.3, z + 0.3 + k * 0.3), 0.03, 'steel')
        strut(mb, (x + r + 0.08, y - 0.3, z), (x + r + 0.08, y - 0.3, z + h), 0.04, 'steel')
        strut(mb, (x + r + 0.08, y + 0.3, z), (x + r + 0.08, y + 0.3, z + h), 0.04, 'steel')


def tank_h(mb, x, y, z, r, L, rot=0.0, mat='steel'):
    c, s = math.cos(rot), math.sin(rot)
    a = (x - c * L / 2, y - s * L / 2, z + r)
    b = (x + c * L / 2, y + s * L / 2, z + r)
    tube(mb, [a, b], r, 18, mat, caps=True)
    for k in (-0.32, 0.32):
        px, py = x + c * L * k, y + s * L * k
        box(mb, px, py, z, 0.5, r * 1.6, r * 0.6, 'concrete', rot=rot + math.pi / 2 if False else rot)


def valve(mb, x, y, z, mat='paint_red', s=1.0):
    cyl(mb, x, y, z, 0.12 * s, 0.35 * s, 8, 'steel')
    tube(mb, [(x, y, z + 0.3 * s), (x, y, z + 0.6 * s)], 0.025 * s, 5, 'steel', caps=False)
    cyl(mb, x, y, z + 0.6 * s, 0.22 * s, 0.03 * s, 12, mat)


def pipe_path(mb, pts, r, mat='steel', seg=10, bend=0.0):
    if bend > 0:
        pts = catmull(pts, 4)
    tube(mb, pts, r, seg, mat, caps=True)


def duct(mb, x0, y0, x1, y1, z, w=1.0, h=0.7, mat='steel'):
    """Rectangular HVAC duct along axis-aligned run."""
    if abs(x1 - x0) >= abs(y1 - y0):
        box2(mb, x0, y0 - w / 2, x1, y0 + w / 2, z, z + h, mat)
    else:
        box2(mb, x0 - w / 2, y0, x0 + w / 2, y1, z, z + h, mat)


def cable_tray(mb, x0, y0, x1, y1, z, w=0.6):
    d = math.hypot(x1 - x0, y1 - y0)
    n = max(1, int(d / 0.6))
    box(mb, (x0 + x1) / 2, (y0 + y1) / 2, z, d, w, 0.04, 'steel', rot=math.atan2(y1 - y0, x1 - x0))
    box(mb, (x0 + x1) / 2, (y0 + y1) / 2, z + 0.04, d, w * 0.85, 0.1, 'cable', rot=math.atan2(y1 - y0, x1 - x0))


def cabinet_row(mb, x, y, z, n, rot=0.0, w=0.9, d=0.9, h=2.2, mat='steel_dark', screens=False):
    c, s = math.cos(rot), math.sin(rot)
    for i in range(n):
        px, py = x + c * w * i, y + s * w * i
        box(mb, px, py, z, w - 0.02, d, h, mat, rot=rot)
        # door seam and handle + LED
        qx, qy = px - s * (-d / 2 - 0.01), py + c * (-d / 2 - 0.01)
        box(mb, px + s * (d / 2 + 0.01), py - c * (d / 2 + 0.01), z + 1.2, 0.05, 0.03, 0.25, 'steel', rot=rot)
        if screens:
            box(mb, px + s * (d / 2 + 0.01), py - c * (d / 2 + 0.01), z + 1.5, 0.5, 0.03, 0.3, 'screen', rot=rot)
        box(mb, px + s * (d / 2 + 0.01), py - c * (d / 2 + 0.01), z + 1.95, 0.08, 0.03, 0.08, 'led_green' if i % 3 else 'led_red', rot=rot)


def crane_bridge(mb, x0, x1, y_a, y_b, z, along='x', span_mat='paint_yellow', rail_mat='steel_dark', hook=True, w=1.6):
    """Overhead bridge crane. Runways along x between y_a and y_b rails; bridge spans y."""
    # runway beams
    box2(mb, x0, y_a - 0.4, x1, y_a + 0.4, z - 0.9, z, rail_mat)
    box2(mb, x0, y_b - 0.4, x1, y_b + 0.4, z - 0.9, z, rail_mat)
    xm = (x0 + x1) / 2
    box2(mb, xm - 1.2, y_a, xm + 1.2, y_b, z, z + 1.4, span_mat)
    box2(mb, xm - 1.4, y_a - 0.5, xm + 1.4, y_a + 0.5, z - 0.3, z + 0.3, 'steel_dark')
    box2(mb, xm - 1.4, y_b - 0.5, xm + 1.4, y_b + 0.5, z - 0.3, z + 0.3, 'steel_dark')
    ty = (y_a + y_b) / 2 + 2
    box2(mb, xm - 1.5, ty - 1.2, xm + 1.5, ty + 1.2, z + 1.4, z + 2.5, 'steel_paint_blue')
    if hook:
        strut(mb, (xm, ty, z + 1.4), (xm, ty, z - 6.0), 0.04, 'steel_dark')
        box(mb, xm, ty, z - 6.8, 0.5, 0.3, 0.8, 'paint_yellow')


def lattice_mast(mb, x, y, z, h, w0, w1, mat='steel', n=None, bar=0.08):
    """Four-leg tapered lattice tower."""
    n = n or max(3, int(h / 4.0))
    levels = [(z + h * i / n, w0 + (w1 - w0) * i / n) for i in range(n + 1)]
    for (za, wa), (zb, wb) in zip(levels[:-1], levels[1:]):
        legs_a = [(x + sx * wa / 2, y + sy * wa / 2, za) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        legs_b = [(x + sx * wb / 2, y + sy * wb / 2, zb) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        for a, b in zip(legs_a, legs_b):
            strut(mb, a, b, bar * 1.6, mat)
        for k in range(4):
            k2 = (k + 1) % 4
            strut(mb, legs_a[k], legs_b[k2], bar, mat)
            strut(mb, legs_a[k2], legs_b[k], bar, mat)
            strut(mb, legs_b[k], legs_b[k2], bar, mat)
