import math, random
import numpy as np
from lib import *
from kit import *
import hf


def card(mb, c, ux, vx, w, h, mat, flip=False, tilt=0.0):
    """Double-sided texture card centred at c; ux horizontal direction, v up (tilt rotates toward ux)."""
    hx = (ux[0] * w / 2, ux[1] * w / 2, ux[2] * w / 2)
    hv = (vx[0] * h / 2, vx[1] * h / 2, vx[2] * h / 2)
    p = [(c[0] - hx[0] - hv[0], c[1] - hx[1] - hv[1], c[2] - hx[2] - hv[2]),
         (c[0] + hx[0] - hv[0], c[1] + hx[1] - hv[1], c[2] + hx[2] - hv[2]),
         (c[0] + hx[0] + hv[0], c[1] + hx[1] + hv[1], c[2] + hx[2] + hv[2]),
         (c[0] - hx[0] + hv[0], c[1] - hx[1] + hv[1], c[2] - hx[2] + hv[2])]
    mb.face(p, mat, smooth=True, uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])


def broadleaf(name, seed, h=9.0, mat='leaf_oak'):
    r = random.Random(seed)
    mb = MB(name)
    # trunk
    pts = [(0, 0, 0), (r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), h * 0.3), (r.uniform(-0.5, 0.5), r.uniform(-0.5, 0.5), h * 0.55)]
    tube(mb, catmull(pts, 3), 0.28, 7, 'bark', caps=False)
    tube(mb, [(0, 0, -0.3), (0, 0, 0.5)], 0.42, 7, 'bark', caps=False)
    # branches + leaf clusters
    for k in range(7):
        a = r.uniform(0, 2 * math.pi)
        zb = h * r.uniform(0.45, 0.75)
        d = r.uniform(1.8, 3.2)
        bx, by = pts[-1][0] + math.cos(a) * d, pts[-1][1] + math.sin(a) * d
        tube(mb, [(pts[-1][0], pts[-1][1], h * 0.5), (bx * 0.6, by * 0.6, zb + 0.4), (bx, by, zb + 0.9)], 0.1, 5, 'bark', caps=False)
        cz = zb + 1.6
        for q in range(4):
            aa = r.uniform(0, math.pi)
            ux = (math.cos(aa), math.sin(aa), 0.0)
            card(mb, (bx + r.uniform(-0.6, 0.6), by + r.uniform(-0.6, 0.6), cz + r.uniform(-0.4, 0.8)), ux, (0, 0, 1), r.uniform(3.4, 4.6), r.uniform(2.6, 3.6), mat)
        for q in range(2):
            ux = (math.cos(q), math.sin(q), 0.0)
            vx = (-math.sin(q) * 0.0, 0.0, 0.0)
            card(mb, (bx, by, cz + 0.2), ux, (-math.sin(q), math.cos(q), 0.0), 4.2, 4.2, mat)
    # crown top
    for q in range(5):
        aa = q * 1.26
        card(mb, (pts[-1][0], pts[-1][1], h * 0.9), (math.cos(aa), math.sin(aa), 0.0), (0, 0, 1), 4.5, 3.4, mat)
    card(mb, (pts[-1][0], pts[-1][1], h * 0.95), (1, 0, 0), (0, 1, 0), 4.6, 4.6, mat)
    return mb


def conifer(name, seed, h=14.0):
    r = random.Random(seed)
    mb = MB(name)
    tube(mb, [(0, 0, -0.2), (0.0, 0.0, h * 0.9)], 0.3, 7, 'bark', caps=False)
    layers = 11
    for L in range(layers):
        t = L / (layers - 1)
        z = 1.5 + t * (h - 2.0)
        rad = (1 - t) * 4.2 + 0.6
        n = 6 if L < layers - 3 else 4
        for k in range(n):
            a = k * 2 * math.pi / n + r.uniform(0, 1)
            ux = (math.cos(a), math.sin(a), 0.0)
            c = (math.cos(a) * rad * 0.5, math.sin(a) * rad * 0.5, z)
            # drooping card: horizontal direction ux, "up" tilted
            up = (-math.cos(a) * 0.0, -math.sin(a) * 0.0, 1.0)
            # card plane spanned by radial axis and vertical tilt
            rad_dir = (math.cos(a), math.sin(a), -0.45)
            ln = math.sqrt(sum(x * x for x in rad_dir))
            rad_dir = tuple(x / ln for x in rad_dir)
            side = (-math.sin(a), math.cos(a), 0.0)
            card(mb, c, side, rad_dir, rad * 1.1 + 0.8, rad * 1.3 + 0.6, 'leaf_pine') if False else None
            # two crossed cards per branch
            card(mb, c, rad_dir, side, rad * 1.5 + 0.8, rad * 1.1 + 0.8, 'leaf_pine')
    return mb


