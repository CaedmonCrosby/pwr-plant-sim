"""Procedural textures (numpy -> PNG through Blender images)."""
import bpy, numpy as np, math, os

TEX = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tex", "gen")
os.makedirs(TEX, exist_ok=True)
rs = np.random.RandomState(1234)


def save(name, rgba, srgb=True):
    h, w, _ = rgba.shape
    img = bpy.data.images.new(name, w, h, alpha=True)
    img.colorspace_settings.name = 'sRGB' if srgb else 'Non-Color'
    img.pixels.foreach_set(np.flipud(rgba).astype(np.float32).ravel())
    img.filepath_raw = os.path.join(TEX, name + ".png")
    img.file_format = 'PNG'
    img.save()


def stamp_ellipse(rgba, cx, cy, a, b, ang, col, soft=1.0):
    h, w, _ = rgba.shape
    r = int(max(a, b) + 2)
    x0, x1 = int(cx) - r, int(cx) + r + 1
    y0, y1 = int(cy) - r, int(cy) + r + 1
    xs = np.arange(x0, x1)
    ys = np.arange(y0, y1)
    X, Y = np.meshgrid(xs, ys)
    dx, dy = X - cx, Y - cy
    c, s = math.cos(ang), math.sin(ang)
    u = (dx * c + dy * s) / a
    v = (-dx * s + dy * c) / b
    m = (u * u + v * v) < 1.0
    # shading across leaf (darker at one side)
    shade = 0.8 + 0.25 * np.clip(v, -1, 1)
    mi, mj = (X[m] % w), (Y[m] % h)
    for ch in range(3):
        rgba[mj, mi, ch] = np.clip(col[ch] * shade[m], 0, 1)
    rgba[mj, mi, 3] = 1.0


def draw_line(rgba, x0, y0, x1, y1, col, th=1.5):
    h, w, _ = rgba.shape
    n = int(max(abs(x1 - x0), abs(y1 - y0)) * 2) + 2
    for i in range(n + 1):
        t = i / n
        x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
        r = int(math.ceil(th))
        for oy in range(-r, r + 1):
            for ox in range(-r, r + 1):
                if ox * ox + oy * oy <= th * th:
                    xi, yi = int(x) + ox, int(y) + oy
                    if 0 <= xi < w and 0 <= yi < h:
                        rgba[yi, xi, :3] = col
                        rgba[yi, xi, 3] = 1.0


def leaf_cluster(name, base, n=170, size=(13, 7), var=0.18, size_px=512):
    rgba = np.zeros((size_px, size_px, 4), np.float32)
    rgba[..., :3] = np.array(base) * 0.6
    for k in range(n):
        cx, cy = rs.uniform(30, size_px - 30), rs.uniform(30, size_px - 30)
        # keep inside a blobby disc
        if (cx - size_px / 2) ** 2 + (cy - size_px / 2) ** 2 > (size_px * 0.46) ** 2:
            continue
        col = np.array(base) * (1 + rs.uniform(-var, var, 3) * np.array([0.6, 1.0, 0.5]))
        stamp_ellipse(rgba, cx, cy, size[0] * rs.uniform(0.8, 1.3), size[1] * rs.uniform(0.8, 1.3), rs.uniform(0, 6.28), col)
    save(name, rgba)


def pine_branch(name, size_px=512):
    rgba = np.zeros((size_px, size_px, 4), np.float32)
    rgba[..., :3] = np.array([0.08, 0.2, 0.08])
    cx = size_px // 2
    draw_line(rgba, cx, size_px - 4, cx, 20, np.array([0.18, 0.12, 0.07]), 2.2)
    for k in range(70):
        y = size_px - 10 - k * (size_px - 40) / 70
        L = 120 * (1 - (size_px - y) / size_px * 0.7) + 25
        for sgn in (-1, 1):
            a = math.radians(rs.uniform(52, 75))
            x1 = cx + sgn * math.sin(a) * L * rs.uniform(0.7, 1.0)
            y1 = y - math.cos(a) * L * rs.uniform(0.35, 0.6) + 14
            col = np.array([0.07, 0.22, 0.09]) * rs.uniform(0.7, 1.4)
            draw_line(rgba, cx, y, x1, y1, col, 1.6)
            # needles
            for q in range(10):
                f = q / 10
                px, py = cx + (x1 - cx) * f, y + (y1 - y) * f
                for t in (-1, 1):
                    draw_line(rgba, px, py, px + t * 14 * math.cos(a * 0.3), py + 9 + rs.uniform(-3, 3), col * 1.1, 0.9)
    save(name, rgba)


def palm_frond(name, size_px=512):
    rgba = np.zeros((size_px, size_px, 4), np.float32)
    cx = 40
    cy = size_px // 2
    draw_line(rgba, 6, cy, size_px - 20, cy + 6, np.array([0.25, 0.3, 0.1]), 2.4)
    n = 60
    for k in range(n):
        f = k / n
        x = 20 + f * (size_px - 60)
        L = 150 * math.sin(math.pi * min(1, f * 1.1 + 0.05)) + 14
        for sgn in (-1, 1):
            x1 = x + 70 * (0.6 + 0.4 * f) * 0.6
            y1 = cy + sgn * L * (0.9) + 12
            col = np.array([0.1, 0.32, 0.08]) * rs.uniform(0.75, 1.3)
            draw_line(rgba, x, cy + 3, x1, cy + sgn * L, col, 1.4)
    save(name, rgba)


