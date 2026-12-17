"""Procedural night sky (equirectangular): stars with colour, a Milky Way band with dust lanes.
Writes tex/gen/stars.png (8-bit sRGB). Run with system python (numpy only)."""
import numpy as np, zlib, struct, os, math

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tex", "gen")
os.makedirs(OUT, exist_ok=True)
W, H = 4096, 2048
rs = np.random.RandomState(77)


def png(path, rgb):
    h, w, _ = rgb.shape
    raw = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


img = np.zeros((H, W, 3), np.float32)

# --- Milky Way: soft band along a tilted great circle, modulated by multi-octave noise
lon = (np.arange(W) + 0.5) / W * 2 * np.pi
lat = (0.5 - (np.arange(H) + 0.5) / H) * np.pi
LON, LAT = np.meshgrid(lon, lat)
x = np.cos(LAT) * np.cos(LON); y = np.cos(LAT) * np.sin(LON); z = np.sin(LAT)
n = np.array([0.35, -0.25, 0.90]); n /= np.linalg.norm(n)
dist = x * n[0] + y * n[1] + z * n[2]      # sin of angular distance from the galactic plane
band = np.exp(-(dist / 0.16) ** 2)


def noise(scale, seed):
    r = np.random.RandomState(seed)
    g = r.rand(max(2, H // scale), max(2, W // scale)).astype(np.float32)
    # bilinear upsample via repeated resize
    from numpy import interp
    gy = np.linspace(0, g.shape[0] - 1, H); gx = np.linspace(0, g.shape[1] - 1, W)
    y0 = np.floor(gy).astype(int); x0 = np.floor(gx).astype(int)
    y1 = np.minimum(y0 + 1, g.shape[0] - 1); x1 = np.minimum(x0 + 1, g.shape[1] - 1)
    fy = (gy - y0)[:, None]; fx = (gx - x0)[None, :]
    return (g[np.ix_(y0, x0)] * (1 - fx) * (1 - fy) + g[np.ix_(y0, x1)] * fx * (1 - fy) + g[np.ix_(y1, x0)] * (1 - fx) * fy + g[np.ix_(y1, x1)] * fx * fy)


nz = 0.5 * noise(256, 1) + 0.3 * noise(96, 2) + 0.2 * noise(32, 3)
dust = np.clip(1.0 - 1.6 * np.clip(noise(64, 9) - 0.45, 0, 1) * band * 2.2, 0.15, 1.0)
mw = band * (0.25 + 0.9 * nz) * dust
core = np.exp(-(((LON - 4.2 + np.pi) % (2 * np.pi) - np.pi) / 0.9) ** 2) * band   # brighter galactic centre
mw = mw * (0.55 + 0.8 * core)
img[..., 0] += mw * 0.060; img[..., 1] += mw * 0.062; img[..., 2] += mw * 0.075

# --- faint star dust inside the band (many tiny stars)
cnt = 90000
sy = np.arccos(1 - 2 * rs.rand(cnt * 3)) ; sy = sy[:cnt * 3]
sx = rs.rand(cnt * 3) * 2 * np.pi
px = (sx / (2 * np.pi) * W).astype(int) % W
py = (sy / np.pi * H).astype(int).clip(0, H - 1)
w_ = band[py, px]
keep = rs.rand(len(px)) < w_ * 0.8
px, py = px[keep][:cnt], py[keep][:cnt]
v = (rs.rand(len(px)) ** 3) * 0.22
img[py, px, :] += v[:, None]

# --- real stars: ~7000, power-law brightness, colour temperature
cnt = 7000
sy = np.arccos(1 - 2 * rs.rand(cnt)); sx = rs.rand(cnt) * 2 * np.pi
px = sx / (2 * np.pi) * W; py = sy / np.pi * H
mag = rs.rand(cnt) ** 6.0            # most are faint
temp = rs.rand(cnt)
col = np.stack([0.75 + 0.25 * (1 - temp), 0.85 + 0.1 * (0.5 - np.abs(temp - 0.5)), 0.7 + 0.3 * temp], 1)
for i in range(cnt):
    cx, cy = px[i], py[i]
    # stars near the poles are stretched by the projection: widen in x
    s = 0.7 + 0.9 * mag[i]
    sxw = s / max(0.25, math.sin(sy[i]))
    r = int(3 * max(s, sxw)) + 1
    x0, y0 = int(cx), int(cy)
    xs = np.arange(x0 - r, x0 + r + 1); ys = np.arange(y0 - r, y0 + r + 1)
    X, Y = np.meshgrid(xs, ys)
    g = np.exp(-(((X - cx) / sxw) ** 2 + ((Y - cy) / s) ** 2))
    inten = 0.12 + 5.0 * mag[i]
    m = (Y >= 0) & (Y < H)
    img[Y[m], X[m] % W, :] += (g[m][:, None] * inten) * col[i]

def tileable_noise(n, beta, seed):
    """Periodic 1/f^beta noise, rank-equalised to a uniform [0,1] distribution."""
    r = np.random.RandomState(seed)
    F = np.fft.fft2(r.randn(n, n))
    fy = np.fft.fftfreq(n)[:, None]; fx = np.fft.fftfreq(n)[None, :]
    f = np.sqrt(fx * fx + fy * fy); f[0, 0] = 1.0
    F = F / f ** beta; F[0, 0] = 0
    a = np.real(np.fft.ifft2(F)).ravel()
    rk = np.empty(len(a)); rk[np.argsort(a)] = np.arange(len(a))
    return (rk / (len(a) - 1)).reshape(n, n)


pn = tileable_noise(1024, 1.7, 5)
g8 = (np.stack([pn, pn, pn], 2) * 255 + 0.5).astype(np.uint8)
png(os.path.join(OUT, "patch_noise.png"), g8)
print("wrote patch_noise.png")

img = np.clip(img, 0, 1.0) ** (1 / 2.2)
png(os.path.join(OUT, "stars.png"), (img * 255 + 0.5).astype(np.uint8))
print("wrote", os.path.join(OUT, "stars.png"))
