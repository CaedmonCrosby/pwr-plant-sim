"""Height field for the SONGS site, built from the real DEM (AWS terrain tiles / USGS 3DEP) in the plant frame.

Frame: +x towards the Pacific (SSW), +y along the coast towards the SE (Unit 3 side), metres.
Vertical: real elevation above sea level + OFFSET so that the plant grade (30 ft MSL = 9.1 m) sits at the Z=10 used all
over the generator.  Sea level in the game is therefore at z = OFFSET (0.9 m).
The geo/ folder (dem_clean.npy, coast_sdf.npy, landcover.npz, geo_world.json) is produced by geo/make_dem.py + geo/extract_world.py.
"""
import os, json
import numpy as np, math

GEO = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "geo")
META = json.load(open(os.path.join(GEO, "dem_plant.json")))
_DEM = np.load(os.path.join(GEO, "dem_clean.npy")).astype(np.float64)
_SDF = np.load(os.path.join(GEO, "coast_sdf.npy")).astype(np.float64)
_LC = np.load(os.path.join(GEO, "landcover.npz"))

OFFSET = 0.9
PLANT_GRADE_REAL = 9.1                  # 30 ft MSL
PAD = dict(x0=-84.0, x1=124.0, y0=-216.0, y1=216.0, z=PLANT_GRADE_REAL + OFFSET, coast_gap=3.0)
# 230 kV switchyard bench on the mesa (real: flat, ~30 m MSL)
PAD2 = dict(x0=-168.0, x1=-95.0, y0=-143.0, y1=153.0, z=30.6 + OFFSET, blend=12.0)
# ISFSI (dry cask storage) bench near sea level, z = median natural height of the rectangle
PAD3 = dict(x0=-62.0, x1=58.0, y0=-338.0, y1=-290.0, z=None, blend=14.0)
PADS = [PAD2, PAD3]
def _catmull_2d(pts, sub=6):
    out = []
    n = len(pts)
    for i in range(n - 1):
        p0 = pts[max(0, i - 1)]
        p1 = pts[i]
        p2 = pts[i + 1]
        p3 = pts[min(n - 1, i + 2)]
        for k in range(sub):
            t = k / float(sub)
            t2, t3 = t * t, t * t * t
            x = 0.5 * ((2 * p1[0]) + (-p0[0] + p2[0]) * t + (2 * p0[0] - 5 * p1[0] + 4 * p2[0] - p3[0]) * t2 + (-p0[0] + 3 * p1[0] - 3 * p2[0] + p3[0]) * t3)
            y = 0.5 * ((2 * p1[1]) + (-p0[1] + p2[1]) * t + (2 * p0[1] - 5 * p1[1] + 4 * p2[1] - p3[1]) * t2 + (-p0[1] + 3 * p1[1] - 3 * p2[1] + p3[1]) * t3)
            out.append((x, y))
    out.append(pts[-1])
    return out

# graded access road from the mesa service road (OSM road 29 at x=-162.5, y=-255) down to plant north road (-74, -168)
_AC_CTRL = [(-162.5, -255.0), (-154.0, -246.0), (-124.0, -234.0), (-102.0, -210.0), (-88.0, -182.0), (-82.0, -170.0), (-74.0, -168.0)]
CUTS = [dict(pts=_catmull_2d(_AC_CTRL, 6) + [(-55.0, -168.0)], w=11.0, blend=16.0, ze=PLANT_GRADE_REAL + OFFSET)]
# extent of the generated terrain mesh
GX0, GX1, GY0, GY1, STEP = -2200.0, 900.0, -2400.0, 2400.0, 6.0


def _bil(a, x, y):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    fx = (x - META['x0']) / META['step']
    fy = (y - META['y0']) / META['step']
    fx = np.clip(fx, 0, META['nx'] - 1.001)
    fy = np.clip(fy, 0, META['ny'] - 1.001)
    ix = np.floor(fx).astype(int)
    iy = np.floor(fy).astype(int)
    tx = fx - ix
    ty = fy - iy
    return (a[iy, ix] * (1 - tx) * (1 - ty) + a[iy, ix + 1] * tx * (1 - ty) + a[iy + 1, ix] * (1 - tx) * ty + a[iy + 1, ix + 1] * tx * ty)