def palm(name, seed, h=11.0):
    r = random.Random(seed)
    mb = MB(name)
    lean = (r.uniform(-1.0, 1.0), r.uniform(-1.0, 1.0))
    pts = [(0, 0, 0), (lean[0] * 0.4, lean[1] * 0.4, h * 0.35), (lean[0], lean[1], h * 0.7), (lean[0] * 1.2, lean[1] * 1.2, h)]
    path = catmull(pts, 4)
    tube(mb, path, 0.24, 8, 'palm_trunk', caps=True)
    top = path[-1]
    for k in range(14):
        a = k * 2 * math.pi / 14 + r.uniform(-0.2, 0.2)
        L = r.uniform(3.6, 4.8)
        droop = r.uniform(0.2, 1.4)
        dirx, diry = math.cos(a), math.sin(a)
        # frond as two bent quads
        p0 = (top[0], top[1], top[2])
        p1 = (top[0] + dirx * L * 0.5, top[1] + diry * L * 0.5, top[2] + L * 0.28)
        p2 = (top[0] + dirx * L, top[1] + diry * L, top[2] - droop + L * 0.05)
        side = (-diry, dirx, 0.0)
        w = 1.5
        for (qa, qb, u0, u1) in ((p0, p1, 0.0, 0.5), (p1, p2, 0.5, 1.0)):
            f = [(qa[0] - side[0] * w * (0.2 + u0), qa[1] - side[1] * w * (0.2 + u0), qa[2]),
                 (qb[0] - side[0] * w * (0.2 + u1), qb[1] - side[1] * w * (0.2 + u1), qb[2]),
                 (qb[0] + side[0] * w * (0.2 + u1), qb[1] + side[1] * w * (0.2 + u1), qb[2]),
                 (qa[0] + side[0] * w * (0.2 + u0), qa[1] + side[1] * w * (0.2 + u0), qa[2])]
            mb.face(f, 'leaf_palm', smooth=True, uvs=[(u0, 0), (u1, 0), (u1, 1), (u0, 1)])
    return mb


def shrub(name, seed):
    r = random.Random(seed)
    mb = MB(name)
    for k in range(9):
        a = r.uniform(0, math.pi)
        card(mb, (r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), 0.7 + r.uniform(0, 0.4)), (math.cos(a), math.sin(a), 0), (0, 0, 1), r.uniform(1.4, 2.2), r.uniform(1.2, 1.8), 'leaf_olive')
    card(mb, (0, 0, 0.9), (1, 0, 0), (0, 1, 0), 2.0, 2.0, 'leaf_olive')
    return mb


def tuft(name, seed):
    r = random.Random(seed)
    mb = MB(name)
    for k in range(4):
        a = k * math.pi / 4 + r.uniform(0, 0.3)
        card(mb, (0, 0, 0.3), (math.cos(a), math.sin(a), 0), (0, 0, 1), 0.9, 0.6, 'grass_blade')
    return mb


def boulder(name, seed, r0=1.0):
    r = random.Random(seed)
    mb = MB(name)
    seg, rings = 10, 6
    P = []
    for j in range(rings + 1):
        phi = -math.pi / 2 + math.pi * j / rings
        row = []
        for i in range(seg):
            th = 2 * math.pi * i / seg
            rr = r0 * (0.75 + 0.5 * r.random())
            row.append((rr * math.cos(phi) * math.cos(th), rr * math.cos(phi) * math.sin(th) * 1.2, rr * math.sin(phi) * 0.75 + 0.45 * r0))
        P.append(row)
    for j in range(rings):
        for i in range(seg):
            i2 = (i + 1) % seg
            a, b, c, d = P[j][i], P[j][i2], P[j + 1][i2], P[j + 1][i]
            mb.face([a, b, c, d], 'rock', smooth=False)
    return mb


def make_props():
    for k in range(3):
        PROPS['tree_broad_%s' % 'abc'[k]] = broadleaf('tree_broad_%s' % 'abc'[k], 10 + k, 8.0 + k * 1.5)
        PROPS['tree_pine_%s' % 'abc'[k]] = conifer('tree_pine_%s' % 'abc'[k], 20 + k, 12.0 + k * 2.5)
    for k in range(2):
        PROPS['palm_%s' % 'ab'[k]] = palm('palm_%s' % 'ab'[k], 30 + k, 10.0 + k * 3.0)
    for k in range(2):
        PROPS['shrub_%s' % 'ab'[k]] = shrub('shrub_%s' % 'ab'[k], 40 + k)
    PROPS['tuft'] = tuft('tuft', 50)
    for k in range(3):
        PROPS['rock_%s' % 'abc'[k]] = boulder('rock_%s' % 'abc'[k], 60 + k, 1.0 + k * 0.6)
    mb = MB('billboard')
    for dx in (-5, 5):
        cyl(mb, dx, 0, 0, 0.5, 14.0, 10, 'steel_dark')
    box(mb, 0, 0, 14.0, 14.0, 0.8, 5.0, 'steel_dark')
    box(mb, 0, -0.45, 14.2, 13.2, 0.1, 4.6, 'billboard_ad')
    for k in range(6):
        box(mb, -5 + k * 2, -0.9, 18.8, 0.3, 0.4, 0.15, 'lamp')
    PROPS['billboard'] = mb
    mb = MB('sign_pole')
    cyl(mb, 0, 0, 0, 0.3, 14.0, 8, 'steel_dark')
    box(mb, 0, 0, 12.0, 3.5, 0.4, 2.5, 'paint_red')
    box(mb, 0, -0.25, 12.2, 3.2, 0.05, 2.1, 'paint_white')
    PROPS['sign_pole'] = mb


