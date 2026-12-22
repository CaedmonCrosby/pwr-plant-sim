"""High-detail nuclear plant equipment (Combustion Engineering 2x4 style, as at San Onofre 2/3).

Every builder returns an MB in a local frame: origin at the footprint centre on the floor, +Z up.
Use place(dst, sub, x, y, z, rot) to put it into the world.
"""
import math
from lib import *


# ------------------------------------------------------------------ helpers
def _rot_to_z(axis):
    """Rotation matrix (3x3 rows) that maps +Z to the unit vector axis."""
    a = norm(axis)
    if abs(a[2] - 1.0) < 1e-9:
        return ((1, 0, 0), (0, 1, 0), (0, 0, 1))
    if abs(a[2] + 1.0) < 1e-9:
        return ((1, 0, 0), (0, -1, 0), (0, 0, -1))
    z = (0.0, 0.0, 1.0)
    v = cross(z, a)
    s = math.sqrt(dot(v, v))
    c = dot(z, a)
    vx = ((0, -v[2], v[1]), (v[2], 0, -v[0]), (-v[1], v[0], 0))
    k = (1 - c) / (s * s)
    R = [[(1 if i == j else 0) + vx[i][j] + k * sum(vx[i][m] * vx[m][j] for m in range(3)) for j in range(3)] for i in range(3)]
    return R


def merge_axis(dst, src, p, axis=(0, 0, 1)):
    """Append src (built along +Z at origin) into dst, rotated so +Z -> axis, translated to p."""
    R = _rot_to_z(axis)
    tv = []
    for (x, y, z) in src.V:
        tv.append((R[0][0] * x + R[0][1] * y + R[0][2] * z + p[0],
                   R[1][0] * x + R[1][1] * y + R[1][2] * z + p[1],
                   R[2][0] * x + R[2][1] * y + R[2][2] * z + p[2]))
    for f, uv, m, sm in zip(src.F, src.UV, src.M, src.S):
        idx = [dst.vid(tv[i]) for i in f]
        if len(set(idx)) < 3:
            continue
        dst.F.append(tuple(idx))
        dst.UV.append(list(uv))
        dst.M.append(dst.mi(src.mats[m]))
        dst.S.append(sm)


def place(dst, sub, x, y, z, rot=0.0, scale=1.0):
    dst.merge(sub, x, y, z, rot, scale)


def lathe(mb, cx, cy, z0, prof, seg, mat, smooth=True, uvs=1.0, a0=0.0):
    """Surface of revolution. prof = [(r, z), ...] bottom to top (outer surface, normals outward)."""
    for j in range(len(prof) - 1):
        r0, h0 = prof[j]
        r1, h1 = prof[j + 1]
        if abs(r0) < 1e-6 and abs(r1) < 1e-6:
            continue
        flat = abs(h1 - h0) < 1e-6
        seglen = math.hypot(r1 - r0, h1 - h0)
        for i in range(seg):
            A = a0 + 2 * math.pi * i / seg
            B = a0 + 2 * math.pi * (i + 1) / seg
            P = lambda rr, hh, a: (cx + rr * math.cos(a), cy + rr * math.sin(a), z0 + hh)
            u0 = max(r0, r1) * A * uvs
            u1 = max(r0, r1) * B * uvs
            if abs(r0) < 1e-6:
                pts = [P(r0, h0, A), P(r1, h1, A), P(r1, h1, B)] if False else [P(0, h0, A), P(r1, h1, B), P(r1, h1, A)]
                pts = [P(0, h0, A), P(r1, h1, A), P(r1, h1, B)]
                uu = [(0, 0), (u0, seglen * uvs), (u1, seglen * uvs)]
                # orientation: bottom pole -> faces down if r1 > 0 and going up; flip so normal is outward
                pts = pts[::-1]
                uu = uu[::-1]
            elif abs(r1) < 1e-6:
                pts = [P(r0, h0, A), P(r0, h0, B), P(0, h1, A)]
                uu = [(u0, 0), (u1, 0), ((u0 + u1) / 2, seglen * uvs)]
            else:
                pts = [P(r0, h0, A), P(r0, h0, B), P(r1, h1, B), P(r1, h1, A)]
                uu = [(u0, 0), (u1, 0), (u1, seglen * uvs), (u0, seglen * uvs)]
            mb.face(pts, mat, smooth=(smooth and not flat), uvs=uu)


