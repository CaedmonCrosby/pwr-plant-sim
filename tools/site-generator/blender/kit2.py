import math, random
from lib import *
from kit import *


def ring_seg(mb, cx, cy, z0, r_in, r_out, h, a0, a1, mat, cap0=False, cap1=False, cap_top=True, cap_bot=False, in_mat=None):
    P = lambda r, a, z: (cx + r * math.cos(a), cy + r * math.sin(a), z)
    z1 = z0 + h
    im = in_mat or mat
    mb.face([P(r_out, a0, z0), P(r_out, a1, z0), P(r_out, a1, z1), P(r_out, a0, z1)], mat, smooth=True,
            uvs=[(r_out * a0, z0), (r_out * a1, z0), (r_out * a1, z1), (r_out * a0, z1)])
    mb.face([P(r_in, a1, z0), P(r_in, a0, z0), P(r_in, a0, z1), P(r_in, a1, z1)], im, smooth=True,
            uvs=[(r_in * a1, z0), (r_in * a0, z0), (r_in * a0, z1), (r_in * a1, z1)])
    if cap_top:
        mb.face([P(r_in, a0, z1), P(r_in, a1, z1), P(r_out, a1, z1), P(r_out, a0, z1)], mat)
    if cap_bot:
        mb.face([P(r_out, a0, z0), P(r_out, a1, z0), P(r_in, a1, z0), P(r_in, a0, z0)], mat)
    if cap0:
        mb.face([P(r_in, a0, z0), P(r_out, a0, z0), P(r_out, a0, z1), P(r_in, a0, z1)], mat)
    if cap1:
        mb.face([P(r_out, a1, z0), P(r_in, a1, z0), P(r_in, a1, z1), P(r_out, a1, z1)], mat)


def disc_slab(mb, cx, cy, R, z, th, mat, exclude=None, cell=1.0, bottom=True):
    n = int(R / cell) + 1
    for j in range(-n, n):
        y = cy + (j + 0.5) * cell
        run = None
        for i in range(-n, n + 1):
            x = cx + (i + 0.5) * cell
            inside = (i < n) and math.hypot(x - cx, y - cy) < R + 0.15 and not (exclude and exclude(x, y))
            if inside and run is None:
                run = i
            if (not inside) and run is not None:
                box2(mb, cx + run * cell, cy + j * cell, cx + i * cell, cy + (j + 1) * cell, z - th, z, mat, bottom=bottom)
                run = None


def helical_stairs(mb, cx, cy, r_mid, width, a_start, a_end, z0, z1, rise=0.18, mat='concrete', rail_mat='paint_yellow', inner_rail=True):
    n = max(1, int(round((z1 - z0) / rise)))
    r = (z1 - z0) / n
    ri, ro = r_mid - width / 2, r_mid + width / 2
    P = lambda rr, a, z: (cx + rr * math.cos(a), cy + rr * math.sin(a), z)
    da = (a_end - a_start) / n
    sgn = 1 if da > 0 else -1
    for i in range(n):
        a0 = a_start + da * i
        a1 = a0 + da
        zt = z0 + r * (i + 1)
        zb = z0
        top = [P(ri, a0, zt), P(ro, a0, zt), P(ro, a1, zt), P(ri, a1, zt)]
        if sgn < 0:
            top = top[::-1]
        mb.face(top, mat)
        if sgn > 0:
            mb.face([P(ri, a0, zt - r), P(ro, a0, zt - r), P(ro, a0, zt), P(ri, a0, zt)], mat)
            mb.face([P(ro, a0, zb), P(ro, a1, zb), P(ro, a1, zt), P(ro, a0, zt)], mat)
            mb.face([P(ri, a1, zb), P(ri, a0, zb), P(ri, a0, zt), P(ri, a1, zt)], mat)
        else:
            mb.face([P(ro, a0, zt - r), P(ri, a0, zt - r), P(ri, a0, zt), P(ro, a0, zt)], mat)
            mb.face([P(ro, a1, zb), P(ro, a0, zb), P(ro, a0, zt), P(ro, a1, zt)], mat)
            mb.face([P(ri, a0, zb), P(ri, a1, zb), P(ri, a1, zt), P(ri, a0, zt)], mat)
    if inner_rail:
        for k in range(0, n + 1, 3):
            a = a_start + da * k
            zz = z0 + r * k
            strut(mb, P(ri, a, zz), P(ri, a, zz + 1.05), 0.04, rail_mat)
        pts = [P(ri, a_start + da * k, z0 + r * k + 1.05) for k in range(0, n + 1, 2)]
        for a, b in zip(pts[:-1], pts[1:]):
            strut(mb, a, b, 0.05, rail_mat)
    return n