def sample_points(rng, n, region, accept, tries=60):
    """Rejection-sample n points in (x0,x1,y0,y1) with accept(x,y)->prob."""
    x0, x1, y0, y1 = region
    out = []
    batch = max(2000, n * 6)
    while len(out) < n and tries > 0:
        xs = np.random.uniform(x0, x1, batch)
        ys = np.random.uniform(y0, y1, batch)
        pr = accept(xs, ys)
        ok = np.random.uniform(0, 1, batch) < pr
        for x, y in zip(xs[ok], ys[ok]):
            out.append((float(x), float(y)))
            if len(out) >= n:
                break
        tries -= 1
    return out


def scatter(rng):
    np.random.seed(11)
    def not_built(x, y):
        # exclusion: plateau, town, highway corridor, roads
        pad = (-300 < x) & (x < 330) & (np.abs(y) < 255)
        town = (-480 < x) & (x < 220) & (y < -300) & (y > -800)
        hwy = np.abs(x + 520 + 0.0) < 14
        harb = (x > 280) & (x < 540) & (np.abs(y) > 140) & (np.abs(y) < 330)
        sea = (x > hf.coast_x(y) - 25)
        return ~(pad | town | hwy | harb | sea)

    def forest_prob(x, y):
        hh = hf.height(x, y)
        sl = np.hypot(hf.height(x + 3, y) - hh, hf.height(x, y + 3) - hh) / 3.0
        base = hf.sstep(-420, -640, x) * 0.9 + 0.08 * (hf.fbm(x / 80, y / 80, 3, 41) > 0.5)
        base = base * (1 - hf.sstep(0.55, 0.9, sl)) * (hf.fbm(x / 60 + 5, y / 60, 3, 77) * 1.3)
        return np.where(not_built(x, y), np.clip(base, 0, 1), 0)

    pts = sample_points(rng, 2600, (-1100, -380, -880, 880), forest_prob)
    r = random.Random(5)
    for (x, y) in pts:
        z = hf.h1(x, y)
        if z < 1.0:
            continue
        s = r.uniform(0.8, 1.5)
        k = r.random()
        if x < -650 and k < 0.75:
            place('tree_pine_' + r.choice('abc'), x, y, z - 0.2, r.uniform(0, 360), s * 1.1)
        else:
            place('tree_broad_' + r.choice('abc'), x, y, z - 0.2, r.uniform(0, 360), s)
    # shrubs & tufts on hills & verges
    def shrub_prob(x, y):
        return np.where(not_built(x, y), np.clip(hf.sstep(-300, -520, x) * 0.5 + 0.05, 0, 1) * hf.fbm(x / 50, y / 50, 2, 91), 0)
    for (x, y) in sample_points(rng, 2400, (-1100, 330, -880, 880), shrub_prob):
        place('shrub_' + r.choice('ab'), x, y, hf.h1(x, y) - 0.05, r.uniform(0, 360), r.uniform(0.7, 1.6))
    def tuft_prob(x, y):
        h = hf.height(x, y)
        return np.where(not_built(x, y) & (h > 2.5), 0.9 * hf.sstep(-250, -420, x), 0)
    for (x, y) in sample_points(rng, 9000, (-760, -300, -700, 700), tuft_prob):
        place('tuft', x, y, hf.h1(x, y) - 0.02, r.uniform(0, 360), r.uniform(0.8, 1.8))
    # boulders on gentle natural slopes + shoreline (keep clear of plant yard, steep retaining embankments & tower footings!)
    def rock_prob(x, y):
        h = hf.height(x, y)
        sl = np.hypot(hf.height(x + 3, y) - h, hf.height(x, y + 3) - h) / 3.0
        d = hf.coast_x(y) - x
        shore = ((d > -5) & (d < 40)) * 0.15
        in_station = (x > -340) & (x < 180) & (np.abs(y) < 420)
        too_steep = (sl > 0.36)
        return np.where(((not_built(x, y) & (~in_station) & (~too_steep)) | ((shore > 0) & (~in_station))), np.clip(hf.sstep(0.22, 0.48, sl) * 0.35 + shore, 0, 1), 0)
    for (x, y) in sample_points(rng, 420, (-1100, 520, -880, 880), rock_prob):
        z = hf.h1(x, y)
        if z > -1.0:
            sc = r.uniform(0.75, 2.6)
            place('rock_' + r.choice('abc'), x, y, z - 0.48 * sc, r.uniform(0, 360), sc)