def ell_head(r, depth, n=10, up=True, z=0.0, rr=None):
    """Profile points of a 2:1-style elliptical head starting at radius r at height z."""
    pts = []
    for k in range(n + 1):
        t = (math.pi / 2) * k / n
        pts.append((r * math.cos(t), z + (depth * math.sin(t) if up else -depth * math.sin(t))))
    return pts


def bolts(mb, cx, cy, z, R, n, br, h, mat='steel_dark', a0=0.0):
    for i in range(n):
        a = a0 + 2 * math.pi * i / n
        cyl(mb, cx + R * math.cos(a), cy + R * math.sin(a), z, br, h, 6, mat, cap_top=True)


def flange(mb, r_pipe, r_fl, th, nb, z=0.0, mat='steel', bmat='steel_dark'):
    """Raised-face bolted flange pair along +Z at height z (centre of the pair)."""
    for dz in (-th - 0.005, 0.005):
        cyl(mb, 0, 0, z + dz, r_fl, th, 28, mat, cap_top=True, cap_bot=True)
    # hub taper
    cyl(mb, 0, 0, z + th + 0.005, r_fl * 0.72, th * 0.9, 24, mat, r_top=r_pipe * 1.08)
    cyl(mb, 0, 0, z - 2 * th * 0.95 - 0.005, r_pipe * 1.08, th * 0.9, 24, mat, r_top=r_fl * 0.72)
    bolts(mb, 0, 0, z - th - 0.03, r_fl * 0.86, nb, max(0.018, r_pipe * 0.05), 2 * th + 0.07, bmat)


def filleted(pts, rad):
    """Replace polyline corners with circular arcs of radius rad (clamped to leg lengths)."""
    if len(pts) < 3:
        return list(pts)
    out = [pts[0]]
    for i in range(1, len(pts) - 1):
        p0, p1, p2 = pts[i - 1], pts[i], pts[i + 1]
        d0 = norm(sub(p0, p1))
        d1 = norm(sub(p2, p1))
        c = max(-1.0, min(1.0, dot(d0, d1)))
        ang = math.acos(c)
        if ang > math.pi - 1e-3 or ang < 1e-3:
            out.append(p1)
            continue
        t = rad / math.tan(ang / 2)
        l0 = math.sqrt(dot(sub(p0, p1), sub(p0, p1)))
        l1 = math.sqrt(dot(sub(p2, p1), sub(p2, p1)))
        t = min(t, 0.48 * l0, 0.48 * l1)
        a = add(p1, mul(d0, t))
        b = add(p1, mul(d1, t))
        n = 8
        for k in range(n + 1):
            u = k / n
            # quadratic Bezier approximation of the arc (control point = corner)
            q = add(add(mul(a, (1 - u) ** 2), mul(p1, 2 * u * (1 - u))), mul(b, u * u))
            out.append(q)
    out.append(pts[-1])
    return out


def pipe(mb, pts, r, mat='steel', bend=1.5, seg=20, lag=0.0, lag_mat='steel_insulation', bands=True, weld_every=0.0):
    """Pipe with true elbows. lag > 0 adds insulation jacket of that thickness (mat for the jacket)."""
    path = filleted(pts, bend * r * 2.0)
    path = _dedupe(path)
    if lag > 0:
        tube(mb, path, r + lag, seg, lag_mat, caps=True)
        if bands:
            L = _poly_len(path)
            n = int(L / 1.1)
            for k in range(1, n + 1):
                q, d = _point_at(path, k * 1.1)
                if q is None:
                    break
                ring = MB("band")
                cyl(ring, 0, 0, -0.03, r + lag + 0.012, 0.06, seg, 'steel', cap_top=False)
                merge_axis(mb, ring, q, d)
    else:
        tube(mb, path, r, seg, mat, caps=True)
        if weld_every > 0:
            L = _poly_len(path)
            n = int(L / weld_every)
            for k in range(1, n + 1):
                q, d = _point_at(path, k * weld_every)
                if q is None:
                    break
                ring = MB("weld")
                cyl(ring, 0, 0, -0.012, r * 1.045, 0.024, seg, mat, cap_top=False)
                merge_axis(mb, ring, q, d)


def _dedupe(p):
    out = [p[0]]
    for q in p[1:]:
        if math.sqrt(dot(sub(q, out[-1]), sub(q, out[-1]))) > 1e-4:
            out.append(q)
    return out


