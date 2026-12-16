"""Height field for the PWR site. Metres. +X east (sea), +Y north."""
import numpy as np, math

PAD = dict(x0=-270.0, x1=290.0, y0=-225.0, y1=225.0, z=10.0)
BASIN_IN = (205.0, 100.0, 430.0, 132.0, -4.5)      # intake forebay  (x0,y0,x1,y1,floor)
BASIN_OUT = (205.0, -132.0, 430.0, -100.0, -4.5)   # discharge canal
GX0, GX1, GY0, GY1, STEP = -1150.0, 950.0, -900.0, 900.0, 5.0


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


def coast_x(y):
    y = np.asarray(y, dtype=np.float64)
    return 310.0 + 30.0 * np.sin(y / 280.0) + 22.0 * np.sin(y / 70.0 + 1.0)


def natural(x, y):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    d = coast_x(y) - x
    land = 3.0 + 0.012 * np.clip(d, 0, None)
    beach = sstep(0.0, 90.0, d)
    h_land = land * beach
    # hills inland
    hill = 140.0 * sstep(-640.0, -1150.0, x) * (0.45 + 0.9 * fbm(x / 260.0, y / 260.0, 4, 3))
    ridge = 38.0 * sstep(-520.0, -760.0, x) * fbm(x / 120.0 + 7, y / 120.0, 4, 9)
    # northern & southern headlands
    head = 55.0 * (sstep(520.0, 850.0, np.abs(y))) * sstep(-300.0, 250.0, x) * (0.4 + fbm(x / 180.0, y / 180.0, 3, 11))
    small = (fbm(x / 35.0, y / 35.0, 3, 21) - 0.5) * 1.6 * sstep(5.0, 40.0, d)
    h_land = h_land + (hill + ridge + head + small) * sstep(2.0, 60.0, d)
    # sea floor
    sea = d * 0.055 - 1.0 * np.abs(fbm(x / 60.0, y / 60.0, 3, 5) - 0.5)
    sea = np.maximum(sea, -70.0)
    return np.where(d >= 0, h_land, sea)


def _rect_dist(x, y, x0, y0, x1, y1):
    dx = np.maximum(np.maximum(x0 - x, x - x1), 0.0)
    dy = np.maximum(np.maximum(y0 - y, y - y1), 0.0)
    return np.hypot(dx, dy)


def pad_mask(x, y):
    p = PAD
    ex = (x - p['x1']) / 12.0
    wx = (p['x0'] - x) / 70.0
    ey = (np.abs(y) - p['y1']) / 70.0
    m = np.maximum(np.maximum(ex, wx), ey)
    return 1.0 - sstep(0.0, 1.0, m)


def height(x, y):
    x = np.asarray(x, dtype=np.float64)
    y = np.asarray(y, dtype=np.float64)
    h = natural(x, y)
    m = pad_mask(x, y)
    h = h * (1 - m) + PAD['z'] * m
    for (bx0, by0, bx1, by1, fz) in (BASIN_IN, BASIN_OUT):
        dd = _rect_dist(x, y, bx0, by0, bx1, by1)
        mb_ = 1.0 - sstep(0.0, 4.0, dd)
        h = h * (1 - mb_) + fz * mb_
    return h


def h1(x, y):
    return float(height(np.array([x]), np.array([y]))[0])


def grid():
    xs = np.arange(GX0, GX1 + 0.1, STEP)
    ys = np.arange(GY0, GY1 + 0.1, STEP)
    return xs, ys