def grass_tuft(name, size_px=256):
    rgba = np.zeros((size_px, size_px, 4), np.float32)
    for k in range(40):
        x0 = rs.uniform(30, size_px - 30)
        lean = rs.uniform(-60, 60)
        H = rs.uniform(110, 245)
        w0 = rs.uniform(3.0, 6.0)
        n = int(H)
        for i in range(n):
            t = i / n
            x = x0 + lean * t * t
            y = size_px - 1 - i
            wd = w0 * (1 - t) * 0.9 + 0.5
            col = np.array([0.18, 0.38, 0.08]) * (0.55 + 0.7 * t) * rs.uniform(0.9, 1.1)
            for xi in range(int(x - wd), int(x + wd) + 1):
                if 0 <= xi < size_px and 0 <= y < size_px:
                    rgba[y, xi, :3] = col
                    rgba[y, xi, 3] = 1.0
    save(name, rgba)


def chainlink(name, size_px=256):
    rgba = np.zeros((size_px, size_px, 4), np.float32)
    s = size_px / 4
    for k in range(-8, 12):
        draw_line(rgba, 0, k * s, size_px, k * s + size_px, np.array([0.62, 0.64, 0.66]), 1.3)
        draw_line(rgba, 0, k * s + size_px, size_px, k * s, np.array([0.62, 0.64, 0.66]), 1.3)
    save(name, rgba)


def solar(name, size_px=256):
    img = np.zeros((size_px, size_px, 4), np.float32)
    img[..., 3] = 1
    img[..., 0], img[..., 1], img[..., 2] = 0.03, 0.06, 0.16
    cell = size_px // 6
    for i in range(6):
        for j in range(10 if False else 6):
            x0, y0 = i * cell, j * cell
            img[y0 + 2:y0 + cell - 2, x0 + 2:x0 + cell - 2, :3] = np.array([0.05, 0.1, 0.27]) * (1 + 0.1 * rs.uniform(-1, 1))
            img[y0 + 2:y0 + cell - 2, x0 + cell // 3:x0 + cell // 3 + 1, :3] = 0.55
            img[y0 + 2:y0 + cell - 2, x0 + 2 * cell // 3:x0 + 2 * cell // 3 + 1, :3] = 0.55
    save(name, img)


def tile_roof(name, size_px=512):
    img = np.zeros((size_px, size_px, 4), np.float32)
    img[..., 3] = 1
    X, Y = np.meshgrid(np.arange(size_px), np.arange(size_px))
    cols = 12
    rows = 14
    u = (X / size_px * cols)
    v = (Y / size_px * rows)
    row = np.floor(v).astype(int)
    uu = (u + (row % 2) * 0.5) % 1.0
    barrel = np.sin(uu * math.pi)
    vv = v % 1.0
    shade = 0.45 + 0.55 * barrel * (0.65 + 0.35 * vv)
    base = np.array([0.62, 0.26, 0.15])
    rnd = rs.uniform(0.85, 1.15, (rows * 2 + 2, cols * 2 + 2))
    var = rnd[(v * 1).astype(int) % rnd.shape[0], (u.astype(int)) % rnd.shape[1]]
    for ch in range(3):
        img[..., ch] = base[ch] * shade * var
    save(name, img)


def wave_normal(name, size_px=512):
    X, Y = np.meshgrid(np.arange(size_px) / size_px * 2 * math.pi, np.arange(size_px) / size_px * 2 * math.pi)
    h = np.zeros_like(X)
    for k in range(14):
        kx, ky = rs.randint(-6, 7), rs.randint(-6, 7)
        if kx == 0 and ky == 0:
            continue
        a = 1.0 / (1 + math.hypot(kx, ky)) ** 1.2
        h += a * np.sin(kx * X + ky * Y + rs.uniform(0, 6.28))
    gx = np.gradient(h, axis=1) * 12
    gy = np.gradient(h, axis=0) * 12
    n = np.stack([-gx, -gy, np.ones_like(h)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    rgba = np.ones((size_px, size_px, 4), np.float32)
    rgba[..., :3] = n * 0.5 + 0.5
    save(name, rgba, srgb=False)


def warning(name, size_px=256):
    img = np.zeros((size_px, size_px, 4), np.float32)
    img[..., 3] = 1
    X, Y = np.meshgrid(np.arange(size_px), np.arange(size_px))
    m = ((X + Y) // 32) % 2 == 0
    img[m, :3] = (0.95, 0.75, 0.05)
    img[~m, :3] = (0.05, 0.05, 0.05)
    save(name, img)


def make_all():
    leaf_cluster("leaf_oak", (0.13, 0.30, 0.07))
    leaf_cluster("leaf_olive", (0.25, 0.34, 0.16), 220, (10, 4))
    pine_branch("leaf_pine")
    palm_frond("leaf_palm")
    grass_tuft("grass_blade")
    chainlink("chainlink")
    solar("solar_cells")
    tile_roof("tile_roof")
    wave_normal("water_normal")
    warning("warning_stripes")