def _poly_len(p):
    return sum(math.sqrt(dot(sub(p[i + 1], p[i]), sub(p[i + 1], p[i]))) for i in range(len(p) - 1))


def _point_at(p, s):
    acc = 0.0
    for i in range(len(p) - 1):
        d = sub(p[i + 1], p[i])
        L = math.sqrt(dot(d, d))
        if acc + L >= s:
            f = (s - acc) / L
            return add(p[i], mul(d, f)), norm(d)
        acc += L
    return None, None


def nozzle(mb, p, axis, r_out, length, mat='steel', fl_r=None, nb=12):
    """Forged nozzle (cylinder + weld-neck flange) sticking out along axis from point p."""
    s = MB("noz")
    cyl(s, 0, 0, 0, r_out, length, 24, mat, cap_top=False)
    f = MB("nf")
    flange(f, r_out, fl_r or r_out * 1.5, max(0.04, r_out * 0.16), nb, z=length)
    merge_axis(s, f, (0, 0, 0), (0, 0, 1))
    merge_axis(mb, s, p, axis)


def manway(mb, p, axis, r=0.28, proud=0.14):
    s = MB("mw")
    cyl(s, 0, 0, 0, r * 1.25, proud, 24, 'steel', cap_top=True, cap_bot=False)
    cyl(s, 0, 0, proud, r * 1.1, 0.07, 24, 'steel_dark', cap_top=True)
    bolts(s, 0, 0, proud - 0.03, r * 0.98, 16, 0.02, 0.14, 'steel_dark')
    # lifting davit eye
    cyl(s, r * 0.3, 0, proud + 0.07, 0.03, 0.12, 8, 'steel_dark')
    merge_axis(mb, s, p, axis)


def bands(mb, cx, cy, z0, z1, r, step, mat='steel', th=0.07, grow=0.012):
    z = z0 + step
    while z < z1 - 0.05:
        cyl(mb, cx, cy, z - th / 2, r + grow, th, 48, mat, cap_top=False)
        z += step