def partition(mb, x0, y0, x1, y1, z, h, t, mat, doors=(), ceil=False):
    """Interior wall between two points; doors = list of (offset from start, width, height)."""
    L = math.hypot(x1 - x0, y1 - y0)
    ang = math.atan2(y1 - y0, x1 - x0)
    c, s = math.cos(ang), math.sin(ang)
    cur = 0.0
    for (off, w, dh) in sorted(doors):
        a, b = off - w / 2, off + w / 2
        for (u0, u1, za, zb) in ((cur, a, 0, h), (a, b, dh, h)):
            if u1 - u0 > 0.01:
                m = (u0 + u1) / 2
                box(mb, x0 + c * m, y0 + s * m, z + za, u1 - u0, t, zb - za, mat, rot=ang)
        cur = b
    if L - cur > 0.01:
        m = (cur + L) / 2
        box(mb, x0 + c * m, y0 + s * m, z, L - cur, t, h, mat, rot=ang)


def pipe_rack_run(mb, x0, y0, x1, y1, z, n=3, spacing=0.9, r=0.18, mats=('steel', 'steel_insulation', 'steel_dark')):
    ang = math.atan2(y1 - y0, x1 - x0)
    nx, ny = -math.sin(ang), math.cos(ang)
    for k in range(n):
        o = (k - (n - 1) / 2) * spacing
        tube(mb, [(x0 + nx * o, y0 + ny * o, z), (x1 + nx * o, y1 + ny * o, z)], r + 0.03 * (k % 3), 8, mats[k % len(mats)])
    # supports
    L = math.hypot(x1 - x0, y1 - y0)
    for k in range(int(L / 3.0) + 1):
        f = min(1.0, k * 3.0 / L)
        px, py = x0 + (x1 - x0) * f, y0 + (y1 - y0) * f
        box(mb, px, py, z - 0.35, 0.18, spacing * n + 0.4, 0.14, 'steel_dark', rot=ang + math.pi / 2 if False else ang)


