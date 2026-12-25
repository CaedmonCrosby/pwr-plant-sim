"""Real-world layer around SONGS: OSM roads / rails / power lines / buildings / tanks / fences, plus SoCal vegetation.

Everything comes from geo/geo_world.json (OSM, already transformed into the plant frame by geo/extract_world.py)
and sits on the DEM height field (hf.py).  Meshes are split into 700 m tiles so Unreal can cull them.

Not drawn here: anything inside the plant zone (build_all.py builds the plant, PA, internal roads and the switchyard).
"""
import math, json, os, random
import numpy as np
from lib import *
from kit import *
import hf, world, siteb

W = json.load(open(os.path.join(hf.GEO, "geo_world.json")))
MBS = []
_TILES = {}
TS = 700.0
EXT = (hf.GX0 + 12.0, hf.GX1 - 12.0, hf.GY0 + 12.0, hf.GY1 - 12.0)
PLANT = (-82.0, 132.0, -206.0, 206.0)           # plant pad box, everything here is hand built
CORE = (-90.0, 135.0, -176.0, 176.0)
BENCH = (-172.0, -90.0, -150.0, 160.0)          # switchyard bench
ISFSI = (-78.0, 68.0, -348.0, -282.0)


def TM(name, x, y):
    k = (name, int(math.floor(x / TS)), int(math.floor(y / TS)))
    m = _TILES.get(k)
    if m is None:
        m = MB('%s_%d_%d' % (name, k[1] + 10, k[2] + 10))
        _TILES[k] = m
        MBS.append(m)
    return m


def inbox(x, y, b, m=0.0):
    return b[0] - m <= x <= b[1] + m and b[2] - m <= y <= b[3] + m


def inside(x, y):
    return EXT[0] <= x <= EXT[1] and EXT[2] <= y <= EXT[3]


def hz(P):
    A = np.asarray(P, dtype=np.float64)
    return hf.height(A[:, 0], A[:, 1])


def smooth(z, win):
    if win <= 0 or len(z) < 3:
        return z
    k = np.ones(2 * win + 1) / (2 * win + 1)
    zp = np.pad(z, win, mode='edge')
    return np.convolve(zp, k, 'valid')


def dens(pts, step):
    return [(p[0], p[1]) for p in resample([(p[0], p[1]) for p in pts], step)]


def _ground_many(xy):
    """Vectorised terrain height for a list of (x, y) points (used to seat road embankments into the ground)."""
    arr = np.asarray(xy, dtype=np.float64).reshape(-1, 2)
    return hf.height(arr[:, 0], arr[:, 1]).tolist()