# ------------------------------------------------------------------ components
def steam_generator(seg=64, zb=5.6, feed_deg=90):
    """CE Model 3410-class recirculating steam generator (22 ft upper / 14 ft lower dia, 65 ft tall).
    Local origin at the centre under the channel head; z=0 is the floor."""
    m = MB("sg")
    r_ch, r_lo, r_up = 2.15, 2.2, 3.35
    z_ts = zb + 2.15           # tubesheet
    z_lo1 = z_ts + 0.8         # start of lower shell
    z_lo2 = z_lo1 + 8.6        # end lower shell
    z_up1 = z_lo2 + 2.6        # start upper shell (after cone)
    z_up2 = z_up1 + 3.8
    # channel head (hemispherical) + tubesheet flange, painted steel under lagging
    prof = [(0.0, zb)] + [(r_ch * math.sin(t), zb + r_ch * (1 - math.cos(t))) for t in [k * (math.pi / 2) / 12 for k in range(1, 13)]]
    prof += [(r_ch + 0.18, z_ts), (r_ch + 0.18, z_ts + 0.55)]
    lathe(m, 0, 0, 0, prof, seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(r_ch + 0.18, z_ts + 0.55), (r_lo + 0.05, z_ts + 0.55), (r_lo + 0.05, z_lo1)], seg, 'steel_dark')
    # lagged lower shell + bands
    lathe(m, 0, 0, 0, [(r_lo + 0.14, z_lo1), (r_lo + 0.14, z_lo2)], seg, 'steel_insulation')
    bands(m, 0, 0, z_lo1, z_lo2, r_lo + 0.14, 1.15, 'steel')
    # transition cone (painted, lagged)
    prof = [(r_lo + 0.14, z_lo2)]
    for k in range(1, 9):
        t = k / 8
        s = t * t * (3 - 2 * t)
        prof.append((r_lo + 0.14 + (r_up + 0.14 - r_lo - 0.14) * s, z_lo2 + (z_up1 - z_lo2) * t))
    lathe(m, 0, 0, 0, prof, seg, 'steel_insulation')
    # upper shell (swirl vane / separator section) + steam dome head
    lathe(m, 0, 0, 0, [(r_up + 0.14, z_up1), (r_up + 0.14, z_up2)], seg, 'steel_insulation')
    bands(m, 0, 0, z_up1, z_up2, r_up + 0.14, 1.25, 'steel')
    hp = [(r_up + 0.14, z_up2)] + [((r_up + 0.14) * math.cos(t), z_up2 + 2.3 * math.sin(t)) for t in [k * (math.pi / 2) / 14 for k in range(1, 15)]]
    lathe(m, 0, 0, 0, hp, seg, 'steel_insulation')
    z_top = z_up2 + 2.3
    # steam outlet nozzles on the head (2), flanged, venturi flow limiter look
    for sgn in (-1, 1):
        nozzle(m, (sgn * 1.2, 0.0, z_top - 0.55), (0, 0, 1), 0.52, 0.85, 'steel', fl_r=0.78, nb=20)
    # secondary manways, handholes
    for a in (40, 140, 230):
        ar = math.radians(a)
        manway(m, ((r_up + 0.1) * math.cos(ar), (r_up + 0.1) * math.sin(ar), z_up1 + 1.6), (math.cos(ar), math.sin(ar), 0.0), 0.32, 0.2)
    for a in (20, 110, 200, 290):
        ar = math.radians(a)
        manway(m, ((r_lo + 0.14) * math.cos(ar), (r_lo + 0.14) * math.sin(ar), z_lo1 + 0.9), (math.cos(ar), math.sin(ar), 0.0), 0.1, 0.12)
    # feedwater nozzle (upper shell side) with elbow header
    ar = math.radians(feed_deg)
    nozzle(m, ((r_up + 0.14) * math.cos(ar), (r_up + 0.14) * math.sin(ar), z_up1 + 1.0), (0, 1, 0), 0.26, 0.4, 'steel', fl_r=0.42, nb=12)
    # primary nozzles on the channel head: hot leg inlet (left) and two cold legs outlets (right, split by divider)
    nozzle(m, (-r_ch + 0.25, 0, zb + 1.0), (-1, 0, 0), 0.76, 0.9, 'steel', fl_r=1.0, nb=24)
    for sgn in (-1, 1):
        # two cold-leg outlets point DOWN (CE pump-suction legs drop to the RCPs)
        nozzle(m, (0.0, sgn * 0.82, zb + 0.5), (0, 0, -1), 0.56, 0.75, 'steel', fl_r=0.78, nb=20)
    # primary manways in the channel head
    for sgn in (-1, 1):
        manway(m, (1.55, sgn * 0.7, zb + 0.9), (1.0, sgn * 0.25, -0.2), 0.28, 0.14)
    # support skirt + four sliding feet / columns, snubber ring at the upper lateral support elevation
    for k in range(4):
        ar = math.radians(45 + 90 * k)
        x, y = 2.05 * math.cos(ar), 2.05 * math.sin(ar)
        cyl(m, x, y, 0.0, 0.34, zb + 1.45, 14, 'steel_dark', cap_top=True)
        cyl(m, x, y, 0.0, 0.55, 0.14, 16, 'steel', cap_top=True)
        box(m, x, y, zb + 1.4, 1.0, 1.0, 0.2, 'steel')
    # upper lateral support: ring beam with 4 hydraulic snubbers
    zs = z_up1 + 2.0
    lathe(m, 0, 0, 0, [(r_up + 0.34, zs - 0.22), (r_up + 0.34, zs + 0.22)], seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(r_up + 0.14, zs - 0.22), (r_up + 0.34, zs - 0.22)], seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(r_up + 0.34, zs + 0.22), (r_up + 0.14, zs + 0.22)], seg, 'steel_dark')
    for k in range(4):
        ar = math.radians(30 + 90 * k)
        c, s = math.cos(ar), math.sin(ar)
        s_ = MB("sn")
        cyl(s_, 0, 0, 0.0, 0.17, 1.5, 16, 'steel_dark', cap_top=True)
        cyl(s_, 0, 0, 1.5, 0.08, 1.0, 12, 'steel')
        cyl(s_, 0, 0, 0.45, 0.24, 0.35, 16, 'paint_red', cap_top=True)
        merge_axis(m, s_, ((r_up + 0.34) * c, (r_up + 0.34) * s, zs), (c, s, 0))
    return m


