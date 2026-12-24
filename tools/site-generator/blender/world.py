"""Roads, markings, vehicles, town (LA-style), harbour, power lines, railway."""
import math, random
import numpy as np
from lib import *
from kit import *
from kit2 import *
import hf

Z = 10.0


def smooth_z(pts, win=5, off=0.05):
    zs = [hf.h1(p[0], p[1]) for p in pts]
    out = []
    for i in range(len(zs)):
        a = max(0, i - win)
        b = min(len(zs), i + win + 1)
        out.append(sum(zs[a:b]) / (b - a))
    return [(p[0], p[1], z + off) for p, z in zip(pts, out)]


ROAD_LIST = []   # for markings/other use


def road(asph, mark, pts, width, kind='street', step=6.0, zoff=0.05, flat=None, sidewalk=False, swmat='concrete_new', swin=4, end_z=None):
    pts = catmull(pts, 6) if len(pts) > 2 else pts
    pts = resample(pts, step)
    if flat is not None:
        P3 = [(p[0], p[1], flat + zoff) for p in pts]
        sk, sk_w, sk_m = 0.06, 0.14, 'asphalt'
    else:
        P3 = smooth_z([(p[0], p[1]) for p in pts], swin, zoff)
        if end_z is not None and len(P3) >= 4:
            # Smoothly blend the final 22 m into end_z BEFORE terrain clearance clamp so road never dips under terrain!
            n_blend = min(len(P3) - 1, max(3, int(22.0 / max(1.0, step))))
            for k in range(n_blend):
                idx = len(P3) - 1 - k
                t = 1.0 - (k / float(n_blend))
                s = t * t * (3.0 - 2.0 * t)
                px, py, pz = P3[idx]
                P3[idx] = (px, py, pz * (1.0 - s) + end_z * s)
        # Ensure graded roads NEVER dip below the exact 6m terrain mesh triangles across their full width
        # at vertices AND mid-segment 0.25/0.5/0.75 fractions!
        A = np.asarray([(p[0], p[1]) for p in pts], dtype=np.float64)
        n_ = len(A)
        if n_ >= 2:
            tang = np.zeros_like(A)
            tang[0] = A[1] - A[0]
            tang[-1] = A[-1] - A[-2]
            if n_ > 2:
                tang[1:-1] = A[2:] - A[:-2]
            tl = np.maximum(np.hypot(tang[:, 0], tang[:, 1]), 1e-6)
            nx_, ny_ = -tang[:, 1] / tl, tang[:, 0] / tl
            offs = np.array([-0.62, -0.45, -0.25, 0.0, 0.25, 0.45, 0.62]) * width
            zm = hf.mesh_height_max(A[:, 0:1] + nx_[:, None] * offs[None, :],
                                    A[:, 1:2] + ny_[:, None] * offs[None, :]).max(axis=1)
            # Also check mid-segment 0.25/0.5/0.75 points and lift adjacent endpoints so chords never cut through terrain
            for frac in (0.25, 0.50, 0.75):
                M = A[:-1] * (1.0 - frac) + A[1:] * frac
                mnx = nx_[:-1] * (1.0 - frac) + nx_[1:] * frac
                mny = ny_[:-1] * (1.0 - frac) + ny_[1:] * frac
                ml = np.maximum(np.hypot(mnx, mny), 1e-6)
                mnx /= ml; mny /= ml
                mzm = hf.mesh_height_max(M[:, 0:1] + mnx[:, None] * offs[None, :],
                                         M[:, 1:2] + mny[:, None] * offs[None, :]).max(axis=1)
                zm[:-1] = np.maximum(zm[:-1], mzm)
                zm[1:]  = np.maximum(zm[1:],  mzm)
            P3 = [(P3[i][0], P3[i][1], max(P3[i][2], float(zm[i]) + 0.16)) for i in range(n_)]
        sk, sk_w, sk_m = 1.20, 1.30, 'gravel_white'
    ribbon(asph, P3, width, 'asphalt', uvs=1.0, skirt=sk, skirt_w=sk_w, skirt_mat=sk_m)
    ROAD_LIST.append((P3, width, kind))
    zm = 0.022
    if kind in ('highway', 'street', 'plant'):
        # edge lines
        for sgn in (-1, 1):
            off = sgn * (width / 2 - 0.35)
            Q = _offset(P3, off, zm)
            ribbon(mark, Q, 0.14, 'road_line_white', uvs=1.0)
    if kind == 'highway':
        for sgn in (-1, 1):
            Q = _offset(P3, sgn * 0.14, zm)
            ribbon(mark, Q, 0.12, 'road_line_yellow', uvs=1.0)
        for off in (-width / 4, width / 4):
            Q = _offset(P3, off, zm)
            dash(mark, Q, 3.0, 9.0, 0.14, 'road_line_white')
    elif kind in ('street', 'plant'):
        dash(mark, _offset(P3, 0, zm), 3.0, 6.0, 0.12, 'road_line_yellow')
    if sidewalk:
        for sgn in (-1, 1):
            Q = _offset(P3, sgn * (width / 2 + 1.1), 0.0)
            ribbon(asph, [(q[0], q[1], q[2] + 0.12) for q in Q], 2.0, swmat, uvs=1.0)


def _offset(P3, off, dz):
    out = []
    n = len(P3)
    for i in range(n):
        a = P3[max(0, i - 1)]
        b = P3[min(n - 1, i + 1)]
        d = norm((b[0] - a[0], b[1] - a[1], 0))
        out.append((P3[i][0] - d[1] * off, P3[i][1] + d[0] * off, P3[i][2] + dz))
    return out


