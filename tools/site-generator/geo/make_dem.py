"""Downloads AWS Terrain Tiles (terrarium, public domain-ish USGS 3DEP/SRTM mix) around SONGS and resamples
them onto a regular grid in the plant frame -> dem_plant.npy (+ meta in dem_plant.json).
Run with the system python (needs numpy + pillow)."""
import os, math, io, json, urllib.request, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo_common as G

here = os.path.dirname(os.path.abspath(__file__))
TD = os.path.join(here, 'tiles')
os.makedirs(TD, exist_ok=True)
Z = 15
# plant-frame extent and grid step of the output DEM
X0, X1, Y0, Y1, STEP = -3200.0, 1300.0, -3000.0, 3000.0, 4.0


def ll_to_tile(lat, lon, z):
    n = 2 ** z
    x = (lon + 180.0) / 360.0 * n
    y = (1.0 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2.0 * n
    return x, y


def tile(z, x, y):
    p = os.path.join(TD, '%d_%d_%d.png' % (z, x, y))
    if not os.path.exists(p):
        url = 'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%d/%d/%d.png' % (z, x, y)
        req = urllib.request.Request(url, headers={'User-Agent': 'pwr-plant-sim/1.0'})
        data = urllib.request.urlopen(req, timeout=60).read()
        open(p, 'wb').write(data)
    im = np.asarray(Image.open(p).convert('RGB')).astype(np.float64)
    return im[..., 0] * 256.0 + im[..., 1] + im[..., 2] / 256.0 - 32768.0


def main():
    corners = [(X0, Y0), (X0, Y1), (X1, Y0), (X1, Y1)]
    lls = [G.enu_to_ll(*G.plant_to_enu(x, y)) for x, y in corners]
    tx = [ll_to_tile(la, lo, Z) for la, lo in lls]
    xa, xb = int(math.floor(min(t[0] for t in tx))), int(math.floor(max(t[0] for t in tx)))
    ya, yb = int(math.floor(min(t[1] for t in tx))), int(math.floor(max(t[1] for t in tx)))
    print('tiles x', xa, xb, 'y', ya, yb, 'count', (xb - xa + 1) * (yb - ya + 1))
    W = (xb - xa + 1) * 256
    Hh = (yb - ya + 1) * 256
    big = np.zeros((Hh, W))
    for j in range(ya, yb + 1):
        for i in range(xa, xb + 1):
            big[(j - ya) * 256:(j - ya + 1) * 256, (i - xa) * 256:(i - xa + 1) * 256] = tile(Z, i, j)
    print('stitched', big.shape, 'min/max', big.min(), big.max())
    xs = np.arange(X0, X1 + 0.01, STEP)
    ys = np.arange(Y0, Y1 + 0.01, STEP)
    PX, PY = np.meshgrid(xs, ys)
    E = G.T[0] + PX * G.NX[0] + PY * G.MY[0]
    N = G.T[1] + PX * G.NX[1] + PY * G.MY[1]
    LAT = G.LAT0 + N / G.KY
    LON = G.LON0 + E / G.KX
    n = 2 ** Z
    u = ((LON + 180.0) / 360.0 * n - xa) * 256.0 - 0.5
    v = ((1.0 - np.arcsinh(np.tan(np.radians(LAT))) / math.pi) / 2.0 * n - ya) * 256.0 - 0.5
    u0 = np.clip(np.floor(u).astype(int), 0, W - 2)
    v0 = np.clip(np.floor(v).astype(int), 0, Hh - 2)
    fu = np.clip(u - u0, 0, 1)
    fv = np.clip(v - v0, 0, 1)
    h = (big[v0, u0] * (1 - fu) * (1 - fv) + big[v0, u0 + 1] * fu * (1 - fv) + big[v0 + 1, u0] * (1 - fu) * fv + big[v0 + 1, u0 + 1] * fu * fv)
    np.save(os.path.join(here, 'dem_plant.npy'), h.astype(np.float32))
    json.dump(dict(x0=X0, x1=X1, y0=Y0, y1=Y1, step=STEP, nx=len(xs), ny=len(ys)), open(os.path.join(here, 'dem_plant.json'), 'w'))
    print('dem', h.shape, h.min(), h.max())
    # plant elevation
    ix = int((-20 - X0) / STEP)
    iy = int((0 - Y0) / STEP)
    print('elevation at containment axis', h[iy, ix])


main()