def rcp(seg=40):
    """Vertical single-suction reactor coolant pump with large motor. Origin: floor under the suction nozzle."""
    m = MB("rcp")
    z0 = 2.6                       # pump casing bottom elevation above floor
    # suction nozzle pointing down (pipe elbow arrives from below the casing)
    nozzle(m, (0, 0, z0 + 0.05), (0, 0, -1), 0.5, 0.55, 'steel', fl_r=0.72, nb=20)
    # casing: volute-like body
    lathe(m, 0, 0, 0, [(0.0, z0 + 0.0), (0.7, z0 + 0.02), (1.25, z0 + 0.25), (1.45, z0 + 0.7), (1.45, z0 + 1.5), (1.25, z0 + 1.9), (0.9, z0 + 2.0)], seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(0.9, z0 + 2.0), (0.9, z0 + 2.35)], seg, 'steel')
    # main flange + bolts
    cyl(m, 0, 0, z0 + 2.35, 1.0, 0.18, seg, 'steel', cap_top=True)
    bolts(m, 0, 0, z0 + 2.3, 0.88, 28, 0.032, 0.3, 'steel_dark')
    # thermal barrier / seal housing
    lathe(m, 0, 0, 0, [(0.55, z0 + 2.53), (0.55, z0 + 3.6), (0.7, z0 + 3.7), (0.7, z0 + 4.2)], seg, 'steel')
    for k in range(3):
        ar = k * 2 * math.pi / 3
        box(m, 0.62 * math.cos(ar), 0.62 * math.sin(ar), z0 + 3.0, 0.22, 0.4, 0.5, 'steel_dark', rot=ar)
    # motor lower bracket + stator housing (painted) + upper bracket + flywheel
    lathe(m, 0, 0, 0, [(0.7, z0 + 4.2), (1.2, z0 + 4.3), (1.2, z0 + 4.6)], seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(1.1, z0 + 4.6), (1.1, z0 + 8.2)], seg, 'steel_paint_blue')
    for k in range(8):                  # cooling ribs
        z = z0 + 4.9 + k * 0.42
        cyl(m, 0, 0, z, 1.14, 0.05, seg, 'steel_paint_blue', cap_top=False)
    lathe(m, 0, 0, 0, [(1.1, z0 + 8.2), (1.2, z0 + 8.3), (1.2, z0 + 8.55), (0.95, z0 + 8.7)], seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(0.95, z0 + 8.7), (0.95, z0 + 9.5), (0.8, z0 + 9.7), (0.0, z0 + 9.7)], seg, 'steel_paint_blue')
    # air coolers on two sides
    for sgn in (-1, 1):
        box(m, sgn * 1.55, 0, z0 + 5.2, 0.55, 1.5, 2.4, 'steel_paint_blue')
        box(m, sgn * 1.55, 0, z0 + 7.7, 0.5, 1.2, 0.35, 'steel_dark')
        for k in range(5):
            box(m, sgn * 1.58, -0.55 + k * 0.28, z0 + 5.3, 0.45, 0.04, 2.2, 'steel_dark')
    # lift lugs and vibration probes
    for k in range(3):
        ar = k * 2 * math.pi / 3 + 0.3
        box(m, 0.85 * math.cos(ar), 0.85 * math.sin(ar), z0 + 9.55, 0.3, 0.05, 0.35, 'steel_dark', rot=ar)
    box(m, 0.0, 1.0, z0 + 9.0, 0.3, 0.25, 0.3, 'steel')
    # discharge nozzles (two, at 90 / 270 deg), horizontal flanges
    for sgn in (-1, 1):
        nozzle(m, (0.0, sgn * 1.35, z0 + 1.0), (0, sgn, 0), 0.48, 0.55, 'steel', fl_r=0.7, nb=20)
    # support legs (3) with base plates
    for k in range(3):
        ar = k * 2 * math.pi / 3 + math.pi / 6
        strut(m, (1.0 * math.cos(ar), 1.0 * math.sin(ar), z0 + 0.4), (1.9 * math.cos(ar), 1.9 * math.sin(ar), 0.0), 0.3, 'steel_dark')
        box(m, 1.95 * math.cos(ar), 1.95 * math.sin(ar), 0.0, 0.7, 0.7, 0.1, 'steel')
    return m