def dash(mb, P3, on, off, w, mat):
    # walk along polyline emitting dashes
    acc = 0.0
    state_on = True
    cur = [P3[0]]
    for i in range(len(P3) - 1):
        a, b = P3[i], P3[i + 1]
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        pos = 0.0
        while pos < L:
            lim = (on if state_on else off) - acc
            step = min(lim, L - pos)
            pos += step
            acc += step
            f = pos / L
            p = (a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f)
            if state_on:
                cur.append(p)
            if acc >= (on if state_on else off) - 1e-6:
                if state_on and len(cur) > 1:
                    ribbon(mb, cur, w, mat)
                state_on = not state_on
                acc = 0.0
                cur = [p] if state_on else []
    if state_on and len(cur) > 1:
        ribbon(mb, cur, w, mat)


def crosswalk(mark, x, y, z, ang, width=6.0, n=6):
    c, s = math.cos(ang), math.sin(ang)
    for k in range(n):
        o = (k - (n - 1) / 2) * 0.9
        px, py = x - s * o, y + c * o
        box(mark, px, py, z, 0.45, 3.0 if False else 3.2, 0.012, 'road_line_white', rot=ang)


# ------------------------------------------------------------------- vehicles
def car_old(color='car_white', kind='sedan'):
    mb = MB('car_' + color + '_' + kind)
    L = {'sedan': 4.7, 'suv': 4.8, 'pickup': 5.4, 'van': 5.2, 'bus': 11.0}[kind]
    W = 1.85 if kind != 'bus' else 2.5
    hb = {'sedan': 0.7, 'suv': 0.9, 'pickup': 0.9, 'van': 1.1, 'bus': 1.2}[kind]
    ht = {'sedan': 1.42, 'suv': 1.7, 'pickup': 1.75, 'van': 2.0, 'bus': 3.1}[kind]
    # body (tapered cross-sections)
    box(mb, 0, 0, 0.3, L, W, hb, color)
    # cabin
    cl = {'sedan': 2.5, 'suv': 3.0, 'pickup': 1.9, 'van': 4.0, 'bus': 10.4}[kind]
    cx_ = {'sedan': -0.2, 'suv': -0.3, 'pickup': 0.6, 'van': 0.2, 'bus': 0.0}[kind]
    zb = 0.3 + hb
    top = ht
    a = [(cx_ - cl / 2, -W / 2 + 0.1, zb), (cx_ + cl / 2, -W / 2 + 0.1, zb), (cx_ + cl / 2, W / 2 - 0.1, zb), (cx_ - cl / 2, W / 2 - 0.1, zb)]
    inset = 0.5 if kind in ('sedan', 'suv', 'pickup') else 0.2
    b = [(cx_ - cl / 2 + inset * 1.2, -W / 2 + 0.2, top), (cx_ + cl / 2 - inset, -W / 2 + 0.2, top), (cx_ + cl / 2 - inset, W / 2 - 0.2, top), (cx_ - cl / 2 + inset * 1.2, W / 2 - 0.2, top)]
    for i in range(4):
        j = (i + 1) % 4
        mat = 'car_glass'
        mb.face([a[i], a[j], b[j], b[i]], mat)
    mb.face(b, color)
    mb.face(a[::-1], color)
    # wheels
    for sx_ in (-1, 1):
        for sy_ in (-1, 1):
            if kind == 'bus' and sx_ > 0:
                wx = L * 0.32
            else:
                wx = sx_ * L * (0.32 if kind != 'bus' else 0.32)
            cyl(mb, wx, sy_ * (W / 2 - 0.12), 0.0, 0.34 if kind != 'bus' else 0.5, 0.22, 10, 'rubber', cap_top=True, cap_bot=True) if False else None
            tube(mb, [(wx, sy_ * (W / 2 - 0.25), 0.34 if kind != 'bus' else 0.5), (wx, sy_ * (W / 2 + 0.0), 0.34 if kind != 'bus' else 0.5)], 0.34 if kind != 'bus' else 0.5, 10, 'rubber', caps=True)
    box(mb, L / 2 - 0.02, 0, 0.5, 0.04, W - 0.4, 0.2, 'car_glass')
    for sy_ in (-1, 1):
        box(mb, L / 2, sy_ * (W / 2 - 0.3), 0.7, 0.05, 0.3, 0.14, 'lamp')
        box(mb, -L / 2, sy_ * (W / 2 - 0.3), 0.7, 0.05, 0.3, 0.14, 'led_red')
    return mb


def _interp(tab, t):
    if t <= tab[0][0]:
        return tab[0][1]
    for i in range(len(tab) - 1):
        if t <= tab[i + 1][0]:
            f = (t - tab[i][0]) / max(1e-6, tab[i + 1][0] - tab[i][0])
            f = f * f * (3 - 2 * f)
            return tab[i][1] + (tab[i + 1][1] - tab[i][1]) * f
    return tab[-1][1]