def landcover(name, x, y):
    return _bil(_LC[name].astype(np.float64), x, y)


def sea_sdf(x, y):
    """Signed distance to the coastline, positive over the ocean."""
    return _bil(_SDF, x, y)


def _hash(ix, iy, seed):
    n = ix * 374761393 + iy * 668265263 + seed * 1442695041
    n = (n ^ (n >> 13)) * 1274126177
    n = (n ^ (n >> 16)) & 0xFFFFFFFF
    return n / 4294967295.0


def vnoise(x, y, seed=0):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    ix = np.floor(x).astype(np.int64)
    iy = np.floor(y).astype(np.int64)
    fx = x - ix
    fy = y - iy
    sx = fx * fx * (3 - 2 * fx)
    sy = fy * fy * (3 - 2 * fy)
    a = _hash(ix, iy, seed)
    b = _hash(ix + 1, iy, seed)
    c = _hash(ix, iy + 1, seed)
    d = _hash(ix + 1, iy + 1, seed)
    return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy


def fbm(x, y, oct=5, seed=0, lac=2.0, gain=0.5):
    s = 0.0
    amp = 1.0
    tot = 0.0
    f = 1.0
    for o in range(oct):
        s = s + amp * vnoise(x * f, y * f, seed + o * 17)
        tot += amp
        amp *= gain
        f *= lac
    return s / tot