def pressurizer(seg=48):
    m = MB("prz")
    r = 1.35
    zb = 4.5
    # skirt
    lathe(m, 0, 0, 0, [(r + 0.02, 0.0), (r + 0.02, zb)], seg, 'steel_dark')
    cyl(m, 0, 0, 0, r + 0.2, 0.14, seg, 'steel', cap_top=True)
    bolts(m, 0, 0, 0.1, r + 0.1, 24, 0.035, 0.2, 'steel_dark')
    # lower head + lagged shell + upper head
    lathe(m, 0, 0, 0, [(0.05, zb - 0.55)] + [(r * math.sin(t) if False else r * math.cos(t), zb - 0.55 * math.sin(t) * 0 + (-0.55 * math.sin(t)) + 0.0) for t in []], seg, 'steel_dark') if False else None
    hp = [(0.0, zb - 0.7)] + [(r * math.sin(t), zb - 0.7 + 0.7 * (1 - math.cos(t))) for t in [k * (math.pi / 2) / 8 for k in range(1, 9)]]
    lathe(m, 0, 0, 0, hp, seg, 'steel_dark')
    lathe(m, 0, 0, 0, [(r + 0.12, zb), (r + 0.12, zb + 12.0)], seg, 'steel_insulation')
    bands(m, 0, 0, zb, zb + 12.0, r + 0.12, 1.1, 'steel')
    tp = [(r + 0.12, zb + 12.0)] + [((r + 0.12) * math.cos(t), zb + 12.0 + 0.85 * math.sin(t)) for t in [k * (math.pi / 2) / 10 for k in range(1, 11)]]
    lathe(m, 0, 0, 0, tp, seg, 'steel_insulation')
    zt = zb + 12.0 + 0.85
    # top: manway + spray nozzle + 3 safety/relief nozzles
    manway(m, (0.0, 0.0, zt - 0.02), (0, 0, 1), 0.36, 0.24)
    nozzle(m, (0.7, 0.2, zt - 0.2), (0, 0, 1), 0.2, 0.6, 'steel', fl_r=0.34, nb=12)
    for k in range(3):
        ar = k * 2 * math.pi / 3 + 0.5
        nozzle(m, (0.55 * math.cos(ar), 0.55 * math.sin(ar) - 0.2, zt - 0.25), (0, 0, 1), 0.18, 0.5, 'steel', fl_r=0.3, nb=12)
    # surge nozzle at the bottom
    nozzle(m, (0, 0, zb - 0.68), (0, 0, -1), 0.28, 0.5, 'steel', fl_r=0.45, nb=12)
    # heater bundle cable boxes and instrument nozzles
    for k in range(3):
        ar = math.radians(70 + 120 * k)
        manway(m, ((r + 0.1) * math.cos(ar), (r + 0.1) * math.sin(ar), zb + 3.0 + k * 3.0), (math.cos(ar), math.sin(ar), 0.0), 0.2, 0.18)
    return m


def accumulator(seg=40):
    m = MB("sit")
    r = 1.75
    lathe(m, 0, 0, 0, [(0.4, 0.0), (r * 0.6, 0.12), (r * 0.6, 0.25)], seg, 'steel_dark')
    # saddle skirt
    lathe(m, 0, 0, 0, [(r * 0.82, 0.0), (r * 0.82, 1.2)], seg, 'steel_dark')
    cyl(m, 0, 0, 0, r * 0.95, 0.12, seg, 'steel', cap_top=True)
    hp = [(0.0, 0.8)] + [(r * math.sin(t), 0.8 + 0.9 * (1 - math.cos(t))) for t in [k * (math.pi / 2) / 8 for k in range(1, 9)]]
    lathe(m, 0, 0, 0, hp, seg, 'steel_paint_green')
    lathe(m, 0, 0, 0, [(r, 1.7), (r, 9.0)], seg, 'steel_paint_green')
    tp = [(r, 9.0)] + [(r * math.cos(t), 9.0 + 0.9 * math.sin(t)) for t in [k * (math.pi / 2) / 8 for k in range(1, 9)]]
    lathe(m, 0, 0, 0, tp, seg, 'steel_paint_green')
    manway(m, (0, 0, 9.88), (0, 0, 1), 0.3, 0.2)
    nozzle(m, (0.0, 0, 0.8), (0, 0, -1), 0.2, 0.3, 'steel', fl_r=0.34, nb=12)
    nozzle(m, (r - 0.05, 0.0, 7.5), (1, 0, 0), 0.18, 0.45, 'steel', fl_r=0.3, nb=12)
    for k in range(4):
        ar = math.radians(45 + 90 * k)
        manway(m, (r * math.cos(ar), r * math.sin(ar), 4.0 + 1.6 * (k % 2)), (math.cos(ar), math.sin(ar), 0), 0.07, 0.08)
    return m