_CAR_PROF = {
    # body top height (rear t=0 .. front t=1), greenhouse roof height over [t0,t1]
    'sedan': dict(L=4.75, W=1.84, body=[(0, 0.80), (0.05, 0.90), (0.14, 0.98), (0.30, 1.0), (0.55, 0.98), (0.72, 0.96), (0.88, 0.90), (0.96, 0.76), (1.0, 0.60)],
                  cab=[(0.27, 1.0), (0.34, 1.22), (0.43, 1.40), (0.53, 1.44), (0.61, 1.40), (0.67, 1.22), (0.73, 0.97)]),
    'suv': dict(L=4.85, W=1.90, body=[(0, 0.95), (0.05, 1.08), (0.14, 1.12), (0.5, 1.12), (0.72, 1.08), (0.88, 1.02), (0.96, 0.84), (1.0, 0.66)],
                cab=[(0.10, 1.12), (0.14, 1.55), (0.22, 1.74), (0.55, 1.76), (0.66, 1.70), (0.74, 1.30), (0.78, 1.10)]),
    'pickup': dict(L=5.4, W=1.95, body=[(0, 0.98), (0.04, 1.04), (0.12, 1.06), (0.48, 1.06), (0.54, 1.10), (0.78, 1.08), (0.9, 1.02), (0.97, 0.84), (1.0, 0.68)],
                   cab=[(0.50, 1.10), (0.54, 1.50), (0.60, 1.74), (0.74, 1.76), (0.80, 1.60), (0.86, 1.25), (0.90, 1.05)]),
}
_CAR_WF = [(0, 0.86), (0.04, 0.95), (0.18, 1.0), (0.84, 1.0), (0.96, 0.92), (1.0, 0.80)]


def car(color='car_white', kind='sedan'):
    if kind not in _CAR_PROF:
        return car_old(color, kind)
    pr = _CAR_PROF[kind]
    L, W = pr['L'], pr['W']
    mb = MB('car_' + color + '_' + kind)
    n = int(L / 0.2)
    sl = L / n
    c0, c1 = pr['cab'][0][0], pr['cab'][-1][0]
    for i in range(n):
        t = (i + 0.5) / n
        x = -L / 2 + t * L
        wf = _interp(_CAR_WF, t)
        top = _interp(pr['body'], t)
        w = W * wf
        # lower body + narrower shoulder
        box(mb, x, 0, 0.30, sl + 0.003, w, top - 0.30 - 0.12, color)
        box(mb, x, 0, top - 0.12, sl + 0.003, w * 0.93, 0.12, color, top=color)
        if c0 <= t <= c1:
            roof = _interp(pr['cab'], t)
            if roof > top + 0.08:
                mid = top + (roof - top) * 0.55
                box(mb, x, 0, top, sl + 0.003, W * 0.86, mid - top, 'car_glass')
                box(mb, x, 0, mid, sl + 0.003, W * 0.76, roof - 0.05 - mid, 'car_glass')
                box(mb, x, 0, roof - 0.05, sl + 0.003, W * 0.72, 0.05, color)
    # wheels (tyres + rim)
    for sx_ in (-1, 1):
        wx = sx_ * L * 0.31
        for sy_ in (-1, 1):
            tube(mb, [(wx, sy_ * (W / 2 - 0.30), 0.34), (wx, sy_ * (W / 2 + 0.0), 0.34)], 0.34, 12, 'rubber', caps=True)
            tube(mb, [(wx, sy_ * (W / 2 - 0.02), 0.34), (wx, sy_ * (W / 2 + 0.02), 0.34)], 0.2, 10, 'steel', caps=True)
    # lights, grille, plates
    for sy_ in (-1, 1):
        box(mb, L / 2 - 0.02, sy_ * (W / 2 - 0.35), 0.62, 0.05, 0.36, 0.11, 'lamp')
        box(mb, -L / 2 + 0.02, sy_ * (W / 2 - 0.33), 0.78, 0.05, 0.34, 0.10, 'led_red')
    box(mb, L / 2 - 0.01, 0, 0.45, 0.05, 0.9, 0.16, 'paint_black')
    return mb

CAR_COLORS = ['car_white', 'car_black', 'car_silver', 'car_red', 'car_blue', 'car_grey', 'car_green']


VEHICLES = []          # drivable vehicles registered for the game: dict(x,y,z,rot,color,kind)
DRIVABLE = False       # when True, place_car registers a drivable vehicle instead of a static prop
CAR_KINDS = ('sedan', 'hatch', 'suv', 'pickup')


def make_cars():
    import cars
    wheels = {k: cars.wheel(k) for k in cars.KINDS}
    for k, w in wheels.items():
        PROPS['wheel_' + k] = w
        PROPS['steerwheel_' + k] = cars.steerwheel(k)
    for c in CAR_COLORS:
        for k in CAR_KINDS:
            body = cars.car_body(c, k, detail=True, open_driver_door=True)
            door = cars.car_door_left(c, k)
            PROPS['carb_%s_%s' % (c, k)] = body
            PROPS['cardoor_%s_%s' % (c, k)] = door
            PROPS['car_%s_%s' % (c, k)] = cars.car_full(c, k)
    PROPS['bus'] = car('car_yellow', 'bus')
    PROPS['van_white'] = cars.car_full('car_white', 'van')
    PROPS['carb_car_white_van'] = cars.car_body('car_white', 'van', detail=True, open_driver_door=True)
    PROPS['cardoor_car_white_van'] = cars.car_door_left('car_white', 'van')
    # Drivable Electric Plant Utility Carts (white & safety-yellow fleet!)
    for cc in ('car_white', 'car_yellow'):
        PROPS['carb_%s_cart' % cc] = cars.car_body(cc, 'cart', detail=True, open_driver_door=True)
        PROPS['cardoor_%s_cart' % cc] = cars.car_door_left(cc, 'cart')
        PROPS['car_%s_cart' % cc] = cars.car_full(cc, 'cart')