def emit(name, P3, width, mat, chunk=10, z_off=0.0, uvs=1.0, skirt=0.0, skirt_w=0.55, skirt_mat=None, ground_fn=None):
    """Emit a 3D polyline ribbon split into spatial tiles with EXACT tangent-continuous seams
    (passes prev_pt / next_pt and cumulative UV run so chunk boundaries weld 100% seamlessly!)."""
    i = 0
    n = len(P3)
    uv_run = 0.0
    while i < n - 1:
        end = min(n, i + chunk)
        seg = P3[i:end]
        if len(seg) < 2:
            break
        prev_pt = P3[i - 1] if i > 0 else None
        next_pt = P3[end] if end < n else None
        m = seg[len(seg) // 2]
        uv_run = ribbon(
            TM(name, m[0], m[1]), seg, width, mat, z_off=z_off, uvs=uvs,
            prev_pt=prev_pt, next_pt=next_pt, uv_start=uv_run,
            skirt=skirt, skirt_w=skirt_w, skirt_mat=skirt_mat, ground_fn=ground_fn,
        )
        if end >= n:
            break
        i = end - 1


def emit_dash(name, P3, on, off, w, mat, chunk=10):
    i = 0
    n = len(P3)
    while i < n - 1:
        seg = P3[i:i + chunk]
        if len(seg) < 2:
            break
        m = seg[len(seg) // 2]
        world.dash(TM(name, m[0], m[1]), seg, on, off, w, mat)
        i += chunk - 1


# ------------------------------------------------------------------ occupancy raster (no veg on top of things)
class Occ:
    def __init__(s):
        s.x0, s.y0, s.res = hf.GX0, hf.GY0, 3.0
        s.nx = int((hf.GX1 - hf.GX0) / s.res) + 2
        s.ny = int((hf.GY1 - hf.GY0) / s.res) + 2
        s.a = np.zeros((s.ny, s.nx), dtype=bool)

    def rect(s, x0, x1, y0, y1):
        i0 = max(0, int((x0 - s.x0) / s.res))
        i1 = min(s.nx, int((x1 - s.x0) / s.res) + 1)
        j0 = max(0, int((y0 - s.y0) / s.res))
        j1 = min(s.ny, int((y1 - s.y0) / s.res) + 1)
        if i1 > i0 and j1 > j0:
            s.a[j0:j1, i0:i1] = True

    def line(s, pts, r):
        for (x, y) in dens(pts, s.res * 1.5):
            s.rect(x - r, x + r, y - r, y + r)

    def at(s, X, Y):
        i = np.clip(((X - s.x0) / s.res).astype(int), 0, s.nx - 1)
        j = np.clip(((Y - s.y0) / s.res).astype(int), 0, s.ny - 1)
        return s.a[j, i]


OCC = Occ()


# ------------------------------------------------------------------ roads
ROADW = {
    'motorway': 18.8, 'motorway_link': 7.5, 'trunk': 12.0, 'primary': 12.0, 'secondary': 10.0, 'tertiary': 8.6,
    'tertiary_link': 6.5, 'unclassified': 7.6, 'residential': 7.0, 'service': 5.2, 'track': 3.8, 'path': 1.8, 'cycleway': 2.4,
}


def _road_prep(r):
    t = r['t']
    hw = t.get('highway')
    if hw not in ROADW or t.get('tunnel') == 'yes':
        return None
    P0 = [(p[0], p[1]) for p in r['pts']]
    if not any(inside(x, y) for x, y in P0):
        return None
    if all(inbox(x, y, PLANT) for x, y in P0):
        return None
    w = ROADW[hw]
    lanes = int(t.get('lanes', '2')) if str(t.get('lanes', '2')).isdigit() else 2
    oneway = t.get('oneway') == 'yes' or hw == 'motorway'
    if hw == 'motorway':
        w = lanes * 3.65 + 4.2
    elif hw in ('tertiary', 'unclassified') and lanes >= 3:
        w = lanes * 3.4 + 1.0
    elif hw == 'service' and t.get('service') == 'parking_aisle':
        w = 6.0
    paved = hw not in ('track', 'path') and t.get('surface') not in ('unpaved', 'dirt', 'ground', 'gravel', 'sand', 'compacted', 'fine_gravel')
    if len(P0) > 2 and polyline_len(P0) / (len(P0) - 1) > 22:
        P0 = [(p[0], p[1]) for p in catmull(P0, 5)]
    P_all = dens(P0, 4.0)
    # hand-built plant ground (pad, switchyard bench, ISFSI) + inner bluff box (leaves OSM mesa service road at x=-162 intact!)
    ACCESS_BLUFF = (-156.0, -76.0, -248.0, -150.0)
    runs, cur = [], []
    for p in P_all:
        valid = (inside(*p)
                 and not inbox(p[0], p[1], PLANT)
                 and not inbox(p[0], p[1], BENCH)
                 and not (hw in ('service', 'track', 'path', 'unclassified') and inbox(p[0], p[1], ACCESS_BLUFF)))
        if valid:
            cur.append(p)
        else:
            if len(cur) >= 3 and polyline_len(cur) >= 14.0:
                runs.append(cur)
            cur = []
    if len(cur) >= 3 and polyline_len(cur) >= 14.0:
        runs.append(cur)
    if not runs:
        return None
    P = max(runs, key=polyline_len)
    return dict(P=P, w=w, hw=hw, lanes=lanes, oneway=oneway, paved=paved, bridge=t.get('bridge') == 'yes', t=t)


ROAD_PREP = []
RAIL_SKIP = {6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17}     # OSM yard / spur fragments that overlapped each other and the plant roads
RAIL_MAIN_TAIL = [(-74.0, -240.0), (-76.0, -200.0), (-76.0, -150.0), (-76.0, -60.0), (-76.0, 40.0), (-76.0, 154.0)]


def _rail_prep(i, r):
    t = r['t']
    if i in RAIL_SKIP or t.get('railway') not in ('rail', 'abandoned', 'disused', None):
        return None
    P0 = [(p[0], p[1]) for p in r['pts']]
    if i == 2:
        # single clean spur entering the plant along its inland edge
        k = [j for j, p in enumerate(P0) if p[1] > -290.0][0]
        P0 = P0[:k] + [(-75.0, -277.0)] + RAIL_MAIN_TAIL
    if not any(inside(x, y) for x, y in P0):
        return None
    if len(P0) > 2 and polyline_len(P0) / (len(P0) - 1) > 30:
        P0 = [(p[0], p[1]) for p in catmull(P0, 5)]
    P = [p for p in dens(P0, 3.0) if inside(*p) and not inbox(p[0], p[1], BENCH)]
    if len(P) < 3:
        return None
    return dict(P=P, bridge=t.get('bridge') == 'yes', t=t)


def _road_mesh_clearance_z(P, w):
    """Return exact maximum terrain-mesh triangle height across the full road cross-section
    (7 lateral samples from -0.58w to +0.58w) at every vertex AND adjacent segment midpoints."""
    A = np.asarray(P, dtype=np.float64)
    n = len(A)
    if n < 2:
        return hf.mesh_height_max(A[:, 0], A[:, 1])
    tang = np.zeros_like(A)
    tang[0] = A[1] - A[0]
    tang[-1] = A[-1] - A[-2]
    if n > 2:
        tang[1:-1] = A[2:] - A[:-2]
    tlen = np.maximum(np.hypot(tang[:, 0], tang[:, 1]), 1e-6)
    nx = -tang[:, 1] / tlen
    ny = tang[:, 0] / tlen
    offs = np.array([-0.58, -0.40, -0.20, 0.0, 0.20, 0.40, 0.58], dtype=np.float64) * w
    # Sample at vertices
    vx = A[:, 0:1] + nx[:, None] * offs[None, :]
    vy = A[:, 1:2] + ny[:, None] * offs[None, :]
    zv = hf.mesh_height_max(vx, vy).max(axis=1)
    # Sample at segment quarter-points & midpoint (prevents terrain ridges/corners between consecutive vertices poking through quads)
    seg = A[1:] - A[:-1]
    slen = np.maximum(np.hypot(seg[:, 0], seg[:, 1]), 1e-6)
    mnx = -seg[:, 1] / slen
    mny = seg[:, 0] / slen
    for frac in (0.25, 0.5, 0.75):
        mid = A[:-1] + seg * frac
        mx = mid[:, 0:1] + mnx[:, None] * offs[None, :]
        my = mid[:, 1:2] + mny[:, None] * offs[None, :]
        zm = hf.mesh_height_max(mx, my).max(axis=1)
        zv[:-1] = np.maximum(zv[:-1], zm)
        zv[1:] = np.maximum(zv[1:], zm)
    return zv


def plan_corridors():
    """Register every road / rail corridor with the height field so the ground is graded under it."""
    n = 0
    ROAD_PREP.clear()
    _PRIO = {'motorway': 0, 'primary': 1, 'secondary': 2, 'tertiary': 3, 'unclassified': 4, 'residential': 5, 'service': 6}
    for r in W['roads']:
        d = _road_prep(r)
        if d is None:
            continue
        ROAD_PREP.append(d)
    ROAD_PREP.sort(key=lambda d: _PRIO.get(d['hw'], 8))
    for d in ROAD_PREP:
        if d['bridge']:
            continue
        P = d['P']
        z = smooth(hz(P), 8 if d['w'] > 9 else 6)
        small = d['hw'] in ('path', 'track', 'cycleway')
        flat_w = 5.0 if small else max(7.0, d['w'] * 0.25 + 5.5)
        hf.add_corridor(P, z, d['w'] / 2 + (1.5 if small else 3.0), flat=flat_w, blend=9.0 if small else 15.0)
        d['zprof'] = z
        n += 1
    # the graded access road into the plant (connects OSM mesa road 29 at (-162.5,-255) smoothly to proad at (-74,-168)!)
    ac_ctrl = [(-162.5, -255.0), (-154.0, -246.0), (-124.0, -234.0), (-102.0, -210.0), (-88.0, -182.0), (-82.0, -170.0), (-74.0, -168.0)]
    ac = dens([(p[0], p[1]) for p in catmull(ac_ctrl, 6)], 3.0)
    z_ac = smooth(hz(ac), 5)
    # Clamp bottom 22 m of access corridor down to PAD grade (Z - 0.04) so its round stamp cap NEVER bulges above proad / BULB_W!
    _pad_z = hf.PAD['z'] - 0.04
    _ds = np.hypot(np.diff([p[0] for p in ac]), np.diff([p[1] for p in ac]))
    _rem = np.concatenate([np.cumsum(_ds[::-1])[::-1], [0.0]])
    _bl = np.clip(1.0 - _rem / 22.0, 0.0, 1.0)
    _bl = _bl * _bl * (3.0 - 2.0 * _bl)
    z_ac = z_ac * (1.0 - _bl) + _pad_z * _bl
    hf.add_corridor(ac, z_ac, 8.2, flat=6.5, blend=15.0)
    # Stamp the west plant road + BULB_W turnaround flat at Z - 0.04 so zero sand ever crosses (-84..-50, -168)
    _junc = dens([(-86.0, -168.0), (-66.0, -168.0), (-50.0, -168.0)], 3.0)
    hf.add_corridor(_junc, np.full(len(_junc), _pad_z), 12.5, flat=5.0, blend=12.0)
    for i, r in enumerate(W['rails']):
        d = _rail_prep(i, r)
        if d is None or d['bridge']:
            continue
        P = d['P']
        hf.add_corridor(P, smooth(hz(P), 12), 3.6, flat=4.5, blend=12.0, kind='rail')
        n += 1
    return n


def build_roads(rng):
    nroad = 0
    for d in ROAD_PREP:
        t = d['t']
        hw, w, lanes, oneway, paved, bridge, P = d['hw'], d['w'], d['lanes'], d['oneway'], d['paved'], d['bridge'], d['P']
        mat = 'asphalt' if paved else 'dirt'
        if hw == 'cycleway':
            mat = 'concrete_new'
        zt = hz(P)
        zmesh = _road_mesh_clearance_z(P, w)
        if bridge:
            n = len(P)
            za = float(zt[:3].mean())
            zb = float(zt[-3:].mean())
            z = za + (zb - za) * np.linspace(0, 1, n)
            z = np.maximum(z, zmesh + 0.14)
        else:
            # Smooth graded profile GUARANTEED >= exact 6m terrain mesh triangle max across full width + 0.15 m
            z_smooth = smooth(np.maximum(zt, zmesh), 5 if w > 9 else 3)
            if 'zprof' in d and len(d['zprof']) == len(P):
                z_base = 0.45 * d['zprof'] + 0.55 * z_smooth
            else:
                z_base = z_smooth
            z = np.maximum(z_base + 0.08, zmesh + 0.15)
        P3 = [(P[i][0], P[i][1], float(z[i])) for i in range(len(P))]
        # Deep grounded shoulder skirts seat every road solidly into terrain with ZERO buried asphalt & ZERO floating edges!
        if bridge:
            emit('GRoad', P3, w, mat, skirt=0.0)
        elif paved:
            sk_mat = 'asphalt' if hw == 'motorway' else 'gravel_white'
            sk_w = 1.45 if hw == 'motorway' else 0.95
            emit('GRoad', P3, w, mat, skirt=0.95, skirt_w=sk_w, skirt_mat=sk_mat, ground_fn=_ground_many)
        else:
            emit('GRoad', P3, w, mat, skirt=0.60, skirt_w=0.65, skirt_mat='dirt', ground_fn=_ground_many)
        OCC.line(P, w / 2 + 2.5)
        nroad += 1
        OCC.line(P, w * 0.5 + 2.5)
        zm = 0.024
        if paved:
            if hw == 'motorway':
                lw = (w - 4.2) / lanes
                left = w / 2 - 1.2
                emit('GMark', world._offset(P3, left, zm), 0.16, 'road_line_yellow')
                emit('GMark', world._offset(P3, -(w / 2 - 3.0), zm), 0.16, 'road_line_white')
                for k in range(1, lanes):
                    emit_dash('GMark', world._offset(P3, left - k * lw, zm), 3.0, 9.0, 0.14, 'road_line_white')
                # Concrete Jersey median barrier along I-5 left (inner) shoulder (non-bridge sections)
                if not bridge:
                    mb_pts = world._offset(P3, w / 2 + 0.25, 0.0)
                    for i in range(0, len(mb_pts) - 1, 2):
                        a = mb_pts[i]
                        b = mb_pts[min(i + 2, len(mb_pts) - 1)]
                        Lseg = math.hypot(b[0] - a[0], b[1] - a[1])
                        if Lseg < 0.3:
                            continue
                        ang = math.atan2(b[1] - a[1], b[0] - a[0])
                        mx, my, mz = (a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5, (a[2] + b[2]) * 0.5
                        tmb = TM('GBridge', mx, my)
                        box(tmb, mx, my, mz - 0.15, Lseg + 0.06, 0.58, 0.32, 'concrete', rot=ang)
                        box(tmb, mx, my, mz + 0.17, Lseg + 0.06, 0.26, 0.68, 'concrete_new', rot=ang)
            elif hw in ('tertiary', 'unclassified', 'secondary', 'primary') and not oneway:
                emit('GMark', world._offset(P3, w / 2 - 0.35, zm), 0.13, 'road_line_white')
                emit('GMark', world._offset(P3, -(w / 2 - 0.35), zm), 0.13, 'road_line_white')
                emit('GMark', world._offset(P3, 0.13, zm), 0.11, 'road_line_yellow')
                emit('GMark', world._offset(P3, -0.13, zm), 0.11, 'road_line_yellow')
            elif hw in ('tertiary', 'unclassified') and oneway:
                emit('GMark', world._offset(P3, w / 2 - 0.35, zm), 0.13, 'road_line_yellow')
                emit('GMark', world._offset(P3, -(w / 2 - 0.35), zm), 0.13, 'road_line_white')
            elif hw == 'residential' and w >= 6.5:
                emit_dash('GMark', world._offset(P3, 0.0, zm), 3.0, 6.0, 0.11, 'road_line_yellow')
            elif hw == 'service' and w >= 5.0 and polyline_len(P) > 40 and t.get('service') != 'parking_aisle':
                emit_dash('GMark', world._offset(P3, 0.0, zm), 2.0, 6.0, 0.1, 'road_line_white')
        if bridge:
            for i in range(0, len(P3) - 1):
                a, b = P3[i], P3[i + 1]
                L = math.hypot(b[0] - a[0], b[1] - a[1])
                ang = math.atan2(b[1] - a[1], b[0] - a[0])
                mx, my, mz = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2
                mb = TM('GBridge', mx, my)
                box(mb, mx, my, mz - 1.6, L + 0.15, w + 0.7, 1.55, 'concrete', rot=ang, bottom=True)
                nx_, ny_ = -math.sin(ang), math.cos(ang)
                for sg in (-1, 1):
                    box(mb, mx + nx_ * sg * (w / 2 + 0.2), my + ny_ * sg * (w / 2 + 0.2), mz, L + 0.1, 0.4, 0.95, 'concrete', rot=ang)
                if i % 6 == 3:
                    gz0 = hf.h1(mx, my)
                    if mz - 1.6 - gz0 > 1.2:
                        for sg in (-1, 1):
                            cyl(mb, mx + nx_ * sg * (w / 2 - 1.5), my + ny_ * sg * (w / 2 - 1.5), gz0 - 0.5, 0.85, mz - 1.6 - gz0 + 0.5, 12, 'concrete')
        # traffic
        if paved and hw in ('motorway', 'tertiary', 'unclassified', 'secondary', 'primary', 'residential'):
            put_traffic(rng, P3, w, hw, oneway, lanes)
    return nroad


TRAFFIC = []   # moving traffic lanes: dict(pts=[(x,y,z)], v=m/s, gap=m)


def put_traffic(rng, P3, w, hw, oneway, lanes):
    """Register moving traffic lanes (driven in the game by APWRTraffic) instead of static cars."""
    if hw != 'residential' and len(P3) >= 3 and polyline_len([(p[0], p[1]) for p in P3]) > 120.0:
        if hw == 'motorway':
            lw = (w - 4.2) / lanes
            for ln in range(lanes):
                off = (w / 2 - 1.2) - (ln + 0.5) * lw
                pts = world._offset(P3, off, 0.0)
                TRAFFIC.append(dict(pts=pts, v=31.0 - 2.2 * ln, gap=58.0 + 14.0 * ln))
        else:
            v = {'tertiary': 15.0, 'unclassified': 12.0, 'secondary': 17.0, 'primary': 20.0}[hw]
            gap = {'tertiary': 140.0, 'unclassified': 190.0, 'secondary': 110.0, 'primary': 90.0}[hw]
            TRAFFIC.append(dict(pts=world._offset(P3, -(w / 4), 0.0), v=v, gap=gap))
            if not oneway:
                rev = list(reversed(P3))
                TRAFFIC.append(dict(pts=world._offset(rev, -(w / 4), 0.0), v=v, gap=gap))
    # parked cars along residential kerbs
    if hw == 'residential':
        acc = 0.0
        for i in range(len(P3) - 1):
            a, b = P3[i], P3[i + 1]
            d = math.hypot(b[0] - a[0], b[1] - a[1])
            acc += d
            if acc > 26.0:
                acc = 0.0
                if rng.random() < 0.55:
                    ang = math.atan2(b[1] - a[1], b[0] - a[0])
                    sd = rng.choice((-1, 1))
                    off = sd * (w / 2 - 1.1)
                    world.place_car(a[0] - math.sin(ang) * off, a[1] + math.cos(ang) * off, a[2], math.degrees(ang) + (0 if sd < 0 else 180), rng)


# ------------------------------------------------------------------ railways
def build_rails(rng):
    n = 0
    # road centrelines for level crossings (rails stop short of the asphalt — includes plant roads & BULB_W!)
    roads = [(np.asarray(d['P']), d['w'] / 2 + 2.0) for d in ROAD_PREP if not d['bridge']]
    roads.append((np.asarray(dens([(-88.0, -168.0), (108.0, -168.0)], 3.0)), 7.2))
    roads.append((np.asarray([(-66.0, -168.0)]), 13.0))
    roads.append((np.asarray(dens([(-68.0, 159.0), (106.0, 159.0)], 3.0)), 6.0))
    _ac_pts = catmull([(-162.0, -250.0), (-124.0, -238.0), (-102.0, -214.0), (-88.0, -189.0), (-84.0, -168.0)], 6)
    roads.append((np.asarray(dens([(p[0], p[1]) for p in _ac_pts], 3.0)), 6.5))
    for i, r in enumerate(W['rails']):
        d = _rail_prep(i, r)
        if d is None:
            continue
        P, t, bridge = d['P'], d['t'], d['bridge']
        zt = hz(P)
        if bridge:
            za, zb = float(zt[:3].mean()), float(zt[-3:].mean())
            z = np.maximum(za + (zb - za) * np.linspace(0, 1, len(P)), zt)
        else:
            z = smooth(zt, 12)
        P3all = [(P[k][0], P[k][1], float(z[k]) + 0.14) for k in range(len(P))]
        # drop the samples that fall on a road, split into runs
        keep = []
        for (x, y, zz) in P3all:
            on_road = False
            for (RP, rw) in roads:
                if RP[:, 0].min() - rw > x or RP[:, 0].max() + rw < x or RP[:, 1].min() - rw > y or RP[:, 1].max() + rw < y:
                    continue
                if np.min(np.hypot(RP[:, 0] - x, RP[:, 1] - y)) < rw:
                    on_road = True
                    break
            keep.append(not on_road)
        runs, cur = [], []
        for p, k in zip(P3all, keep):
            if k:
                cur.append(p)
            else:
                if len(cur) > 2:
                    runs.append(cur)
                cur = []
        if len(cur) > 2:
            runs.append(cur)
        for run in runs:
            build_track(run)
        OCC.line(P, 6.0)
        P3 = P3all
        if bridge:
            for i in range(0, len(P3) - 1, 2):
                a, b = P3[i], P3[min(i + 2, len(P3) - 1)]
                ang = math.atan2(b[1] - a[1], b[0] - a[0])
                mx, my, mz = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2
                box(TM('GBridge', mx, my), mx, my, mz - 1.8, math.hypot(b[0] - a[0], b[1] - a[1]) + 0.1, 5.2, 'concrete', rot=ang, bottom=True)
        n += 1
    return n


def build_track(P3):
    emit('GRail', P3, 4.6, 'gravel_white', chunk=12)
    nrm = lambda P: world._offset(P, 0.0, 0.0)
    L = polyline_len(P3)
    # sleepers every 0.8 m (flat quads), rails as thin steel members
    i = 0
    acc = 0.0
    for i in range(len(P3) - 1):
        a, b = P3[i], P3[i + 1]
        d = math.hypot(b[0] - a[0], b[1] - a[1])
        if d < 1e-6:
            continue
        ux, uy = (b[0] - a[0]) / d, (b[1] - a[1]) / d
        mb = TM('GRail', a[0], a[1])
        t_ = -acc
        while t_ < d:
            if t_ >= 0:
                f = t_ / d
                cx, cy, cz = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f
                h = 1.3
                p0 = (cx - uy * h + ux * 0.13, cy + ux * h + uy * 0.13, cz + 0.07)
                p1 = (cx + uy * h + ux * 0.13, cy - ux * h + uy * 0.13, cz + 0.07)
                p2 = (cx + uy * h - ux * 0.13, cy - ux * h - uy * 0.13, cz + 0.07)
                p3 = (cx - uy * h - ux * 0.13, cy + ux * h - uy * 0.13, cz + 0.07)
                mb.face([p0, p1, p2, p3], 'wood_dark')
            t_ += 0.8
        acc = (acc + d) % 0.8
    for off in (-0.7175, 0.7175):
        Q = world._offset(P3, off, 0.0)
        j = 0
        while j < len(Q) - 1:
            seg = Q[j:j + 3]
            if len(seg) > 1:
                strut(TM('GRail', seg[0][0], seg[0][1]), (seg[0][0], seg[0][1], seg[0][2] + 0.15), (seg[-1][0], seg[-1][1], seg[-1][2] + 0.15), 0.12, 'steel_rail', h=0.2)
            j += 2


# ------------------------------------------------------------------ power
def nearest_line_dir(x, y):
    best = (1e18, (1.0, 0.0), None)
    for li, l in enumerate(W['lines']):
        P = l['pts']
        for i in range(len(P) - 1):
            ax, ay = P[i]
            bx, by = P[i + 1]
            dx, dy = bx - ax, by - ay
            L2 = dx * dx + dy * dy
            if L2 < 1e-9:
                continue
            t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / L2))
            d = (x - ax - t * dx) ** 2 + (y - ay - t * dy) ** 2
            if d < best[0]:
                L = math.sqrt(L2)
                best = (d, (dx / L, dy / L), li)
    return best


def _build_hv_lattice_tower(mb, x, y, z, tx, ty, px, py):
    """Authentic SoCal Edison 230 kV double-circuit waisted steel lattice transmission tower."""
    # Profile stations: (height_m, half_width_along_line, half_width_across_line)
    # Flared 4-leg skirt -> slender waist -> straight upper cage
    stations = [
        (0.0,  4.2, 4.2),
        (4.0,  3.5, 3.5),
        (8.0,  2.85, 2.85),
        (12.0, 2.30, 2.30),
        (17.0, 1.95, 1.95),
        (22.0, 1.68, 1.68),
        (27.0, 1.50, 1.50),
        (32.0, 1.42, 1.42),
        (37.0, 1.34, 1.34),
        (42.0, 1.25, 1.25),
    ]

    def corner(st_h, st_u, st_v, su, sv):
        return (
            x + tx * (su * st_u) + px * (sv * st_v),
            y + ty * (su * st_u) + py * (sv * st_v),
            z + st_h,
        )

    # 1) Concrete pier footings embedded deep into sloped terrain so no leg ever floats
    for su in (-1, 1):
        for sv in (-1, 1):
            fx, fy, _ = corner(0.0, 4.2, 4.2, su, sv)
            gz = min(z, hf.h1(fx, fy))
            cyl(mb, fx, fy, gz - 2.2, 0.52, (z + 0.55) - (gz - 2.2), 8, 'concrete', r_top=0.40, cap_top=True)
            # Steel base shoe plate
            cyl(mb, fx, fy, z + 0.55, 0.34, 0.14, 8, 'steel_dark', cap_top=True)

    # 2) Continuous 4 corner angle-iron legs + horizontal girts + X-bracing diagonals on all 4 faces
    faces = [((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))]
    for i in range(len(stations) - 1):
        h0, u0, v0 = stations[i]
        h1, u1, v1 = stations[i + 1]
        leg_w = 0.24 if i < 3 else (0.19 if i < 6 else 0.16)
        brace_w = 0.11 if i < 3 else 0.085
        for su in (-1, 1):
            for sv in (-1, 1):
                strut(mb, corner(h0, u0, v0, su, sv), corner(h1, u1, v1, su, sv), leg_w, 'steel_galv')
        for (a_u, a_v), (b_u, b_v) in faces:
            p00 = corner(h0, u0, v0, a_u, a_v)
            p10 = corner(h0, u0, v0, b_u, b_v)
            p01 = corner(h1, u1, v1, a_u, a_v)
            p11 = corner(h1, u1, v1, b_u, b_v)
            # Horizontal girt at top of bay + X-bracing
            strut(mb, p01, p11, brace_w, 'steel_galv')
            strut(mb, p00, p11, brace_w, 'steel_galv')
            strut(mb, p10, p01, brace_w, 'steel_galv')

    # 3) Twin tapered lightning-shield peak ears rising above the top cage (z+42 -> z+46.8)
    for sv in (-1, 1):
        tip = (x + px * (sv * 1.55), y + py * (sv * 1.55), z + 46.8)
        for su in (-1, 1):
            strut(mb, corner(42.0, 1.25, 1.25, su, sv), tip, 0.12, 'steel_galv')
            strut(mb, corner(42.0, 1.25, 1.25, su, -sv), tip, 0.08, 'steel_galv')
        cyl(mb, tip[0], tip[1], tip[2], 0.045, 0.65, 6, 'steel_galv', r_top=0.02, cap_top=True)

    # 4) 3-tier triangulated tapered steel truss cross-arms + ribbed porcelain suspension insulator strings
    arm_tiers = (
        (29.5, 5.8, 1.46),
        (35.5, 6.6, 1.38),
        (41.5, 5.1, 1.26),
    )
    for hh, hw, cage_w in arm_tiers:
        zz = z + hh
        for sv in (-1, 1):
            tip_pt = (x + px * (sv * hw), y + py * (sv * hw), zz)
            mid_lo = (x + px * (sv * (cage_w + (hw - cage_w) * 0.52)), y + py * (sv * (cage_w + (hw - cage_w) * 0.52)), zz)
            mid_hi = (x + px * (sv * (cage_w + (hw - cage_w) * 0.45)), y + py * (sv * (cage_w + (hw - cage_w) * 0.45)), zz + 1.15)
            # Front & back lower compression chords + upper tension chords converging to the arm tip
            for su in (-1, 1):
                root_lo = (x + tx * (su * cage_w) + px * (sv * cage_w), y + ty * (su * cage_w) + py * (sv * cage_w), zz)
                root_hi = (x + tx * (su * cage_w) + px * (sv * cage_w), y + ty * (su * cage_w) + py * (sv * cage_w), zz + 2.25)
                root_kn = (x + tx * (su * cage_w) + px * (sv * cage_w), y + ty * (su * cage_w) + py * (sv * cage_w), zz - 1.55)
                strut(mb, root_lo, tip_pt, 0.16, 'steel_galv')
                strut(mb, root_hi, tip_pt, 0.13, 'steel_galv')
                strut(mb, root_kn, mid_lo, 0.11, 'steel_galv')
                strut(mb, root_lo, mid_hi, 0.085, 'steel_galv')
            # Internal web diagonal inside arm truss
            strut(mb, mid_lo, mid_hi, 0.085, 'steel_galv')
            # Ribbed porcelain suspension insulator string (2.6 m) + 7 ceramic sheds + lower conductor clamp
            ix, iy = tip_pt[0], tip_pt[1]
            cyl(mb, ix, iy, zz - 2.6, 0.055, 2.6, 6, 'steel_dark', cap_top=True)
            for q in range(7):
                cyl(mb, ix, iy, zz - 2.35 + q * 0.30, 0.22, 0.065, 8, 'insulator', cap_top=True)
            # Lower aluminum corona/conductor suspension clamp
            box(mb, ix, iy, zz - 2.74, 0.18, 0.28, 0.16, 'steel_galv')


def _build_utility_pole(mb, x, y, z, tx, ty, px, py, idx):
    """Realistic tapered timber distribution/sub-transmission pole with V-braces, ceramic insulators & transformer."""
    H = 18.5
    gz = min(z, hf.h1(x, y))
    # Tapered wooden pole embedded deep below terrain
    cyl(mb, x, y, gz - 1.4, 0.27, (z + H) - (gz - 1.4), 10, 'wood_dark', r_top=0.16, cap_top=True)
    # Galvanized steel pole-top lightning static wire pin
    cyl(mb, x, y, z + H, 0.04, 0.85, 6, 'steel_galv', r_top=0.025, cap_top=True)
    cyl(mb, x, y, z + H + 0.72, 0.11, 0.14, 8, 'insulator', cap_top=True)

    # Double cross-arms with galvanized V-shaped diagonal knee braces + porcelain pin insulators
    for hh, wid in ((H - 1.2, 4.4), (H - 4.2, 3.6)):
        zz = z + hh
        hw = wid * 0.5
        # Cross-arm timber beam mounted slightly offset from pole face
        ax = x + tx * 0.22
        ay = y + ty * 0.22
        strut(mb, (ax - px * hw, ay - py * hw, zz), (ax + px * hw, ay + py * hw, zz), 0.16, 'wood_dark')
        # Galvanized steel mounting collar band around pole
        cyl(mb, x, y, zz - 0.12, 0.21, 0.24, 8, 'steel_galv', cap_top=False)
        # Galvanized V-shaped diagonal knee braces underneath cross-arm
        brace_base = (x + tx * 0.18, y + ty * 0.18, zz - 1.05)
        for s_ in (-1, 1):
            b_end = (ax + px * s_ * (hw * 0.62), ay + py * s_ * (hw * 0.62), zz - 0.06)
            strut(mb, brace_base, b_end, 0.055, 'steel_galv')
            # Porcelain pin insulator stack at each arm tip
            ix = ax + px * s_ * (hw - 0.12)
            iy = ay + py * s_ * (hw - 0.12)
            cyl(mb, ix, iy, zz + 0.08, 0.035, 0.34, 6, 'steel_galv', cap_top=True)
            for q in range(3):
                cyl(mb, ix, iy, zz + 0.14 + q * 0.09, 0.12 - q * 0.015, 0.05, 8, 'insulator', cap_top=True)

    # Every 3rd distribution pole carries a pole-mounted cylindrical distribution transformer
    if idx % 3 == 0:
        tx_c = x - tx * 0.52
        ty_c = y - ty * 0.52
        tz_c = z + H - 6.8
        cyl(mb, tx_c, ty_c, tz_c, 0.32, 1.15, 10, 'steel_galv', cap_top=True)
        # Mounting brackets to pole
        strut(mb, (x, y, tz_c + 0.25), (tx_c, ty_c, tz_c + 0.25), 0.07, 'steel_dark')
        strut(mb, (x, y, tz_c + 0.92), (tx_c, ty_c, tz_c + 0.92), 0.07, 'steel_dark')
        # Twin porcelain HV bushings on transformer lid
        for s_ in (-1, 1):
            bx = tx_c + px * s_ * 0.14
            by = ty_c + py * s_ * 0.14
            cyl(mb, bx, by, tz_c + 1.15, 0.055, 0.42, 6, 'insulator', r_top=0.04, cap_top=True)


def build_power(rng):
    # Keep utility poles off plant north road, BULB_W turnaround, arrival plaza, access road, and OSM roads!
    _pole_roads = [(np.asarray(d['P']), d['w'] / 2 + 1.8) for d in ROAD_PREP if not d['bridge']]
    _pole_roads.append((np.asarray(dens([(-88.0, -168.0), (108.0, -168.0)], 3.0)), 7.5))
    _pole_roads.append((np.asarray([(-66.0, -168.0)]), 13.5))
    _ac_p = catmull([(-162.0, -250.0), (-124.0, -238.0), (-102.0, -214.0), (-88.0, -189.0), (-84.0, -168.0)], 6)
    _pole_roads.append((np.asarray(dens([(p[0], p[1]) for p in _ac_p], 3.0)), 6.5))

    towers = {}
    for tw in W['towers']:
        x, y = tw['p']
        if not inside(x, y) or inbox(x, y, PLANT):
            continue
        # Never place a utility pole on the plant road, BULB_W, arrival plaza (-68..-38, -184..-172), or any road lane!
        if (-68.0 <= x <= -38.0 and -184.0 <= y <= -160.0):
            continue
        _on_rd = False
        for (RP, rw) in _pole_roads:
            if RP[:, 0].min() - rw <= x <= RP[:, 0].max() + rw and RP[:, 1].min() - rw <= y <= RP[:, 1].max() + rw:
                if float(np.min(np.hypot(RP[:, 0] - x, RP[:, 1] - y))) < rw:
                    _on_rd = True
                    break
        if _on_rd:
            continue
        d, tdir, li = nearest_line_dir(x, y)
        towers[(round(x, 1), round(y, 1))] = (x, y, tdir, tw['k'], li)
    for idx, (x, y, tdir, kind, li) in enumerate(towers.values()):
        z = hf.h1(x, y)
        mb = TM('GPower', x, y)
        tx, ty = tdir[0], tdir[1]
        px, py = -ty, tx
        if kind == 'tower':
            _build_hv_lattice_tower(mb, x, y, z, tx, ty, px, py)
        else:
            _build_utility_pole(mb, x, y, z, tx, ty, px, py, idx)
        OCC.rect(x - 6, x + 6, y - 6, y + 6)
    # conductors & overhead lightning shield wires along each line between structures
    def find(px_, py_):
        best, bd = None, 6.0
        for v in towers.values():
            d = math.hypot(v[0] - px_, v[1] - py_)
            if d < bd:
                best, bd = v, d
        return best

    for li, l in enumerate(W['lines']):
        P = l['pts']
        S = [find(px_, py_) for (px_, py_) in P]
        for i in range(len(P) - 1):
            a, b = S[i], S[i + 1]
            if a is None or b is None:
                continue
            tw = a[3] == 'tower' and b[3] == 'tower'
            za, zb = hf.h1(a[0], a[1]), hf.h1(b[0], b[1])
            dirx, diry = b[0] - a[0], b[1] - a[1]
            L = math.hypot(dirx, diry)
            if L < 5 or L > 900:
                continue
            ux, uy = dirx / L, diry / L
            px, py = -uy, ux
            n = max(8, int(L / 22.0))
            if tw:
                # 6 phase conductors hanging from the bottom of each 2.6 m porcelain insulator string
                heights = ((29.5, 5.8), (35.5, 6.6), (41.5, 5.1))
                for hh, off in heights:
                    for s_ in (-1, 1):
                        p0 = (a[0] + px * off * s_, a[1] + py * off * s_, za + hh - 2.68)
                        p1 = (b[0] + px * off * s_, b[1] + py * off * s_, zb + hh - 2.68)
                        sag = 0.022 * L
                        pts_ = [
                            (p0[0] + (p1[0] - p0[0]) * (k / n),
                             p0[1] + (p1[1] - p0[1]) * (k / n),
                             p0[2] + (p1[2] - p0[2]) * (k / n) - sag * 4 * (k / n) * (1 - k / n))
                            for k in range(n + 1)
                        ]
                        mid = pts_[len(pts_) // 2]
                        tube(TM('GPower', mid[0], mid[1]), pts_, 0.055, 4, 'cable', caps=False)
                # Twin overhead lightning shield wires between peak ears (z + 46.8)
                for s_ in (-1, 1):
                    p0 = (a[0] + px * 1.55 * s_, a[1] + py * 1.55 * s_, za + 46.8)
                    p1 = (b[0] + px * 1.55 * s_, b[1] + py * 1.55 * s_, zb + 46.8)
                    sag = 0.015 * L
                    pts_ = [
                        (p0[0] + (p1[0] - p0[0]) * (k / n),
                         p0[1] + (p1[1] - p0[1]) * (k / n),
                         p0[2] + (p1[2] - p0[2]) * (k / n) - sag * 4 * (k / n) * (1 - k / n))
                        for k in range(n + 1)
                    ]
                    mid = pts_[len(pts_) // 2]
                    tube(TM('GPower', mid[0], mid[1]), pts_, 0.032, 4, 'steel_galv', caps=False)
            else:
                # Distribution pole conductors perched on top of ceramic pin insulators + static wire at peak
                heights = ((17.3, 2.08), (14.3, 1.68))
                for hh, off in heights:
                    for s_ in (-1, 1):
                        p0 = (a[0] + px * off * s_, a[1] + py * off * s_, za + hh + 0.36)
                        p1 = (b[0] + px * off * s_, b[1] + py * off * s_, zb + hh + 0.36)
                        sag = 0.018 * L
                        pts_ = [
                            (p0[0] + (p1[0] - p0[0]) * (k / n),
                             p0[1] + (p1[1] - p0[1]) * (k / n),
                             p0[2] + (p1[2] - p0[2]) * (k / n) - sag * 4 * (k / n) * (1 - k / n))
                            for k in range(n + 1)
                        ]
                        mid = pts_[len(pts_) // 2]
                        tube(TM('GPower', mid[0], mid[1]), pts_, 0.038, 4, 'cable', caps=False)
                # Overhead static wire between pole peaks
                p0 = (a[0], a[1], za + 19.3)
                p1 = (b[0], b[1], zb + 19.3)
                sag = 0.013 * L
                pts_ = [
                    (p0[0] + (p1[0] - p0[0]) * (k / n),
                     p0[1] + (p1[1] - p0[1]) * (k / n),
                     p0[2] + (p1[2] - p0[2]) * (k / n) - sag * 4 * (k / n) * (1 - k / n))
                    for k in range(n + 1)
                ]
                mid = pts_[len(pts_) // 2]
                tube(TM('GPower', mid[0], mid[1]), pts_, 0.025, 4, 'steel_galv', caps=False)


# ------------------------------------------------------------------ buildings
WALLS = ['plaster_white', 'plaster_white', 'plaster_tan', 'plaster_tan', 'plaster_grey', 'plaster_yellow', 'plaster_pink', 'plaster_blue']


def poly_area(P):
    s = 0.0
    for i in range(len(P)):
        a, b = P[i], P[(i + 1) % len(P)]
        s += a[0] * b[1] - b[0] * a[1]
    return abs(s) / 2


def min_rect(P):
    A = np.array(P)
    best = None
    n = len(A)
    for i in range(n):
        e = A[(i + 1) % n] - A[i]
        if abs(e[0]) + abs(e[1]) < 1e-6:
            continue
        a = math.atan2(e[1], e[0])
        c, s = math.cos(-a), math.sin(-a)
        R = np.stack([A[:, 0] * c - A[:, 1] * s, A[:, 0] * s + A[:, 1] * c], 1)
        mn, mx = R.min(0), R.max(0)
        area = float((mx - mn).prod())
        if best is None or area < best[0]:
            best = (area, a, mn, mx)
    area, a, mn, mx = best
    cxl, cyl_ = (mn + mx) / 2
    cx = cxl * math.cos(a) - cyl_ * math.sin(a)
    cy = cxl * math.sin(a) + cyl_ * math.cos(a)
    return cx, cy, float(mx[0] - mn[0]), float(mx[1] - mn[1]), a


def windows(mb, cx, cy, rot, sx, sy, z0, H, fh, door=True, rng=None):
    hx, hy = sx / 2, sy / 2
    c, s = math.cos(rot), math.sin(rot)
    T = lambda x, y: (cx + x * c - y * s, cy + x * s + y * c)
    loc = [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]
    floors = max(1, int(round(H / fh)))
    for i in range(4):
        a, b = loc[i], loc[(i + 1) % 4]
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        if L < 3.0:
            continue
        ex, ey = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        ox, oy = ey, -ex
        nwin = max(1, int((L - 1.0) / 3.4))
        for f in range(floors):
            zs = z0 + f * fh + 0.95
            if zs + 1.2 > z0 + H - 0.2:
                break
            for k in range(nwin):
                u = (k + 0.5) * L / nwin
                ww = 0.65
                P = []
                for (uu, zz) in ((u - ww, zs), (u + ww, zs), (u + ww, zs + 1.25), (u - ww, zs + 1.25)):
                    lx = a[0] + ex * uu + ox * 0.04
                    ly = a[1] + ey * uu + oy * 0.04
                    wx, wy = T(lx, ly)
                    P.append((wx, wy, zz))
                mb.face(P, 'glass_blue')


def build_buildings(rng):
    n = 0
    for b in W['buildings']:
        P = [tuple(p) for p in b['pts']]
        if P[0] == P[-1]:
            P = P[:-1]
        if len(P) < 3:
            continue
        cx = sum(p[0] for p in P) / len(P)
        cy = sum(p[1] for p in P) / len(P)
        if not inside(cx, cy):
            continue
        if inbox(cx, cy, PLANT) or inbox(cx, cy, BENCH) or inbox(cx, cy, ISFSI):
            continue
        # Never spawn an OSM building overlapping any road corridor!
        _bld_on_rd = False
        for d_rd in ROAD_PREP:
            if d_rd['bridge']:
                continue
            RP = np.asarray(d_rd['P'], dtype=np.float64)
            rw = d_rd['w'] * 0.5 + 4.5
            if RP[:, 0].min() - rw <= cx <= RP[:, 0].max() + rw and RP[:, 1].min() - rw <= cy <= RP[:, 1].max() + rw:
                if float(np.min(np.hypot(RP[:, 0] - cx, RP[:, 1] - cy))) < rw:
                    _bld_on_rd = True
                    break
        if _bld_on_rd:
            continue
        if hf.sea_sdf(np.array([cx]), np.array([cy]))[0] > -4:
            continue
        t = b['t']
        typ = t.get('building', 'yes')
        area = poly_area(P)
        if area < 6.0:
            continue
        Z = hz(P + [(cx, cy)])
        zb = float(Z.min())
        zt = float(Z.max())
        h = None
        if 'height' in t:
            try:
                h = float(str(t['height']).split()[0])
            except Exception:
                pass
        if h is None and 'building:levels' in t:
            try:
                h = float(t['building:levels']) * 3.2 + 0.8
            except Exception:
                pass
        r = random.Random(b.get('id', 1) % 100003)
        roof = 'flat'
        wall = r.choice(WALLS)
        rmat = 'concrete'
        if typ in ('house', 'detached', 'residential'):
            h = h or r.uniform(4.0, 5.2)
            roof = 'gable'
            rmat = 'tile_roof' if r.random() < 0.75 else 'shingle'
        elif typ == 'static_caravan':
            h = h or 2.9
            wall = 'paint_white'
            rmat = 'paint_white'
        elif typ == 'school':
            h = h or 5.0
            wall = 'plaster_tan'
            rmat = 'concrete'
        elif typ in ('industrial', 'warehouse', 'service', 'commercial', 'retail'):
            h = h or r.uniform(7.0, 10.0)
            wall = 'corrugated' if r.random() < 0.7 else 'plaster_grey'
            rmat = 'concrete'
        else:
            if area < 30:
                h = h or 2.8
            elif area < 130:
                h = h or r.uniform(3.4, 4.6)
                if r.random() < 0.5:
                    roof = 'gable'
                    rmat = 'tile_roof'
            elif area < 900:
                h = h or r.uniform(4.5, 6.5)
            else:
                h = h or r.uniform(7.5, 11.0)
                wall = 'corrugated' if r.random() < 0.6 else wall
        mb = TM('GBld', cx, cy)
        # Deep grounded foundation plinth so sloped hillside buildings NEVER float or show gaps underneath
        zbase = zb - 4.0
        zroof = zt + h
        rx, ry, sx, sy, a = min_rect(P)
        fill = area / max(1.0, sx * sy)
        if len(P) <= 6 and fill > 0.8:
            if sy > sx:
                sx, sy = sy, sx
                a += math.pi / 2
            hh = zroof - zbase
            box(mb, rx, ry, zbase, sx, sy, hh, wall, rot=a, top=rmat if roof == 'flat' else wall)
            if roof == 'gable':
                gable(mb, rx, ry, zbase + hh, sx, sy, min(sy * 0.3, 2.4), rmat, rot=a, over=0.35, gmat=wall)
            else:
                # parapet
                box(mb, rx, ry, zbase + hh, sx + 0.1, sy + 0.1, 0.0, rmat) if False else None
            if area > 40:
                windows(mb, rx, ry, a, sx, sy, zt, h, 3.4 if typ != 'school' else 3.6)
        else:
            nP = len(P)
            for i in range(nP):
                p, q = P[i], P[(i + 1) % nP]
                mb.face([(p[0], p[1], zbase), (q[0], q[1], zbase), (q[0], q[1], zroof), (p[0], p[1], zroof)], wall)
            mb.face([(p[0], p[1], zroof) for p in P], rmat)
            # plain polygon: orient roof upward
        mm = max(sx, sy) / 2 + 3.0
        OCC.rect(cx - mm, cx + mm, cy - mm, cy + mm)
        n += 1
    return n


# ------------------------------------------------------------------ tanks, fences, helipad, parking
def build_tanks(rng):
    road_pts = [(np.asarray(d['P'], dtype=np.float64), d['w'] * 0.5 + 4.5) for d in ROAD_PREP]
    for tk in W['tanks']:
        x, y = tk['c']
        r = tk['r']
        if not inside(x, y):
            continue
        # Never spawn OSM tanks inside hand-built plant/bench/ISFSI zones (fixes tanks blocking PA roads!)
        if inbox(x, y, PLANT, r + 5.0) or inbox(x, y, BENCH, r + 5.0) or inbox(x, y, ISFSI, r + 5.0):
            continue
        # Never spawn an OSM tank overlapping any road corridor
        on_road = False
        for RP, rw in road_pts:
            m = r + rw
            if RP[:, 0].min() - m > x or RP[:, 0].max() + m < x or RP[:, 1].min() - m > y or RP[:, 1].max() + m < y:
                continue
            if float(np.min(np.hypot(RP[:, 0] - x, RP[:, 1] - y))) < m:
                on_road = True
                break
        if on_road:
            continue
        # Seat tank foundation 1.5 m below lowest perimeter ground height so tanks on slopes never float
        ang_s = np.linspace(0.0, 2.0 * math.pi, 12, endpoint=False)
        z_ring = hf.height(x + r * np.cos(ang_s), y + r * np.sin(ang_s))
        zb_t = float(z_ring.min()) - 1.5
        zt_t = float(z_ring.max())
        mb = TM('GTank', x, y)
        h = float(np.clip(r * 2.0, 7.0, 15.0)) + (zt_t - zb_t)
        mat = rng.choice(['steel_paint_blue', 'paint_white', 'steel'])
        if r > 4.0:
            tank_v(mb, x, y, zb_t, r, h, mat, dome_top=True, seg=28, ladder=True)
        else:
            tank_v(mb, x, y, zb_t, r, h * 0.85, mat, dome_top=False, seg=20, ladder=False)
        OCC.rect(x - r - 3, x + r + 3, y - r - 3, y + r + 3)


def build_fences(rng):
    for bar in W['barriers']:
        t = bar['t']
        P = [(p[0], p[1]) for p in bar['pts']]
        if not any(inside(x, y) for x, y in P):
            continue
        if t.get('barrier') == 'fence':
            closed = P[0] == P[-1]
            if closed:
                P = P[:-1]
            D = [(p[0], p[1]) for p in resample(P + ([P[0]] if closed else []), 20.0)] if False else P
            siteb.fence_poly(TM('GFence', P[0][0], P[0][1]), D, hf.h1, 2.4, razor=False, closed=closed, post_step=3.5)
        else:
            for i in range(len(P) - 1):
                a, b = P[i], P[i + 1]
                L = math.hypot(b[0] - a[0], b[1] - a[1])
                n = max(1, int(L / 3.0))
                for k in range(n):
                    f = (k + 0.5) / n
                    x, y = a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f
                    box(TM('GFence', x, y), x, y, hf.h1(x, y) - 0.2, L / n + 0.05, 0.3, 2.0, 'concrete', rot=math.atan2(b[1] - a[1], b[0] - a[0]))


def build_helipad_parking(rng):
    for a in W['areas']:
        t = a['t']
        P = [tuple(p) for p in a['pts']]
        if P[0] == P[-1]:
            P = P[:-1]
        cx = sum(p[0] for p in P) / len(P)
        cy = sum(p[1] for p in P) / len(P)
        if not inside(cx, cy) or inbox(cx, cy, PLANT):
            continue
        if t.get('aeroway') == 'helipad':
            z = hf.h1(cx, cy)
            mb = TM('GBld', cx, cy)
            cyl(mb, cx, cy, z, 11.0, 0.15, 36, 'concrete_new', cap_top=True)
            cyl(mb, cx, cy, z + 0.15, 9.5, 0.02, 36, 'paint_yellow', cap_top=True)
            cyl(mb, cx, cy, z + 0.17, 8.6, 0.02, 36, 'concrete_new', cap_top=True)
            box(mb, cx, cy, z + 0.19, 1.0, 6.2, 0.01, 'paint_white')
            box(mb, cx, cy, z + 0.19, 5.0, 1.0, 0.01, 'paint_white')
            box(mb, cx - 3.0, cy, z + 0.19, 1.0, 6.2, 0.01, 'paint_white')
            box(mb, cx + 3.0, cy, z + 0.19, 1.0, 6.2, 0.01, 'paint_white')
        elif t.get('amenity') == 'parking':
            area = poly_area(P)
            if area < 150 or len(P) > 40:
                continue
            rx, ry, sx, sy, ang = min_rect(P)
            z = float(hz([(rx, ry)])[0])
            paved = t.get('surface') not in ('sand', 'unpaved', 'gravel', 'dirt')
            mbA = TM('GRoad', rx, ry)
            mbM = TM('GMark', rx, ry)
            if paved and sx > 12 and sy > 12:
                dz = z - 10.0
                local_build(world.parking_lot, ['GRoad', 'GMark'], [mbA, mbM], rx, ry, dz, math.degrees(ang),
                            -sx / 2, -sy / 2, sx / 2, sy / 2, rng, 'y', 0.45, 10.0, False, False)
            else:
                box(mbA, rx, ry, z + 0.04, sx, sy, 0.06, 'dirt' if not paved else 'asphalt', rot=ang)
            OCC.rect(rx - sx / 2 - 2, rx + sx / 2 + 2, ry - sx / 2 - 2, ry + sx / 2 + 2)


def local_build(fn, names, targets, x, y, dz, rot_deg, *a, **k):
    """Run a builder in local coordinates (origin, z as built) and merge it rotated/translated, moving new lights/instances/ladders too."""
    nl = len(LIGHTS)
    nlad = len(LADDERS)
    ni = {kk: len(v) for kk, v in INST.items()}
    temps = [MB(n) for n in names]
    fn(*temps, *a, **k)
    rot = math.radians(rot_deg)
    c, s = math.cos(rot), math.sin(rot)
    for t, tg in zip(temps, targets):
        tg.merge(t, x, y, dz, rot)
    for L in LIGHTS[nl:]:
        px, py = L['x'], L['y']
        L['x'] = px * c - py * s + x
        L['y'] = px * s + py * c + y
        L['z'] = L['z'] + dz
    for ld in LADDERS[nlad:]:
        px, py = ld['x'], ld['y']
        ld['x'] = px * c - py * s + x
        ld['y'] = px * s + py * c + y
        ld['z0'] = ld['z0'] + dz
        ld['z1'] = ld['z1'] + dz
        ld['yaw'] = ld['yaw'] + rot_deg
    for kk, lst in INST.items():
        for idx in range(ni.get(kk, 0), len(lst)):
            px, py, pz, r, sc = lst[idx]
            lst[idx] = (px * c - py * s + x, px * s + py * c + y, pz + dz, r + rot_deg, sc)
    return temps


# ------------------------------------------------------------------ vegetation
def sample(rng_np, n_cand, region, prob_fn, n_max):
    x0, x1, y0, y1 = region
    out = []
    got = 0
    while got < n_max and len(out) < 40:
        xs = rng_np.uniform(x0, x1, n_cand)
        ys = rng_np.uniform(y0, y1, n_cand)
        p = prob_fn(xs, ys)
        ok = rng_np.uniform(0, 1, n_cand) < p
        out.append(np.stack([xs[ok], ys[ok]], 1))
        got += int(ok.sum())
    if not out:
        return np.zeros((0, 2))
    A = np.concatenate(out, 0)
    if len(A) > n_max:
        A = A[rng_np.choice(len(A), n_max, replace=False)]
    return A


def build_vegetation(rng):
    nr = np.random.RandomState(7)
    r = random.Random(11)
    LC = lambda nm, X, Y: hf.landcover(nm, X, Y)
    plant_c = np.array([-120.0, 0.0])

    def common(X, Y):
        sdf = hf.sea_sdf(X, Y)
        occ = OCC.at(X, Y)
        pl = (X > PLANT[0]) & (X < PLANT[1]) & (np.abs(Y) < PLANT[3])
        ben = (X > BENCH[0]) & (X < BENCH[1]) & (Y > BENCH[2]) & (Y < BENCH[3])
        isf = (X > ISFSI[0]) & (X < ISFSI[1]) & (Y > ISFSI[2]) & (Y < ISFSI[3])
        ok = (~occ) & (~pl) & (~ben) & (~isf) & (sdf < -14.0)
        d = np.hypot(X - plant_c[0], Y - plant_c[1])
        dw = 0.22 + 0.78 * np.exp(-d / 650.0)
        return ok, dw, sdf

    def slope(X, Y):
        a = hf._bil(hf._DEM, X, Y)
        return np.hypot(hf._bil(hf._DEM, X + 5, Y) - a, hf._bil(hf._DEM, X, Y + 5) - a) / 5.0

    region = (hf.GX0 + 60, 160.0, hf.GY0 + 60, hf.GY1 - 60)

    def shrub_p(X, Y):
        ok, dw, sdf = common(X, Y)
        sc, bu, sa = LC('scrub', X, Y), LC('built', X, Y), LC('sand', X, Y)
        base = 0.16 + 0.8 * sc + 0.5 * LC('wood', X, Y)
        base = base * (0.7 + 0.5 * hf.fbm(X / 35.0, Y / 35.0, 3, 31))
        return np.where(ok, np.clip(base * (1 - bu) * (1 - sa) * dw * 1.4, 0, 1), 0)

    def tuft_p(X, Y):
        ok, dw, sdf = common(X, Y)
        bu, sa = LC('built', X, Y), LC('sand', X, Y)
        return np.where(ok, np.clip(0.7 * (1 - bu) * (1 - sa * 0.8) * dw * (0.5 + hf.fbm(X / 22.0, Y / 22.0, 2, 71)), 0, 1), 0)

    def tree_p(X, Y):
        ok, dw, sdf = common(X, Y)
        sl = slope(X, Y)
        p = 0.9 * LC('wood', X, Y) + 0.45 * LC('wetland', X, Y) + 0.04 * LC('scrub', X, Y)
        p = p * (1 - np.clip((sl - 0.45) * 2.5, 0, 1)) * (0.5 + hf.fbm(X / 60.0, Y / 60.0, 3, 5)) * (1 - LC('built', X, Y))
        return np.where(ok, np.clip(p * (0.4 + dw), 0, 1), 0)

    def rock_p(X, Y):
        ok, dw, sdf = common(X, Y)
        sl = slope(X, Y)
        in_station = (X > -380) & (X < 180) & (np.abs(Y) < 480)
        gentle = (sl < 0.42)
        return np.where((ok & (~in_station) & gentle) | ((sdf > -14) & (sdf < 3) & (~OCC.at(X, Y)) & (~in_station)),
                        np.clip(hf.sstep(0.18, 0.40, sl) * 0.35 * dw + ((sdf > -14) & (sdf < 2)) * 0.05, 0, 1), 0)

    def put(name_fn, pts, scale, zoff=-0.1, minh=1.5):
        k = 0
        if len(pts) == 0:
            return 0
        Z = hf.height(pts[:, 0], pts[:, 1])
        for (x, y), z in zip(pts, Z):
            if z < minh:
                continue
            place(name_fn(), float(x), float(y), float(z) + zoff, r.uniform(0, 360), r.uniform(*scale))
            k += 1
        return k

    p = sample(nr, 900000, region, shrub_p, 30000)
    n1 = put(lambda: 'shrub_' + r.choice('ab'), p, (0.7, 1.8), -0.05)
    p = sample(nr, 900000, region, tuft_p, 60000)
    n2 = put(lambda: 'tuft', p, (0.8, 1.9), -0.02, 2.0)
    p = sample(nr, 700000, region, tree_p, 8500)
    n3 = put(lambda: 'tree_broad_' + r.choice('abc'), p, (0.8, 1.7), -0.2)
    p = sample(nr, 400000, region, rock_p, 1600)
    n4 = put(lambda: 'rock_' + r.choice('abc'), p, (0.7, 2.2), -0.65, -5.0)
    # street / garden trees in built-up land: palms and broadleaf along residential and tertiary roads
    n5 = 0
    for rd in W['roads']:
        hw = rd['t'].get('highway')
        if hw not in ('residential', 'tertiary') or rd['t'].get('tunnel') == 'yes':
            continue
        Pq = dens(rd['pts'], 16.0)
        for i in range(1, len(Pq) - 1):
            x, y = Pq[i]
            if not inside(x, y) or inbox(x, y, PLANT):
                continue
            bu = float(hf.landcover('built', np.array([x]), np.array([y]))[0])
            if bu < 0.35 or r.random() > 0.65:
                continue
            ang = math.atan2(Pq[i + 1][1] - Pq[i - 1][1], Pq[i + 1][0] - Pq[i - 1][0])
            sd = r.choice((-1, 1))
            off = sd * (ROADW[hw] / 2 + 3.2)
            px, py = x - math.sin(ang) * off, y + math.cos(ang) * off
            z = hf.h1(px, py)
            if z < 2.0:
                continue
            nm = 'palm_' + r.choice('ab') if r.random() < 0.5 else 'tree_broad_' + r.choice('abc')
            place(nm, px, py, z - 0.1, r.uniform(0, 360), r.uniform(0.9, 1.3))
            n5 += 1
    return n1, n2, n3, n4, n5


def plant_spur():
    """On-site rail spur along the inland edge of the plant pad (real SONGS: x = -77..-68), joined to the OSM line to the north."""
    P = dens([(-70.5, 174.0), (-70.5, 90.0), (-70.5, 0.0), (-70.5, -120.0), (-70.5, -176.0), (-72.0, -198.0)], 3.0)
    z = smooth(hz(P), 2) + 0.10
    P3 = [(P[i][0], P[i][1], float(z[i])) for i in range(len(P))]
    build_track(P3)


def merge_traffic():
    """Chain lane polylines of consecutive OSM ways (end of one ~ start of the next, same speed class) into long lanes."""
    changed = True
    while changed:
        changed = False
        for a in TRAFFIC:
            for b in TRAFFIC:
                if a is b or abs(a['v'] - b['v']) > 1e-6 or a['gap'] != b['gap']:
                    continue
                e, s = a['pts'][-1], b['pts'][0]
                if math.hypot(e[0] - s[0], e[1] - s[1]) < 9.0 and math.hypot(e[0] - b['pts'][-1][0], e[1] - b['pts'][-1][1]) > 9.0:
                    a['pts'] = list(a['pts']) + list(b['pts'])
                    TRAFFIC.remove(b)
                    changed = True
                    break
            if changed:
                break
    return len(TRAFFIC)

def build_surf(rng):
    """Foam: a swash line along the shore and three broken breaker lines offshore (flat white ribbons just above the sea plane)."""
    zs = hf.SEA_LEVEL + 0.05
    n = 0
    ys = np.arange(-1700.0, 1700.0, 5.0)
    xs = hf.coast_x(ys)
    # swash line (continuous, variable width)
    for i0 in range(0, len(ys) - 1, 12):
        idx = range(i0, min(i0 + 13, len(ys)))
        pts, wd = [], []
        for i in idx:
            y = float(ys[i])
            w = 1.4 + 1.6 * abs(math.sin(y / 19.0 + 1.0)) + 1.2 * abs(math.sin(y / 7.3))
            pts.append((float(xs[i]) + w * 0.5 - 0.3, y, zs))
            wd.append(w)
        if len(pts) > 1:
            m = pts[len(pts) // 2]
            ribbon(TM('GSurf', m[0], m[1]), pts, 1.0, 'foam', widths=wd)
            n += 1
    # breaker lines
    for k, (d0, amp, per) in enumerate(((17.0, 6.0, 41.0), (40.0, 10.0, 67.0), (74.0, 14.0, 97.0))):
        y = -1700.0
        while y < 1700.0:
            on = rng.uniform(14.0, 60.0)
            off = rng.uniform(9.0, 45.0)
            # keep clear of the intake structures
            skip = any(abs(y + on / 2 - cy) < 34.0 for cy in (-65.88, 65.88)) and k == 0
            if not skip:
                pts, wd = [], []
                m_ = max(3, int(on / 5.0))
                for j in range(m_ + 1):
                    yy = y + on * j / m_
                    x = float(hf.coast_x(yy)) + d0 + amp * math.sin(yy / per + k)
                    pts.append((x, yy, zs))
                    t_ = j / m_
                    wd.append((0.7 + (1.0 + 1.1 * k * 0.4) * math.sin(math.pi * t_)) * (0.8 + 0.4 * rng.random()))
                m = pts[len(pts) // 2]
                ribbon(TM('GSurf', m[0], m[1]), pts, 1.0, 'foam', widths=wd)
                n += 1
            y += on + off
    return n

def build_all(rng):
    OCC.rect(PLANT[0], PLANT[1], PLANT[2], PLANT[3])
    OCC.rect(BENCH[0], BENCH[1], BENCH[2], BENCH[3])
    OCC.rect(ISFSI[0], ISFSI[1], ISFSI[2], ISFSI[3])
    OCC.line([(-162.0, -250.0), (-120.0, -238.0), (-100.0, -215.0), (-88.0, -190.0), (-84.0, -166.0)], 14.0)
    out = {}
    out['roads'] = build_roads(rng)
    out['rails'] = build_rails(rng)
    out['bld'] = build_buildings(rng)
    out['power'] = build_power(rng)
    build_tanks(rng)
    build_fences(rng)
    build_helipad_parking(rng)
    out['veg'] = build_vegetation(rng)
    out['surf'] = build_surf(rng)
    out['traffic_lanes'] = merge_traffic()
    return out
