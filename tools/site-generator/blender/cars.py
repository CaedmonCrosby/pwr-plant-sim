"""Lofted passenger-car bodies + separate wheel meshes (sedan / hatch / suv / pickup / van).

Car frame: +x forward, +y left, +z up, origin on the ground under the middle of the car.
Body is lofted from cross-sections along the length (side-view tables for belt line, width, ground clearance and
greenhouse), wheel arches are cut into the sill, glass / pillars / bumpers get their own material.  Wheels are separate
meshes (axis = y, outer face = +y) so the game can spin and steer them.
"""
import math
import numpy as np
from lib import *


def pchip(pts):
    xs = np.array([p[0] for p in pts], dtype=float)
    ys = np.array([p[1] for p in pts], dtype=float)
    h = np.diff(xs)
    d = np.diff(ys) / h
    m = np.zeros(len(xs))
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, len(xs) - 1):
        if d[i - 1] * d[i] <= 0:
            m[i] = 0.0
        else:
            w1 = 2 * h[i] + h[i - 1]
            w2 = h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def f(x):
        x = min(max(x, xs[0]), xs[-1])
        i = min(int(np.searchsorted(xs, x, 'right')) - 1, len(xs) - 2)
        t = (x - xs[i]) / h[i]
        t2, t3 = t * t, t * t * t
        return float((2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * h[i] * m[i] + (-2 * t3 + 3 * t2) * ys[i + 1] + (t3 - t2) * h[i] * m[i + 1])
    return f


KINDS = {
    'sedan': dict(
        L=4.80, W=1.86, R=0.335, tw=0.225, rear_ax=0.98, front_ax=3.84, track=1.58, mass=1500.0, cg=0.52,
        belt=[(0, 0.80), (0.12, 0.90), (0.5, 0.97), (1.2, 1.0), (2.0, 1.01), (3.2, 1.01), (3.8, 1.0), (4.2, 0.96), (4.55, 0.86), (4.72, 0.74), (4.80, 0.64)],
        hw=[(0, 0.74), (0.1, 0.85), (0.35, 0.915), (0.9, 0.93), (3.6, 0.93), (4.3, 0.915), (4.65, 0.86), (4.80, 0.76)],
        bot=[(0, 0.32), (0.25, 0.24), (0.5, 0.16), (4.0, 0.16), (4.5, 0.20), (4.8, 0.30)],
        cab=[(1.10, 1.0), (1.40, 1.17), (1.72, 1.33), (2.1, 1.42), (2.5, 1.445), (2.8, 1.42), (3.05, 1.28), (3.42, 1.02)],
        roof=(1.85, 2.75), wins=[(1.62, 2.45), (2.57, 3.12)], doors=(3.2, 2.52, 1.62), mir=3.10),
    'hatch': dict(
        L=4.10, W=1.80, R=0.31, tw=0.195, rear_ax=0.67, front_ax=3.22, track=1.54, mass=1200.0, cg=0.50,
        belt=[(0, 0.78), (0.15, 0.92), (0.5, 0.98), (2.8, 0.98), (3.4, 0.94), (3.8, 0.84), (4.0, 0.72), (4.1, 0.62)],
        hw=[(0, 0.72), (0.1, 0.83), (0.35, 0.89), (0.9, 0.90), (3.2, 0.90), (3.8, 0.87), (4.1, 0.76)],
        bot=[(0, 0.32), (0.25, 0.22), (0.5, 0.15), (3.5, 0.15), (4.1, 0.28)],
        cab=[(0.55, 0.98), (0.62, 1.15), (0.8, 1.35), (1.15, 1.46), (2.0, 1.48), (2.35, 1.44), (2.65, 1.28), (3.0, 0.99)],
        roof=(1.2, 2.2), wins=[(0.9, 1.8), (1.92, 2.55)], doors=(2.65, 1.85, 1.05), mir=2.55),
    'suv': dict(
        L=4.85, W=1.95, R=0.37, tw=0.235, rear_ax=0.95, front_ax=3.80, track=1.65, mass=2000.0, cg=0.68,
        belt=[(0, 0.98), (0.15, 1.08), (0.5, 1.12), (3.4, 1.12), (4.0, 1.10), (4.4, 1.02), (4.7, 0.88), (4.85, 0.72)],
        hw=[(0, 0.80), (0.1, 0.90), (0.35, 0.96), (4.2, 0.97), (4.6, 0.90), (4.85, 0.80)],
        bot=[(0, 0.42), (0.3, 0.32), (0.6, 0.22), (4.0, 0.22), (4.5, 0.26), (4.85, 0.36)],
        cab=[(0.50, 1.12), (0.60, 1.50), (0.85, 1.74), (1.4, 1.80), (2.8, 1.80), (3.1, 1.70), (3.4, 1.45), (3.72, 1.13)],
        roof=(0.9, 2.85), wins=[(0.85, 1.5), (1.62, 2.4), (2.52, 3.2)], doors=(3.25, 2.45, 1.55), mir=3.15),
    'pickup': dict(
        L=5.80, W=2.03, R=0.40, tw=0.265, rear_ax=1.25, front_ax=4.80, track=1.70, mass=2400.0, cg=0.72,
        belt=[(0, 1.02), (0.1, 1.08), (0.4, 1.12), (3.0, 1.12), (3.8, 1.12), (4.4, 1.14), (5.0, 1.10), (5.45, 0.98), (5.7, 0.82), (5.8, 0.70)],
        hw=[(0, 0.86), (0.1, 0.95), (0.3, 1.0), (5.2, 1.0), (5.6, 0.94), (5.8, 0.84)],
        bot=[(0, 0.45), (0.3, 0.33), (0.6, 0.26), (5.0, 0.26), (5.5, 0.30), (5.8, 0.40)],
        cab=[(3.0, 1.12), (3.04, 1.50), (3.15, 1.78), (3.5, 1.95), (3.9, 1.96), (4.12, 1.90), (4.35, 1.55), (4.58, 1.14)],
        roof=(3.3, 3.95), wins=[(3.2, 3.65), (3.78, 4.2)], doors=(4.28, 3.72, 3.12), mir=4.15, bed=(0.10, 2.95, 0.90)),
    'van': dict(
        L=5.30, W=2.00, R=0.345, tw=0.215, rear_ax=1.05, front_ax=4.35, track=1.70, mass=2200.0, cg=0.80,
        belt=[(0, 0.85), (0.12, 0.95), (0.5, 1.02), (4.4, 1.02), (4.8, 0.98), (5.1, 0.84), (5.3, 0.64)],
        hw=[(0, 0.85), (0.1, 0.94), (0.35, 0.99), (4.5, 0.995), (4.9, 0.94), (5.3, 0.85)],
        bot=[(0, 0.42), (0.3, 0.30), (0.6, 0.24), (4.8, 0.24), (5.3, 0.32)],
        cab=[(0.05, 1.02), (0.10, 1.5), (0.2, 2.0), (0.5, 2.08), (3.7, 2.08), (4.1, 1.98), (4.45, 1.55), (4.85, 1.04)],
        roof=(0.5, 4.0), wins=[(1.0, 2.4), (3.45, 4.3)], doors=(4.5, 3.4, 2.6), mir=4.3),
}


def _sm(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def _orient(pts, ref):
    """Return pts ordered so the face normal points away from the reference point."""
    a, b, c = pts[0], pts[1], pts[2]
    n = cross(sub(b, a), sub(c, a))
    cen = (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts), sum(p[2] for p in pts) / len(pts))
    if dot(n, sub(cen, ref)) < 0:
        return pts[::-1]
    return pts


def _facing(pts, want):
    a, b, c = pts[0], pts[1], pts[2]
    n = cross(sub(b, a), sub(c, a))
    return pts if dot(n, want) >= 0 else pts[::-1]


def car_body(color, kind, detail=True):
    K = KINDS[kind]
    L, W, R = K['L'], K['W'], K['R']
    mb = MB('carb_%s_%s' % (color, kind))
    fbelt, fhw, fbot = pchip(K['belt']), pchip(K['hw']), pchip(K['bot'])
    fcab = pchip(K['cab'])
    cab0, cab1 = K['cab'][0][0], K['cab'][-1][0]
    bed = K.get('bed')
    axles = (K['rear_ax'], K['front_ax'])
    Ra = R + 0.075
    wz = R
    ns = int(L / 0.055) + 1
    S = [L * i / (ns - 1) for i in range(ns)]

    def section(s):
        belt, hw, bot = fbelt(s), fhw(s), fbot(s)
        zs = bot + 0.03
        for ax in axles:
            d = abs(s - ax)
            if d < Ra:
                zs = max(zs, wz + math.sqrt(Ra * Ra - d * d))
        k = max(0.0, fcab(s) - belt) if cab0 <= s <= cab1 else 0.0
        c = _sm(k / 0.10)
        hgb = hw * 0.90
        tumble = 0.17 * min(1.0, k / 0.35) * (hw / 0.93)
        hgt = hgb - tumble
        # non-cabin top (hood / deck) and cabin top, blended
        nc = [(hw * 0.88, belt + 0.012), (hw * 0.66, belt + 0.030), (hw * 0.33, belt + 0.042), (0.0, belt + 0.046)]
        cc = [(hgb, belt + 0.012), (hgt, belt + 0.94 * k + 0.012), (hgt * 0.5, belt + k + 0.022), (0.0, belt + k + 0.034)]
        top = [(nc[i][0] + (cc[i][0] - nc[i][0]) * c, nc[i][1] + (cc[i][1] - nc[i][1]) * c) for i in range(4)]
        pts = [
            (0.0, bot),
            (hw * 0.86, zs),
            (hw * 0.985, zs + 0.10),
            (hw, zs + (belt - zs) * 0.42),
            (hw * 0.975, belt - 0.07),
            (hw * 0.93, belt),
        ] + top
        if bed and bed[0] <= s <= bed[1]:
            wall = 0.13
            fl = bed[2]
            pts = pts[:6] + [(hw * 0.93 - 0.02, belt + 0.005), (hw - wall - 0.03, belt + 0.005), (hw - wall - 0.03, fl), (0.0, fl)]
        return dict(s=s, pts=pts, k=k, belt=belt, hw=hw, bot=bot, zs=zs, inbed=bool(bed and bed[0] <= s <= bed[1]))

    secs = [section(s) for s in S]
    NP = len(secs[0]['pts'])
    for si in range(ns - 1):
        A, B = secs[si], secs[si + 1]
        s0, s1 = A['s'], B['s']
        sm = 0.5 * (s0 + s1)
        inbed = A['inbed'] and B['inbed']
        for side in (1, -1):
            for i in range(NP - 1):
                def P(sec, j):
                    y, z = sec['pts'][j]
                    return (sec['s'] - L / 2, side * y, z)
                q = [P(A, i), P(B, i), P(B, i + 1), P(A, i + 1)]
                mat = color
                if i == 0:
                    mat = 'paint_black'               # belly
                elif i <= 1 and (sm < 0.30 or sm > L - 0.30):
                    mat = 'paint_black'               # bumper valance
                elif i == 1 or i == 2:
                    mat = color if False else color
                kk = 0.5 * (A['k'] + B['k'])
                if i == 5 and kk > 0.03:
                    mat = 'paint_black'               # belt moulding / window seal
                if i == 6 and kk > 0.15 and any(a <= sm <= b for a, b in K['wins']):
                    mat = 'car_glass'                 # side windows (pillars stay painted)
                if i in (7, 8) and kk > 0.12 and (sm < K['roof'][0] or sm > K['roof'][1]):
                    mat = 'car_glass'                 # windscreen / backlight
                if inbed and i >= 6:
                    mat = color if i == 6 else 'paint_black'
                    want = (0.0, -side, 0.0) if i == 7 else (0.0, 0.0, 1.0)     # bed interior faces into the bed
                    f = _facing(q, want)
                else:
                    ref = (0.5 * (A['s'] + B['s']) - L / 2, 0.0, 0.5 * (A['bot'] + A['belt'] + A['k']) * 0.9)
                    f = _orient(q, ref)
                mb.face(f, mat, smooth=True)
    # end caps (rear s=0, front s=L): horizontal strips between mirrored point rows
    for (sec, front) in ((secs[0], False), (secs[-1], True)):
        for i in range(NP - 1):
            y0, z0 = sec['pts'][i]
            y1, z1 = sec['pts'][i + 1]
            q = [(sec['s'] - L / 2, -y0, z0), (sec['s'] - L / 2, y0, z0), (sec['s'] - L / 2, y1, z1), (sec['s'] - L / 2, -y1, z1)]
            mat = color
            if i <= 1:
                mat = 'paint_black'
            if i in (3, 4) and front:
                mat = 'paint_black' if False else color
            if sec['inbed'] and i >= 6:
                continue
            f = _facing(q, (1.0 if front else -1.0, 0, 0))
            mb.face(f, mat, smooth=False)
    if not detail:
        return mb
    # ---- details
    sB = fbelt
    zf = sB(L - 0.12)
    # front lamps / grille / plate
    for sd in (-1, 1):
        y = sd * fhw(L - 0.12) * 0.64
        box(mb, L / 2 - 0.085, y, zf - 0.13, 0.09, 0.40, 0.12, 'lamp', top='lamp')
        box(mb, L / 2 - 0.07, y, zf - 0.21, 0.06, 0.30, 0.04, 'paint_black')
    box(mb, L / 2 - 0.05, 0, zf - 0.20, 0.08, 0.78, 0.19, 'paint_black')
    box(mb, L / 2 - 0.045, 0, zf - 0.12, 0.085, 0.82, 0.02, 'steel')
    plate = 'ABCDEFGHJKLMNPRSTUVWXYZ'
    tag = '%d%s%s%s%03d' % ((len(kind) * 3) % 7 + 1, plate[(len(color) * 3) % 23], plate[(len(kind) * 5) % 23], plate[(len(color) + len(kind)) % 23], (len(color) * 137 + len(kind) * 71) % 1000)
    box(mb, L / 2 - 0.03, 0, 0.42, 0.04, 0.52, 0.12, 'paint_white')
    text(mb, tag, L / 2 - 0.0, 0.0, 0.445, 0.07, 0.0, 'paint_black')
    # rear lamps, plate, exhaust
    zr = sB(0.14)
    for sd in (-1, 1):
        y = sd * fhw(0.14) * 0.70
        box(mb, -L / 2 + 0.05, y, zr - 0.15, 0.08, 0.34, 0.11, 'led_red')
    box(mb, -L / 2 + 0.03, 0, 0.42 if kind != 'pickup' else 0.60, 0.04, 0.52, 0.12, 'paint_white')
    text(mb, tag, -L / 2 - 0.0, 0.0, (0.445 if kind != 'pickup' else 0.625), 0.07, 180.0, 'paint_black')
    ze = fbot(0.2) + 0.07
    tube(mb, [(-L / 2 + 0.25, -0.55, ze), (-L / 2 - 0.05, -0.55, ze)], 0.04, 8, 'steel', caps=True)
    # door shut lines, handles, mirrors, B pillar
    for sx in K['doors']:
        for sd in (-1, 1):
            hwx = fhw(sx)
            zs = fbot(sx) + 0.16
            hb = fbelt(sx)
            box(mb, sx - L / 2, sd * (hwx * 0.992 + 0.001), zs + 0.02, 0.012, 0.008, hb - zs - 0.08, 'paint_black')
    for (a, b) in zip(K['doors'][:-1], K['doors'][1:]):
        for sd in (-1, 1):
            sx = (a + b) / 2 - 0.12
            box(mb, sx - L / 2, sd * (fhw(sx) * 0.99 + 0.002), fbelt(sx) - 0.14, 0.16, 0.012, 0.025, 'steel')
    for sd in (-1, 1):
        sx = K['mir']
        y = sd * (fhw(sx) * 0.92 + 0.10)
        zb = fbelt(sx) + 0.16
        strut(mb, (sx - L / 2, sd * fhw(sx) * 0.80, zb - 0.07), (sx - L / 2 - 0.02, y - sd * 0.03, zb), 0.03, 'paint_black')
        box(mb, sx - L / 2 - 0.02, y, zb - 0.05, 0.11, 0.20, 0.12, color)
    # roof antenna, wipers
    rs = 0.5 * (K['roof'][0] + K['roof'][1])
    zroof = fcab(rs) + 0.04
    strut(mb, (K['roof'][1] - 0.35 - L / 2, 0, zroof), (K['roof'][1] - 0.45 - L / 2, 0, zroof + 0.22), 0.012, 'paint_black')
    return mb


# --------------------------------------------------------------------------------------------- wheels
def _revolve(mb, prof, mat, n=28, smooth=True, ref=None, want=None):
    """Revolve a (r, y) profile around the y axis (wheel axle)."""
    for i in range(len(prof) - 1):
        (r0, y0), (r1, y1) = prof[i], prof[i + 1]
        for k in range(n):
            a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
            q = [(r0 * math.cos(a0), y0, r0 * math.sin(a0)), (r0 * math.cos(a1), y0, r0 * math.sin(a1)),
                 (r1 * math.cos(a1), y1, r1 * math.sin(a1)), (r1 * math.cos(a0), y1, r1 * math.sin(a0))]
            if want is not None:
                q = _facing(q, want)
            elif ref is not None:
                cen = (sum(p[0] for p in q) / 4, sum(p[1] for p in q) / 4, sum(p[2] for p in q) / 4)
                am = (a0 + a1) / 2
                rr = ref(am, cen)
                q = _orient(q, rr)
            mb.face(q, mat, smooth=smooth)


def wheel(kind):
    K = KINDS[kind]
    R, tw = K['R'], K['tw']
    h = tw / 2
    Rr = R * 0.60                     # rim radius
    mb = MB('wheel_' + kind)
    n = 32
    tr = (R + Rr) / 2
    tire = [(Rr + 0.01, -h * 0.92), (Rr + 0.045, -h), (R * 0.90, -h * 1.0), (R * 0.965, -h * 0.90), (R * 0.995, -h * 0.60), (R, -h * 0.30), (R, h * 0.30), (R * 0.995, h * 0.60), (R * 0.965, h * 0.90), (R * 0.90, h), (Rr + 0.045, h), (Rr + 0.01, h * 0.92)]
    _revolve(mb, tire, 'rubber', n, True, ref=lambda am, cen: (tr * math.cos(am), 0.0, tr * math.sin(am)))
    # rim barrel (inside), face lip, dark disc behind, brake disc + caliper
    _revolve(mb, [(Rr + 0.01, h * 0.92), (Rr - 0.02, h * 0.96), (Rr - 0.02, -h * 0.9)], 'steel', n, True, ref=lambda am, cen: (cen[0] * 4.0, cen[1], cen[2] * 4.0))
    _revolve(mb, [(Rr - 0.02, -h * 0.55), (0.0, -h * 0.55)], 'paint_black', n, False, want=(0, 1, 0))
    # brake disc
    _revolve(mb, [(0.08, h * 0.10), (Rr * 0.86, h * 0.10), (Rr * 0.86, h * 0.30)], 'steel_dark', n, False, want=(0, 1, 0))
    box(mb, 0.0, h * 0.20, Rr * 0.56, 0.17, 0.09, 0.10, 'paint_red', rot=0.0)
    # spokes (5) on the outer face + hub cap
    ns = 5
    y_o = h * 0.93
    for s_ in range(ns):
        a = 2 * math.pi * s_ / ns + 0.3
        ca, sa = math.cos(a), math.sin(a)
        pa = lambda r, off: (r * ca - off * sa, y_o, r * sa + off * ca)
        w0, w1 = 0.020, 0.036
        mb.face(_facing([pa(0.06, -w0), pa(Rr * 0.97, -w1), pa(Rr * 0.97, w1), pa(0.06, w0)], (0, 1, 0)), 'steel', smooth=False)
        # spoke side walls for depth
        yi = y_o - 0.035
        pb = lambda r, off: (r * ca - off * sa, yi, r * sa + off * ca)
        mb.face(_facing([pa(Rr * 0.97, w1), pa(Rr * 0.97, -w1), pb(Rr * 0.97, -w1), pb(Rr * 0.97, w1)], (1, 0, 0) if False else (ca, 0, sa)), 'steel', smooth=False)
    _revolve(mb, [(0.0, y_o + 0.012), (0.07, y_o + 0.008), (0.085, y_o - 0.005)], 'steel', n, True, ref=lambda am, cen: (cen[0], -2.0, cen[2]))
    # outer rim lip ring
    _revolve(mb, [(Rr * 0.97, y_o), (Rr + 0.012, y_o - 0.004), (Rr + 0.012, h * 0.80)], 'steel', n, True, ref=lambda am, cen: (0.0, 0.0, 0.0) if False else (cen[0] * 0.2, cen[1] - 0.5, cen[2] * 0.2))
    return mb


def wheel_positions(kind):
    """[(x, y, z)] front-left, front-right, rear-left, rear-right (wheel centres, car frame) and steering flags."""
    K = KINDS[kind]
    L = K['L']
    xf, xr = K['front_ax'] - L / 2, K['rear_ax'] - L / 2
    t = K['track'] / 2
    z = K['R']
    return [(xf, t, z, True), (xf, -t, z, True), (xr, t, z, False), (xr, -t, z, False)]


def car_full(color, kind):
    mb = MB('car_%s_%s' % (color, kind))
    body = car_body(color, kind)
    mb.merge(body)
    w = wheel(kind)
    for (x, y, z, st) in wheel_positions(kind):
        mb.merge(w, x, y, z, rot=0.0 if y > 0 else math.pi)
    return mb


def vehicle_info(kind):
    K = KINDS[kind]
    wp = wheel_positions(kind)
    return dict(L=K['L'], W=K['W'], R=K['R'], mass=K['mass'], cg=K['cg'], track=K['track'], tw=K['tw'],
                front_x=wp[0][0], rear_x=wp[2][0], H=max(c[1] for c in K['cab']) if K['cab'] else 1.5)