def place_car(x, y, z, rot_deg, rng, kinds=CAR_KINDS, force_static=False):
    c = rng.choice(CAR_COLORS)
    k = rng.choices(kinds, weights=[4, 3, 3, 2][:len(kinds)])[0]
    if DRIVABLE and not force_static:
        VEHICLES.append(dict(x=x, y=y, z=z, rot=rot_deg, color=c, kind=k))
    else:
        place('car_%s_%s' % (c, k), x, y, z, rot_deg)

def parking_lot(asph, mark, x0, y0, x1, y1, rng, rows_ax='y', fill=0.7, z=Z, carports=False, lights=True):
    box2(asph, x0, y0, x1, y1, z + 0.03, z + 0.05, 'asphalt', top='asphalt', bottom=False)
    w, d = x1 - x0, y1 - y0
    # stalls along x: double rows with aisles
    stall_w, stall_l = 2.7, 5.4
    aisle = 6.5
    block = 2 * stall_l + aisle
    n_blocks = max(1, int((d - 1.0) // block))
    for b in range(n_blocks):
        ya = y0 + 0.5 + b * block
        for side in (0, 1):
            ys = ya if side == 0 else ya + stall_l + aisle
            n = int((w - 1.0) // stall_w)
            for k in range(n + 1):
                xs = x0 + 0.5 + k * stall_w
                if xs > x1 - 0.3:
                    break
                box2(mark, xs - 0.05, ys, xs + 0.05, ys + stall_l, z + 0.05, z + 0.062, 'road_line_white')
                if k < n and rng.random() < fill:
                    cx_ = xs + stall_w / 2
                    cy_ = ys + stall_l / 2
                    place_car(cx_, cy_, z + 0.05, 90.0 if side == 0 else -90.0, rng)
        if carports:
            for k in range(int(w // 5.8)):
                place('solar_carport', x0 + 3.0 + k * 5.8, ya + stall_l / 2, z + 0.05, 0.0)
                place('solar_carport', x0 + 3.0 + k * 5.8, ya + stall_l + aisle + stall_l / 2, z + 0.05, 180.0)
    if lights:
        for k in range(int(w // 26) + 1):
            for b in range(n_blocks + 1):
                place('lamp_post', x0 + 8 + k * 26, y0 + b * block, z + 0.05, 90.0)


# --------------------------------------------------------------------- town
def house(mb, x, y, rot, rng, z=None):
    z0 = hf.h1(x, y) if z is None else z
    sx, sy = rng.uniform(11, 15), rng.uniform(8, 11)
    wall = rng.choice(['plaster_white', 'plaster_tan', 'plaster_pink', 'plaster_blue', 'plaster_grey', 'plaster_yellow'])
    roof = rng.choice(['tile_roof', 'tile_roof', 'shingle'])
    ops = [O('S', -sx * 0.2, 1.0, 2.1), O('S', sx * 0.1, 2.4, 1.3, sill=0.9, glass=True, mull=1), O('S', sx * 0.32, 2.0, 1.3, sill=0.9, glass=True, mull=1),
           O('N', 0, 1.0, 2.1), O('E', 0, 1.8, 1.2, sill=0.9, glass=True, mull=1), O('W', 0, 1.8, 1.2, sill=0.9, glass=True, mull=1),
           O('N', sx * 0.25, 2.0, 1.2, sill=0.9, glass=True)]
    foundation = 1.2
    box(mb, x, y, z0 - foundation, sx + 0.4, sy + 0.4, foundation + 0.25, 'concrete', rot=rot)
    shell(mb, x, y, sx, sy, z0 + 0.25, 3.2, 0.2, wall, rot, ops=ops, roof=True, floor_mat='tile_floor', slab_t=0.2, roof_mat=wall)
    if rng.random() < 0.55:
        gable(mb, x, y, z0 + 3.45, sx, sy, 2.2, roof, rot, over=0.5, gmat=wall)
    else:
        hip(mb, x, y, z0 + 3.45, sx, sy, 2.0, roof, rot, over=0.5)
    # garage + door
    gx, gy = toL(x, y, rot, sx / 2 + 3.0, -1.0)
    shell(mb, gx, gy, 6.0, 6.0, z0 + 0.25, 3.0, 0.2, wall, rot, ops=[O('S', 0, 4.6, 2.2)], roof=True, floor_mat='concrete', roof_mat=wall, slab_t=0.2)
    # interior: sofa, table, bed boxes
    lx = toL(x, y, rot, -1.0, 0.0)
    for (dx, dy, sx_, sy_, hh, m) in ((-sx * 0.2, 1.8, 2.0, 0.9, 0.8, 'fabric_grey'), (sx * 0.15, 0.0, 1.4, 1.0, 0.75, 'wood'), (-sx * 0.3, -2.0, 2.0, 1.6, 0.5, 'fabric_blue')):
        px, py = toL(x, y, rot, dx, dy)
        box(mb, px, py, z0 + 0.25, sx_, sy_, hh, m, rot=rot)
    # fence/driveway
    dx, dy = toL(x, y, rot, sx / 2 + 3.0, -9.0)
    box(mb, dx, dy, z0 + 0.0, 5.0, 12.0, 0.2, 'concrete_new', rot=rot)
    # palm / tree placements
    px, py = toL(x, y, rot, rng.uniform(-sx / 2, 0), -sy / 2 - 4.5)
    place(rng.choice(['palm_a', 'palm_b', 'tree_broad_a', 'tree_broad_b']), px, py, hf.h1(px, py), rng.uniform(0, 360), rng.uniform(0.8, 1.2))
    return z0


def town(asph, mark, struct, rng):
    """LA-ish grid south of the plant."""
    ys = [-380.0, -500.0, -620.0, -740.0]
    xs = [-420.0, -320.0, -220.0, -120.0, -20.0, 80.0, 180.0]
    for y in ys:
        road(asph, mark, [(xs[0] - 30, y), (xs[-1] + 40, y)], 13.0, 'street', 8.0, sidewalk=True)
    for x in xs:
        road(asph, mark, [(x, ys[0] + 6), (x, ys[-1] - 40)], 11.0, 'street', 8.0, sidewalk=True)
    for ix in range(len(xs) - 1):
        for iy in range(len(ys) - 1):
            bx0, bx1 = xs[ix] + 7.5, xs[ix + 1] - 7.5
            by0, by1 = ys[iy + 1] + 8.0, ys[iy] - 8.0
            if iy == 0 and ix in (1, 2):
                continue  # commercial strip handled separately
            # houses face north & south streets
            n = int((bx1 - bx0) // 17.0)
            for k in range(n):
                hx = bx0 + 9.0 + k * 17.0
                house(struct, hx, by1 - 11.0, 0.0, rng)
                house(struct, hx, by0 + 11.0, math.pi, rng)
            # parked cars on streets
            for k in range(n):
                if rng.random() < 0.6:
                    place_car(bx0 + 6 + k * 17, ys[iy] - 5.5, hf.h1(bx0, ys[iy]), 0.0, rng)
            # street trees (palms line the avenues)
            for k in range(int((bx1 - bx0) // 12)):
                px = bx0 + 3 + k * 12
                place('palm_a' if k % 2 else 'palm_b', px, ys[iy] - 8.2, hf.h1(px, ys[iy]), rng.uniform(0, 360), rng.uniform(0.9, 1.25))
    # commercial strip mall + parking
    sx0, sx1, sy0, sy1 = -310.0, -130.0, -475.0, -392.0
    mall(struct, asph, mark, (sx0 + sx1) / 2, -415.0, 150.0, 26.0, rng)
    parking_lot(asph, mark, -320.0, -480.0, -120.0, -435.0, rng, z=hf.h1(-220, -460) - 0.0, fill=0.55) if False else None
    # gas station
    gas_station(struct, asph, 100.0, -440.0, rng)
    # apartments (mid-rise)
    for k in range(3):
        apartment(struct, -300.0 + k * 90.0, -560.0, rng)
    # billboard
    for (bx, by, ba) in ((-440.0, -300.0, 0.0), (240.0, -380.0, 90.0)):
        place('billboard', bx, by, hf.h1(bx, by), ba)


def mall(struct, asph, mark, cx, cy, sx, sy, rng):
    z0 = hf.h1(cx, cy)
    stores = 6
    w = sx / stores
    box(struct, cx, cy, z0 - 1.0, sx + 1.0, sy + 1.0, 1.0, 'concrete')
    ops = []
    for k in range(stores):
        c = -sx / 2 + (k + 0.5) * w
        ops.append(O('S', c, w - 4.0, 3.4, glass='glass_blue', mull=3))
        ops.append(O('S', c + w / 2 - 1.2, 1.4, 2.2))
        ops.append(O('N', c, 2.0, 2.4))
    shell(struct, cx, cy, sx, sy, z0, 6.5, 0.3, 'plaster_tan', 0.0, ops=ops, parapet=1.2, floor_mat='tile_floor')
    for k in range(1, stores):
        partition(struct, cx - sx / 2 + k * w, cy - sy / 2 + 0.3, cx - sx / 2 + k * w, cy + sy / 2 - 0.3, z0, 6.0, 0.25, 'plaster_white', [(sy / 2, 1.2, 2.2)])
    for k in range(stores):
        px = cx - sx / 2 + (k + 0.5) * w
        box(struct, px, cy - sy / 2 - 0.4, z0 + 4.2, w - 1.0, 0.25, 1.3, ['paint_red', 'paint_blue', 'paint_yellow', 'paint_white', 'paint_red', 'paint_green'][k])
        box(struct, px, cy + 3, z0, 4.0, 1.0, 1.0, 'wood')
        for q in range(3):
            box(struct, px - 3 + q * 2.0, cy + 8.0, z0, 0.3, 4.0, 2.0, 'steel_paint_blue')
        place('ceil_light', px, cy, z0 + 6.2, 0.0) if False else None
        ceiling_lights(struct, px - 3, cy - 4, px + 3, cy + 4, z0 + 6.2, 1, 1, i=2000.0, r=800.0)
    parking_lot(asph, mark, cx - sx / 2 - 5, cy - sy / 2 - 48.0, cx + sx / 2 + 5, cy - sy / 2 - 3.0, rng, z=z0 - 0.04, fill=0.55)


def gas_station(struct, asph, x, y, rng):
    z0 = hf.h1(x, y)
    box(struct, x, y, z0 + 0.0, 46.0, 36.0, 0.1, 'concrete_new')
    # canopy
    for dx in (-8, 8):
        for dy in (-5, 5):
            box(struct, x + dx, y + dy, z0, 0.8, 0.8, 5.6, 'paint_white')
    box(struct, x, y, z0 + 5.6, 24.0, 16.0, 0.9, 'paint_red')
    box(struct, x, y, z0 + 5.4, 24.4, 16.4, 0.22, 'paint_white')
    for k in range(4):
        for sgn in (-1, 1):
            box(struct, x - 6 + k * 4.0, y + sgn * 0.0, z0 + 0.1, 0.9, 0.5, 1.7, 'paint_white') if False else None
        box(struct, x - 6 + k * 4.0, y, z0 + 0.1, 0.9, 0.5, 1.7, 'paint_white')
        box(struct, x - 6 + k * 4.0, y, z0 + 1.0, 0.95, 0.52, 0.6, 'screen')
    ceiling_lights(struct, x - 10, y - 6, x + 10, y + 6, z0 + 5.5, 3, 2, i=3000.0, r=1000.0, every=3)
    shell(struct, x + 14.0, y + 12.0, 14.0, 8.0, z0 + 0.1, 3.8, 0.25, 'plaster_white', 0.0,
          ops=[O('S', 0, 5.0, 2.6, glass='glass_blue', mull=2), O('S', -5, 1.0, 2.1)], parapet=0.6, floor_mat='tile_floor')
    for k in range(4):
        box(struct, x + 14.0 - 4.5 + k * 2.4, y + 12.5, z0 + 0.1, 0.7, 6.0, 1.9, 'steel_paint_blue')
    place('sign_pole', x - 22.0, y - 14.0, z0, 0.0)


def apartment(struct, x, y, rng):
    z0 = hf.h1(x, y)
    sx, sy, fl = 60.0, 18.0, 5
    fh = 3.2
    ops = [O('S', 0, 3.6, 3.0, glass='glass_blue', mull=2), O('N', 0, 2.0, 2.4)]
    for f in range(fl):
        for k in range(8):
            c = -sx / 2 + (k + 0.5) * sx / 8
            if f == 0 and abs(c) < 3:
                continue
            ops.append(O('S', c, 2.2, 1.7, sill=f * fh + 0.8, glass=True, mull=1))
            ops.append(O('N', c, 2.2, 1.7, sill=f * fh + 0.8, glass=True, mull=1))
    holes = [(f * fh, (-sx / 2 + 6, -1.0, -sx / 2 + 6 + (fh / 0.18) * 0.28 - 3.4, 1.0)) for f in range(1, fl)]
    holes = [(f * fh, (-sx / 2 + 1.6 + 3.2, -1.0, -sx / 2 + 1.6 + 3.2 + (fh / 0.18) * 0.28 - 3.2, 1.0)) for f in range(1, fl)]
    shell(struct, x, y, sx, sy, z0, fl * fh, 0.3, rng.choice(['plaster_tan', 'plaster_white', 'plaster_pink']), 0.0, ops=ops, floors=holes, parapet=1.0, floor_mat='carpet')
    for f in range(fl - 1):
        stairs(struct, x - sx / 2 + 1.6, y, z0 + f * fh, z0 + (f + 1) * fh, 1.8, 0.0, 'concrete', rise=fh / round(fh / 0.18), run=0.28)
    for f in range(fl):
        for k in range(8):
            ceiling_lights(struct, x - sx / 2 + 4 + k * 7, y - 2, x - sx / 2 + 8 + k * 7, y + 2, z0 + (f + 1) * fh - 0.05, 1, 1, lm=(k % 4 == 0 and f % 2 == 0), i=1800.0, r=700.0)
    for k in range(10):
        box(struct, x - 25 + k * 5.5, y - sy / 2 - 0.9, z0 + fh * 2, 3.0, 1.6, 0.1, 'steel_dark') if False else None
    for f in range(1, fl):
        for k in range(8):
            c = -sx / 2 + (k + 0.5) * sx / 8
            box(struct, x + c, y - sy / 2 - 0.5, z0 + f * fh - 0.06, 3.0, 1.0, 0.12, 'concrete')
            rail_line(struct, [(x + c - 1.5, y - sy / 2 - 1.0), (x + c + 1.5, y - sy / 2 - 1.0)], z0 + f * fh, 'steel_dark', 1.0, 3.0)


# -------------------------------------------------------------------- harbour
def harbour(struct, wmb, rng):
    # quay platform NE of plant over the water
    qx0, qx1, qy0, qy1 = 285.0, 365.0, 150.0, 215.0
    z = 5.0
    box2(struct, qx0, qy0, qx1, qy1, z - 1.0, z, 'concrete_worn', bottom=True)
    for k in range(int((qx1 - qx0) // 4)):
        box2(struct, qx0 + k * 4, qy0 - 0.3, qx0 + k * 4 + 1.0, qy0 + 0.2, -8.0, z - 1.0, 'concrete')
        for yy in (qy0, qy1):
            box2(struct, qx0 + k * 4, yy - 0.5, qx0 + k * 4 + 1.0, yy + 0.5, -8.0, z - 1.0, 'concrete')
    # fenders, bollards
    for k in range(12):
        box(struct, qx0 + 4 + k * 6.0, qy1 + 0.3, z - 1.0, 0.8, 0.6, 1.2, 'rubber')
        cyl(struct, qx0 + 4 + k * 6.0, qy1 - 1.0, z, 0.35, 0.6, 10, 'steel_dark')
    # connection road deck to plateau
    box2(struct, 276.0, 176.0, qx0 + 1, 196.0, z - 0.5, z + 0.0, 'asphalt')
    # heavy gantry crane (portal)
    for yy in (qy0 + 6.0, qy0 + 22.0):
        for xx in (qx0 + 28.0, qx0 + 54.0):
            box(struct, xx, yy, z, 1.0, 1.0, 22.0, 'paint_yellow') if False else None
    for xx in (qx0 + 28.0,):
        for yy in (qy0 + 8.0, qy0 + 30.0):
            box(struct, xx, yy, z, 1.2, 1.2, 20.0, 'paint_yellow')
            box(struct, xx + 16.0, yy, z, 1.2, 1.2, 20.0, 'paint_yellow')
        box2(struct, xx - 1, qy0 + 7.0, xx + 17.0, qy0 + 31.0, z + 20.0, z + 21.5, 'paint_yellow') if False else None
        box2(struct, xx - 1.0, qy0 + 7.5, xx + 17.0, qy0 + 8.5, z + 19.0, z + 21.0, 'paint_yellow')
        box2(struct, xx - 1.0, qy0 + 29.5, xx + 17.0, qy0 + 30.5, z + 19.0, z + 21.0, 'paint_yellow')
        box2(struct, xx + 6.0, qy0 + 5.0, xx + 8.0, qy0 + 34.0, z + 21.0, z + 22.5, 'paint_yellow')
    # container stacks
    for i in range(6):
        for j in range(3):
            for lv in range(2):
                place(rng.choice(['container_blue', 'container_red', 'container_green', 'container_grey']), qx0 + 8 + i * 6.3, qy1 - 8 - j * 2.6 - 6, z + lv * 2.6, 0.0)
    # ship (cargo vessel) at the north face
    ship(struct, 322.0, 228.0, z - 1.5, rng)
    # breakwaters (rubble mound) curved from NE and SE corners
    for sign in (1, -1):
        pts = [(292.0, sign * 215.0), (340.0, sign * 260.0), (400.0, sign * 300.0), (470.0, sign * 300.0), (520.0, sign * 270.0)]
        bw = catmull(pts, 6)
        bw = resample(bw, 6.0)
        for i in range(len(bw) - 1):
            a, b = bw[i], bw[i + 1]
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            ang = math.atan2(b[1] - a[1], b[0] - a[0])
            # mound = wide low box + armour
            box(struct, mid[0], mid[1], -6.0, 7.0, 22.0, 9.2, 'rock_dark', rot=ang)
            box(struct, mid[0], mid[1], 3.2, 7.0, 7.0, 1.8, 'rock_dark', rot=ang)
        for i in range(0, len(bw) - 1, 1):
            a = bw[i]
            for q in range(3):
                place('tetrapod', a[0] + rng.uniform(-3, 3) , a[1] + rng.uniform(-4, 4) + sign * (q - 1) * 5.0, 1.0 + rng.uniform(-0.5, 2.5), rng.uniform(0, 360), rng.uniform(0.9, 1.3))
        e = bw[-1]
        cyl(struct, e[0], e[1], 4.5, 1.6, 6.0, 12, 'paint_red' if sign > 0 else 'paint_white')
        cyl(struct, e[0], e[1], 10.5, 1.1, 1.8, 10, 'glass')
        cyl(struct, e[0], e[1], 12.3, 1.3, 0.3, 10, 'steel_dark')
        light(e[0], e[1], 11.4, 20000.0, 4000.0, (1.0, 0.2, 0.2) if sign > 0 else (0.2, 1.0, 0.3))


def ship(mb, x, y, z, rng):
    """Cargo ship loft along x."""
    L, W, H = 120.0, 20.0, 12.0
    st = 16
    prof = []
    for i in range(st + 1):
        t = i / st
        w = W / 2 * (1 - (2 * t - 1) ** 6) ** 0.5 if 0 < t < 1 else 0.3
        w = max(0.2, w if t > 0.12 else W / 2 * (t / 0.12) ** 0.7)
        prof.append((x - L / 2 + L * t, w))
    for i in range(st):
        (xa, wa), (xb, wb) = prof[i], prof[i + 1]
        mb.face([(xa, y - wa, z), (xa, y + wa, z), (xb, y + wb, z), (xb, y - wb, z)][::-1], 'paint_red')
        mb.face([(xa, y - wa, z + H), (xb, y - wb, z + H), (xb, y + wb, z + H), (xa, y + wa, z + H)], 'steel_dark')
        mb.face([(xa, y - wa * 0.9, z), (xb, y - wb * 0.9, z), (xb, y - wb, z + H * 0.35), (xa, y - wa, z + H * 0.35)], 'paint_red')
        mb.face([(xa, y - wa, z + H * 0.35), (xb, y - wb, z + H * 0.35), (xb, y - wb, z + H), (xa, y - wa, z + H)], 'paint_black')
        mb.face([(xa, y + wa * 0.9, z), (xa, y + wa, z + H * 0.35), (xb, y + wb, z + H * 0.35), (xb, y + wb * 0.9, z)], 'paint_red')
        mb.face([(xa, y + wa, z + H * 0.35), (xa, y + wa, z + H), (xb, y + wb, z + H), (xb, y + wb, z + H * 0.35)], 'paint_black')
    # superstructure at stern, funnel
    box(mb, x - L / 2 + 14, y, z + H, 16.0, 16.0, 6.0, 'paint_white')
    box(mb, x - L / 2 + 14, y, z + H + 6.0, 12.0, 14.0, 4.0, 'paint_white')
    box(mb, x - L / 2 + 14, y, z + H + 10.0, 10.0, 16.0, 3.0, 'paint_white')
    box(mb, x - L / 2 + 14, y, z + H + 13.0, 12.0, 17.0, 0.5, 'steel_dark')
    cyl(mb, x - L / 2 + 8, y, z + H + 6.0, 2.2, 9.0, 14, 'paint_red')
    # hold covers & containers
    for k in range(6):
        for j in range(3):
            for lv in range(3):
                col = rng.choice(['container_blue', 'container_red', 'container_green', 'container_grey'])
                place(col, x - L / 2 + 28 + k * 11.0, y + (j - 1) * 2.7 + (0 if True else 0), z + H + lv * 2.6, 0.0)
    for k in range(2):
        cyl(mb, x - 5 + k * 40, y, z + H, 0.5, 22.0, 8, 'paint_yellow')


# ---------------------------------------------------------------- power lines
def transmission_line(struct, pts, rng):
    """500 kV Double-Circuit Lattice Towers with triangulated cross-arms, ceramic disc insulator strings,
    twin-bundled catenary conductors, and dual overhead lightning shield wires."""
    towers = []
    for (x, y) in pts:
        z = hf.h1(x, y)
        # Concrete pier footings under all 4 tower legs
        for lx in (-4.2, 4.2):
            for ly in (-4.2, 4.2):
                box(struct, x + lx, y + ly, z - 0.8, 1.35, 1.35, 1.8, 'concrete')
        lattice_mast(struct, x, y, z, 54.0, 9.0, 2.8, 'steel_galv', n=13, bar=0.22)
        # Tapered lightning-arrestor peak ears at top of tower
        for sx in (-1.6, 1.6):
            strut(struct, (x + sx * 0.75, y, z + 52.0), (x + sx, y, z + 56.2), 0.14, 'steel_galv')
            strut(struct, (x, y, z + 53.5), (x + sx, y, z + 56.2), 0.11, 'steel_galv')
        # Triangulated 3-tier 500 kV cross-arms + ribbed porcelain suspension insulator strings + corona rings!
        for zz, wid in ((z + 34.0, 16.0), (z + 41.0, 15.0), (z + 48.0, 13.0)):
            hw = wid * 0.5
            strut(struct, (x - hw, y, zz), (x + hw, y, zz), 0.28, 'steel_galv')
            for s_ in (-1, 1):
                # Upper & lower diagonal truss braces to tower waist
                strut(struct, (x + s_ * 1.6, y, zz + 2.4), (x + s_ * hw, y, zz), 0.16, 'steel_galv')
                strut(struct, (x + s_ * 1.8, y, zz - 1.6), (x + s_ * hw * 0.72, y, zz), 0.14, 'steel_galv')
                # Hanging ceramic disc insulator string (3.0m) + aluminum corona ring
                ix = x + s_ * hw
                cyl(struct, ix, y, zz - 3.0, 0.08, 3.0, 8, 'insulator', cap_top=True)
                for q in range(7):
                    cyl(struct, ix, y, zz - 2.75 + q * 0.36, 0.26, 0.07, 10, 'insulator')
                cyl(struct, ix, y, zz - 3.05, 0.36, 0.09, 10, 'steel', cap_top=True)
        towers.append((x, y, z))

    for (a, b) in zip(towers[:-1], towers[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        # Dual overhead ground / lightning shield wires at tower peak
        for sx in (-1.6, 1.6):
            p0 = (a[0] + sx, a[1], a[2] + 56.2)
            p1 = (b[0] + sx, b[1], b[2] + 56.2)
            pts_g = []
            for k in range(13):
                t = k / 12.0
                sag = 2.6 * (L / 300.0) ** 2 * 4.0 * t * (1.0 - t) * 10.0
                pts_g.append((p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t, p0[2] + (p1[2] - p0[2]) * t - sag))
            tube(struct, pts_g, 0.045, 4, 'steel_galv', caps=False)
        # 6 Twin-bundled 500 kV phase conductors with realistic catenary sag!
        for zz, off in ((34.0, 8.0), (41.0, 7.5), (48.0, 6.5)):
            for s_ in (-1, 1):
                for b_off in (-0.24, 0.24):
                    p0 = (a[0] + s_ * off + b_off, a[1], a[2] + zz - 3.05)
                    p1 = (b[0] + s_ * off + b_off, b[1], b[2] + zz - 3.05)
                    n = 16
                    pts_ = []
                    for k in range(n + 1):
                        t = k / n
                        sag = 3.8 * (L / 300.0) ** 2 * 4.0 * t * (1.0 - t) * 11.5
                        pts_.append((p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t, p0[2] + (p1[2] - p0[2]) * t - sag))
                    tube(struct, pts_, 0.065, 5, 'cable', caps=False)


# ---------------------------------------------------------------- railway
def railway(struct, pts, rng):
    P = resample(catmull(pts, 8), 0.65)
    P3 = smooth_z([(p[0], p[1]) for p in P], 6, 0.0)
    # ballast bed
    Pb = [(p[0], p[1], p[2] + 0.1) for p in resample(catmull(pts, 8), 5.0)]
    Pb = smooth_z([(p[0], p[1]) for p in Pb], 3, 0.1)
    ribbon(struct, Pb, 4.4, 'gravel_white', uvs=1.0)
    for i in range(len(P3) - 1):
        a, b = P3[i], P3[i + 1]
        ang = math.atan2(b[1] - a[1], b[0] - a[0])
        box(struct, a[0], a[1], a[2] + 0.1, 0.25, 2.6, 0.18, 'wood_dark', rot=ang)
    for off in (-0.7175, 0.7175):
        Q = _offset([(p[0], p[1], p[2] + 0.28) for p in P3], off, 0.0)
        # rail as a thin ribbon top (cheap)
        for i in range(0, len(Q) - 1, 6):
            seg = Q[i:i + 7]
            if len(seg) > 1:
                ribbon(struct, [(q[0], q[1], q[2] + 0.17) for q in seg], 0.12, 'steel_rail', uvs=1.0)
                ribbon(struct, [(q[0], q[1], q[2]) for q in seg], 0.2, 'steel_rail', uvs=1.0)