def sstep(a, b, x):
    t = np.clip((np.asarray(x, dtype=np.float64) - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def pad_east_x(y):
    """East seawall/pad edge X coordinate — stays >= 112 m along the plant pad so every 6m terrain grid cell under SE aprons & roads is 100% flat Z=10."""
    p = PAD
    return np.maximum(112.0, np.minimum(p['x1'], coast_x(y) - p['coast_gap']))


def pad_mask(x, y):
    p = PAD
    x1y = pad_east_x(y)
    ex = (x - x1y) / 6.0
    wx = (p['x0'] - x) / 25.0
    ey = (np.abs(y) - p['y1']) / 40.0
    m = np.maximum(np.maximum(ex, wx), ey)
    return 1.0 - sstep(0.0, 1.0, m)


def pad_n_mask(p, x, y):
    dx = np.maximum(np.maximum(p['x0'] - x, x - p['x1']), 0.0)
    dy = np.maximum(np.maximum(p['y0'] - y, y - p['y1']), 0.0)
    return 1.0 - sstep(0.0, p['blend'], np.hypot(dx, dy))


_CUT_CACHE = {}


def _cut_info(ci, x, y):
    """distance to the cut polyline and arc-length fraction"""
    c = CUTS[ci]
    P = np.array(c['pts'], dtype=np.float64)
    seg = np.diff(P, axis=0)
    ln = np.hypot(seg[:, 0], seg[:, 1])
    cum = np.concatenate([[0.0], np.cumsum(ln)])
    best = np.full(x.shape, 1e9)
    bs = np.zeros(x.shape)
    for i in range(len(seg)):
        ax, ay = P[i]
        t = ((x - ax) * seg[i, 0] + (y - ay) * seg[i, 1]) / (ln[i] ** 2)
        t = np.clip(t, 0.0, 1.0)
        d = np.hypot(x - (ax + t * seg[i, 0]), y - (ay + t * seg[i, 1]))
        up = d < best
        best = np.where(up, d, best)
        bs = np.where(up, cum[i] + t * ln[i], bs)
    return best, bs / cum[-1]


def apply_cuts(h, x, y):
    for ci, c in enumerate(CUTS):
        d, f = _cut_info(ci, x, y)
        if 'zs' not in c:
            c['zs'] = float(natural(np.array([c['pts'][0][0]]), np.array([c['pts'][0][1]]))[0]) + OFFSET
        zr = c['zs'] + (c['ze'] - c['zs']) * np.clip(f, 0, 1)
        w = 1.0 - sstep(c['w'], c['w'] + c['blend'], d)
        h = h * (1 - w) + zr * w
    return h


def natural(x, y):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    dem = _bil(_DEM, x, y)
    sdf = _bil(_SDF, x, y)
    # fine detail so the 4 m DEM does not look like a smooth blanket
    det = (fbm(x / 9.0, y / 9.0, 3, 5) - 0.5) * 0.5 + (fbm(x / 3.0, y / 3.0, 2, 9) - 0.5) * 0.12
    land = np.maximum(dem + det * np.clip(dem / 6.0, 0, 1), 0.25 + 0.035 * np.clip(-sdf, 0, 40))
    sea = -(0.4 + 0.045 * np.clip(sdf, 0, None))
    sea = np.maximum(sea, -35.0)
    w = sstep(-5.0, 7.0, sdf)
    return land * (1 - w) + sea * w


def height(x, y):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    h = natural(x, y) + OFFSET
    for p in PADS:
        if p['z'] is None:
            gx, gy = np.meshgrid(np.arange(p['x0'], p['x1'], 4.0), np.arange(p['y0'], p['y1'], 4.0))
            p['z'] = float(np.median(natural(gx, gy))) + OFFSET
        m2 = pad_n_mask(p, x, y)
        h = h * (1 - m2) + p['z'] * m2
    h = apply_cuts(h, x, y)
    m = pad_mask(x, y)
    h = h * (1 - m) + PAD['z'] * m
    if _ST is not None:
        w, wz = _stamp(x, y)
        h = h * (1 - w) + wz
    return h


# ------------------------------------------------------------------ road / rail corridors stamped into the ground
# Roads and tracks are ribbons draped on the terrain.  On a coarse grid the ground used to poke through them (or they
# floated), so every corridor is flattened across its width (a graded bench) along a smoothed longitudinal profile, and
# the ribbons are then built exactly on that profile.
_ST = None
_CORR = []
ST_RES = 3.0           # raster step, must divide STEP so terrain vertices land on raster nodes


def add_corridor(P, z, hw, flat=3.0, blend=10.0, kind='road'):
    P = np.asarray(P, dtype=np.float64).reshape(-1, 2)
    if len(P) >= 2:
        _CORR.append((P, np.asarray(z, dtype=np.float64), float(hw), float(flat), float(blend), kind))


def bake_stamps():
    global _ST
    res = ST_RES
    nx = int((GX1 - GX0) / res) + 2
    ny = int((GY1 - GY0) / res) + 2
    M = np.full(ny * nx, 1e9)
    Zf = np.zeros(ny * nx)
    FL = np.full(ny * nx, 3.0)
    BL = np.full(ny * nx, 10.0)
    for P, z, hw, flat, blend, kind in _CORR:
        d = np.hypot(np.diff(P[:, 0]), np.diff(P[:, 1]))
        cum = np.concatenate([[0.0], np.cumsum(d)])
        if cum[-1] < 1e-3:
            continue
        n = max(2, int(cum[-1] / 1.5) + 1)
        s = np.linspace(0.0, cum[-1], n)
        px = np.interp(s, cum, P[:, 0])
        py = np.interp(s, cum, P[:, 1])
        pz = np.interp(s, cum, z)
        R = hw + flat + blend
        k = int(math.ceil(R / res))
        ci = np.round((px - GX0) / res).astype(int)
        cj = np.round((py - GY0) / res).astype(int)
        for dj in range(-k, k + 1):
            for di in range(-k, k + 1):
                ii = ci + di
                jj = cj + dj
                ok = (ii >= 0) & (ii < nx) & (jj >= 0) & (jj < ny)
                m = np.hypot(GX0 + ii * res - px, GY0 + jj * res - py) - hw
                ok &= m < flat + blend
                if not ok.any():
                    continue
                m, idx, zz = m[ok], (jj * nx + ii)[ok], pz[ok]
                o = np.argsort(-m)
                m, idx, zz = m[o], idx[o], zz[o]
                bt = m < M[idx]
                if bt.any():
                    M[idx[bt]] = m[bt]
                    Zf[idx[bt]] = zz[bt]
                    FL[idx[bt]] = flat
                    BL[idx[bt]] = blend
    t = np.clip((M - FL) / BL, 0.0, 1.0)
    w = 1.0 - t * t * (3 - 2 * t)
    w[M > 1e8] = 0.0
    _ST = (w.reshape(ny, nx), (w * Zf).reshape(ny, nx), nx, ny)
    invalidate_mesh_cache()
    return int((w > 0.5).sum())


def _stamp(x, y):
    W_, WZ, nx, ny = _ST
    fx = np.clip((x - GX0) / ST_RES, 0, nx - 1.001)
    fy = np.clip((y - GY0) / ST_RES, 0, ny - 1.001)
    ix = np.floor(fx).astype(int)
    iy = np.floor(fy).astype(int)
    tx = fx - ix
    ty = fy - iy

    def bl(a):
        return a[iy, ix] * (1 - tx) * (1 - ty) + a[iy, ix + 1] * tx * (1 - ty) + a[iy + 1, ix] * (1 - tx) * ty + a[iy + 1, ix + 1] * tx * ty
    return bl(W_), bl(WZ)


def h1(x, y):
    return float(height(np.array([x]), np.array([y]))[0])


def _build_coast_x():
    ys = np.arange(-2400, 2401, 20.0)
    out = []
    for y in ys:
        xs = np.arange(-300.0, 700.0, 4.0)
        s = _bil(_SDF, xs, np.full_like(xs, y))
        i = np.where(s > 0)[0]
        out.append(xs[i[0]] if len(i) else 700.0)
    return ys, np.array(out)

_CY, _CX = _build_coast_x()


def coast_x(y):
    """x of the shoreline at northing y (compat helper)."""
    return np.interp(np.asarray(y, dtype=np.float64), _CY, _CX)


def grid():
    xs = np.arange(GX0, GX1 + 0.1, STEP)
    ys = np.arange(GY0, GY1 + 0.1, STEP)
    return xs, ys


_MESH_H = None


def invalidate_mesh_cache():
    global _MESH_H
    _MESH_H = None


def mesh_height_max(x, y):
    """Exact maximum height of EITHER possible diagonal triangulation of the STEP=6m terrain mesh quads.
    Guarantees roads/slabs placed above this value NEVER have a terrain triangle poking through."""
    global _MESH_H
    if _MESH_H is None:
        xs, ys = grid()
        Xg, Yg = np.meshgrid(xs, ys)
        _MESH_H = height(Xg, Yg)
    H = _MESH_H
    ny, nx = H.shape
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    fx = np.clip((x - GX0) / STEP, 0.0, nx - 1.0001)
    fy = np.clip((y - GY0) / STEP, 0.0, ny - 1.0001)
    ix = np.floor(fx).astype(int)
    iy = np.floor(fy).astype(int)
    tx = fx - ix
    ty = fy - iy
    a = H[iy, ix]
    b = H[iy, ix + 1]
    c = H[iy + 1, ix + 1]
    d = H[iy + 1, ix]
    # Triangulation 1: diagonal a-c
    h1_ = np.where(tx >= ty, a + (b - a) * tx + (c - b) * ty, a + (c - d) * tx + (d - a) * ty)
    # Triangulation 2: diagonal b-d
    h2_ = np.where(tx + ty <= 1.0, a + (b - a) * tx + (d - a) * ty, c + (d - c) * (1.0 - tx) + (b - c) * (1.0 - ty))
    return np.maximum(h1_, h2_)


SEA_LEVEL = OFFSET