def gate_valve(r=0.22, actuator=True):
    """Motor-operated gate valve on a horizontal run along +X; origin at the pipe axis centre."""
    m = MB("valve")
    body = MB("b")
    # body (X axis): build vertically then rotate
    cyl(body, 0, 0, -r * 2.0, r * 1.5, r * 4.0, 20, 'paint_red', cap_top=True, cap_bot=True)
    merge_axis(m, body, (0, 0, 0), (1, 0, 0))
    bonnet = MB("bo")
    cyl(bonnet, 0, 0, 0, r * 1.1, r * 2.4, 20, 'paint_red', cap_top=True)
    cyl(bonnet, 0, 0, r * 2.4, r * 0.5, r * 3.2, 14, 'steel', cap_top=True)       # yoke
    cyl(bonnet, 0, 0, r * 5.6, r * 1.6, r * 2.2, 20, 'steel_paint_blue', cap_top=True)  # actuator gearbox
    cyl(bonnet, r * 2.0, 0, r * 5.9, r * 0.9, r * 1.4, 16, 'steel_paint_blue', cap_top=True)
    cyl(bonnet, 0, 0, r * 7.8, r * 0.25, r * 1.0, 8, 'steel')
    m.merge(bonnet, 0, 0, r * 1.0)
    # handwheel
    hw = MB("hw")
    tube(hw, [(r * 0.9 * math.cos(a), r * 0.9 * math.sin(a), 0) for a in [i * math.pi / 8 for i in range(17)]], r * 0.08, 8, 'steel_dark', caps=False)
    m.merge(hw, 0, 0, r * 9.0)
    for k in range(2):
        flange(m, r, r * 1.6, r * 0.24, 8, z=0) if False else None
    return m


def hanger_bracket(w=0.3, h=2.5):
    """Vertical rod hanger with clevis (for overhead piping)."""
    m = MB("hang")
    cyl(m, 0, 0, 0, 0.018, h, 8, 'steel', cap_top=True)
    box(m, 0, 0, h, 0.14, 0.14, 0.05, 'steel_dark')
    return m


def snubber_pair(length=1.2):
    m = MB("snub")
    cyl(m, 0, 0, 0, 0.06, length * 0.6, 12, 'steel_dark', cap_top=True)
    cyl(m, 0, 0, length * 0.6, 0.03, length * 0.4, 8, 'steel')
    box(m, 0, 0, -0.04, 0.2, 0.2, 0.04, 'steel')
    return m