# -------------------------------------------------- room fillers (interior density)
def fill_room(mb, kind, x0, y0, x1, y1, z, H, rng):
    w, d = x1 - x0, y1 - y0
    if w < 3 or d < 3:
        return
    cxm, cym = (x0 + x1) / 2, (y0 + y1) / 2
    # Architectural polish for every plant interior room: safety-yellow equipment boundary stripes,
    # overhead structural steel I-beams, and a real 3D recessed fire extinguisher cabinet!
    box(mb, cxm, y0 + 0.38, z + 0.012, w - 0.8, 0.08, 0.008, 'paint_yellow')
    box(mb, cxm, y1 - 0.38, z + 0.012, w - 0.8, 0.08, 0.008, 'paint_yellow')
    for bx_i in range(max(1, int(w // 5.5))):
        bx = x0 + 2.5 + bx_i * (w - 4.0) / max(1, int(w // 5.5))
        box(mb, bx, cym, z + H - 0.45, 0.22, d - 0.4, 0.30, 'steel_dark')
    fire_cabinet(mb, x0 + 0.14, y0 + 1.1, z + 1.05, yaw_deg=0.0)
    if kind == 'pumps':
        n = max(1, int((w - 2) // 4.2))
        for i in range(n):
            px = x0 + 1.5 + i * (w - 3) / max(1, n)
            # Concrete housekeeping pads under each pump skid
            box(mb, px, cym - d * 0.15, z, 2.5, 1.3, 0.14, 'concrete')
            box(mb, px, cym + d * 0.20, z, 2.5, 1.3, 0.14, 'concrete')
            pump_h(mb, px, cym - d * 0.15, z + 0.14, 0.0, 1.0, 'steel')
            pump_h(mb, px, cym + d * 0.20, z + 0.14, math.pi, 1.0, 'steel_dark', 'steel')
            # Vertical suction/discharge risers connecting pumps to overhead headers + pressure gauges
            tube(mb, [(px + 0.6, cym - d * 0.15, z + 0.9), (px + 0.6, cym - d * 0.38, z + 2.4)], 0.11, 8, 'steel')
            tube(mb, [(px - 0.6, cym + d * 0.20, z + 0.9), (px - 0.6, cym + d * 0.38, z + 2.4)], 0.11, 8, 'steel')
            cyl(mb, px + 0.6, cym - d * 0.26, z + 1.75, 0.07, 0.04, 8, 'paint_white', cap_top=True)
        # headers
        for (yy, r) in ((cym - d * 0.38, 0.22), (cym + d * 0.38, 0.3)):
            tube(mb, [(x0 + 0.5, yy, z + 2.4), (x1 - 0.5, yy, z + 2.4)], r, 10, 'steel_insulation')
            for i in range(n):
                valve(mb, x0 + 1.5 + i * (w - 3) / max(1, n), yy, z + 2.65, 'paint_red' if i % 2 == 0 else 'steel_dark')
        cable_tray(mb, x0 + 0.4, y0 + 0.5, x1 - 0.4, y0 + 0.5, z + H - 1.2)
    elif kind == 'tanks':
        n = max(1, int(min(w, d) // 4.5)) if min(w, d) > 4.5 else 1
        r = min(1.6, min(w, d) / 3.2)
        for i in range(max(1, int(w // (2 * r + 1.2)))):
            tank_v(mb, x0 + r + 0.8 + i * (2 * r + 1.2), cym, z, r, min(H - 2.5, 6.0), 'steel', base=False, ladder=False)
        pipe_rack_run(mb, x0 + 0.6, y0 + 0.8, x1 - 0.6, y0 + 0.8, z + H - 1.5, 2)
    elif kind == 'hx':
        n = max(1, int(d // 3.2))
        for i in range(n):
            yy = y0 + 1.6 + i * (d - 2.0) / max(1, n)
            tank_h(mb, cxm, yy, z + 0.5, 0.85, min(w - 2, 9.0), 0.0, 'steel')
            box(mb, cxm - min(w - 2, 9.0) / 2 - 0.4, yy, z + 0.5, 0.8, 1.9, 1.9, 'steel_dark')
            valve(mb, cxm, yy, z + 2.4, 'steel')
        pipe_rack_run(mb, x0 + 0.5, y1 - 0.7, x1 - 0.5, y1 - 0.7, z + H - 1.4, 3)
    elif kind == 'elec':
        rows = max(1, int((d - 2.0) // 3.2))
        for r_ in range(rows):
            yy = y0 + 1.2 + r_ * (d - 2.0) / rows
            n = max(1, int((w - 2.0) // 0.9))
            cabinet_row(mb, x0 + 1.0, yy, z, min(n, 16), 0.0, 0.9, 1.0, 2.3, rng.choice(['steel', 'steel_dark', 'steel_paint_green']), screens=(r_ % 2 == 0))
        cable_tray(mb, x0 + 0.5, cym, x1 - 0.5, cym, z + H - 1.0, 0.9)
        for k in range(int(w // 4)):
            cable_tray(mb, x0 + 1.5 + k * 4, y0 + 0.5, x0 + 1.5 + k * 4, y1 - 0.5, z + H - 0.8, 0.45)
    elif kind == 'battery':
        for r_ in range(max(1, int((d - 1.6) // 2.0))):
            yy = y0 + 1.0 + r_ * 2.0
            box2(mb, x0 + 0.8, yy, x1 - 0.8, yy + 0.8, z, z + 0.4, 'steel_dark')
            for k in range(int((w - 1.6) // 0.35)):
                box(mb, x0 + 1.0 + k * 0.35, yy + 0.4, z + 0.4, 0.28, 0.6, 0.55, 'paint_black' if k % 2 else 'steel_dark')
                box(mb, x0 + 1.0 + k * 0.35, yy + 0.4, z + 0.95, 0.28, 0.6, 0.55, 'paint_blue')
    elif kind == 'hvac':
        n = max(1, int(w // 5.5))
        for i in range(n):
            px = x0 + 2.5 + i * (w - 3) / max(1, n)
            box(mb, px, cym, z, 4.0, min(d - 2.0, 3.0), 2.8, 'steel')
            cyl(mb, px, cym, z + 2.8, 0.9, 0.3, 14, 'steel_dark')
            duct(mb, px, cym, px, y1 - 0.3, z + H - 1.6, 1.0, 0.8)
        duct(mb, x0 + 0.5, y1 - 0.8, x1 - 0.5, y1 - 0.8, z + H - 1.0, 1.2, 0.8)
    elif kind == 'valves':
        n = max(1, int((w - 1.2) // 1.9))
        for i in range(n):
            xx = x0 + 1.2 + i * 1.9
            pmat = rng.choice(['steel', 'steel_insulation', 'steel_dark'])
            # Floor anchor flange plate + vertical riser + flanged gate valve + horizontal header
            cyl(mb, xx, y0 + 0.85, z, 0.26, 0.06, 12, 'steel_dark', cap_top=True)
            tube(mb, [(xx, y0 + 0.85, z + 0.06), (xx, y0 + 0.85, z + 3.2), (xx, y1 - 0.85, z + 3.2)], 0.13, 12, pmat)
            # Bolted flanged valve body + handwheel mounted cleanly on riser (no floating black rings!)
            cyl(mb, xx, y0 + 0.85, z + 1.35, 0.20, 0.36, 12, 'steel_dark', cap_top=True, cap_bot=True)
            cyl(mb, xx, y0 + 0.85, z + 1.32, 0.24, 0.05, 12, 'steel', cap_top=True, cap_bot=True)
            cyl(mb, xx, y0 + 0.85, z + 1.68, 0.24, 0.05, 12, 'steel', cap_top=True, cap_bot=True)
            # Horizontal stem + spoked valve handwheel facing into walkway
            tube(mb, [(xx, y0 + 0.85, z + 1.53), (xx, y0 + 1.22, z + 1.53)], 0.03, 8, 'steel')
            hw_mat = 'paint_red' if i % 4 == 0 else 'steel_dark'
            tube(mb, [(xx + 0.18 * math.cos(a), y0 + 1.22, z + 1.53 + 0.18 * math.sin(a)) for a in [k * math.pi / 6 for k in range(13)]], 0.02, 6, hw_mat, caps=False)
            # Ceiling pipe hanger rod
            cyl(mb, xx, cym, z + 3.2, 0.02, H - 3.6, 6, 'steel_dark')
        # Horizontal floor header connecting risers cleanly
        tube(mb, [(x0 + 0.8, y0 + 0.85, z + 0.55), (x1 - 0.8, y0 + 0.85, z + 0.55)], 0.16, 12, 'steel_insulation')
    else:  # storage
        rows = max(1, int((d - 2.0) // 2.2))
        for r_ in range(rows):
            yy = y0 + 1.2 + r_ * 2.2
            for k in range(int((w - 2) // 1.4)):
                box(mb, x0 + 1.0 + k * 1.4, yy, z, 0.1, 1.0, 2.4, 'steel_dark')
            for lv in range(4):
                box2(mb, x0 + 0.9, yy - 0.5, x0 + 1.0 + (int((w - 2) // 1.4)) * 1.4, yy + 0.5, z + 0.3 + lv * 0.65, z + 0.36 + lv * 0.65, 'steel')
            for k in range(int((w - 2) // 1.4)):
                if rng.random() < 0.7:
                    box(mb, x0 + 1.7 + k * 1.4, yy, z + 0.36 + rng.randint(0, 3) * 0.65, 1.0, 0.8, 0.45, rng.choice(['wood', 'cardboard']))
    ceiling_lights(mb, x0 + 0.5, y0 + 0.5, x1 - 0.5, y1 - 0.5, z + H - 0.1, max(1, int(w // 6)), max(1, int(d // 6)), lm=(w * d > 75), i=1150.0, r=780.0, every=3)
