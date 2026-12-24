"""High-detail modern passenger vehicles + separate hinged driver doors + alloy wheels.

Car frame (Blender): +x forward, +y left (becomes -y left / US driver side in UE FBX), +z up,
origin on the ground under the longitudinal center of the car.

Exports per (color, kind):
  - carb_<color>_<kind>      : drivable body shell (with recessed wheel wells, interior cabin,
                               front/rear sculpted fascias, and driver-door opening on +y)
  - cardoor_<color>_<kind>   : hinged left (driver) door pivoted at its front hinge (0,0,0)
  - wheel_<kind>             : sculpted tire + deep twin-spoke alloy rim + brake rotor & caliper
  - car_<color>_<kind>       : merged static/traffic car (body + closed driver door + 4 wheels)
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
        return float((2 * t3 - 3 * t2 + 1) * ys[i]
                     + (t3 - 2 * t2 + t) * h[i] * m[i]
                     + (-2 * t3 + 3 * t2) * ys[i + 1]
                     + (t3 - t2) * h[i] * m[i + 1])
    return f


KINDS = {
    'sedan': dict(
        L=4.82, W=1.88, R=0.34, tw=0.235, rear_ax=0.98, front_ax=3.86, track=1.60, mass=1500.0, cg=0.48, tumble=0.18,
        belt=[(0.0, 0.84), (0.10, 0.94), (0.48, 0.98), (1.15, 0.99), (2.20, 0.97), (3.30, 0.95),
              (3.95, 0.90), (4.48, 0.82), (4.72, 0.74), (4.82, 0.64)],
        hw=[(0.0, 0.76), (0.10, 0.88), (0.35, 0.93), (1.00, 0.94), (3.75, 0.94),
            (4.40, 0.92), (4.70, 0.86), (4.82, 0.74)],
        bot=[(0.0, 0.26), (0.22, 0.20), (0.50, 0.16), (4.15, 0.16), (4.58, 0.19), (4.82, 0.22)],
        cab=[(0.96, 0.98), (1.32, 1.20), (1.70, 1.37), (2.08, 1.42), (2.64, 1.42),
             (2.96, 1.37), (3.26, 1.18), (3.54, 0.95)],
        roof=(1.78, 2.88), wins=[(1.34, 2.34), (2.46, 3.38)],
        doors=(3.34, 2.40, 1.42), mir=3.18, spoiler=True, dual_exhaust=True),
    'hatch': dict(
        L=4.24, W=1.82, R=0.32, tw=0.215, rear_ax=0.72, front_ax=3.34, track=1.56, mass=1240.0, cg=0.47, tumble=0.17,
        belt=[(0.0, 0.84), (0.10, 0.94), (0.48, 0.97), (2.96, 0.95), (3.55, 0.89),
              (3.96, 0.82), (4.15, 0.73), (4.24, 0.63)],
        hw=[(0.0, 0.74), (0.10, 0.86), (0.35, 0.90), (0.95, 0.91), (3.38, 0.91),
            (3.90, 0.89), (4.13, 0.83), (4.24, 0.72)],
        bot=[(0.0, 0.26), (0.22, 0.19), (0.48, 0.15), (3.64, 0.15), (4.02, 0.18), (4.24, 0.21)],
        cab=[(0.16, 0.94), (0.32, 1.20), (0.64, 1.41), (1.12, 1.46), (2.18, 1.46),
             (2.56, 1.41), (2.86, 1.23), (3.16, 0.95)],
        roof=(0.86, 2.44), wins=[(0.66, 1.80), (1.92, 3.00)],
        doors=(2.84, 1.86, 0.94), mir=2.70, roof_spoiler=True, dual_exhaust=True),
    'suv': dict(
        L=4.90, W=1.96, R=0.38, tw=0.255, rear_ax=0.98, front_ax=3.86, track=1.68, mass=2050.0, cg=0.64, tumble=0.14,
        belt=[(0.0, 1.00), (0.10, 1.09), (0.48, 1.12), (3.45, 1.11), (4.12, 1.07),
              (4.56, 1.00), (4.80, 0.92), (4.90, 0.80)],
        hw=[(0.0, 0.82), (0.10, 0.93), (0.38, 0.97), (4.28, 0.98), (4.68, 0.93), (4.90, 0.82)],
        bot=[(0.0, 0.36), (0.26, 0.28), (0.56, 0.23), (4.14, 0.23), (4.60, 0.26), (4.90, 0.31)],
        cab=[(0.12, 1.08), (0.26, 1.48), (0.58, 1.74), (1.15, 1.78), (2.94, 1.78),
             (3.24, 1.70), (3.54, 1.44), (3.82, 1.11)],
        roof=(0.68, 3.00), wins=[(0.56, 1.44), (1.56, 2.38), (2.50, 3.64)],
        doors=(3.38, 2.46, 1.50), mir=3.24, roof_rails=True, roof_spoiler=True, dual_exhaust=True),
    'pickup': dict(
        L=5.82, W=2.04, R=0.41, tw=0.275, rear_ax=1.26, front_ax=4.82, track=1.74, mass=2400.0, cg=0.68, tumble=0.13,
        belt=[(0.0, 1.10), (0.08, 1.15), (0.40, 1.16), (2.40, 1.16), (3.90, 1.16),
              (4.50, 1.16), (5.16, 1.12), (5.58, 1.06), (5.74, 0.99), (5.82, 0.88)],
        hw=[(0.0, 0.90), (0.10, 0.98), (0.35, 1.01), (5.28, 1.02), (5.64, 0.97), (5.82, 0.88)],
        bot=[(0.0, 0.42), (0.28, 0.33), (0.58, 0.27), (5.08, 0.27), (5.54, 0.30), (5.82, 0.35)],
        cab=[(2.42, 1.16), (2.50, 1.56), (2.68, 1.88), (3.02, 1.95), (3.98, 1.95),
             (4.24, 1.88), (4.48, 1.54), (4.70, 1.16)],
        roof=(2.76, 4.06), wins=[(2.64, 3.44), (3.56, 4.52)],
        doors=(4.38, 3.50, 2.58), mir=4.22, bed=(0.12, 2.38, 0.88), dual_exhaust=True),
    'van': dict(
        L=5.32, W=2.02, R=0.35, tw=0.225, rear_ax=1.06, front_ax=4.36, track=1.72, mass=2200.0, cg=0.76, tumble=0.12,
        belt=[(0.0, 0.96), (0.10, 1.04), (0.45, 1.05), (4.42, 1.04), (4.86, 1.00),
              (5.16, 0.91), (5.32, 0.78)],
        hw=[(0.0, 0.88), (0.12, 0.96), (0.38, 1.00), (4.58, 1.00), (4.98, 0.95), (5.32, 0.84)],
        bot=[(0.0, 0.36), (0.28, 0.27), (0.56, 0.23), (4.82, 0.23), (5.32, 0.28)],
        cab=[(0.08, 1.04), (0.16, 1.56), (0.32, 2.02), (0.65, 2.12), (3.72, 2.12),
             (4.14, 2.00), (4.50, 1.56), (4.88, 1.04)],
        roof=(0.55, 4.02), wins=[(3.44, 4.38)],
        doors=(4.48, 3.38, 2.30), mir=4.30, dual_exhaust=False),
    'coupe': dict(
        L=4.58, W=1.94, R=0.35, tw=0.265, rear_ax=0.94, front_ax=3.66, track=1.66, mass=1420.0, cg=0.42, tumble=0.21,
        belt=[(0.0, 0.86), (0.10, 0.94), (0.55, 0.96), (1.30, 0.95), (2.40, 0.92), (3.25, 0.90),
              (3.88, 0.86), (4.30, 0.80), (4.50, 0.72), (4.58, 0.62)],
        hw=[(0.0, 0.78), (0.10, 0.91), (0.42, 0.97), (1.15, 0.97), (2.25, 0.94), (3.45, 0.96),
            (4.18, 0.93), (4.46, 0.86), (4.58, 0.74)],
        bot=[(0.0, 0.23), (0.22, 0.16), (0.52, 0.12), (3.98, 0.12), (4.36, 0.14), (4.58, 0.18)],
        cab=[(0.64, 0.95), (1.06, 1.15), (1.50, 1.28), (2.05, 1.32), (2.52, 1.30),
             (2.84, 1.21), (3.14, 1.05), (3.40, 0.90)],
        roof=(1.54, 2.66), wins=[(1.50, 2.96)],
        doors=(3.10, 1.72, 1.20), mir=2.96, gt_wing=True, quad_exhaust=True, full_taillight_bar=True),
    'muscle': dict(
        L=4.88, W=1.96, R=0.36, tw=0.270, rear_ax=1.04, front_ax=3.90, track=1.68, mass=1740.0, cg=0.46, tumble=0.19,
        belt=[(0.0, 0.94), (0.10, 1.01), (0.55, 1.02), (1.40, 1.01), (2.45, 0.98), (3.30, 0.99),
              (4.08, 0.98), (4.62, 0.94), (4.80, 0.88), (4.88, 0.76)],
        hw=[(0.0, 0.82), (0.10, 0.93), (0.42, 0.98), (1.20, 0.98), (3.72, 0.97),
            (4.48, 0.95), (4.76, 0.90), (4.88, 0.80)],
        bot=[(0.0, 0.27), (0.22, 0.20), (0.52, 0.15), (4.22, 0.15), (4.64, 0.18), (4.88, 0.22)],
        cab=[(0.76, 1.01), (1.18, 1.19), (1.62, 1.33), (2.12, 1.37), (2.66, 1.36),
             (2.96, 1.29), (3.24, 1.13), (3.48, 0.98)],
        roof=(1.68, 2.78), wins=[(1.58, 3.04)],
        doors=(3.18, 1.80, 1.25), mir=3.02, spoiler=True, hood_scoop=True, dual_exhaust=True, quad_round_lights=True),
    'police': dict(
        L=5.06, W=1.96, R=0.37, tw=0.255, rear_ax=1.04, front_ax=4.04, track=1.68, mass=1980.0, cg=0.50, tumble=0.17,
        belt=[(0.0, 0.94), (0.10, 1.02), (0.50, 1.03), (1.25, 1.03), (2.35, 1.01), (3.45, 1.00),
              (4.18, 0.98), (4.68, 0.93), (4.94, 0.86), (5.06, 0.75)],
        hw=[(0.0, 0.80), (0.10, 0.92), (0.40, 0.97), (1.05, 0.98), (3.92, 0.98),
            (4.58, 0.95), (4.90, 0.89), (5.06, 0.78)],
        bot=[(0.0, 0.29), (0.24, 0.22), (0.54, 0.17), (4.38, 0.17), (4.80, 0.20), (5.06, 0.24)],
        cab=[(0.98, 1.02), (1.36, 1.24), (1.76, 1.42), (2.18, 1.48), (2.78, 1.49),
             (3.16, 1.42), (3.46, 1.22), (3.76, 1.00)],
        roof=(1.88, 3.04), wins=[(1.56, 2.48), (2.60, 3.40)],
        doors=(3.52, 2.54, 1.50), mir=3.34, is_police=True, spoiler=True, dual_exhaust=True),
    'compact': dict(
        L=3.76, W=1.74, R=0.30, tw=0.205, rear_ax=0.66, front_ax=2.98, track=1.48, mass=1080.0, cg=0.46, tumble=0.16,
        belt=[(0.0, 0.86), (0.10, 0.95), (0.44, 0.97), (2.64, 0.96), (3.14, 0.92),
              (3.50, 0.86), (3.68, 0.79), (3.76, 0.68)],
        hw=[(0.0, 0.70), (0.10, 0.82), (0.36, 0.86), (0.85, 0.87), (2.98, 0.87),
            (3.44, 0.85), (3.66, 0.79), (3.76, 0.68)],
        bot=[(0.0, 0.25), (0.20, 0.19), (0.44, 0.14), (3.24, 0.14), (3.58, 0.17), (3.76, 0.20)],
        cab=[(0.30, 0.96), (0.42, 1.18), (0.64, 1.38), (1.02, 1.46), (1.92, 1.46),
             (2.30, 1.40), (2.58, 1.22), (2.86, 0.96)],
        roof=(0.92, 2.18), wins=[(0.72, 1.62), (1.72, 2.46)],
        doors=(2.56, 1.66, 0.82), mir=2.42, roof_spoiler=True, dual_exhaust=False),
    'cart': dict(
        L=2.86, W=1.34, R=0.24, tw=0.16, rear_ax=0.62, front_ax=2.26, track=1.14, mass=520.0, cg=0.40,
        belt=[(0.0, 0.68), (2.86, 0.68)],
        hw=[(0.0, 0.65), (2.86, 0.65)],
        bot=[(0.0, 0.24), (2.86, 0.24)],
        cab=[(0.9, 0.68), (2.1, 1.82)],
        roof=(0.95, 2.15), wins=[],
        doors=(2.05, 1.15, 0.90), mir=2.05, is_cart=True),
}


def _sm(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def _orient(pts, ref):
    a, b, c = pts[0], pts[1], pts[2]
    n = cross(sub(b, a), sub(c, a))
    cen = (sum(p[0] for p in pts) / len(pts),
           sum(p[1] for p in pts) / len(pts),
           sum(p[2] for p in pts) / len(pts))
    if dot(n, sub(cen, ref)) < 0:
        return pts[::-1]
    return pts


def _facing(pts, want):
    a, b, c = pts[0], pts[1], pts[2]
    n = cross(sub(b, a), sub(c, a))
    return pts if dot(n, want) >= 0 else pts[::-1]


def door_hinge(kind):
    """Return (hinge_x, hinge_y, door_rear_x, door_front_x) in car local metres (+y = left/driver in Blender)."""
    K = KINDS[kind]
    L = K['L']
    fhw = pchip(K['hw'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    hx = s_front - L / 2.0
    hy = fhw(s_front) * 0.965
    return hx, hy, s_mid - L / 2.0, s_front - L / 2.0


def _add_wheel_wells(mb, K):
    """Add dark recessed inner wheel-well tubs and sculpted fender-arch flare lips on all 4 corners."""
    L, R = K['L'], K['R']
    fhw = pchip(K['hw'])
    fbot = pchip(K['bot'])
    Ra = R + 0.085
    depth = 0.34
    n_arc = 16
    for ax in (K['rear_ax'], K['front_ax']):
        cx = ax - L / 2.0
        hw = fhw(ax)
        bot = fbot(ax) + 0.01
        for side in (1, -1):
            y_out = side * (hw * 0.99)
            y_in = side * (hw - depth)
            # Inner semicircular tub ceiling + back wall
            pts_out, pts_in = [], []
            for k in range(n_arc + 1):
                ang = math.pi * (1.0 - k / n_arc)  # pi (rear) -> 0 (front)
                px = cx + Ra * math.cos(ang)
                pz = max(bot, R + Ra * math.sin(ang))
                pts_out.append((px, y_out, pz))
                pts_in.append((px, y_in, pz))
            for k in range(n_arc):
                q = [pts_out[k], pts_out[k + 1], pts_in[k + 1], pts_in[k]]
                mb.face(_orient(q, (cx, side * (hw - 0.12), R - 0.35)), 'paint_black', smooth=True)
            # Back wall closing inner tub so you never see through the car behind the wheel
            center_in = (cx, y_in, R * 0.75)
            for k in range(n_arc):
                tri = [pts_in[k], pts_in[k + 1], center_in]
                mb.face(_facing(tri, (0.0, side, 0.0)), 'paint_black', smooth=False)
            # Flared wheel-arch outer lip trim
            lip_out = side * (hw * 1.022)
            for k in range(n_arc):
                ang0 = math.pi * (1.0 - k / n_arc)
                ang1 = math.pi * (1.0 - (k + 1) / n_arc)
                p0 = (cx + Ra * math.cos(ang0), y_out, max(bot, R + Ra * math.sin(ang0)))
                p1 = (cx + Ra * math.cos(ang1), y_out, max(bot, R + Ra * math.sin(ang1)))
                q0 = (cx + (Ra + 0.045) * math.cos(ang0), lip_out, max(bot, R + (Ra + 0.045) * math.sin(ang0)))
                q1 = (cx + (Ra + 0.045) * math.cos(ang1), lip_out, max(bot, R + (Ra + 0.045) * math.sin(ang1)))
                mb.face(_facing([p0, p1, q1, q0], (0.0, side, 0.25)), 'paint_black', smooth=True)


# =============================================================================================
# Studio-Grade Photorealistic Automotive Interior Geometry Helpers
# =============================================================================================

def _loft(mb, rings, mat, smooth=True, uv_scale=1.0, closed_v=False, flip=False):
    """Smooth-shaded lofted surface across a list of equal-length 3D point rings with physical arc-length UVs."""
    nr = len(rings)
    if nr < 2:
        return
    np_ = len(rings[0])
    # Accumulate physical distance along U (ring index) and V (point index) for zero UV distortion!
    u_dist = [0.0] * nr
    for i in range(1, nr):
        d = 0.0
        for j in range(np_):
            a, b = rings[i - 1][j], rings[i][j]
            d += math.sqrt((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2 + (b[2] - a[2]) ** 2)
        u_dist[i] = u_dist[i - 1] + (d / max(1, np_)) * uv_scale

    v_dist = [0.0] * (np_ + (1 if closed_v else 0))
    mid_r = rings[nr // 2]
    for j in range(1, len(v_dist)):
        a, b = mid_r[j - 1], mid_r[j % np_]
        v_dist[j] = v_dist[j - 1] + math.sqrt((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2 + (b[2] - a[2]) ** 2) * uv_scale

    seg_v = np_ if closed_v else (np_ - 1)
    for i in range(nr - 1):
        r0, r1 = rings[i], rings[i + 1]
        u0, u1 = u_dist[i], u_dist[i + 1]
        for j in range(seg_v):
            jn = (j + 1) % np_
            v0, v1 = v_dist[j], v_dist[j + 1]
            pts = [r0[j], r1[j], r1[jn], r0[jn]]
            uvs = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            if flip:
                pts = pts[::-1]
                uvs = uvs[::-1]
            mb.face(pts, mat, smooth=smooth, uvs=uvs)


def _uv_quad(mb, pBL, pBR, pTR, pTL, mat, smooth=False):
    """Exact 0..1 planar-UV display quad (pBL=driver bottom-left -> u=0,v=0; pTR=top-right -> u=1,v=1).
    Accounts for UE FBX V-flip (v_ue = 1 - v_blender) so PIL/System.Drawing PNG top=v_blender=1 renders upright!"""
    mb.face([pBL, pBR, pTR, pTL], mat, smooth=smooth, uvs=[(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)])


def _cyl_x(mb, x0, cy, cz, r0, len_x, seg, mat, r1=None, cap_neg=True, cap_pos=False, smooth=True, uvs=1.0):
    """Cylinder aligned along X axis from x0 (rear/-X toward driver) to x0 + len_x (front/+X)."""
    r1 = r0 if r1 is None else r1
    x1 = x0 + len_x
    ring0, ring1 = [], []
    for k in range(seg + 1):
        a = 2.0 * math.pi * k / seg
        ca, sa = math.cos(a), math.sin(a)
        ring0.append((x0, cy + r0 * ca, cz + r0 * sa))
        ring1.append((x1, cy + r1 * ca, cz + r1 * sa))
    for k in range(seg):
        u0 = r0 * 2.0 * math.pi * k / seg * uvs
        u1 = r0 * 2.0 * math.pi * (k + 1) / seg * uvs
        q = [ring0[k], ring0[k + 1], ring1[k + 1], ring1[k]]
        # Ensure outward radial normal
        a_mid = 2.0 * math.pi * (k + 0.5) / seg
        want = (0.0, math.cos(a_mid), math.sin(a_mid))
        q = _facing(q, want)
        mb.face(q, mat, smooth=smooth, uvs=[(u0, 0.0), (u1, 0.0), (u1, abs(len_x) * uvs), (u0, abs(len_x) * uvs)])
    if cap_neg and r0 > 0.002:
        pts = _facing(ring0[:-1], (-1.0, 0.0, 0.0))
        mb.face(pts, mat, smooth=False, uvscale=uvs)
    if cap_pos and r1 > 0.002:
        pts = _facing(ring1[:-1], (1.0, 0.0, 0.0))
        mb.face(pts, mat, smooth=False, uvscale=uvs)


def _bezel_ring_x(mb, x_back, cy, cz, r_in, r_out, depth, seg, mat):
    """3D beveled circular automotive gauge/speaker bezel facing -X (toward driver), protruding from x_back to x_back-depth."""
    x_front = x_back - depth
    r_mid_in = r_in + (r_out - r_in) * 0.28
    r_mid_out = r_out - (r_out - r_in) * 0.22
    prof = [
        (x_back, r_in),
        (x_front + depth * 0.25, r_in),
        (x_front, r_mid_in),
        (x_front, r_mid_out),
        (x_front + depth * 0.30, r_out),
        (x_back, r_out),
    ]
    rings = []
    for (px, pr) in prof:
        ring = []
        for k in range(seg):
            a = 2.0 * math.pi * k / seg
            ring.append((px, cy + pr * math.cos(a), cz + pr * math.sin(a)))
        rings.append(ring)
    _loft(mb, rings, mat, smooth=True, uv_scale=4.0, closed_v=True, flip=False)


def _rbox(mb, cx, cy, cz, sx, sy, sz, mat, bevel=0.012, seg_b=2, smooth=True):
    """Soft-beveled rounded automotive panel/pad (eliminates harsh sharp box edges!) centered at (cx,cy,cz)."""
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    b = min(bevel, hx * 0.42, hy * 0.42, hz * 0.42)
    if b < 0.003:
        box(mb, cx, cy, cz - hz, sx, sy, sz, mat)
        return
    # Loft along X with rounded YZ profile (3 rings on front bevel, body, 3 rings on rear bevel)
    xs = [
        (cx - hx, 0.0),
        (cx - hx + b * 0.35, 0.65),
        (cx - hx + b, 1.0),
        (cx + hx - b, 1.0),
        (cx + hx - b * 0.35, 0.65),
        (cx + hx, 0.0),
    ]
    # Rounded rectangle loop in YZ (16 pts)
    def yz_loop(shrink):
        ry = max(0.003, hy - b * (1.0 - shrink))
        rz = max(0.003, hz - b * (1.0 - shrink))
        rb = max(0.002, b * shrink)
        pts = []
        corners = [
            (ry - rb, rz - rb, 0.0, math.pi * 0.5),
            (-(ry - rb), rz - rb, math.pi * 0.5, math.pi),
            (-(ry - rb), -(rz - rb), math.pi, math.pi * 1.5),
            (ry - rb, -(rz - rb), math.pi * 1.5, math.pi * 2.0),
        ]
        for (oy, oz, a0, a1) in corners:
            for k in range(seg_b + 1):
                a = a0 + (a1 - a0) * k / seg_b
                pts.append((cy + oy + rb * math.cos(a), cz + oz + rb * math.sin(a)))
        return pts

    rings = []
    for (px, sh) in xs:
        rings.append([(px, py, pz) for (py, pz) in yz_loop(sh)])
    _loft(mb, rings, mat, smooth=smooth, uv_scale=1.0, closed_v=True, flip=False)
    # Front (-X) & Back (+X) caps
    mb.face(_facing(rings[0], (-1.0, 0.0, 0.0)), mat, smooth=False)
    mb.face(_facing(rings[-1], (1.0, 0.0, 0.0)), mat, smooth=False)


def _oval_pillar(mb, p0, p1, rx, ry, mat, seg=20):
    """Smooth 20-segment contoured oval automotive A/B/C pillar from p0 to p1 (zero octagonal faceting!)."""
    x0, y0, z0 = p0
    x1, y1, z1 = p1
    dx, dy, dz = x1 - x0, y1 - y0, z1 - z0
    ln = math.sqrt(dx * dx + dy * dy + dz * dz) or 1.0
    tx, ty, tz = dx / ln, dy / ln, dz / ln
    # Build local orthonormal frame (u mostly along X/fore-aft, v mostly along Y/inboard-outboard)
    ax, ay, az = (0.0, 1.0, 0.0) if abs(ty) < 0.85 else (1.0, 0.0, 0.0)
    # u = normalize(t x a)
    ux = ty * az - tz * ay
    uy = tz * ax - tx * az
    uz = tx * ay - ty * ax
    ul = math.sqrt(ux * ux + uy * uy + uz * uz) or 1.0
    ux, uy, uz = ux / ul, uy / ul, uz / ul
    # v = t x u
    vx = ty * uz - tz * uy
    vy = tz * ux - tx * uz
    vz = tx * uy - ty * ux
    rings = []
    for t in (0.0, 0.33, 0.67, 1.0):
        cx, cy, cz = x0 + dx * t, y0 + dy * t, z0 + dz * t
        ring = []
        for k in range(seg):
            a = 2.0 * math.pi * k / seg
            ca, sa = math.cos(a) * rx, math.sin(a) * ry
            ring.append((cx + ux * ca + vx * sa, cy + uy * ca + vy * sa, cz + uz * ca + vz * sa))
        rings.append(ring)
    _loft(mb, rings, mat, smooth=True, uv_scale=2.0, closed_v=True, flip=False)


def _driver_y(kind):
    return {'cart': 0.30, 'hatch': 0.37, 'sedan': 0.38, 'suv': 0.39, 'pickup': 0.40, 'van': 0.41}.get(kind, 0.38)


def steer_pos(kind):
    """Return (x, y, z) of the steering wheel hub in car local metres (+y = left/driver in Blender)."""
    K = KINDS[kind]
    if K.get('is_cart'):
        return (0.44, 0.30, 1.04)
    L = K['L']
    fbelt = pchip(K['belt'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    x_dash = s_front - L / 2.0 + 0.08
    z_belt = fbelt(s_mid)
    return (x_dash - 0.31, _driver_y(kind), z_belt - 0.055)


def gauge_pos(kind):
    """Return (x_face, y_center, z_center, width, height) of the recessed instrument cluster plane in car local metres."""
    K = KINDS[kind]
    L = K['L']
    fbelt = pchip(K['belt'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    x_dash = s_front - L / 2.0 + 0.08
    z_belt = fbelt(s_mid)
    # Recessed deeply inside the hollow curved dashboard binnacle arch, cleanly visible through upper steering wheel!
    return (x_dash - 0.084, _driver_y(kind), z_belt + 0.008, 0.360, 0.135)


def driver_eye_pos(kind):
    """Return (x, y, z) of the 1st-person driver eye point in car local metres (+y = left/driver in Blender)."""
    K = KINDS[kind]
    if K.get('is_cart'):
        return (-0.12, 0.30, 1.46)
    L = K['L']
    fbelt, fcab = pchip(K['belt']), pchip(K['cab'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    x_dash = s_front - L / 2.0 + 0.08
    z_roof = fcab(0.5 * (s_front + s_mid))
    z_belt = fbelt(s_mid)
    # Authentic ergonomic driver eye distance (~61 cm behind steering wheel hub) framing full wheel, gauges, screen & mirrors!
    return (x_dash - 0.92, _driver_y(kind), z_belt + (z_roof - z_belt) * 0.61)


def gauge_needle():
    """Separate illuminated 3D automotive instrument needle pivoted at (0,0,0), pointing straight UP (+Z, 12 o'clock).
    Faces -X (toward driver). C++ rotates Roll around local X from -130 deg (0) to +130 deg (max)!"""
    mb = MB('gauge_needle')
    # Machined dark-anodized central hub cap + fine satin chrome outer ring
    _cyl_x(mb, -0.004, 0.0, 0.0, 0.0085, 0.005, 16, 'car_carbon', r1=0.0095, cap_neg=True, cap_pos=False)
    _bezel_ring_x(mb, -0.001, 0.0, 0.0, 0.0070, 0.0092, 0.0032, 16, 'car_chrome')

    # Tapered 3D illuminated Porsche/Audi red-orange acrylic needle blade (+Z pointer + short counterbalance tail)
    x_f, x_b = -0.0055, -0.0015
    w_base, w_tip, z_tip, z_tail = 0.0026, 0.0009, 0.052, -0.013
    # Front face (-X)
    mb.face([(x_f, w_base, z_tail), (x_f, -w_base, z_tail), (x_f, -w_tip, z_tip), (x_f, w_tip, z_tip)],
            'car_needle_glow', smooth=False)
    # Tapered left/right bevel sides
    mb.face([(x_b, w_base, z_tail), (x_f, w_base, z_tail), (x_f, w_tip, z_tip), (x_b, w_tip, z_tip)],
            'car_needle_glow', smooth=False)
    mb.face([(x_f, -w_base, z_tail), (x_b, -w_base, z_tail), (x_b, -w_tip, z_tip), (x_f, -w_tip, z_tip)],
            'car_needle_glow', smooth=False)
    mb.face([(x_f, -w_tip, z_tip), (x_b, -w_tip, z_tip), (x_b, w_tip, z_tip), (x_f, w_tip, z_tip)],
            'car_needle_glow', smooth=False)
    return mb


def steerwheel(kind):
    """Studio-grade sculpted 3-spoke sport-touring steering wheel pivoted at hub (0,0,0):
    - 36-segment thick contoured oval-section leather rim with slight flat-bottom sport profile
    - Perforated leather 9 & 3 o'clock grip zones with ergonomic contoured thumb swells
    - Contrast inner rim French-stitch bead + top 12-o'clock centering stripe
    - Smooth sculpted rounded-trapezoid stitched leather airbag boss + satin-chrome emblem ring
    - Tapered satin brushed-aluminum 3-spoke Y-frame (split twin lower spoke!)
    - Backlit multi-function audio & cruise control switch pods + knurled thumb rollers
    - Brushed-aluminum rear shift paddles (- left / + right)!"""
    K = KINDS[kind]
    is_cart = bool(K.get('is_cart'))
    r = 0.152 if is_cart else 0.168
    mb = MB('steerwheel_' + kind)

    # 1) Sculpted 36-segment ergonomic leather rim (slight sport flat-bottom at -Z, ergonomic oval section!)
    n_sw = 36
    n_sec = 12
    rim_rings_smooth = []
    rim_rings_perf_l = []
    rim_rings_perf_r = []

    def rim_center(a):
        cy = math.cos(a) * r
        cz = math.sin(a) * r
        # Subtle modern sport flat-bottom contour near 6 o'clock (sin(a) < -0.78)
        if (not is_cart) and cz < -r * 0.84:
            cz = -r * 0.84 + (cz + r * 0.84) * 0.28
        return cy, cz

    rim_rings = []
    for k in range(n_sw + 1):
        a = 2.0 * math.pi * k / n_sw
        cy, cz = rim_center(a)
        # Radial outward unit vector in YZ
        ry, rz = math.cos(a), math.sin(a)
        # Ergonomic thumb swell near 10 & 2 o'clock (a ~ 22 deg and 158 deg)
        swell = 0.0
        for a_sw in (math.radians(18.0), math.radians(162.0)):
            da = math.atan2(math.sin(a - a_sw), math.cos(a - a_sw))
            swell = max(swell, math.exp(-((da / 0.22) ** 2)))
        rx_rad = (0.0165 if is_cart else 0.0185) + 0.0035 * swell
        rr_rad = (0.0155 if is_cart else 0.0168) + 0.0045 * swell
        ring = []
        for j in range(n_sec):
            b = 2.0 * math.pi * j / n_sec
            # Oval grip cross-section slightly thicker in X (fore-aft) + subtle inner thumb ridge
            px = math.cos(b) * rx_rad
            pr = math.sin(b) * rr_rad - 0.004 * swell * max(0.0, -math.sin(b))
            ring.append((px, cy + ry * pr, cz + rz * pr))
        rim_rings.append((a, ring))

    # Emit smooth-shaded rim segments: perforated leather on 9 & 3 grips, smooth Nappa top/bottom, red 12-o'clock band!
    for k in range(n_sw):
        a0, r0 = rim_rings[k]
        a1, r1 = rim_rings[k + 1]
        am = 0.5 * (a0 + a1)
        deg = (math.degrees(am) % 360.0)
        if abs(deg - 90.0) < 4.5:
            mat = 'paint_yellow' if is_cart else 'paint_red'
        elif (not is_cart) and (deg < 38.0 or deg > 322.0 or (142.0 < deg < 218.0)):
            mat = 'car_leather_perf'
        else:
            mat = 'car_leather'
        _loft(mb, [r0, r1], mat, smooth=True, uv_scale=4.5, closed_v=True, flip=False)

    # Subtle flush French-stitching micro-bead around inner circumference of the rim
    if not is_cart:
        st_pts = []
        for k in range(n_sw + 1):
            a = 2.0 * math.pi * k / n_sw
            cy, cz = rim_center(a)
            st_pts.append((0.002, cy * 0.902, cz * 0.902))
        tube(mb, st_pts, 0.0014, 6, 'car_stitch', caps=False, smooth=True)

    # 2) Sleek Sculpted OEM Flat-Crowned Leather Airbag Pad (modern Audi/BMW chamfered trapezoid, NOT a round ball!)
    boss_rings = []
    b_prof = [
        (0.022, 0.048, 0.042),
        (0.006, 0.062, 0.054),
        (-0.012, 0.064, 0.055),
        (-0.020, 0.060, 0.051),
        (-0.025, 0.050, 0.043),
        (-0.027, 0.032, 0.027),
    ]
    n_boss = 28
    for (px, ry, rz) in b_prof:
        ring = []
        for k in range(n_boss):
            a = 2.0 * math.pi * k / n_boss
            # Sculpted rounded-trapezoid airbag silhouette (broad upper shoulder, softly tapered lower chin)
            sy = math.cos(a)
            sz = math.sin(a)
            taper = 1.0 + 0.10 * sz
            ring.append((px, sy * ry * taper, sz * rz))
        boss_rings.append(ring)
    _loft(mb, boss_rings, 'car_leather', smooth=True, uv_scale=4.0, closed_v=True)
    mb.face(_facing(boss_rings[-1], (-1.0, 0.0, 0.0)), 'car_leather', smooth=True)

    # Raised satin-chrome emblem ring + gloss piano-black center badge + refined chrome crossbar!
    _bezel_ring_x(mb, -0.026, 0.0, 0.003, 0.016, 0.0205, 0.0040, 28, 'car_chrome')
    _cyl_x(mb, -0.0295, 0.0, 0.003, 0.016, 0.004, 28, 'car_piano_black', cap_neg=True)
    _rbox(mb, -0.0305, 0.0, 0.003, 0.0030, 0.020, 0.0040, 'car_chrome', bevel=0.0010)

    # 3) Sculpted Satin Brushed-Aluminum 3-Spoke Y-Frame + Split Lower Sport Spoke!
    for sy_sp in (-1.0, 1.0):
        # Tapered horizontal spoke from airbag boss to 9/3 o'clock rim
        sp_rings = []
        for t, (y_off, z_off, w_z, d_x) in enumerate([
            (0.052, -0.004, 0.026, 0.016),
            (0.095, -0.006, 0.022, 0.014),
            (r - 0.012, -0.004, 0.016, 0.012),
        ]):
            x_c = 0.002 + (0.006 if t == 0 else 0.0)
            sp_rings.append([
                (x_c - d_x, sy_sp * y_off, z_off + w_z),
                (x_c + d_x, sy_sp * y_off, z_off + w_z * 0.8),
                (x_c + d_x, sy_sp * y_off, z_off - w_z * 0.8),
                (x_c - d_x, sy_sp * y_off, z_off - w_z),
            ])
        _loft(mb, sp_rings, 'car_alu', smooth=True, uv_scale=4.0, closed_v=True, flip=(sy_sp < 0))

    # Split twin-strut 6-o'clock satin aluminum lower spoke (classic sport-luxury look!)
    for sy_lo in (-1.0, 1.0):
        strut(mb, (0.006, sy_lo * 0.024, -0.044), (0.002, sy_lo * 0.016, -(r * 0.82)), 0.010, 'car_alu')
    # Gloss piano-black bridge inset at 6 o'clock
    _rbox(mb, -0.002, 0.0, -(r * 0.62), 0.012, 0.032, 0.044, 'car_piano_black', bevel=0.004)

    if not is_cart:
        # 4) Sleek Piano-Black Multi-Function Button Pods (refined micro-LED pips + dark knurled thumb rollers!)
        for sy_b in (-1.0, 1.0):
            _rbox(mb, -0.010, sy_b * 0.095, -0.004, 0.014, 0.046, 0.032, 'car_piano_black', bevel=0.004)
            # Subtle hairline backlit switch icons
            for bz in (-0.008, 0.008):
                for by_o in (-0.012, 0.012):
                    box(mb, -0.018, sy_b * 0.095 + by_o, -0.004 + bz - 0.0015, 0.002, 0.0055, 0.0028, 'car_switch_glow')
            # Sleek dark knurled metallic thumb scroll wheel
            _cyl_x(mb, -0.019, sy_b * 0.095, -0.004, 0.0055, 0.009, 14, 'car_alu', cap_neg=True)

        # 5) Sleek Sculpted Tapered Sport Shift Paddles tucked discreetly behind 9 & 3 spokes!
        for sy_p in (-1.0, 1.0):
            _rbox(mb, 0.034, sy_p * 0.110, 0.022, 0.006, 0.022, 0.052, 'car_piano_black', bevel=0.003)
            _rbox(mb, 0.031, sy_p * 0.110, 0.040, 0.005, 0.018, 0.014, 'car_alu', bevel=0.002)

    return mb


def _add_door_card(mb, s0, s1, L, fbelt, fhw, fbot, fcab, side_sign, hx=0.0, hy=0.0, is_front=True):
    """Build a complete sculpted luxury automotive interior door card (used for BOTH hinged Driver Door
    AND static Passenger / Rear Doors inside the cabin!).
    side_sign = +1 for left (driver) door, -1 for right (passenger) door.
    When hx/hy are nonzero, coordinates are relative to hinge (for cardoor_L)."""
    sm_c = 0.5 * (s0 + s1)
    dlen = abs(s1 - s0)
    cx = (sm_c - L / 2.0) - hx
    hw_c = fhw(sm_c)
    zb = fbelt(sm_c)
    zf = fbot(sm_c) + 0.22
    # Inner face Y position (inward toward cabin centerline by ~9 cm from outer skin)
    y_skin = side_sign * (hw_c * 0.91) - hy
    inw = -side_sign  # unit direction pointing INTO the cabin!

    # 1) Smooth-shaded curved 3-tier door trim panel (upper soft-touch bolster -> perforated leather center -> lower hard pocket)
    ns = 8
    panel_rings = []
    for i in range(ns):
        s = s0 + (s1 - s0) * i / (ns - 1)
        px = (s - L / 2.0) - hx
        hw = fhw(s)
        belt = fbelt(s)
        bot = fbot(s) + 0.20
        yb = side_sign * (hw * 0.90) - hy
        # Curved cross-section from lower sill up to window beltline lip
        prof = [
            (yb + inw * 0.020, bot),
            (yb + inw * 0.032, bot + (belt - bot) * 0.28),
            (yb + inw * 0.048, bot + (belt - bot) * 0.56),
            (yb + inw * 0.035, bot + (belt - bot) * 0.80),
            (yb + inw * 0.056, belt - 0.035),
            (yb + inw * 0.010, belt + 0.010),
        ]
        panel_rings.append([(px, py, pz) for (py, pz) in prof])
    _loft(mb, panel_rings, 'car_dash_vinyl', smooth=True, uv_scale=1.0, flip=(side_sign < 0))

    # 2) Stitched Perforated-Leather Center Door Insert + Satin Brushed-Aluminum Trim Blade!
    ins_rings = []
    for i in range(6):
        t = 0.12 + 0.76 * i / 5.0
        s = s0 + (s1 - s0) * t
        px = (s - L / 2.0) - hx
        yb = side_sign * (fhw(s) * 0.90) - hy
        belt = fbelt(s)
        ins_rings.append([
            (px, yb + inw * 0.046, belt - 0.24),
            (px, yb + inw * 0.055, belt - 0.16),
            (px, yb + inw * 0.048, belt - 0.07),
        ])
    _loft(mb, ins_rings, 'car_leather_perf', smooth=True, uv_scale=1.2, flip=(side_sign < 0))
    # Brushed aluminum horizontal accent trim blade + ambient LED accent strip
    _rbox(mb, cx, y_skin + inw * 0.056, zb - 0.078, dlen * 0.76, 0.014, 0.022, 'car_alu', bevel=0.004)
    if is_front:
        box(mb, cx, y_skin + inw * 0.062, zb - 0.094, dlen * 0.70, 0.005, 0.006, 'car_switch_glow')

    # 3) Contoured Padded Leather Armrest Shelf + Angled Ergonomic Grab Pull Handle
    _rbox(mb, cx - 0.02, y_skin + inw * 0.075, zb - 0.255, dlen * 0.68, 0.088, 0.056, 'car_leather', bevel=0.016)
    # Contrast stitch seam along armrest outer edge
    tube(mb, [
        (cx - dlen * 0.34, y_skin + inw * 0.115, zb - 0.232),
        (cx + dlen * 0.30, y_skin + inw * 0.115, zb - 0.232),
    ], 0.003, 6, 'car_stitch', caps=False)
    # Angled grab handle bridge
    strut(mb, (cx + 0.04, y_skin + inw * 0.088, zb - 0.23),
          (cx + 0.19, y_skin + inw * 0.072, zb - 0.13), 0.017, 'car_leather')

    # 4) Recessed Brushed-Chrome Door Release Latch & Lock Housing
    lx = cx + dlen * 0.26
    _rbox(mb, lx, y_skin + inw * 0.048, zb - 0.105, 0.125, 0.022, 0.048, 'car_carbon', bevel=0.005)
    _rbox(mb, lx + 0.005, y_skin + inw * 0.062, zb - 0.105, 0.085, 0.014, 0.022, 'car_chrome', bevel=0.004)

    # 5) Angled Power Window & Mirror Control Switch Pod (with backlit micro-LEDs!)
    if is_front:
        wx_p = cx + dlen * 0.17
        _rbox(mb, wx_p, y_skin + inw * 0.086, zb - 0.222, 0.165, 0.044, 0.026, 'car_carbon', bevel=0.006)
        n_sw = 4 if side_sign > 0 else 1
        for k in range(n_sw):
            sx_k = wx_p - 0.042 + k * 0.026
            box(mb, sx_k, y_skin + inw * 0.086, zb - 0.208, 0.016, 0.020, 0.009, 'car_alu')
            box(mb, sx_k, y_skin + inw * 0.086, zb - 0.199, 0.008, 0.006, 0.003, 'car_switch_glow')

        # 6) Lower Circular Micro-Perforated Bose/Harman Speaker Grille + Satin Chrome Trim Ring!
        sp_x = cx + dlen * 0.25
        sp_z = max(zf + 0.11, zb - 0.43)
        sp_y = y_skin + inw * 0.040
        # Circular speaker disc facing into cabin (normal = inw along Y!)
        n_sp = 20
        r_sp = 0.078
        disc_pts = [(sp_x + r_sp * math.cos(2 * math.pi * k / n_sp), sp_y + inw * 0.008,
                     sp_z + r_sp * math.sin(2 * math.pi * k / n_sp)) for k in range(n_sp)]
        mb.face(_facing(disc_pts, (0.0, inw, 0.0)), 'car_speaker', smooth=False, uvscale=2.2)
        # Chrome speaker surround ring
        for k in range(n_sp):
            a0 = 2.0 * math.pi * k / n_sp
            a1 = 2.0 * math.pi * (k + 1) / n_sp
            r_in_s, r_out_s = r_sp - 0.004, r_sp + 0.009
            q = [
                (sp_x + r_in_s * math.cos(a0), sp_y + inw * 0.012, sp_z + r_in_s * math.sin(a0)),
                (sp_x + r_in_s * math.cos(a1), sp_y + inw * 0.012, sp_z + r_in_s * math.sin(a1)),
                (sp_x + r_out_s * math.cos(a1), sp_y + inw * 0.004, sp_z + r_out_s * math.sin(a1)),
                (sp_x + r_out_s * math.cos(a0), sp_y + inw * 0.004, sp_z + r_out_s * math.sin(a0)),
            ]
            mb.face(_facing(q, (0.0, inw, 0.0)), 'car_alu', smooth=True)

        # Lower Door Map & Bottle Pocket
        _rbox(mb, cx - 0.06, y_skin + inw * 0.056, max(zf + 0.08, zb - 0.45), dlen * 0.44, 0.052, 0.13, 'car_dash_vinyl', bevel=0.010)
        # A-pillar sail corner tweeter triangle!
        tw_x = (s1 - L / 2.0) - hx - 0.07
        _rbox(mb, tw_x, y_skin + inw * 0.036, zb + 0.055, 0.095, 0.024, 0.085, 'car_speaker', bevel=0.006)


def _interior_theme(kind):
    """Per-vehicle-class distinct interior palette & equipment so no two car classes share the same cabin!"""
    themes = {
        'sedan':   dict(dash='car_dash_vinyl', seat_bol='car_leather_tan', seat_ctr='car_leather_tan',
                        trim='car_wood_walnut', console='car_wood_walnut', metal='car_alu', glow='car_switch_glow',
                        headliner='car_headliner', carpet='car_carpet'),
        'coupe':   dict(dash='car_dash_vinyl', seat_bol='car_leather_red', seat_ctr='car_leather_perf',
                        trim='car_carbon', console='car_carbon', metal='car_alu', glow='car_red_glow',
                        headliner='car_rubber', carpet='car_carpet', sport_cockpit=True),
        'muscle':  dict(dash='car_dash_vinyl', seat_bol='car_leather', seat_ctr='car_leather_perf',
                        trim='car_chrome', console='car_piano_black', metal='car_chrome', glow='car_amber',
                        headliner='car_rubber', carpet='car_carpet', retro_shifter=True),
        'suv':     dict(dash='car_dash_vinyl', seat_bol='car_leather_tan', seat_ctr='car_leather_perf',
                        trim='car_wood_walnut', console='car_piano_black', metal='car_alu', glow='car_switch_glow',
                        headliner='car_headliner', carpet='car_carpet', grab_handles=True),
        'pickup':  dict(dash='car_dash_grey', seat_bol='car_dash_grey', seat_ctr='car_cloth_grey',
                        trim='car_alu', console='car_dash_grey', metal='steel_dark', glow='car_amber',
                        headliner='car_cloth_grey', carpet='car_rubber', grab_handles=True),
        'police':  dict(dash='car_dash_vinyl', seat_bol='car_rubber', seat_ctr='car_dash_vinyl',
                        trim='steel_dark', console='car_piano_black', metal='steel_dark', glow='car_lightbar_blue',
                        headliner='car_dash_grey', carpet='car_rubber', police_gear=True),
        'hatch':   dict(dash='car_dash_grey', seat_bol='car_dash_vinyl', seat_ctr='car_cloth_grey',
                        trim='car_alu', console='car_piano_black', metal='car_alu', glow='car_switch_glow',
                        headliner='car_headliner', carpet='car_carpet'),
        'compact': dict(dash='car_dash_grey', seat_bol='car_cloth_grey', seat_ctr='car_cloth_grey',
                        trim='car_alu', console='car_dash_grey', metal='car_chrome', glow='car_switch_glow',
                        headliner='car_cloth_grey', carpet='car_carpet'),
        'van':     dict(dash='car_dash_grey', seat_bol='car_dash_grey', seat_ctr='car_rubber',
                        trim='steel_dark', console='car_dash_grey', metal='steel_dark', glow='car_amber',
                        headliner='car_dash_grey', carpet='car_rubber'),
    }
    return themes.get(kind, themes['sedan'])


def _add_bucket_seat(mb, x_seat, sy, z_floor, bolster_mat='car_leather', center_mat='car_leather_perf'):
    """Build an ergonomic multi-bolster luxury automotive bucket seat with smooth curved cushions,
    perforated leather center inserts, side thigh & rib bolsters, contrast stitching, sculpted
    reclined backrest, chrome headrest posts, and contoured leather headrest!"""
    # 1) Sculpted Seat Cushion Base (smooth lofted thigh support with recessed perforated center!)
    # Side thigh bolsters (smooth Nappa leather)
    for sb in (-0.195, 0.195):
        bol_rings = []
        for t, (dx, dz, ry, rz) in enumerate([
            (-0.22, 0.08, 0.058, 0.065),
            (-0.04, 0.10, 0.066, 0.078),
            (0.14, 0.115, 0.068, 0.082),
            (0.25, 0.095, 0.052, 0.062),
        ]):
            ring = []
            for k in range(10):
                a = 2.0 * math.pi * k / 10
                ring.append((x_seat + dx, sy + sb + ry * math.cos(a), z_floor + dz + rz * math.sin(a)))
            bol_rings.append(ring)
        _loft(mb, bol_rings, bolster_mat, smooth=True, uv_scale=2.2, closed_v=True, flip=True)

    # Center seat cushion pad (perforated leather with horizontal pleats!)
    _rbox(mb, x_seat + 0.02, sy, z_floor + 0.105, 0.46, 0.30, 0.125, center_mat, bevel=0.022)
    for px_p in (-0.08, 0.05, 0.16):
        tube(mb, [(x_seat + px_p, sy - 0.14, z_floor + 0.168), (x_seat + px_p, sy + 0.14, z_floor + 0.168)],
             0.004, 6, 'car_stitch', caps=False)

    # 2) Reclined Ergonomic Backrest (14 deg natural recline back in -X!)
    # Center perforated lumbar/torso panel lofted smoothly from lumbar up to shoulders
    back_rings = []
    for (dz, dx_rec, wy, th) in [
        (0.15, -0.17, 0.155, 0.062),
        (0.32, -0.20, 0.162, 0.068),  # sculpted lumbar curve
        (0.50, -0.25, 0.165, 0.062),
        (0.66, -0.29, 0.152, 0.056),
        (0.75, -0.31, 0.128, 0.044),
    ]:
        ring = []
        for k in range(12):
            a = 2.0 * math.pi * k / 12
            ring.append((x_seat + dx_rec + th * math.cos(a), sy + wy * math.sin(a), z_floor + dz))
        back_rings.append(ring)
    _loft(mb, back_rings, center_mat, smooth=True, uv_scale=2.2, closed_v=True, flip=True)
    mb.face(_facing(back_rings[-1], (0.0, 0.0, 1.0)), bolster_mat, smooth=True)

    # Sculpted Side Rib & Shoulder Bolsters (wrap forward to cradle driver!)
    for sb in (-0.185, 0.185):
        sb_rings = []
        for (dz, dx_rec, ry, rx) in [
            (0.18, -0.14, 0.055, 0.072),
            (0.36, -0.17, 0.062, 0.088),
            (0.54, -0.22, 0.060, 0.084),
            (0.70, -0.27, 0.048, 0.064),
        ]:
            ring = []
            for k in range(10):
                a = 2.0 * math.pi * k / 10
                ring.append((x_seat + dx_rec + rx * math.cos(a), sy + sb + ry * math.sin(a), z_floor + dz))
            sb_rings.append(ring)
        _loft(mb, sb_rings, bolster_mat, smooth=True, uv_scale=2.2, closed_v=True, flip=True)
        mb.face(_facing(sb_rings[-1], (0.0, 0.0, 1.0)), bolster_mat, smooth=True)

    # 3) Twin Chrome Headrest Posts + Escutcheon Collars + Contoured Leather Headrest!
    for hr in (-0.062, 0.062):
        cyl(mb, x_seat - 0.30, sy + hr, z_floor + 0.74, 0.014, 0.018, 10, 'car_carbon', cap_top=True)
        cyl(mb, x_seat - 0.30, sy + hr, z_floor + 0.75, 0.007, 0.085, 10, 'car_chrome', cap_top=True)
    _rbox(mb, x_seat - 0.285, sy, z_floor + 0.875, 0.115, 0.24, 0.19, bolster_mat, bevel=0.032)


def _add_interior(mb, K, kind='sedan', include_wheel=False):
    """Build studio-grade photorealistic 1st-person automotive cabin interior:
    - Sealed curved woven Alcantara headliner + sculpted A/B/C pillars + black rubber weatherstripping
    - Multi-tier curved soft-touch micro-pebbled dashboard with French-stitched brow & hooded instrument binnacle
    - Exact 0..1 UV-mapped 2K Backlit Instrument Cluster + twin 3D beveled circular satin-chrome gauge bezels
    - Angled 2K CarPlay/San Onofre GPS Infotainment Touchscreen in piano-black/chrome bezel
    - Multi-vane slatted HVAC vents + 2K Backlit Climate Control Panel + 3 real 3D knurled aluminum rotary dials + push-start
    - Swept center console bridge with leather knee pads, carbon trim, 2K illuminated PRNDL gate, stitched leather shift boot,
      ergonomic shift knob, chrome-ringed twin cupholders, electronic parking brake, double-stitched padded armrest
    - Complete sculpted passenger & rear door cards, B-pillar retractable seatbelts, ribbed floor carpet + pedal box
    - Overhead dome/map-light console, frameless auto-dimming rearview mirror with frit mount, sun visors with vanity flaps
    - Ergonomic multi-bolster perforated leather bucket seats & rear bench!"""
    L = K['L']
    fbelt, fhw, fbot, fcab = pchip(K['belt']), pchip(K['hw']), pchip(K['bot']), pchip(K['cab'])
    s_front, s_mid, s_rear = K['doors'][0], K['doors'][1], K['doors'][2]
    cab0, cab1 = K['cab'][0][0], K['cab'][-1][0]
    x_dash = s_front - L / 2.0 + 0.08
    x_seat_f = (s_front + s_mid) * 0.5 - L / 2.0 - 0.14
    x_seat_r = (s_mid + s_rear) * 0.5 - L / 2.0 - 0.10
    hw_cab = fhw(s_mid) * 0.85
    z_floor = fbot(s_mid) + 0.18
    z_belt = fbelt(s_mid)
    z_roof = fcab(0.5 * (s_front + s_mid))
    y_drv = _driver_y(kind)
    TH = _interior_theme(kind)

    # =========================================================================
    # 1. SEALED INTERIOR FLOOR CARPET TUB, FIREWALL & PEDAL BOX
    # =========================================================================
    cab_len = max(1.15, (s_front - s_rear) + 0.36)
    cab_cx = 0.5 * (s_front + s_rear) - L / 2.0
    box(mb, cab_cx, 0.0, z_floor - 0.02, cab_len, hw_cab * 1.94, 0.06, TH['carpet'], uvs=1.2)
    # Forward firewall bulkhead closing footwells completely (zero sky/road leak!)
    box(mb, x_dash + 0.24, 0.0, z_floor, 0.06, hw_cab * 1.92, (z_belt - z_floor) + 0.04, 'car_carpet', uvs=1.0)
    # Driver molded rubber heel-pad floor mat
    _rbox(mb, x_dash - 0.24, y_drv, z_floor + 0.045, 0.52, 0.44, 0.014, 'car_rubber', bevel=0.004)
    # Sculpted brushed-aluminum + rubber-ribbed Pedal Box (gas, wide brake, dead footrest) on steel arms!
    for py_p, pw_p, ph_p, px_o in ((y_drv - 0.12, 0.055, 0.135, 0.05), (y_drv + 0.00, 0.105, 0.075, 0.02), (y_drv + 0.145, 0.078, 0.16, 0.07)):
        strut(mb, (x_dash + 0.18, py_p, z_floor + 0.34), (x_dash + px_o + 0.01, py_p, z_floor + 0.16), 0.010, 'steel_dark')
        _rbox(mb, x_dash + px_o, py_p, z_floor + 0.15, 0.018, pw_p, ph_p, 'car_alu', bevel=0.004)
        for rz_g in (-0.032, 0.0, 0.032):
            box(mb, x_dash + px_o - 0.010, py_p, z_floor + 0.15 + rz_g, 0.005, pw_p * 0.72, 0.012, 'car_rubber')

    # =========================================================================
    # 2. SEALED CURVED WOVEN HEADLINER, A/B/C PILLARS & WEATHERSTRIPPING
    # =========================================================================
    r0, r1 = K['roof']
    ns_hl = 10
    hl_rings = []
    for i in range(ns_hl):
        s = (r0 - 0.06) + ((r1 + 0.06) - (r0 - 0.06)) * i / (ns_hl - 1)
        px = s - L / 2.0
        belt = fbelt(s)
        hw = fhw(s)
        k = max(0.05, fcab(s) - belt)
        hgb = hw * 0.87
        tumble = 0.24 * min(1.0, k / 0.35) * (hw / 0.93)
        hgt = max(0.35, hgb - tumble) * 0.94
        zr = belt + k - 0.025  # inset 2.5 cm below outer painted roof skin
        # Smooth arched cross-section from right (-Y) across ceiling crown to left (+Y), normal facing DOWN!
        ring = []
        for j in range(9):
            u = -1.0 + 2.0 * j / 8.0
            py = u * hgt
            pz = zr + 0.035 * (1.0 - u * u) - 0.025 * (u ** 4)
            ring.append((px, py, pz))
        hl_rings.append(ring)
    _loft(mb, hl_rings, 'car_headliner', smooth=True, uv_scale=1.0, flip=True)

    # Rear cab bulkhead for pickup / cargo van so cabin is 100% enclosed behind driver
    if kind in ('pickup', 'van'):
        s_bk = K['doors'][-1] - (0.04 if kind == 'pickup' else 0.10)
        x_bk = s_bk - L / 2.0
        box(mb, x_bk, 0.0, z_floor, 0.06, hw_cab * 1.88, (z_belt - z_floor) + 0.04, 'car_carpet')
        if kind == 'van':
            box(mb, x_bk, 0.0, z_belt, 0.06, hw_cab * 1.72, z_roof - z_belt - 0.02, 'steel_dark')

    # Sculpted 20-segment Oval Interior A-Pillars, B-Pillars (with seatbelts!), C-Pillars + rubber door seals
    # Derived directly from _car_section() inset inward so interior pillars NEVER poke outside the roof/glass!
    sec_wt = _car_section(K, r1, fbelt, fhw, fbot, fcab)
    sec_wb = _car_section(K, cab1 - 0.04, fbelt, fhw, fbot, fcab)
    x_wind_top = r1 - L / 2.0 - 0.02
    x_wind_bot = cab1 - L / 2.0 - 0.05
    z_wind_top = sec_wt['pts'][8][1] - 0.032
    hw_wt = max(0.32, sec_wt['pts'][8][0] - 0.048)
    hw_wb = max(0.45, sec_wb['pts'][7][0] - 0.052)
    for sy in (-1.0, 1.0):
        # Smooth 20-segment contoured cloth-wrapped A-pillar trim tucked cleanly INSIDE exterior A-pillar!
        _oval_pillar(mb, (x_wind_bot, sy * hw_wb, z_belt - 0.02),
                     (x_wind_top, sy * hw_wt, z_wind_top), 0.032, 0.024, 'car_headliner', seg=20)
        # Inner black rubber windshield gasket / ceramic frit side edge
        _oval_pillar(mb, (x_wind_bot + 0.014, sy * (hw_wb - 0.022), z_belt),
                     (x_wind_top + 0.014, sy * (hw_wt - 0.020), z_wind_top), 0.011, 0.009, 'car_rubber', seg=12)

        # Sculpted B-pillar post (between front & rear doors) + Retractable Seatbelt + Chrome D-ring!
        sec_bp = _car_section(K, s_mid, fbelt, fhw, fbot, fcab)
        x_bp = s_mid - L / 2.0
        z_bp_top = sec_bp['pts'][8][1] - 0.035
        y_bp_bot = sy * max(0.45, sec_bp['pts'][6][0] - 0.045)
        y_bp_top = sy * max(0.32, sec_bp['pts'][8][0] - 0.048)
        _oval_pillar(mb, (x_bp, y_bp_bot, z_floor + 0.12), (x_bp, y_bp_bot * 0.96, z_belt), 0.044, 0.032, 'car_dash_vinyl', seg=16)
        _oval_pillar(mb, (x_bp, y_bp_bot * 0.96, z_belt), (x_bp, y_bp_top, z_bp_top), 0.038, 0.028, 'car_headliner', seg=16)
        # Black rubber door weatherstripping along B-pillar
        _oval_pillar(mb, (x_bp + 0.030, y_bp_bot * 0.98, z_floor + 0.14), (x_bp + 0.026, y_bp_top * 1.01, z_bp_top), 0.011, 0.010, 'car_rubber', seg=10)
        # Seatbelt upper chrome D-ring anchor + diagonal nylon webbing strap + metallic latch tongue!
        _rbox(mb, x_bp - 0.01, y_bp_top - sy * 0.042, z_bp_top - 0.12, 0.024, 0.018, 0.046, 'car_chrome', bevel=0.004)
        _oval_pillar(mb, (x_bp - 0.01, y_bp_top - sy * 0.045, z_bp_top - 0.14),
                     (x_bp - 0.02, y_bp_bot - sy * 0.042, z_floor + 0.22), 0.020, 0.005, 'car_rubber', seg=10)

        # Sculpted C-pillar post at rear of cabin
        s_cp_top = max(r0, s_rear)
        sec_cp_b = _car_section(K, s_rear, fbelt, fhw, fbot, fcab)
        sec_cp_t = _car_section(K, s_cp_top, fbelt, fhw, fbot, fcab)
        x_cp = s_rear - L / 2.0
        z_cp_top = sec_cp_t['pts'][8][1] - 0.040
        _oval_pillar(mb, (x_cp, sy * max(0.45, sec_cp_b['pts'][7][0] - 0.048), z_belt - 0.02),
                     (s_cp_top - L / 2.0 + 0.02, sy * max(0.32, sec_cp_t['pts'][8][0] - 0.048), z_cp_top), 0.042, 0.030, 'car_headliner', seg=16)

    # Upper & Lower Windshield Ceramic-Frit Black Trim Border (tucked cleanly inside glass!)
    strut(mb, (x_wind_top + 0.01, -hw_wt + 0.01, z_wind_top - 0.005),
          (x_wind_top + 0.01, hw_wt - 0.01, z_wind_top - 0.005), 0.018, 'car_rubber')
    strut(mb, (x_wind_bot + 0.01, -hw_wb + 0.01, z_belt + 0.008),
          (x_wind_bot + 0.01, hw_wb - 0.01, z_belt + 0.008), 0.015, 'car_rubber')

    # =========================================================================
    # 3. OVERHEAD DOME CONSOLE, TUCKED SUN VISORS & SLEEK FRAMELESS REARVIEW MIRROR
    # =========================================================================
    # Sculpted windshield header bolster (tucked cleanly flush inside roof edge)
    _rbox(mb, x_wind_top - 0.05, 0.0, z_wind_top - 0.005, 0.11, hw_wt * 1.82, 0.034, 'car_headliner', bevel=0.010)
    # Overhead map-light & sunglasses console
    _rbox(mb, x_wind_top - 0.19, 0.0, z_wind_top - 0.006, 0.19, 0.19, 0.030, 'car_dash_vinyl', bevel=0.008)
    _rbox(mb, x_wind_top - 0.22, 0.0, z_wind_top - 0.020, 0.080, 0.135, 0.006, 'car_piano_black', bevel=0.002)
    for my_l in (-0.054, 0.054):
        _rbox(mb, x_wind_top - 0.13, my_l, z_wind_top - 0.021, 0.044, 0.040, 0.006, 'car_dome_lens', bevel=0.002)
    _rbox(mb, x_wind_top - 0.13, 0.0, z_wind_top - 0.021, 0.036, 0.040, 0.006, 'car_speaker', bevel=0.002)

    # Sleek Folded-Up Driver & Passenger Sun Visors (tucked cleanly against roof header, never blocking view!)
    for sy in (-1.0, 1.0):
        _rbox(mb, x_wind_top - 0.05, sy * 0.34, z_wind_top - 0.016, 0.125, 0.32, 0.016, 'car_headliner', bevel=0.006)
        _rbox(mb, x_wind_top - 0.05, sy * 0.34, z_wind_top - 0.023, 0.075, 0.15, 0.004, 'car_dash_vinyl', bevel=0.002)

    # Ceramic-frit ADAS camera housing + curved stalk + Sleek Compact Auto-Dimming Rearview Mirror!
    _rbox(mb, x_wind_top + 0.03, 0.0, z_wind_top - 0.032, 0.075, 0.085, 0.058, 'car_rubber', bevel=0.010)
    strut(mb, (x_wind_top + 0.00, 0.0, z_wind_top - 0.042), (x_wind_top - 0.040, 0.0, z_wind_top - 0.112), 0.009, 'car_rubber')
    _rbox(mb, x_wind_top - 0.048, 0.0, z_wind_top - 0.120, 0.022, 0.215, 0.056, 'car_rubber', bevel=0.006)
    # Tinted auto-dimming mirror glass face (facing -X toward driver!)
    box(mb, x_wind_top - 0.060, 0.0, z_wind_top - 0.144, 0.004, 0.204, 0.048, 'car_mirror_glass')
    box(mb, x_wind_top - 0.062, 0.0, z_wind_top - 0.145, 0.002, 0.005, 0.003, 'mcr_led_green')

    # =========================================================================
    # 4. SCULPTED MULTI-TIER CURVED DASHBOARD WITH HOLLOW HOODED GAUGE BINNACLE
    # =========================================================================
    # High-res 36-segment curved soft-touch dashboard cowl sweeping smoothly from passenger (-Y) to driver (+Y)
    # with a true hollow anti-glare eyebrow hood over gauges and a clean flat center deck for the floating GPS screen!
    ny_d = 36
    dash_rings = []
    for i in range(ny_d + 1):
        u = -1.0 + 2.0 * i / ny_d  # -1 (passenger) -> +1 (driver)
        py = u * (hw_cab * 0.97)
        # Gentle automotive cockpit wrap-around curvature
        wrap_x = -0.052 * (u * u)
        # Broad flat-topped super-Gaussian binnacle eyebrow arch smoothly centered over y_drv!
        dy = abs(py - y_drv)
        arch = 0.064 * math.exp(-((dy / 0.250) ** 4) * 1.35) if dy < 0.42 else 0.0
        # Hollow recessed cavity mask: 1.0 across full gauge cluster width, smoothly 0.0 outside binnacle cheeks!
        cav = 1.0 - _sm((dy - 0.195) / 0.052)
        # Clamp dashboard height below exterior windshield glass so binnacle NEVER pokes through hood/windshield!
        s_brow = min(cab1 - 0.08, x_dash - 0.04 + L / 2.0)
        z_glass_cap = fcab(s_brow) - 0.045
        z_top = min(z_belt + 0.012 + arch, z_glass_cap)
        x_cowl = min(x_dash + 0.10, cab1 - L / 2.0 - 0.04)
        # Cross-section: brow overhangs driver gauge cavity (-0.065 * cav), stays sleekly recessed (-0.155) at center so
        # the floating 2K GPS infotainment display sits cleanly proud in front with ZERO clipping!
        prof = [
            (x_cowl, z_belt - 0.012),                                                     # windshield base cowl (below glass!)
            (min(x_cowl - 0.04, x_dash + 0.00 + wrap_x), min(z_top, z_glass_cap - 0.015)),# upper dash deck
            (x_dash - 0.125 + wrap_x - 0.058 * cav, z_top),                               # sculpted brow peak
            (x_dash - 0.158 + wrap_x - 0.068 * cav, z_top - 0.020),                       # rounded brow lip
            (x_dash - 0.152 + wrap_x + 0.098 * cav, z_top - 0.028 - 0.014 * (1.0 - cav)), # recessed cavity ceiling
            (x_dash - 0.150 + wrap_x + 0.102 * cav, z_belt - 0.068),                      # recessed cavity back wall
            (x_dash - 0.152 + wrap_x, z_belt - 0.098),                                    # lower binnacle shelf
            (x_dash - 0.115 + wrap_x, z_belt - 0.235),                                    # mid fascia / glovebox plane
            (x_dash - 0.020 + wrap_x, z_belt - 0.345),                                    # lower knee bolster
            (x_cowl, z_belt - 0.360),                                                     # sealed under-dash kick panel to firewall!
        ]
        dash_rings.append([(px, py, pz) for (px, pz) in prof])
    _loft(mb, dash_rings, TH['dash'], smooth=True, uv_scale=1.0, flip=False)

    # Windshield defroster vent grille recessed along upper cowl (cleanly inside glass!)
    _rbox(mb, x_dash - 0.01, 0.0, z_belt - 0.002, 0.055, hw_cab * 1.18, 0.008, 'car_speaker', bevel=0.003)

    # Class-unique Dashboard Trim Blade & Ambient Light Strip (walnut / carbon / chrome / rugged utility!)
    _rbox(mb, x_dash - 0.158, -0.44, z_belt - 0.095, 0.018, hw_cab * 0.68, 0.028, TH['trim'], bevel=0.005)
    box(mb, x_dash - 0.168, -0.44, z_belt - 0.112, 0.004, hw_cab * 0.64, 0.004, TH['glow'])
    # Passenger glovebox recessed door + handle latch
    _rbox(mb, x_dash - 0.128, -0.45, z_belt - 0.215, 0.026, 0.44, 0.165, TH['dash'], bevel=0.010)
    _rbox(mb, x_dash - 0.144, -0.29, z_belt - 0.155, 0.012, 0.085, 0.018, TH['metal'], bevel=0.003)

    # =========================================================================
    # 5. RECESSED 2K BACKLIT INSTRUMENT GAUGE CLUSTER + TWIN 3D CHROME BEZELS!
    # =========================================================================
    gx, gy, gz, gw, gh = gauge_pos(kind)
    # Sleek recessed piano-black instrument backing frame tucked 100% INSIDE the curved binnacle arch (zero poke-out!)
    _rbox(mb, gx + 0.010, gy, gz, 0.016, gw + 0.022, gh + 0.016, 'car_carbon', bevel=0.004)
    # Exact 0..1 UV-mapped 2K Gauge Cluster Face facing -X (100% unobstructed inside hollow hood!)
    x_gface = gx
    _uv_quad(
        mb,
        (x_gface, gy + gw * 0.5, gz - gh * 0.5),  # pBL (driver left, bottom) -> u=0, v=0
        (x_gface, gy - gw * 0.5, gz - gh * 0.5),  # pBR (driver right, bottom) -> u=1, v=0
        (x_gface, gy - gw * 0.5, gz + gh * 0.5),  # pTR (driver right, top) -> u=1, v=1
        (x_gface, gy + gw * 0.5, gz + gh * 0.5),  # pTL (driver left, top) -> u=0, v=1
        'car_gauge_cluster',
    )
    # Twin true 3D beveled circular satin-aluminum gauge bezels matching exact U=0.235 (Tach) & U=0.765 (Speed) centers!
    y_tach = gy + (0.5 - 0.235) * gw
    y_speed = gy - (0.765 - 0.5) * gw
    r_dial = (336.0 / 768.0) * gh  # exact 1:1 match to 2K texture dial circle!
    _bezel_ring_x(mb, x_gface + 0.002, y_tach, gz, r_dial - 0.002, r_dial + 0.007, 0.018, 32, 'car_alu')
    _bezel_ring_x(mb, x_gface + 0.002, y_speed, gz, r_dial - 0.002, r_dial + 0.007, 0.018, 32, 'car_alu')
    # If static traffic car (include_wheel=True), bake static red needles at idle so traffic interiors look real too!
    if include_wheel:
        mb.merge(gauge_needle(), x_gface - 0.004, y_tach, gz)
        mb.merge(gauge_needle(), x_gface - 0.004, y_speed, gz)

    # =========================================================================
    # 6. CENTER STACK: 2K GPS INFOTAINMENT + SLATTED VENTS + 2K HVAC + KNOBS
    # =========================================================================
    # Sleek floating OEM beveled piano-black + satin-aluminum infotainment touchscreen (100% proud & unobstructed!)
    ix = x_dash - 0.196
    iz = z_belt - 0.028
    iw, ih = 0.285, 0.160  # exact 16:9 aspect matching 2048x1152 auto_infotainment_2k.png!
    _rbox(mb, ix + 0.014, 0.0, iz, 0.028, iw + 0.022, ih + 0.020, 'car_piano_black', bevel=0.006)
    _rbox(mb, ix + 0.020, 0.0, iz, 0.012, iw + 0.028, ih + 0.026, 'car_alu', bevel=0.004)
    # Exact 0..1 UV-mapped 2K San Onofre Coastal GPS / CarPlay Display!
    x_if = ix - 0.002
    _uv_quad(
        mb,
        (x_if,  iw * 0.5, iz - ih * 0.5),
        (x_if, -iw * 0.5, iz - ih * 0.5),
        (x_if, -iw * 0.5, iz + ih * 0.5),
        (x_if,  iw * 0.5, iz + ih * 0.5),
        'car_infotainment',
    )

    # Sculpted Multi-Vane Slatted HVAC Air Vents (center pair below screen + outer driver & passenger vents!)
    vent_specs = [
        (x_dash - 0.165,  0.078, z_belt - 0.145, 0.115, 0.044),  # center-left
        (x_dash - 0.165, -0.078, z_belt - 0.145, 0.115, 0.044),  # center-right
        (x_dash - 0.185,  hw_cab * 0.78, z_belt - 0.055, 0.110, 0.068),  # driver outer
        (x_dash - 0.185, -hw_cab * 0.78, z_belt - 0.055, 0.110, 0.068),  # passenger outer
    ]
    for (vx, vy, vz, vw, vh) in vent_specs:
        _rbox(mb, vx + 0.012, vy, vz, 0.026, vw + 0.018, vh + 0.016, 'car_alu', bevel=0.005)
        box(mb, vx + 0.006, vy, vz - vh * 0.45, 0.014, vw, vh * 0.90, 'car_rubber')  # deep dark vent duct cavity
        for k_v in (-0.28, 0.0, 0.28):
            box(mb, vx - 0.002, vy, vz + vh * k_v - 0.0025, 0.014, vw * 0.94, 0.005, 'car_carbon')
        # Chrome center airflow direction thumb-slider tab!
        _rbox(mb, vx - 0.009, vy, vz, 0.008, 0.018, 0.014, 'car_chrome', bevel=0.002)

    # Backlit 2K Dual-Zone Climate Control Panel below center vents!
    hx_p = x_dash - 0.160
    hz_p = z_belt - 0.228
    hw_p, hh_p = 0.245, 0.092  # exact 2.67:1 aspect matching 1024x384 auto_hvac_panel_2k.png!
    _rbox(mb, hx_p + 0.014, 0.0, hz_p, 0.028, hw_p + 0.024, hh_p + 0.018, 'car_carbon', bevel=0.006)
    _uv_quad(
        mb,
        (hx_p - 0.002,  hw_p * 0.5, hz_p - hh_p * 0.5),
        (hx_p - 0.002, -hw_p * 0.5, hz_p - hh_p * 0.5),
        (hx_p - 0.002, -hw_p * 0.5, hz_p + hh_p * 0.5),
        (hx_p - 0.002,  hw_p * 0.5, hz_p + hh_p * 0.5),
        'car_hvac_panel',
    )

    # 3 Real 3D Cylindrical Knurled Satin-Aluminum HVAC Rotary Dials (Driver Temp, Fan, Passenger Temp!)
    for ky_d in (0.105, 0.0, -0.105):
        _bezel_ring_x(mb, hx_p - 0.001, ky_d, hz_p - 0.068, 0.016, 0.021, 0.022, 20, 'car_alu')
        _cyl_x(mb, hx_p - 0.024, ky_d, hz_p - 0.068, 0.016, 0.020, 20, 'car_carbon', cap_neg=True)
        box(mb, hx_p - 0.025, ky_d, hz_p - 0.060, 0.003, 0.004, 0.008, 'car_switch_glow')

    # Chrome-Ringed Red/Illuminated Push-Button Engine START/STOP beside Steering Column!
    _bezel_ring_x(mb, x_dash - 0.158, y_drv - 0.175, z_belt - 0.135, 0.014, 0.019, 0.012, 20, 'car_chrome')
    _cyl_x(mb, x_dash - 0.171, y_drv - 0.175, z_belt - 0.135, 0.014, 0.010, 20, 'paint_red', cap_neg=True)

    # =========================================================================
    # 7. SWEPT CENTER CONSOLE BRIDGE, SHIFTER BOOT, 2K PRNDL GATE & ARMREST
    # =========================================================================
    # Lofted continuous center console tunnel sweeping smoothly from dashboard stack to rear armrest!
    con_rings = []
    for (cx_c, w_bot, w_top, z_c) in [
        (x_dash - 0.06, 0.18, 0.15, z_belt - 0.28),
        (x_dash - 0.22, 0.17, 0.145, z_floor + 0.34),
        (x_dash - 0.45, 0.165, 0.140, z_floor + 0.33),
        (x_seat_f - 0.22, 0.165, 0.140, z_floor + 0.33),
    ]:
        con_rings.append([
            (cx_c, -w_bot, z_floor + 0.02),
            (cx_c, -w_top, z_c - 0.02),
            (cx_c, -w_top * 0.88, z_c),
            (cx_c,  w_top * 0.88, z_c),
            (cx_c,  w_top, z_c - 0.02),
            (cx_c,  w_bot, z_floor + 0.02),
        ])
    _loft(mb, con_rings, 'car_dash_vinyl', smooth=True, uv_scale=1.2, flip=True)

    # Class-unique Center Console Top Trim Plate + Side Rails!
    z_con = z_floor + 0.336
    _rbox(mb, x_dash - 0.36, 0.0, z_con, 0.44, 0.22, 0.020, TH['console'], bevel=0.006)
    for sy_r in (-0.115, 0.115):
        # Soft stitched leather knee bolsters flanking center console
        _rbox(mb, x_dash - 0.22, sy_r * 1.18, z_floor + 0.26, 0.36, 0.042, 0.11, TH['seat_bol'], bevel=0.014)
        _rbox(mb, x_dash - 0.36, sy_r, z_con + 0.006, 0.44, 0.016, 0.016, TH['metal'], bevel=0.004)

    # Illuminated 2K PRNDL Shifter Gate Plate (cleanly positioned on center console behind HVAC stack!)
    sx_sh = x_dash - 0.35
    gw_p, gl_p = 0.088, 0.176  # 1:2 aspect matching 512x1024 auto_prndl_gate_2k.png!
    # Top face: driver's left is +Y, forward (P) is +X, rear (S) is -X!
    _uv_quad(
        mb,
        (sx_sh - gl_p * 0.5,  gw_p * 0.5, z_con + 0.013),  # BL (rear-left -> u=0, v=0)
        (sx_sh - gl_p * 0.5, -gw_p * 0.5, z_con + 0.013),  # BR (rear-right -> u=1, v=0)
        (sx_sh + gl_p * 0.5, -gw_p * 0.5, z_con + 0.013),  # TR (front-right -> u=1, v=1)
        (sx_sh + gl_p * 0.5,  gw_p * 0.5, z_con + 0.013),  # TL (front-left -> u=0, v=1)
        'car_prndl_gate',
    )

    # Sculpted Stitched Leather Shifter Boot + Satin Collar + Low-Profile Sport-Luxury Shift Knob!
    sh_y = -0.014
    boot_rings = []
    for (dz_b, rx_b, ry_b) in [
        (0.012, 0.052, 0.034),
        (0.044, 0.036, 0.024),
        (0.072, 0.020, 0.016),
        (0.090, 0.013, 0.013),
    ]:
        ring = []
        for k in range(12):
            a = 2.0 * math.pi * k / 12
            ring.append((sx_sh + rx_b * math.cos(a), sh_y + ry_b * math.sin(a), z_con + dz_b))
        boot_rings.append(ring)
    _loft(mb, boot_rings, 'car_leather', smooth=True, uv_scale=4.0, closed_v=True, flip=True)
    cyl(mb, sx_sh, sh_y, z_con + 0.088, 0.014, 0.016, 16, 'car_alu', cap_top=True)
    # Sleek modern Audi/Porsche ergonomic Nappa leather & satin-metal shift knob
    _rbox(mb, sx_sh + 0.006, sh_y, z_con + 0.126, 0.052, 0.042, 0.054, 'car_leather', bevel=0.015)
    _rbox(mb, sx_sh + 0.006, sh_y, z_con + 0.152, 0.032, 0.028, 0.008, 'car_piano_black', bevel=0.003)

    # Electronic Parking Brake chrome toggle + Drive Mode rotary dial beside shifter
    _rbox(mb, sx_sh - 0.115, 0.065, z_con + 0.016, 0.036, 0.028, 0.016, 'car_alu', bevel=0.004)
    box(mb, sx_sh - 0.115, 0.065, z_con + 0.025, 0.012, 0.014, 0.003, 'paint_red')
    cyl(mb, sx_sh - 0.115, -0.055, z_con + 0.010, 0.022, 0.016, 18, 'car_alu', cap_top=True, top_mat='car_carbon')

    # Twin Recessed Chrome-Rimmed Cupholders!
    for cx_cup in (x_dash - 0.44, x_dash - 0.54):
        ring_wall(mb, cx_cup, 0.0, z_con + 0.004, 0.037, 0.044, 0.012, 18, 'car_alu')
        cyl(mb, cx_cup, 0.0, z_con - 0.018, 0.037, 0.024, 18, 'car_rubber', cap_top=True)

    # Double-Stitched Padded Nappa Leather Center Armrest Lid
    _rbox(mb, x_seat_f - 0.08, 0.0, z_con + 0.046, 0.42, 0.23, 0.085, 'car_leather', bevel=0.024)
    for sy_st in (-0.095, 0.095):
        tube(mb, [(x_seat_f - 0.26, sy_st, z_con + 0.088), (x_seat_f + 0.10, sy_st, z_con + 0.088)],
             0.0028, 6, 'car_stitch', caps=False)

    # =========================================================================
    # 8. STEERING COLUMN SHROUD, BOOT & SCULPTED TURN-SIGNAL / WIPER STALKS
    # =========================================================================
    sw_x, sw_y, sw_z = steer_pos(kind)
    # Sculpted rounded steering column housing
    strut(mb, (x_dash - 0.04, sw_y, sw_z - 0.035), (sw_x + 0.035, sw_y, sw_z + 0.005), 0.052, 'car_dash_vinyl')
    _cyl_x(mb, sw_x + 0.018, sw_y, sw_z, 0.042, 0.045, 18, 'car_rubber', cap_neg=True)
    # Tapered left Turn-Signal / Headlight stalk + chrome end-collar
    strut(mb, (sw_x + 0.055, sw_y + 0.038, sw_z - 0.006), (sw_x + 0.045, sw_y + 0.175, sw_z + 0.026), 0.010, 'car_carbon')
    strut(mb, (sw_x + 0.046, sw_y + 0.155, sw_z + 0.021), (sw_x + 0.044, sw_y + 0.178, sw_z + 0.027), 0.012, 'car_alu')
    # Tapered right Wiper / Washer stalk + chrome end-collar
    strut(mb, (sw_x + 0.055, sw_y - 0.038, sw_z - 0.006), (sw_x + 0.045, sw_y - 0.165, sw_z + 0.022), 0.010, 'car_carbon')
    strut(mb, (sw_x + 0.046, sw_y - 0.145, sw_z + 0.018), (sw_x + 0.044, sw_y - 0.168, sw_z + 0.023), 0.012, 'car_alu')

    if include_wheel:
        mb.merge(steerwheel(kind), sw_x, sw_y, sw_z)

    # =========================================================================
    # 9. FULL SCULPTED INTERIOR DOOR CARDS (PASSENGER FRONT + REAR DOORS)
    # =========================================================================
    # Front passenger door card (-Y side) always lives on body shell
    _add_door_card(mb, s_mid, s_front, L, fbelt, fhw, fbot, fcab, side_sign=-1, is_front=True)
    # Rear door cards on 4-door vehicles
    if K.get('wins') and len(K['wins']) >= 2 and (s_mid - s_rear) > 0.45:
        _add_door_card(mb, s_rear, s_mid, L, fbelt, fhw, fbot, fcab, side_sign=-1, is_front=False)
        _add_door_card(mb, s_rear, s_mid, L, fbelt, fhw, fbot, fcab, side_sign=+1, is_front=False)

    # =========================================================================
    # 10. ERGONOMIC MULTI-BOLSTER BUCKET SEATS, REAR BENCH & CLASS-SPECIFIC CABIN GEAR!
    # =========================================================================
    _add_bucket_seat(mb, x_seat_f,  y_drv, z_floor, TH['seat_bol'], TH['seat_ctr'])
    _add_bucket_seat(mb, x_seat_f, -y_drv, z_floor, TH['seat_bol'], TH['seat_ctr'])

    # Class-specific unique cabin hardware:
    if TH.get('grab_handles'):
        # Rugged SUV / Pickup A-pillar grab handles
        for sy in (-1.0, 1.0):
            strut(mb, (x_wind_bot + 0.04, sy * (hw_wb - 0.06), z_belt + 0.10),
                  (x_wind_top + 0.06, sy * (hw_wt - 0.04), z_wind_top - 0.16), 0.016, 'car_rubber')

    if TH.get('retro_shifter'):
        # Classic Muscle Car tall chrome cue-ball shifter + chrome console trim
        cyl(mb, sx_sh, sh_y, z_con + 0.10, 0.009, 0.12, 12, 'car_chrome', cap_top=True)
        _rbox(mb, sx_sh, sh_y, z_con + 0.23, 0.048, 0.048, 0.048, 'car_chrome', bevel=0.020)

    if TH.get('police_gear'):
        # Police Interceptor: Swivel-mounted MDC Laptop Computer + Siren/Lightbar Control Box + Steel Prisoner Partition Cage!
        strut(mb, (x_dash - 0.20, -0.08, z_con), (x_dash - 0.16, -0.06, z_con + 0.28), 0.022, 'steel_dark')
        _rbox(mb, x_dash - 0.16, -0.08, z_con + 0.29, 0.22, 0.28, 0.024, 'steel_dark', bevel=0.005)  # keyboard base
        _rbox(mb, x_dash - 0.08, -0.08, z_con + 0.41, 0.024, 0.27, 0.20, 'steel_dark', bevel=0.005)  # screen lid
        _rbox(mb, x_dash - 0.095, -0.08, z_con + 0.41, 0.008, 0.24, 0.17, 'car_police_mdc', bevel=0.002)  # glowing dispatch UI
        # Siren & Lightbar control panel on center console
        _rbox(mb, x_dash - 0.42, 0.0, z_con + 0.035, 0.16, 0.18, 0.048, 'steel_dark', bevel=0.006)
        _rbox(mb, x_dash - 0.40, 0.04, z_con + 0.062, 0.03, 0.04, 0.012, 'car_lightbar_red', bevel=0.002)
        _rbox(mb, x_dash - 0.40, -0.04, z_con + 0.062, 0.03, 0.04, 0.012, 'car_lightbar_blue', bevel=0.002)
        # Heavy Steel Prisoner Partition Cage behind front seats
        x_cage = x_seat_f - 0.42
        _rbox(mb, x_cage, 0.0, z_floor + 0.35, 0.04, hw_cab * 1.72, 0.62, 'steel_dark', bevel=0.006)
        for gy_bar in (-0.58, -0.38, -0.18, 0.02, 0.22, 0.42, 0.58):
            strut(mb, (x_cage, gy_bar, z_floor + 0.64), (x_cage, gy_bar, z_roof - 0.06), 0.011, 'steel_dark')
        for gz_bar in (z_floor + 0.80, z_floor + 0.96, z_floor + 1.12):
            if gz_bar < z_roof - 0.08:
                strut(mb, (x_cage, -hw_cab * 0.78, gz_bar), (x_cage, hw_cab * 0.78, gz_bar), 0.010, 'steel_dark')

    if K.get('wins') and len(K['wins']) >= 2:
        _rbox(mb, x_seat_r + 0.05, 0.0, z_floor + 0.11, 0.48, hw_cab * 1.66, 0.16, TH['seat_ctr'], bevel=0.028)
        _rbox(mb, x_seat_r - 0.21, 0.0, z_floor + 0.44, 0.15, hw_cab * 1.62, 0.56, TH['seat_ctr'], bevel=0.030)
        for sy_r in (-0.42, 0.42):
            for hr in (-0.055, 0.055):
                cyl(mb, x_seat_r - 0.22, sy_r + hr, z_floor + 0.71, 0.007, 0.075, 8, 'car_chrome', cap_top=True)
            _rbox(mb, x_seat_r - 0.22, sy_r, z_floor + 0.82, 0.105, 0.22, 0.165, TH['seat_bol'], bevel=0.026)


def cart_body(color='car_white', include_wheel=False):
    """High-detail drivable Industrial Electric Plant Utility Cart (Taylor-Dunn / Cushman style):
    Sculpted molded front nose cowl with LED headlights & rubber bumper, ribbed rubber floor mat &
    aluminum pedals, contoured dashboard with 2K backlit EV battery/speed LCD panel, key switch & F/N/R
    selector, stitched marine-vinyl 2-person seat with bolsters, tubular steel canopy with woven
    headliner, rearview & side mirrors, amber safety strobe beacon, and rear diamond-plate cargo bed!"""
    mb = MB('carb_%s_cart' % color)
    # Heavy powder-coated steel chassis frame + lower rocker skirts + rubber front/rear bumpers
    box(mb, 0.0, 0.0, 0.26, 2.70, 1.24, 0.14, 'steel_dark')
    _rbox(mb, 1.38, 0.0, 0.36, 0.12, 1.30, 0.16, 'car_rubber', bevel=0.025)
    _rbox(mb, -1.38, 0.0, 0.36, 0.12, 1.30, 0.16, 'car_rubber', bevel=0.025)
    # Walk-in ribbed rubber footwell mat + sculpted brushed-aluminum accelerator & brake pedals
    box(mb, 0.45, 0.0, 0.40, 0.85, 1.16, 0.03, 'car_carpet', uvs=1.4)
    for py_p, pw_p, ph_p in ((0.21, 0.065, 0.13), (0.35, 0.105, 0.09)):
        strut(mb, (0.86, py_p, 0.62), (0.78, py_p, 0.50), 0.010, 'steel_dark')
        _rbox(mb, 0.77, py_p, 0.50, 0.020, pw_p, ph_p, 'car_alu', bevel=0.004)
    # Sculpted front cowl & wheel fenders (painted body color)
    _rbox(mb, 0.98, 0.0, 0.64, 0.82, 1.26, 0.48, color, bevel=0.045)
    _rbox(mb, 1.24, 0.0, 0.57, 0.32, 1.22, 0.34, color, bevel=0.035)
    # Front tubular steel brush guard + dark grille recess + twin bright LED headlights + amber turn signals
    box(mb, 1.39, 0.0, 0.56, 0.04, 0.82, 0.16, 'car_carbon')
    for sy_bg in (-0.48, 0.48):
        strut(mb, (1.42, sy_bg, 0.36), (1.44, sy_bg, 0.76), 0.022, 'steel_dark')
    strut(mb, (1.44, -0.50, 0.76), (1.44, 0.50, 0.76), 0.022, 'steel_dark')
    strut(mb, (1.43, -0.50, 0.54), (1.43, 0.50, 0.54), 0.018, 'steel_dark')
    for sy in (-0.44, 0.44):
        box(mb, 1.38, sy, 0.62, 0.06, 0.20, 0.12, 'car_headlight')
        box(mb, 1.37, sy * 1.20, 0.62, 0.06, 0.07, 0.10, 'car_amber')

    # Sculpted Pebbled-Vinyl Utility Cart Dashboard + 2K Backlit EV LCD Display!
    _rbox(mb, 0.64, 0.0, 0.94, 0.30, 1.20, 0.18, 'car_dash_vinyl', bevel=0.024)
    _rbox(mb, 0.52, 0.28, 1.045, 0.10, 0.34, 0.155, 'car_carbon', bevel=0.012)
    # Exact 0..1 UV-mapped 2K Industrial EV LCD Dash (1024x512 = 2:1 aspect!)
    _uv_quad(
        mb,
        (0.468, 0.28 + 0.145, 1.045 - 0.068),
        (0.468, 0.28 - 0.145, 1.045 - 0.068),
        (0.468, 0.28 - 0.145, 1.045 + 0.068),
        (0.468, 0.28 + 0.145, 1.045 + 0.068),
        'car_cart_dash',
    )
    # F/N/R heavy toggle switch + chrome ignition key cylinder + red emergency E-stop mushroom + cupholder + clipboard
    _rbox(mb, 0.49, 0.02, 0.97, 0.036, 0.055, 0.068, 'car_carbon', bevel=0.006)
    strut(mb, (0.47, 0.02, 0.97), (0.43, 0.02, 1.01), 0.009, 'car_chrome')
    _bezel_ring_x(mb, 0.488, 0.095, 0.97, 0.012, 0.018, 0.012, 16, 'car_chrome')
    _cyl_x(mb, 0.468, -0.065, 0.97, 0.019, 0.022, 16, 'paint_red', cap_neg=True)  # EV E-stop button
    ring_wall(mb, 0.58, -0.18, 1.025, 0.036, 0.044, 0.014, 16, 'car_alu')
    _rbox(mb, 0.58, -0.40, 1.038, 0.22, 0.16, 0.014, 'wood', bevel=0.003)
    box(mb, 0.58, -0.40, 1.046, 0.17, 0.125, 0.005, 'paint_white')
    # Steering column (+Y driver side)
    strut(mb, (0.72, 0.30, 0.50), (0.46, 0.30, 1.03), 0.040, 'car_dash_vinyl')
    if include_wheel:
        mb.merge(steerwheel('cart'), 0.44, 0.30, 1.04)

    # Contoured Stitched Marine-Vinyl 2-Seat Bench + Hip Bolster Bars
    box(mb, -0.05, 0.0, 0.40, 0.58, 1.18, 0.34, color)
    _rbox(mb, 0.00, 0.0, 0.805, 0.48, 1.14, 0.14, 'car_leather', bevel=0.028)
    _rbox(mb, -0.22, 0.0, 1.08, 0.14, 1.12, 0.44, 'car_leather_perf', bevel=0.028)
    for sy in (-0.58, 0.58):
        strut(mb, (-0.18, sy, 0.82), (0.18, sy, 0.86), 0.022, 'steel_dark')
        strut(mb, (0.18, sy, 0.86), (0.18, sy, 0.72), 0.022, 'steel_dark')

    # Tubular steel canopy struts + painted roof + soft woven headliner + rearview mirror + side mirrors!
    for sx_p, sy_p in ((0.68, -0.56), (0.68, 0.56), (-0.30, -0.56), (-0.30, 0.56)):
        strut(mb, (sx_p, sy_p, 0.88), (sx_p - (0.12 if sx_p > 0 else 0.0), sy_p, 1.84), 0.026, 'steel_dark')
    _rbox(mb, 0.14, 0.0, 1.865, 1.38, 1.26, 0.06, color, bevel=0.018)
    _rbox(mb, 0.14, 0.0, 1.825, 1.30, 1.18, 0.024, 'car_headliner', bevel=0.006)
    # Interior rearview mirror under canopy header
    strut(mb, (0.52, 0.0, 1.81), (0.48, 0.0, 1.72), 0.010, 'car_rubber')
    _rbox(mb, 0.47, 0.0, 1.71, 0.024, 0.22, 0.062, 'car_carbon', bevel=0.006)
    box(mb, 0.456, 0.0, 1.685, 0.005, 0.205, 0.050, 'car_mirror_glass')
    # Roof amber safety strobe beacon + reflective side mirrors
    cyl(mb, 0.14, 0.0, 1.90, 0.055, 0.04, 14, 'steel_dark', cap_top=True)
    cyl(mb, 0.14, 0.0, 1.94, 0.062, 0.11, 14, 'car_amber', cap_top=True)
    for sy in (-0.64, 0.64):
        _rbox(mb, 0.58, sy, 1.48, 0.055, 0.145, 0.11, 'car_carbon', bevel=0.012)
        box(mb, 0.550, sy, 1.435, 0.006, 0.125, 0.090, 'car_mirror_glass')
    # Windshield surround frame
    box(mb, 0.61, 0.0, 1.04, 0.03, 1.12, 0.03, 'steel_dark')
    box(mb, 0.56, 0.0, 1.78, 0.03, 1.12, 0.03, 'steel_dark')
    # Rear diamond-plate aluminum cargo flatbed + side rails + red toolbox + safety cones
    box(mb, -0.82, 0.0, 0.44, 1.08, 1.24, 0.10, 'metal_plate')
    box(mb, -1.34, 0.0, 0.54, 0.06, 1.24, 0.28, 'steel_galv')
    for sy in (-0.59, 0.59):
        box(mb, -0.82, sy, 0.54, 1.06, 0.05, 0.28, 'steel_galv')
    for sy in (-0.46, 0.46):
        box(mb, -1.38, sy, 0.48, 0.04, 0.18, 0.09, 'car_taillight')
    box(mb, -0.68, -0.22, 0.54, 0.52, 0.30, 0.28, 'cast_iron_red')
    box(mb, -0.68, -0.22, 0.82, 0.16, 0.04, 0.05, 'car_chrome')
    for cy_c in (0.24, 0.42):
        box(mb, -0.96, cy_c, 0.54, 0.22, 0.22, 0.03, 'paint_black')
        cyl(mb, -0.96, cy_c, 0.57, 0.08, 0.34, 10, 'cloth_orange', r_top=0.02, cap_top=True)
        cyl(mb, -0.96, cy_c, 0.72, 0.058, 0.06, 10, 'hivis_reflect', r_top=0.048, cap_top=False)
    return mb


def _car_section(K, s, fbelt, fhw, fbot, fcab):
    """Shared sculpted half cross-section used identically by BOTH car_body() and car_door_left()
    so closed hinged doors sit 100% flush with zero gaps or step seams."""
    L, R = K['L'], K['R']
    cab0, cab1 = K['cab'][0][0], K['cab'][-1][0]
    bed = K.get('bed')
    axles = (K['rear_ax'], K['front_ax'])
    Ra = R + 0.080
    wz = R

    belt, hw, bot = fbelt(s), fhw(s), fbot(s)
    # Use the true plan-view width directly (NO double-taper that turns the nose into a pointy egg!)
    hw_eff = hw

    zs = bot + 0.025
    flare = 0.0
    for ax in axles:
        d = abs(s - ax)
        if d < Ra:
            zs = max(zs, wz + math.sqrt(Ra * Ra - d * d))
            flare = max(flare, 0.032 * math.sqrt(max(0.0, 1.0 - (d / Ra) ** 2)))
        elif d < Ra + 0.14:
            flare = max(flare, 0.014 * (1.0 - (d - Ra) / 0.14))

    k = max(0.0, fcab(s) - belt) if cab0 <= s <= cab1 else 0.0
    c = _sm(k / 0.08)
    hgb = hw_eff * 0.915
    # Realistic per-class greenhouse tumblehome (wide/upright on SUV/pickup/van, sleek on sedan/coupe)
    cab_mid = 0.5 * (cab0 + cab1)
    cab_half = max(0.4, 0.5 * (cab1 - cab0))
    cab_taper = 1.0 - 0.035 * min(1.0, ((s - cab_mid) / cab_half) ** 2)
    tumble_max = K.get('tumble', 0.18)
    tumble = tumble_max * min(1.0, k / 0.42) * (hw_eff / 0.94)
    hgt = max(0.42, (hgb - tumble) * cab_taper)

    # Crisp modern automotive hood sculpting (flat-crowned hood with subtle twin character ridges, NO egg droop!)
    hood_mask = _sm((s - cab1) / 0.25) * _sm((L - 0.10 - s) / 0.22) if s > cab1 else 0.0
    hood_ridge = 0.018 * hood_mask
    belt_s = belt

    nc = [
        (hw_eff * 0.89, belt_s + 0.008),
        (hw_eff * 0.66, belt_s + 0.022 + hood_ridge * 0.7),
        (hw_eff * 0.34, belt_s + 0.030 + hood_ridge),
        (0.0, belt_s + 0.034 + hood_ridge * 0.6),
    ]
    cc = [
        (hgb, belt_s + 0.010),
        (hgt + 0.025, belt_s + 0.86 * k + 0.010),
        (hgt * 0.92, belt_s + 0.98 * k + 0.014),
        (0.0, belt_s + k + 0.028),
    ]
    top = [(nc[i][0] + (cc[i][0] - nc[i][0]) * c, nc[i][1] + (cc[i][1] - nc[i][1]) * c) for i in range(4)]

    # Sculpted 11-point half cross-section with athletic fender flare, crisp shoulder line & subtle lower door tuck
    pts = [
        (0.0, bot),
        (hw_eff * 0.86, zs),
        (hw_eff * 0.965 + flare * 0.5, zs + 0.055),
        (hw_eff * 0.995 + flare, zs + (belt_s - zs) * 0.35),
        (hw_eff * 1.012 + flare * 0.6, zs + (belt_s - zs) * 0.70),
        (hw_eff * 0.978, belt_s - 0.045),
        (hw_eff * 0.935, belt_s),
    ] + top
    if bed and bed[0] <= s <= bed[1]:
        wall = 0.13
        fl = bed[2]
        pts = pts[:7] + [
            (hw_eff * 0.92, belt + 0.008),
            (hw_eff - wall, belt + 0.008),
            (hw_eff - wall, fl),
            (0.0, fl),
        ]
    return dict(s=s, pts=pts, k=k, belt=belt_s, hw=hw_eff, bot=bot, zs=zs,
                inbed=bool(bed and bed[0] <= s <= bed[1]))


def car_door_left(color, kind):
    """Build separate hinged left (driver) door mesh pivoted at its front hinge (0,0,0) in Blender.
    Uses the EXACT same _car_section() profile as car_body() for a 100% flush seam."""
    K = KINDS[kind]
    if K.get('is_cart'):
        mb = MB('cardoor_%s_%s' % (color, kind))
        box(mb, -0.35, 0.0, 0.76, 0.55, 0.03, 0.03, 'steel_dark')
        return mb
    L = K['L']
    fbelt, fhw, fbot, fcab = pchip(K['belt']), pchip(K['hw']), pchip(K['bot']), pchip(K['cab'])
    hx, hy, _, _ = door_hinge(kind)
    s0, s1 = K['doors'][1], K['doors'][0]  # rear -> front of driver door
    mb = MB('cardoor_%s_%s' % (color, kind))

    ns = 18
    S = [s0 + (s1 - s0) * i / (ns - 1) for i in range(ns)]
    secs = []
    for s in S:
        sec = _car_section(K, s, fbelt, fhw, fbot, fcab)
        dx = (s - L / 2.0) - hx
        # Exact slice pts[2..8] matching car_body cutout (2 <= i <= 7)!
        pts = [(y - hy, z) for (y, z) in sec['pts'][2:9]]
        secs.append((dx, pts, sec['k'], sec['belt'], sec['hw']))

    NP = len(secs[0][1])
    for si in range(ns - 1):
        dx0, p0, k0, _, _ = secs[si]
        dx1, p1, k1, _, _ = secs[si + 1]
        sm = 0.5 * (S[si] + S[si + 1])
        kk = 0.5 * (k0 + k1)
        for j in range(NP - 1):
            body_i = j + 2  # matches i = 2..7 in car_body()
            q = [(dx0, p0[j][0], p0[j][1]), (dx1, p1[j][0], p1[j][1]),
                 (dx1, p1[j + 1][0], p1[j + 1][1]), (dx0, p0[j + 1][0], p0[j + 1][1])]
            mat = color
            if K.get('is_police') and (K['doors'][2] <= sm <= K['doors'][0] and 2 <= body_i <= 6):
                mat = 'car_white'
            if body_i == 6 and kk > 0.03:
                mat = 'paint_black'  # flush beltline rubber seal
            elif body_i == 7:
                in_win = any(a <= sm <= b for a, b in K['wins'])
                mat = 'car_glass' if (kk > 0.14 and in_win) else mat
            mb.face(_facing(q, (0.0, 1.0, 0.15)), mat, smooth=True)
            # Inner window frame & upper metal surround (lower door card is sculpted by _add_door_card!)
            if body_i >= 6 and mat != 'car_glass':
                qi = [(dx0, p0[j][0] - 0.045, p0[j][1]), (dx0, p0[j + 1][0] - 0.045, p0[j + 1][1]),
                      (dx1, p1[j + 1][0] - 0.045, p1[j + 1][1]), (dx1, p1[j][0] - 0.045, p1[j][1])]
                mb.face(_facing(qi, (0.0, -1.0, 0.0)), 'car_rubber', smooth=True)

    # Crisp 4.5cm solid door-edge shut-faces (front, rear, bottom) so door looks solid & never paper-thin!
    for (idx_e, want_x) in ((0, -1.0), (ns - 1, 1.0)):
        dxe, pe, _, _, _ = secs[idx_e]
        for j in range(NP - 1):
            qe = [(dxe, pe[j][0], pe[j][1]), (dxe, pe[j][0] - 0.048, pe[j][1]),
                  (dxe, pe[j + 1][0] - 0.048, pe[j + 1][1]), (dxe, pe[j + 1][0], pe[j + 1][1])]
            mb.face(_facing(qe, (want_x, 0.0, 0.0)), 'paint_black', smooth=False)
    for si in range(ns - 1):
        dx0, p0, _, _, _ = secs[si]
        dx1, p1, _, _, _ = secs[si + 1]
        qb = [(dx0, p0[0][0], p0[0][1]), (dx0, p0[0][0] - 0.048, p0[0][1]),
              (dx1, p1[0][0] - 0.048, p1[0][1]), (dx1, p1[0][0], p1[0][1])]
        mb.face(_facing(qb, (0.0, 0.0, -1.0)), 'paint_black', smooth=False)

    # Full sculpted luxury driver interior door card (relative to door hinge!)
    _add_door_card(mb, s0, s1, L, fbelt, fhw, fbot, fcab, side_sign=+1, hx=hx, hy=hy, is_front=True)

    # Exterior handle + Aerodynamic Driver Side Mirror seated flush on exact door skin!
    sh = s0 + (s1 - s0) * 0.24
    sec_h = _car_section(K, sh, fbelt, fhw, fbot, fcab)
    _rbox(mb, (sh - L / 2.0) - hx, sec_h['hw'] * 0.99 - hy + 0.012, sec_h['belt'] - 0.115, 0.16, 0.032, 0.030, 'car_chrome', bevel=0.008)
    sm_x = K['mir']
    sec_m = _car_section(K, sm_x, fbelt, fhw, fbot, fcab)
    mx = (sm_x - L / 2.0) - hx
    my = (sec_m['hw'] * 0.95 + 0.135) - hy
    mz = sec_m['belt'] + 0.100
    strut(mb, (mx + 0.025, sec_m['hw'] * 0.90 - hy, mz - 0.055), (mx + 0.005, my - 0.045, mz - 0.005), 0.024, 'car_carbon')
    _rbox(mb, mx + 0.008, my, mz - 0.005, 0.115, 0.195, 0.108, color, bevel=0.026)
    _rbox(mb, mx - 0.045, my, mz - 0.005, 0.018, 0.180, 0.094, 'car_carbon', bevel=0.008)
    box(mb, mx - 0.055, my + 0.004, mz - 0.045, 0.005, 0.166, 0.080, 'car_mirror_glass')
    return mb


def car_body(color, kind, detail=True, open_driver_door=True):
    """Build sculpted modern car body shell (with wheel wells, interior, bumpers, grille, lights)."""
    K = KINDS[kind]
    if K.get('is_cart'):
        return cart_body(color, include_wheel=(not open_driver_door))
    L, W, R = K['L'], K['W'], K['R']
    mb = MB('carb_%s_%s' % (color, kind))
    fbelt, fhw, fbot = pchip(K['belt']), pchip(K['hw']), pchip(K['bot'])
    fcab = pchip(K['cab'])
    cab0, cab1 = K['cab'][0][0], K['cab'][-1][0]
    d_front, d_mid = K['doors'][0], K['doors'][1]

    # Dense station spacing + EXACT d_mid and d_front stations so driver door cutout aligns to the millimeter!
    ns_base = int(L / 0.055) + 1
    raw_S = [L * i / (ns_base - 1) for i in range(ns_base)]
    if open_driver_door:
        raw_S.extend([d_mid, d_front])
    raw_S.sort()
    S = []
    for sv in raw_S:
        if not S or abs(sv - S[-1]) > 1e-4:
            S.append(sv)
    ns = len(S)

    secs = [_car_section(K, s, fbelt, fhw, fbot, fcab) for s in S]
    NP = len(secs[0]['pts'])
    for si in range(ns - 1):
        A, B = secs[si], secs[si + 1]
        s0, s1 = A['s'], B['s']
        sm = 0.5 * (s0 + s1)
        inbed = A['inbed'] and B['inbed']
        for side in (1, -1):
            for i in range(NP - 1):
                # Cut out driver-side (+1 in Blender -> -Y left in UE) door skin at EXACT [d_mid, d_front]!
                if open_driver_door and side == 1 and d_mid <= sm <= d_front and (2 <= i <= 7):
                    continue

                def P(sec, j):
                    y, z = sec['pts'][j]
                    return (sec['s'] - L / 2.0, side * y, z)

                q = [P(A, i), P(B, i), P(B, i + 1), P(A, i + 1)]
                mat = color
                if K.get('is_police') and ((K['doors'][2] <= sm <= K['doors'][0] and 2 <= i <= 6) or (K['roof'][0] <= sm <= K['roof'][1] and i >= 8)):
                    mat = 'car_white'  # Classic black-and-white police interceptor livery!
                if i == 0:
                    mat = 'paint_black'  # underbody
                elif i == 1:
                    mat = 'paint_black'  # dark side rocker skirt / lower bumper valance
                elif i == 2 and (sm < 0.34 or sm > L - 0.34):
                    mat = 'paint_black'  # front splitter & rear diffuser valance
                kk = 0.5 * (A['k'] + B['k'])
                if i == 6 and kk > 0.03:
                    mat = 'paint_black'  # black rubber beltline window trim
                if i == 7 and kk > 0.14:
                    if any(a <= sm <= b for a, b in K['wins']):
                        mat = 'car_glass'        # tinted side windows
                    elif len(K['wins']) >= 2 and K['wins'][0][1] < sm < K['wins'][-1][0]:
                        mat = 'car_piano_black'  # sleek modern gloss-black B/C intermediate pillars!
                if i == 8 and kk > 0.12 and (sm < K['roof'][0] or sm > K['roof'][1]):
                    mat = 'car_glass'    # raked front windshield & rear glass upper edge (roof rail stays body color!)
                if i == 9 and kk > 0.12 and (sm < K['roof'][0] or sm > K['roof'][1]):
                    mat = 'car_glass'    # raked front windshield & rear glass center
                if inbed and i >= 7:
                    mat = color if i == 7 else 'paint_black'
                    want = (0.0, -side, 0.0) if i == 8 else (0.0, 0.0, 1.0)
                    f = _facing(q, want)
                else:
                    ref = (0.5 * (A['s'] + B['s']) - L / 2.0, 0.0, 0.5 * (A['bot'] + A['belt'] + A['k']) * 0.88)
                    f = _orient(q, ref)
                mb.face(f, mat, smooth=True)

    # Dark recessed driver door-jamb aperture trim (eliminates hollow see-through seam around door!)
    if open_driver_door:
        for (s_jamb, want_x) in ((d_mid, 1.0), (d_front, -1.0)):
            sj = _car_section(K, s_jamb, fbelt, fhw, fbot, fcab)
            jx = s_jamb - L / 2.0
            for i in range(2, 8):
                y0, z0 = sj['pts'][i]
                y1, z1 = sj['pts'][i + 1]
                qj = [(jx, y0, z0), (jx, y0 - 0.06, z0), (jx, y1 - 0.06, z1), (jx, y1, z1)]
                mb.face(_facing(qj, (want_x, 0.0, 0.0)), 'paint_black', smooth=False)
        for si in range(ns - 1):
            A, B = secs[si], secs[si + 1]
            sm = 0.5 * (A['s'] + B['s'])
            if d_mid <= sm <= d_front:
                xa, xb = A['s'] - L / 2.0, B['s'] - L / 2.0
                ya, za = A['pts'][2]
                yb, zb = B['pts'][2]
                qs = [(xa, ya, za), (xb, yb, zb), (xb, yb - 0.06, zb), (xa, ya - 0.06, za)]
                mb.face(_facing(qs, (0.0, 0.0, 1.0)), 'paint_black', smooth=False)

    # Smooth modern curved nose & tail caps (subtle 0.055m automotive bumper crown — NOT a 0.145m balloon!)
    def _cap_bulge(u, z, z_bot):
        return 0.058 * (1.0 - u * u) * (0.45 + 0.55 * _sm((z - z_bot) / 0.32))

    for (sec, front) in ((secs[0], False), (secs[-1], True)):
        sign_x = 1.0 if front else -1.0
        for i in range(NP - 1):
            if sec['inbed'] and i >= 7:
                continue
            y0, z0 = sec['pts'][i]
            y1, z1 = sec['pts'][i + 1]
            ts = (-1.0, -0.76, -0.46, -0.18, 0.0, 0.18, 0.46, 0.76, 1.0)
            for k in range(len(ts) - 1):
                u0, u1 = ts[k], ts[k + 1]
                bulge0 = _cap_bulge(u0, z0, sec['bot'])
                bulge1 = _cap_bulge(u1, z0, sec['bot'])
                bulge0_t = _cap_bulge(u0, z1, sec['bot'])
                bulge1_t = _cap_bulge(u1, z1, sec['bot'])
                bx = sec['s'] - L / 2.0
                q = [
                    (bx + sign_x * bulge0, u0 * y0, z0),
                    (bx + sign_x * bulge1, u1 * y0, z0),
                    (bx + sign_x * bulge1_t, u1 * y1, z1),
                    (bx + sign_x * bulge0_t, u0 * y1, z1),
                ]
                mat = 'paint_black' if i <= 1 else color
                mb.face(_facing(q, (sign_x, 0.0, 0.0)), mat, smooth=True)

    # Flush Exterior A-Pillar Trim (tucked cleanly into windshield edge — zero protruding rods!)
    for sd in (-1, 1):
        s_a0, s_a1 = cab1 - 0.04, K['roof'][1]
        a_pts = []
        for k_ap in range(7):
            sa = s_a0 + (s_a1 - s_a0) * k_ap / 6.0
            sec_a = _car_section(K, sa, fbelt, fhw, fbot, fcab)
            ya, za = sec_a['pts'][8]
            a_pts.append((sa - L / 2.0 - 0.012, sd * (ya - 0.014), za - 0.004))
        tube(mb, a_pts, 0.014, 8, color, caps=True, smooth=True)

    if not detail:
        return mb

    # ---- Recessed wheel wells + visible cabin interior
    _add_wheel_wells(mb, K)
    _add_interior(mb, K, kind=kind, include_wheel=(not open_driver_door))

    # Helper: emit a flush curved fascia strip following the exact front/rear bumper surface!
    def _fascia_strip(bx, sign_x, hw_ref, z_bot_ref, u_pts, z_lo, z_hi, offset_x, mat, smooth=True):
        """Build a 3D flush-seated curved panel following the exact bumper contour from u_pts[0] to u_pts[-1]."""
        front_lo, front_hi, back_lo, back_hi = [], [], [], []
        for u in u_pts:
            y = u * hw_ref
            # Wrap-around curve: pulls smoothly back along the fender as |u| approaches 1.0
            xb_lo = bx + sign_x * (_cap_bulge(min(1.0, abs(u)), z_lo, z_bot_ref) + offset_x)
            xb_hi = bx + sign_x * (_cap_bulge(min(1.0, abs(u)), z_hi, z_bot_ref) + offset_x)
            xi_lo = xb_lo - sign_x * 0.045
            xi_hi = xb_hi - sign_x * 0.045
            front_lo.append((xb_lo, y, z_lo))
            front_hi.append((xb_hi, y, z_hi))
            back_lo.append((xi_lo, y, z_lo))
            back_hi.append((xi_hi, y, z_hi))
        for k in range(len(u_pts) - 1):
            # Front face
            mb.face(_facing([front_lo[k], front_lo[k + 1], front_hi[k + 1], front_hi[k]], (sign_x, 0.0, 0.0)), mat, smooth=smooth)
            # Top & bottom bevel edges
            mb.face(_facing([front_hi[k], front_hi[k + 1], back_hi[k + 1], back_hi[k]], (0.0, 0.0, 1.0)), mat, smooth=False)
            mb.face(_facing([back_lo[k], back_lo[k + 1], front_lo[k + 1], front_lo[k]], (0.0, 0.0, -1.0)), mat, smooth=False)
        # Side end caps
        mb.face(_facing([back_lo[0], front_lo[0], front_hi[0], back_hi[0]], (0.0, -1.0, 0.0)), mat, smooth=False)
        mb.face(_facing([front_lo[-1], back_lo[-1], back_hi[-1], front_hi[-1]], (0.0, 1.0, 0.0)), mat, smooth=False)

    # ---- Flush Integrated Modern Front Fascia (curved to match exact nose bumper — ZERO floating boxes!)
    sec_f0 = secs[-1]
    zf_hood = fbelt(L - 0.14)
    zf_tip = sec_f0['belt']
    z_bot_f = sec_f0['bot']
    hwf = sec_f0['hw']
    xf = L / 2.0

    # 1) Recessed full-width lower bumper air intake dam + clean integrated chin lip + SCULPTED BODY-COLOR BUMPER BEAM!
    intake_lo = z_bot_f + 0.045
    intake_hi = z_bot_f + (0.185 if kind in ('pickup', 'suv', 'van') else 0.145)
    _fascia_strip(xf, +1.0, hwf, z_bot_f, (-0.78, -0.45, 0.0, 0.45, 0.78), intake_lo, intake_hi, 0.012, 'car_piano_black')
    # Subtle lower air-dam horizontal bar
    _fascia_strip(xf, +1.0, hwf, z_bot_f, (-0.74, -0.36, 0.0, 0.36, 0.74),
                  0.5 * (intake_lo + intake_hi) - 0.008, 0.5 * (intake_lo + intake_hi) + 0.008, 0.018, 'paint_black')
    # Clean flush lower front lip (follows bumper curve)
    _fascia_strip(xf, +1.0, hwf, z_bot_f, (-0.88, -0.50, 0.0, 0.50, 0.88), z_bot_f + 0.005, z_bot_f + 0.036, 0.016,
                  'car_carbon' if kind == 'coupe' else 'paint_black')
    # Sculpted body-colored horizontal front bumper beam separating lower air dam from upper grille & headlights!
    bmpr_lo = intake_hi + 0.004
    bmpr_hi = bmpr_lo + (0.095 if kind in ('pickup', 'suv', 'van') else 0.075)
    _fascia_strip(xf, +1.0, hwf, z_bot_f, (-0.98, -0.70, -0.35, 0.0, 0.35, 0.70, 0.98), bmpr_lo, bmpr_hi, 0.034, color)

    # 2) Wide, flush curved modern radiator grille (bright satin-chrome perimeter frame + dark mesh + slats + emblem!)
    gr_u = 0.48 if kind in ('pickup', 'suv', 'van') else 0.44
    gr_hi = zf_tip + 0.018
    gr_lo = max(bmpr_hi + 0.008, gr_hi - (0.28 if kind in ('pickup', 'suv') else 0.20))
    gr_mid = 0.5 * (gr_lo + gr_hi)
    us_gr = (-gr_u, -gr_u * 0.5, 0.0, gr_u * 0.5, gr_u)
    _fascia_strip(xf, +1.0, hwf, z_bot_f, us_gr, gr_lo, gr_hi, 0.016, 'car_piano_black')
    # Bright satin chrome upper, lower & side grille surround frame
    _fascia_strip(xf, +1.0, hwf, z_bot_f, (-gr_u - 0.025, -gr_u * 0.5, 0.0, gr_u * 0.5, gr_u + 0.025), gr_hi - 0.016, gr_hi + 0.008, 0.024, 'car_chrome')
    _fascia_strip(xf, +1.0, hwf, z_bot_f, (-gr_u - 0.015, -gr_u * 0.5, 0.0, gr_u * 0.5, gr_u + 0.015), gr_lo - 0.008, gr_lo + 0.014, 0.024, 'car_chrome')
    # Crisp horizontal grille slats
    for slat_f in (0.26, 0.50, 0.74):
        zs_l = gr_lo + (gr_hi - gr_lo) * slat_f
        _fascia_strip(xf, +1.0, hwf, z_bot_f, (-gr_u * 0.94, 0.0, gr_u * 0.94), zs_l - 0.007, zs_l + 0.007, 0.022, 'car_chrome')
    # Small refined circular chrome emblem centered in grille
    x_emb = xf + _cap_bulge(0.0, gr_mid, z_bot_f) + 0.026
    _cyl_x(mb, x_emb - 0.008, 0.0, gr_mid, 0.040, 0.014, 20, 'car_chrome', cap_pos=True)
    _cyl_x(mb, x_emb - 0.005, 0.0, gr_mid, 0.030, 0.012, 20, 'car_piano_black', cap_pos=True)

    # 3) Flush Sculpted Wrap-Around Headlights (front fascia + side fender wrap-around wing!)
    hl_hi = zf_tip + 0.026
    hl_lo = hl_hi - (0.145 if kind in ('pickup', 'suv', 'van') else 0.115)
    hl_mid = 0.5 * (hl_lo + hl_hi)
    for sd in (-1, 1):
        u_in = sd * (gr_u + 0.025)
        u_mid = sd * 0.76
        u_out = sd * 0.98
        us_hl = (u_in, u_mid, u_out) if sd > 0 else (u_out, u_mid, u_in)
        if K.get('quad_round_lights'):
            _fascia_strip(xf, +1.0, hwf, z_bot_f, us_hl, hl_lo - 0.01, hl_hi + 0.01, 0.018, 'car_piano_black')
            for u_r in (sd * 0.62, sd * 0.80):
                xr_l = xf + _cap_bulge(abs(u_r), hl_mid, z_bot_f) + 0.018
                _bezel_ring_x(mb, xr_l + 0.008, u_r * hwf, hl_mid, 0.046, 0.058, 0.018, 18, 'car_chrome')
                _cyl_x(mb, xr_l - 0.004, u_r * hwf, hl_mid, 0.046, 0.018, 16, 'car_headlight', cap_pos=True)
        else:
            # Smoked dark projector housing flush in front fascia
            _fascia_strip(xf, +1.0, hwf, z_bot_f, us_hl, hl_lo, hl_hi, 0.018, 'car_piano_black')
            # Bright LED projector main lens band
            us_lens = (sd * (gr_u + 0.05), sd * 0.75, sd * 0.90) if sd > 0 else (sd * 0.90, sd * 0.75, sd * (gr_u + 0.05))
            _fascia_strip(xf, +1.0, hwf, z_bot_f, us_lens, hl_lo + 0.022, hl_hi - 0.024, 0.024, 'car_headlight')
            # Crisp upper LED Daytime Running Light signature brow
            _fascia_strip(xf, +1.0, hwf, z_bot_f, us_hl, hl_hi - 0.020, hl_hi - 0.002, 0.026, 'car_headlight')
            # Flush amber corner turn signal wrapping onto fender corner
            us_amb = (sd * 0.88, sd * 0.99) if sd > 0 else (sd * 0.99, sd * 0.88)
            _fascia_strip(xf, +1.0, hwf, z_bot_f, us_amb, hl_lo + 0.014, hl_hi - 0.020, 0.025, 'car_amber')
            # Side-fender wrap-around headlight wing (makes front 3/4 view look unmistakably like a real modern car!)
            sec_hw_f = _car_section(K, L - 0.16, fbelt, fhw, fbot, fcab)
            y_wing = sd * (sec_hw_f['hw'] * 0.965)
            _rbox(mb, xf - 0.14, y_wing, hl_mid + 0.012, 0.24, 0.036, (hl_hi - hl_lo) * 0.72, 'car_piano_black', bevel=0.008)
            _rbox(mb, xf - 0.13, y_wing + sd * 0.008, hl_mid + 0.018, 0.20, 0.024, (hl_hi - hl_lo) * 0.42, 'car_headlight', bevel=0.006)
            _rbox(mb, xf - 0.21, y_wing + sd * 0.010, hl_mid + 0.006, 0.075, 0.022, (hl_hi - hl_lo) * 0.48, 'car_amber', bevel=0.005)
        # Flush lower corner fog-light bezel + LED fog lamp
        us_fog = (sd * 0.66, sd * 0.87) if sd > 0 else (sd * 0.87, sd * 0.66)
        _fascia_strip(xf, +1.0, hwf, z_bot_f, us_fog, intake_lo + 0.018, intake_hi + 0.008, 0.018, 'car_piano_black')
        us_fogl = (sd * 0.70, sd * 0.83) if sd > 0 else (sd * 0.83, sd * 0.70)
        _fascia_strip(xf, +1.0, hwf, z_bot_f, us_fogl, intake_lo + 0.034, intake_hi - 0.010, 0.024, 'car_headlight')

    # Muscle car raised hood power scoop!
    if K.get('hood_scoop'):
        x_sc = L * 0.20
        z_sc = fbelt(L * 0.70) + 0.042
        _rbox(mb, x_sc, 0.0, z_sc, 0.78, 0.44, 0.075, color, bevel=0.020)
        _rbox(mb, x_sc + 0.38, 0.0, z_sc + 0.004, 0.04, 0.36, 0.048, 'car_piano_black', bevel=0.008)

    # Police Interceptor: Heavy steel push-bar (bullbar) + Rooftop Red/Blue LED Lightbar + A-pillar Spotlight!
    if K.get('is_police'):
        # Front steel push-bar
        for py_b in (-0.36, 0.36):
            _rbox(mb, xf + 0.11, py_b, z_bot_f + 0.32, 0.08, 0.045, 0.44, 'steel_dark', bevel=0.010)
        _rbox(mb, xf + 0.13, 0.0, z_bot_f + 0.44, 0.050, 0.78, 0.050, 'steel_dark', bevel=0.010)
        _rbox(mb, xf + 0.13, 0.0, z_bot_f + 0.24, 0.050, 0.78, 0.050, 'steel_dark', bevel=0.010)
        # Rooftop Red/White/Blue LED Lightbar
        x_lb = 0.5 * (K['roof'][0] + K['roof'][1]) - L / 2.0 + 0.10
        z_lb = fcab(0.5 * (K['roof'][0] + K['roof'][1])) + 0.068
        _rbox(mb, x_lb, 0.0, z_lb - 0.026, 0.24, 1.18, 0.030, 'steel_dark', bevel=0.008)
        _rbox(mb, x_lb,  0.34, z_lb + 0.010, 0.20, 0.44, 0.066, 'car_lightbar_red', bevel=0.014)
        _rbox(mb, x_lb, -0.34, z_lb + 0.010, 0.20, 0.44, 0.066, 'car_lightbar_blue', bevel=0.014)
        _rbox(mb, x_lb,  0.00, z_lb + 0.010, 0.20, 0.20, 0.064, 'car_headlight', bevel=0.012)
        # Driver A-pillar chrome searchlight
        strut(mb, (K['mir'] - L / 2.0 + 0.14, hwf * 0.90, zf_hood + 0.05), (K['mir'] - L / 2.0 + 0.22, hwf * 1.02, zf_hood + 0.15), 0.014, 'car_chrome')
        _rbox(mb, K['mir'] - L / 2.0 + 0.24, hwf * 1.04, zf_hood + 0.17, 0.12, 0.12, 0.12, 'car_piano_black', bevel=0.035)
        _cyl_x(mb, K['mir'] - L / 2.0 + 0.29, hwf * 1.04, zf_hood + 0.17, 0.048, 0.018, 14, 'car_headlight', cap_pos=True)

    # Flush Front license plate
    plate = 'ABCDEFGHJKLMNPRSTUVWXYZ'
    tag = '%d%s%s%s%03d' % (
        (len(kind) * 3) % 7 + 1,
        plate[(len(color) * 3) % 23],
        plate[(len(kind) * 5) % 23],
        plate[(len(color) + len(kind)) % 23],
        (len(color) * 137 + len(kind) * 71) % 1000,
    )
    z_pl_f = intake_hi + 0.010
    x_pl_f = xf + _cap_bulge(0.0, z_pl_f, z_bot_f) + 0.020
    _rbox(mb, x_pl_f, 0.0, z_pl_f, 0.016, 0.32, 0.125, 'paint_white', bevel=0.004)
    text(mb, tag, x_pl_f + 0.010, 0.0, z_pl_f + 0.035, 0.048, 0.0, 'paint_black')

    # ---- Flush Sculpted Rear Fascia (curved to match exact tail bumper — ZERO floating taillights!)
    sec_r0 = secs[0]
    zr = sec_r0['belt']
    z_bot_r = sec_r0['bot']
    hwr = sec_r0['hw']
    xr = -L / 2.0
    # Flush rear aerodynamic diffuser + vertical fins
    _fascia_strip(xr, -1.0, hwr, z_bot_r, (-0.82, -0.45, 0.0, 0.45, 0.82), z_bot_r + 0.015, z_bot_r + 0.150, 0.014,
                  'car_carbon' if kind == 'coupe' else 'car_piano_black')
    for fy_d in (-0.30, -0.10, 0.10, 0.30):
        x_fin = xr - _cap_bulge(abs(fy_d) / max(0.3, hwr), z_bot_r + 0.06, z_bot_r) - 0.024
        _rbox(mb, x_fin, fy_d, z_bot_r + 0.065, 0.038, 0.014, 0.085, 'car_piano_black', bevel=0.004)
    # Flush wrap-around LED taillights
    tl_hi = zr - 0.035
    tl_lo = tl_hi - (0.120 if kind in ('pickup', 'suv', 'van') else 0.095)
    for sd in (-1, 1):
        us_tl = (sd * 0.50, sd * 0.76, sd * 0.96) if sd > 0 else (sd * 0.96, sd * 0.76, sd * 0.50)
        _fascia_strip(xr, -1.0, hwr, z_bot_r, us_tl, tl_lo, tl_hi, 0.015, 'car_piano_black')
        us_tll = (sd * 0.52, sd * 0.76, sd * 0.93) if sd > 0 else (sd * 0.93, sd * 0.76, sd * 0.52)
        _fascia_strip(xr, -1.0, hwr, z_bot_r, us_tll, tl_lo + 0.016, tl_hi - 0.016, 0.021, 'car_taillight')
        us_rev = (sd * 0.53, sd * 0.66) if sd > 0 else (sd * 0.66, sd * 0.53)
        _fascia_strip(xr, -1.0, hwr, z_bot_r, us_rev, tl_lo + 0.010, tl_lo + 0.032, 0.023, 'paint_white')
        us_ramb = (sd * 0.88, sd * 0.96) if sd > 0 else (sd * 0.96, sd * 0.88)
        _fascia_strip(xr, -1.0, hwr, z_bot_r, us_ramb, tl_lo + 0.016, tl_hi - 0.018, 0.022, 'car_amber')
        # Lower rear bumper reflector strip
        us_ref = (sd * 0.62, sd * 0.84) if sd > 0 else (sd * 0.84, sd * 0.62)
        _fascia_strip(xr, -1.0, hwr, z_bot_r, us_ref, z_bot_r + 0.175, z_bot_r + 0.198, 0.018, 'car_taillight')
    # Full-width modern LED taillight signature bar on sleek sports coupe & sedan
    if K.get('full_taillight_bar') or kind == 'sedan':
        _fascia_strip(xr, -1.0, hwr, z_bot_r, (-0.54, -0.25, 0.0, 0.25, 0.54), tl_hi - 0.036, tl_hi - 0.016, 0.021, 'car_taillight')
    # Center trunk trim bar & flush rear license plate
    pz = max(z_bot_r + 0.24, tl_lo - 0.12)
    x_pl_r = xr - _cap_bulge(0.0, pz, z_bot_r) - 0.020
    _rbox(mb, x_pl_r, 0.0, pz, 0.016, 0.32, 0.125, 'paint_white', bevel=0.004)
    text(mb, tag, x_pl_r - 0.010, 0.0, pz + 0.035, 0.048, 180.0, 'paint_black')
    _fascia_strip(xr, -1.0, hwr, z_bot_r, (-0.40, 0.0, 0.40), tl_hi + 0.008, tl_hi + 0.024, 0.018, 'car_chrome')

    # Exhaust tips (quad on coupe, dual chrome on sedan/hatch/suv/pickup/muscle/police, single on van/compact)
    ze = z_bot_r + 0.058
    if K.get('quad_exhaust'):
        ex_ys = (-hwr * 0.68, -hwr * 0.54, hwr * 0.54, hwr * 0.68)
    elif K.get('dual_exhaust'):
        ex_ys = (-hwr * 0.62, hwr * 0.62)
    else:
        ex_ys = (-hwr * 0.58,)
    for ey in ex_ys:
        x_ex = xr - _cap_bulge(abs(ey) / max(0.3, hwr), ze, z_bot_r) - 0.035
        tube(mb, [(x_ex + 0.18, ey, ze), (x_ex, ey, ze)], 0.038, 12, 'car_chrome', caps=True)
        tube(mb, [(x_ex + 0.02, ey, ze), (x_ex - 0.006, ey, ze)], 0.028, 10, 'paint_black', caps=True)

    # Sculpted GT Wing / Lip Spoiler / Roof Spoiler / Seated Roof Rails
    if K.get('gt_wing'):
        for wy_s in (-hwr * 0.52, hwr * 0.52):
            _rbox(mb, xr + 0.22, wy_s, zr + 0.09, 0.12, 0.024, 0.16, 'car_piano_black', bevel=0.006)
        _rbox(mb, xr + 0.18, 0.0, zr + 0.18, 0.22, hwr * 1.80, 0.032, 'car_carbon', bevel=0.010)
        for wy_e in (-hwr * 0.90, hwr * 0.90):
            _rbox(mb, xr + 0.18, wy_e, zr + 0.17, 0.26, 0.018, 0.11, color, bevel=0.005)
    elif K.get('spoiler'):
        _rbox(mb, xr + 0.10, 0.0, zr + 0.022, 0.14, hwr * 1.56, 0.032, color, bevel=0.010)
    if K.get('roof_spoiler'):
        sr = K['roof'][0] - 0.08
        sec_rs = _car_section(K, K['roof'][0], fbelt, fhw, fbot, fcab)
        _rbox(mb, sr - L / 2.0, 0.0, sec_rs['pts'][9][1] + 0.014, 0.20, sec_rs['pts'][8][0] * 1.88, 0.040, 'car_piano_black', bevel=0.010)
    if K.get('roof_rails'):
        r0, r1 = K['roof']
        rcx = 0.5 * (r0 + r1) - L / 2.0
        rlen = (r1 - r0) * 0.84
        sec_rm = _car_section(K, 0.5 * (r0 + r1), fbelt, fhw, fbot, fcab)
        rz_base = sec_rm['pts'][8][1] + 0.008
        ry_rail = sec_rm['pts'][8][0] * 0.90
        for sd in (-1, 1):
            # Flush rail bar + front/rear mounting stanchions seated directly on roof edge (ZERO floating!)
            _rbox(mb, rcx, sd * ry_rail, rz_base + 0.028, rlen, 0.034, 0.026, 'steel_dark', bevel=0.008)
            for sx_st in (rcx - rlen * 0.44, rcx + rlen * 0.44):
                _rbox(mb, sx_st, sd * ry_rail, rz_base + 0.012, 0.08, 0.036, 0.028, 'steel_dark', bevel=0.006)

    # Ultra-fine flush door shut lines (0.0035m seam, NOT thick protruding black bars!), handles & passenger mirror
    for sx in K['doors']:
        for sd in (-1, 1):
            sec_d = _car_section(K, sx, fbelt, fhw, fbot, fcab)
            hwx = sec_d['hw']
            zs = sec_d['zs'] + 0.08
            hb = sec_d['belt']
            box(mb, sx - L / 2.0, sd * (hwx * 1.008), zs + 0.02, 0.0035, 0.003, hb - zs - 0.05, 'paint_black')
    for idx_d, (a, b) in enumerate(zip(K['doors'][:-1], K['doors'][1:])):
        for sd in (-1, 1):
            if open_driver_door and sd == 1 and idx_d == 0:
                continue  # driver handle is on hinged cardoor_L
            sx = (a + b) * 0.5 - 0.14
            _rbox(mb, sx - L / 2.0, sd * (fhw(sx) * 1.005 + 0.010), fbelt(sx) - 0.125, 0.15, 0.026, 0.026, 'car_chrome', bevel=0.006)

    # Passenger-side mirror (sd == -1; driver mirror sd == +1 is on hinged cardoor_L unless closed)
    mir_sides = (-1,) if open_driver_door else (-1, 1)
    for sd in mir_sides:
        sx = K['mir']
        mx_m = sx - L / 2.0
        y = sd * (fhw(sx) * 0.96 + 0.135)
        zb = fbelt(sx) + 0.100
        strut(mb, (mx_m + 0.025, sd * fhw(sx) * 0.91, zb - 0.055),
              (mx_m + 0.005, y - sd * 0.045, zb - 0.005), 0.022, 'car_carbon')
        _rbox(mb, mx_m + 0.008, y, zb - 0.005, 0.115, 0.190, 0.102, color, bevel=0.024)
        _rbox(mb, mx_m - 0.045, y, zb - 0.005, 0.018, 0.175, 0.090, 'car_carbon', bevel=0.008)
        box(mb, mx_m - 0.055, y + sd * 0.004, zb - 0.042, 0.005, 0.162, 0.076, 'car_mirror_glass')

    # Articulated Windshield Wipers + Recessed Black Cowl Grille + Shark-Fin Roof Antenna
    wx = cab1 - 0.05 - L / 2.0
    wz_w = fbelt(cab1) + 0.018
    _rbox(mb, wx + 0.06, 0.0, wz_w - 0.008, 0.13, fhw(cab1) * 1.56, 0.020, 'car_rubber', bevel=0.004)
    for (py_piv, py_tip, bl_len) in ((0.06, 0.56, 0.54), (-0.42, 0.04, 0.48)):
        cyl(mb, wx + 0.05, py_piv, wz_w, 0.015, 0.018, 10, 'car_rubber', cap_top=True)
        strut(mb, (wx + 0.05, py_piv, wz_w + 0.014), (wx - 0.02, 0.5 * (py_piv + py_tip), wz_w + 0.032), 0.007, 'car_carbon')
        strut(mb, (wx - 0.02, py_tip - bl_len * 0.5, wz_w + 0.028), (wx - 0.04, py_tip + bl_len * 0.5, wz_w + 0.036), 0.008, 'car_rubber')
    arx = K['roof'][0] + 0.35 - L / 2.0
    arz = fcab(K['roof'][0] + 0.35) + 0.028
    _rbox(mb, arx, 0.0, arz + 0.026, 0.16, 0.040, 0.064, 'car_carbon', bevel=0.010)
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
    """High-detail tire + deep 5-twin-spoke alloy rim + slotted brake rotor & painted caliper."""
    K = KINDS[kind]
    R, tw = K['R'], K['tw']
    h = tw / 2.0
    Rr = R * 0.64  # modern alloy rim size
    mb = MB('wheel_' + kind)
    n = 32
    tr = (R + Rr) / 2.0
    tire = [
        (Rr + 0.008, -h * 0.90), (Rr + 0.045, -h), (R * 0.90, -h),
        (R * 0.965, -h * 0.92), (R * 0.996, -h * 0.64), (R, -h * 0.28),
        (R, h * 0.28), (R * 0.996, h * 0.64), (R * 0.965, h * 0.92),
        (R * 0.90, h), (Rr + 0.045, h), (Rr + 0.008, h * 0.90),
    ]
    _revolve(mb, tire, 'rubber', n, True, ref=lambda am, cen: (tr * math.cos(am), 0.0, tr * math.sin(am)))
    # Deep alloy rim barrel + outer lip
    _revolve(mb, [(Rr + 0.008, h * 0.90), (Rr - 0.018, h * 0.94), (Rr - 0.022, -h * 0.88)],
             'car_chrome', n, True, ref=lambda am, cen: (cen[0] * 4.0, cen[1], cen[2] * 4.0))
    _revolve(mb, [(Rr - 0.022, -h * 0.55), (0.0, -h * 0.55)], 'paint_black', n, False, want=(0, 1, 0))
    # Brake rotor + red/performance caliper
    _revolve(mb, [(0.075, h * 0.08), (Rr * 0.84, h * 0.08), (Rr * 0.84, h * 0.26)],
             'steel', n, False, want=(0, 1, 0))
    box(mb, 0.02, h * 0.18, Rr * 0.58, 0.18, 0.08, 0.11, 'paint_red', rot=0.0)
    # 5 twin-spokes (10 sculpted spokes total!)
    y_o = h * 0.91
    for s_ in range(5):
        base_a = 2 * math.pi * s_ / 5.0 + 0.25
        for sub_a in (-0.13, 0.13):
            a = base_a + sub_a
            ca, sa = math.cos(a), math.sin(a)
            pa = lambda r, off: (r * ca - off * sa, y_o, r * sa + off * ca)
            pb = lambda r, off: (r * ca - off * sa, y_o - 0.04, r * sa + off * ca)
            w0, w1 = 0.013, 0.020
            mb.face(_facing([pa(0.055, -w0), pa(Rr * 0.96, -w1), pa(Rr * 0.96, w1), pa(0.055, w0)], (0, 1, 0)),
                    'car_chrome', smooth=False)
            mb.face(_facing([pa(Rr * 0.96, w1), pa(Rr * 0.96, -w1), pb(Rr * 0.96, -w1), pb(Rr * 0.96, w1)],
                            (ca, 0, sa)), 'steel_dark', smooth=False)
    # Center hub cap + 5 lug nuts
    _revolve(mb, [(0.0, y_o + 0.016), (0.062, y_o + 0.010), (0.075, y_o - 0.008)],
             'steel_dark', n, True, ref=lambda am, cen: (cen[0], -2.0, cen[2]))
    for k in range(5):
        a = 2 * math.pi * k / 5.0
        box(mb, 0.042 * math.cos(a), y_o + 0.008, 0.042 * math.sin(a), 0.014, 0.018, 0.014, 'car_chrome')
    # Outer rim lip ring
    _revolve(mb, [(Rr * 0.95, y_o), (Rr + 0.010, y_o - 0.004), (Rr + 0.010, h * 0.78)],
             'car_chrome', n, True, ref=lambda am, cen: (cen[0] * 0.2, cen[1] - 0.5, cen[2] * 0.2))
    return mb


def wheel_positions(kind):
    """[(x, y, z, steer)] front-left, front-right, rear-left, rear-right (Blender frame)."""
    K = KINDS[kind]
    L = K['L']
    xf, xr = K['front_ax'] - L / 2.0, K['rear_ax'] - L / 2.0
    t = K['track'] / 2.0
    z = K['R']
    return [(xf, t, z, True), (xf, -t, z, True), (xr, t, z, False), (xr, -t, z, False)]


def car_full(color, kind):
    """Static / traffic merged car (body + closed driver door + 4 wheels)."""
    mb = MB('car_%s_%s' % (color, kind))
    mb.merge(car_body(color, kind, detail=True, open_driver_door=False))
    w = wheel(kind)
    for (x, y, z, st) in wheel_positions(kind):
        mb.merge(w, x, y, z, rot=0.0 if y > 0 else math.pi)
    return mb


def vehicle_info(kind):
    K = KINDS[kind]
    L = K['L']
    hx, hy, _, _ = door_hinge(kind)
    sx, sy, sz = steer_pos(kind)
    ex, ey, ez = driver_eye_pos(kind)
    return dict(
        L=L, W=K['W'], R=K['R'], track=K['track'], mass=K['mass'],
        front_x=round(K['front_ax'] - L / 2.0, 3),
        rear_x=round(K['rear_ax'] - L / 2.0, 3),
        door_hinge_x=round(hx, 3),
        door_hinge_y=round(hy, 3),
        steer_x=round(sx, 3), steer_y=round(sy, 3), steer_z=round(sz, 3),
        eye_x=round(ex, 3), eye_y=round(ey, 3), eye_z=round(ez, 3),
        is_cart=bool(K.get('is_cart', False)),
    )