def rpv_head_assembly(seg=56):
    """Realistic PWR Reactor Pressure Vessel closure head + Integrated Head Package (IHP):
    Heavy bolted steel vessel flange (48 tensioned studs + nuts), hemispherical dome,
    visible circular array of stainless CRDM control-rod drive housings (matching reference cutaways),
    open-frame yellow/steel IHP lifting tripod & seismic tie-back ring, and cable bridge.
    z=0 at the vessel flange."""
    m = MB("rpv")
    r = 2.65
    # Heavy forged lower vessel flange + upper closure head flange + 48 large tensioned closure studs
    cyl(m, 0, 0, -0.55, r + 0.58, 0.55, seg, 'steel_dark', cap_top=True)
    cyl(m, 0, 0,  0.00, r + 0.54, 0.62, seg, 'steel', cap_top=True)
    cyl(m, 0, 0,  0.62, r + 0.38, 0.14, seg, 'steel_galv', cap_top=True)
    bolts(m, 0, 0, 0.58, r + 0.34, 48, 0.068, 0.42, 'steel_dark')
    # Closure head hemispherical dome (machined stainless / insulated silver shell)
    hp = [(r + 0.12, 0.68)] + [((r + 0.12) * math.cos(t), 0.68 + 1.55 * math.sin(t))
                                for t in [k * (math.pi / 2) / 14 for k in range(1, 15)]]
    lathe(m, 0, 0, 0, hp, seg, 'steel_insulation')
    # Visible array of 37 Control Rod Drive Mechanism (CRDM) housings rising out of the head!
    # Center + 2 concentric rings of stainless magnetic-jack housings + top coil stacks
    crdm_pts = [(0.0, 0.0)]
    for ring_r, cnt in ((0.62, 6), (1.18, 12), (1.68, 18)):
        for k in range(cnt):
            a = 2.0 * math.pi * k / cnt
            crdm_pts.append((ring_r * math.cos(a), ring_r * math.sin(a)))
    for (cx_, cy_) in crdm_pts:
        rr_ = math.hypot(cx_, cy_)
        # Dome surface height at radius rr_
        zd = 0.68 + 1.55 * math.sqrt(max(0.05, 1.0 - (rr_ / (r + 0.12)) ** 2)) - 0.12
        # Stainless pressure housing tube
        cyl(m, cx_, cy_, zd, 0.075, 4.45 - (zd - 1.6) * 0.4, 10, 'steel_galv', cap_top=True)
        # Magnetic jack coil stack jacket (distinctive orange-amber / dark steel banded coils!)
        cyl(m, cx_, cy_, zd + 1.35, 0.105, 1.55, 10, 'steel_paint_blue', cap_top=True)
        cyl(m, cx_, cy_, zd + 3.05, 0.095, 0.25, 10, 'paint_yellow', cap_top=True)
    # Open-frame Integrated Head Package (IHP) seismic support ring & cooling shroud posts (lets you SEE the CRDMs!)
    sh = MB("sh")
    # Lower octagonal cooling plenum ring + upper seismic tie-plate ring
    for zr in (0.45, 2.55, 4.35):
        pts_r = [(2.10 * math.cos(2 * math.pi * k / 24), 2.10 * math.sin(2 * math.pi * k / 24), zr) for k in range(25)]
        tube(sh, pts_r, 0.10, 8, 'paint_yellow' if zr > 2.0 else 'steel_dark', caps=False)
    # 6 vertical I-column shroud legs + diagonal cross bracing
    for k in range(6):
        ar = 2.0 * math.pi * k / 6.0
        x0_, y0_ = 2.10 * math.cos(ar), 2.10 * math.sin(ar)
        box(sh, x0_, y0_, 0.30, 0.16, 0.16, 4.20, 'paint_yellow', rot=ar)
        # Top lifting tripod legs converging to central polar-crane clevis
        if k % 2 == 0:
            strut(sh, (x0_ * 0.85, y0_ * 0.85, 4.40), (0.0, 0.0, 6.85), 0.18, 'paint_yellow')
    # Central polar-crane lifting clevis & lug
    cyl(sh, 0, 0, 6.75, 0.34, 0.45, 14, 'steel_dark', cap_top=True)
    box(sh, 0, 0, 7.20, 0.14, 0.50, 0.55, 'paint_yellow')
    m.merge(sh, 0, 0, 1.35)
    # Instrument & CRDM power cable bundles exiting to head cable bridge
    for k in range(6):
        ar = math.radians(15 + 60 * k)
        pts = [(2.05 * math.cos(ar), 2.05 * math.sin(ar), 4.0),
               (2.95 * math.cos(ar), 2.95 * math.sin(ar), 3.6),
               (3.65 * math.cos(ar), 3.65 * math.sin(ar), 2.2)]
        tube(m, pts, 0.09, 8, 'cable', caps=True)
    return m


def reactor_cavity_vessel(seg=56):
    """Lower RPV (heavy forged nozzle belt, steel beltline shell, reflective insulation jacket, lower elliptical head
    with bottom-mounted instrumentation tubes). z=0 at flange elevation, extends downward into illuminated reactor pit."""
    m = MB("rpv_low")
    r = 2.48
    # Upper nozzle belt ring (machined steel)
    lathe(m, 0, 0, 0, [(r + 0.36, -0.55), (r + 0.36, -2.8)], seg, 'steel')
    # Lower core beltline cylinder (distinctive dark-steel / reflective insulated panels)
    lathe(m, 0, 0, 0, [(r + 0.28, -2.8), (r + 0.28, -8.8)], seg, 'steel_insulation')
    bands(m, 0, 0, -8.6, -2.8, r + 0.28, 1.2, 'steel_dark')
    # Lower hemispherical head
    hp = [(r + 0.28, -8.8)] + [((r + 0.28) * math.cos(t), -8.8 - 2.2 * math.sin(t))
                                for t in [k * (math.pi / 2) / 12 for k in range(1, 13)]]
    lathe(m, 0, 0, 0, hp, seg, 'steel_dark')
    # Vertical vessel support pads under nozzle belt
    for k in range(4):
        a = math.radians(45 + 90 * k)
        box(m, (r + 0.55) * math.cos(a), (r + 0.55) * math.sin(a), -3.2, 0.65, 0.65, 1.2, 'steel_dark', rot=a)
    return m
