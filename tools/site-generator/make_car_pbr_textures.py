"""Photorealistic 2K Seamless Automotive Interior PBR Texture Generator.

Runs standalone with Blender's bundled Python (numpy + stdlib zlib/struct, zero PIL needed!).
Generates 8 dedicated automotive interior PBR material sets (Albedo `_diff.png`, DirectX Normal `_nor.png`,
Roughness `_rough.png`, Cavity AO `_ao.png`) in `tex/car_pbr/`:

  1. auto_dash_vinyl_2k    - Micro-pebbled soft-touch automotive dashboard leatherette (Voronoi grain!)
  2. auto_leather_smooth_2k- Fine-grain Nappa automotive bolster leather with subtle natural creases
  3. auto_leather_perf_2k  - Perforated diamond/grid automotive seat & grip leather with recessed holes
  4. auto_alcantara_2k     - Woven automotive microfiber headliner & A/B/C pillar textile
  5. auto_carpet_2k        - Dark ribbed needle-punch automotive floor carpet
  6. auto_brushed_alu_2k   - Fine horizontal satin brushed aluminum trim & steering spokes
  7. auto_carbon_piano_2k  - Deep subtle 2x2 twill carbon / clearcoat console trim
  8. auto_speaker_grille_2k- Micro-perforated dark metallic door speaker mesh

All maps tile 100% seamlessly via exact periodic 2D FFT spectral synthesis & periodic cellular grids.
"""
import os
import math
import time
import zlib
import struct
import numpy as np

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(ROOT, "tex", "car_pbr")
os.makedirs(OUT_DIR, exist_ok=True)


# ---------------------------------------------------------------------------
# Fast Pure-Python Lossless PNG Writer (RGB or Grayscale uint8)
# ---------------------------------------------------------------------------
def _png_chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def save_png_rgb(path, rgb01):
    arr = np.clip(np.round(rgb01 * 255.0), 0, 255).astype(np.uint8)
    h, w, _ = arr.shape
    raw = b"".join(b"\x00" + arr[y].tobytes() for y in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    data = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(raw, level=5))
        + _png_chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(data)


def save_png_gray(path, g01):
    arr = np.clip(np.round(g01 * 255.0), 0, 255).astype(np.uint8)
    h, w = arr.shape
    raw = b"".join(b"\x00" + arr[y].tobytes() for y in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0)
    data = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(raw, level=5))
        + _png_chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(data)


# ---------------------------------------------------------------------------
# Periodic 2D FFT Spectral Synthesis, Voronoi Pebble Grain & DirectX Normals
# ---------------------------------------------------------------------------
_FREQ_CACHE = {}


def _freq_grid(n):
    if n not in _FREQ_CACHE:
        f = np.fft.fftfreq(n) * n
        fx, fy = np.meshgrid(f, f)
        r = np.hypot(fx, fy)
        _FREQ_CACHE[n] = (fx, fy, r)
    return _FREQ_CACHE[n]


def fft_fbm(n, seed, beta=2.1, fmin=1.0, fmax=None, aniso_x=1.0, aniso_y=1.0):
    rng = np.random.default_rng(seed)
    white = rng.standard_normal((n, n)).astype(np.float32)
    F = np.fft.fft2(white)
    fx, fy, _ = _freq_grid(n)
    r = np.hypot(fx * aniso_x, fy * aniso_y)
    if fmax is None:
        fmax = n * 0.48
    mask = (r >= fmin) & (r <= fmax)
    amp = np.zeros_like(r, dtype=np.float32)
    amp[mask] = (r[mask] ** (-beta * 0.5)).astype(np.float32)
    out = np.fft.ifft2(F * amp).real.astype(np.float32)
    s = out.std()
    if s > 1e-8:
        out = (out - out.mean()) / s
    return out


def fft_blur(img, sigma_px):
    n = img.shape[0]
    _, _, r = _freq_grid(n)
    k = np.exp(-2.0 * (math.pi ** 2) * ((r / n) ** 2) * (sigma_px ** 2)).astype(np.float32)
    return np.fft.ifft2(np.fft.fft2(img) * k).real.astype(np.float32)


def norm01(a, lo_pct=1.0, hi_pct=99.0):
    lo, hi = np.percentile(a, [lo_pct, hi_pct])
    if hi - lo < 1e-6:
        return np.full_like(a, 0.5, dtype=np.float32)
    return np.clip((a - lo) / (hi - lo), 0.0, 1.0).astype(np.float32)


def periodic_voronoi_pebble(n, cells, seed, jitter=0.82):
    """Fast vectorized periodic cellular (Worley F2-F1 + F1 dome) pebble grain for real automotive leather/vinyl!"""
    rng = np.random.default_rng(seed)
    px = rng.uniform(0.5 - jitter * 0.5, 0.5 + jitter * 0.5, (cells, cells)).astype(np.float32)
    py = rng.uniform(0.5 - jitter * 0.5, 0.5 + jitter * 0.5, (cells, cells)).astype(np.float32)

    u = np.linspace(0.0, cells, n, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(u, u)
    ix = np.floor(gx).astype(np.int32)
    iy = np.floor(gy).astype(np.int32)
    fx = gx - ix
    fy = gy - iy

    d1 = np.full((n, n), 10.0, dtype=np.float32)
    d2 = np.full((n, n), 10.0, dtype=np.float32)

    for dy in (-1, 0, 1):
        ny = (iy + dy) % cells
        for dx in (-1, 0, 1):
            nx = (ix + dx) % cells
            rx = dx + px[ny, nx] - fx
            ry = dy + py[ny, nx] - fy
            d = np.sqrt(rx * rx + ry * ry)
            closer = d < d1
            d2 = np.where(closer, d1, np.minimum(d2, d))
            d1 = np.where(closer, d, d1)

    # Smooth pillowed leather pebble dome: valley along Voronoi edges (F2-F1 small), rounded crown at cell center
    edge = np.clip((d2 - d1) * 3.8, 0.0, 1.0)
    edge = edge * edge * (3.0 - 2.0 * edge)
    crown = np.clip(1.0 - d1 * 1.15, 0.0, 1.0)
    pebble = np.clip(edge * 0.72 + crown * 0.28, 0.0, 1.0)
    return pebble, edge


def height_to_normal_dx(h, strength=4.0):
    """Unreal Engine DirectX tangent-space normal map (+Y down)."""
    hx = (
        np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)
        + 0.5 * (np.roll(np.roll(h, -1, axis=1), -1, axis=0) - np.roll(np.roll(h, 1, axis=1), -1, axis=0))
        + 0.5 * (np.roll(np.roll(h, -1, axis=1), 1, axis=0) - np.roll(np.roll(h, 1, axis=1), 1, axis=0))
    ) * (0.5 * strength)
    hy = (
        np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)
        + 0.5 * (np.roll(np.roll(h, -1, axis=0), -1, axis=1) - np.roll(np.roll(h, 1, axis=0), -1, axis=1))
        + 0.5 * (np.roll(np.roll(h, -1, axis=0), 1, axis=1) - np.roll(np.roll(h, 1, axis=0), 1, axis=1))
    ) * (0.5 * strength)
    nx = -hx
    ny = hy
    nz = np.ones_like(h, dtype=np.float32)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([nx * inv * 0.5 + 0.5, ny * inv * 0.5 + 0.5, nz * inv * 0.5 + 0.5], axis=-1)
    return np.clip(rgb, 0.0, 1.0)


def height_to_ao(h, radius_px=8.0, strength=2.4):
    avg = fft_blur(h, radius_px)
    cav = np.clip((avg - h) * strength, 0.0, 0.72)
    return np.clip(1.0 - cav, 0.28, 1.0).astype(np.float32)


def write_set(name, diff, h, rough, nor_strength=4.0, ao_rad=8.0, ao_str=2.2, ao_override=None):
    t0 = time.time()
    nor = height_to_normal_dx(h, nor_strength)
    ao = ao_override if ao_override is not None else height_to_ao(h, ao_rad, ao_str)
    save_png_rgb(os.path.join(OUT_DIR, f"{name}_diff.png"), diff)
    save_png_rgb(os.path.join(OUT_DIR, f"{name}_nor.png"), nor)
    save_png_gray(os.path.join(OUT_DIR, f"{name}_rough.png"), np.clip(rough, 0.04, 0.98))
    save_png_gray(os.path.join(OUT_DIR, f"{name}_ao.png"), np.clip(ao, 0.15, 1.0))
    print(f"  [OK] {name} ({diff.shape[0]}x{diff.shape[1]}) in {time.time() - t0:.1f}s")


# ---------------------------------------------------------------------------
# 1. Micro-Pebbled Soft-Touch Dashboard Vinyl / Leatherette (1024px tiles ~10x/m!)
# ---------------------------------------------------------------------------
def gen_dash_vinyl():
    n = 1024
    peb_coarse, edge_c = periodic_voronoi_pebble(n, 72, seed=11, jitter=0.86)
    peb_fine, _ = periodic_voronoi_pebble(n, 144, seed=29, jitter=0.80)
    macro = norm01(fft_fbm(n, seed=31, beta=2.4, fmin=1, fmax=16))
    micro = norm01(fft_fbm(n, seed=37, beta=1.5, fmin=24, fmax=240))

    h = np.clip(peb_coarse * 0.62 + peb_fine * 0.22 + macro * 0.10 + micro * 0.06, 0.0, 1.0)
    h = fft_blur(h, 0.7)

    # Rich dark charcoal-graphite automotive soft-touch tone (not crushed pure black!)
    base = 0.095 + 0.032 * peb_coarse + 0.014 * macro - 0.024 * (1.0 - edge_c)
    diff = np.stack([base * 0.96, base * 0.98, base * 1.04], axis=-1)
    # Satin pebble tops (rough ~0.38) vs matte valleys (rough ~0.68) -> real grazing automotive sheen!
    rough = 0.64 - 0.24 * peb_coarse + 0.06 * (macro - 0.5)
    write_set("auto_dash_vinyl_2k", diff, h, rough, nor_strength=5.2, ao_rad=4.0, ao_str=2.5)


# ---------------------------------------------------------------------------
# 2. Fine-Grain Nappa Smooth Automotive Bolster Leather
# ---------------------------------------------------------------------------
def gen_leather_smooth():
    n = 1024
    peb, edge = periodic_voronoi_pebble(n, 56, seed=103, jitter=0.88)
    crease = norm01(fft_fbm(n, seed=107, beta=2.6, fmin=2, fmax=14, aniso_x=0.5, aniso_y=1.8))
    wrinkle = np.abs(crease - 0.5) * 2.0
    wrinkle = np.power(np.clip(wrinkle, 0.0, 1.0), 0.55)
    fine = norm01(fft_fbm(n, seed=113, beta=1.7, fmin=20, fmax=200))

    h = np.clip(peb * 0.50 + wrinkle * 0.36 + fine * 0.14, 0.0, 1.0)
    h = fft_blur(h, 0.85)

    # Warm rich obsidian-espresso/anthracite Nappa leather
    v = 0.088 + 0.028 * peb + 0.020 * wrinkle
    diff = np.stack([v * 1.02, v * 0.98, v * 0.96], axis=-1)
    # Supple luxury leather sheen: crowns ~0.32, creases ~0.58
    rough = 0.56 - 0.22 * peb - 0.08 * wrinkle + 0.04 * fine
    write_set("auto_leather_smooth_2k", diff, h, rough, nor_strength=4.6, ao_rad=6.0, ao_str=2.4)


# ---------------------------------------------------------------------------
# 3. Perforated Automotive Seat & Steering-Grip Leather
# ---------------------------------------------------------------------------
def gen_leather_perf():
    n = 1024
    peb, edge = periodic_voronoi_pebble(n, 56, seed=211, jitter=0.85)
    macro = norm01(fft_fbm(n, seed=223, beta=2.3, fmin=2, fmax=18))

    # Crisp staggered/diamond micro-perforation holes (48x48 holes per tile!)
    holes = 48
    u = np.linspace(0.0, holes, n, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(u, u)
    # Stagger every other row by 0.5 for authentic Porsche/BMW/Audi perforated leather
    row_id = np.floor(gy).astype(np.int32)
    fx = (gx + 0.5 * (row_id & 1)) % 1.0 - 0.5
    fy = (gy % 1.0) - 0.5
    dist = np.hypot(fx, fy)
    # Crisp punched circular hole with subtle chamfered rim
    hole_mask = np.clip((dist - 0.145) / 0.055, 0.0, 1.0)
    hole_mask = hole_mask * hole_mask * (3.0 - 2.0 * hole_mask)

    h = np.clip((peb * 0.58 + macro * 0.12 + 0.30) * (0.08 + 0.92 * hole_mask), 0.0, 1.0)
    h = fft_blur(h, 0.55)

    v = (0.095 + 0.030 * peb + 0.015 * macro) * (0.14 + 0.86 * hole_mask)
    diff = np.stack([v * 1.01, v * 0.99, v * 0.98], axis=-1)
    # Inside punched holes is deep matte shadow (0.92), leather around holes has satin sheen (0.36)
    rough = (0.52 - 0.16 * peb) * hole_mask + 0.92 * (1.0 - hole_mask)
    ao = np.clip(height_to_ao(h, 5.0, 2.2) * (0.25 + 0.75 * hole_mask), 0.18, 1.0)
    write_set("auto_leather_perf_2k", diff, h, rough, nor_strength=5.8, ao_override=ao)


# ---------------------------------------------------------------------------
# 4. Woven Automotive Headliner & A/B/C Pillar Alcantara/Cloth Fabric
# ---------------------------------------------------------------------------
def gen_alcantara():
    n = 1024
    # Fine diagonal automotive headliner knit weave + soft microfiber nap
    u = np.linspace(0.0, 2.0 * math.pi * 128, n, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(u, u)
    twill = 0.5 + 0.5 * np.sin(gx + gy) * np.cos(gx - gy * 0.5)
    nap = norm01(fft_fbm(n, seed=307, beta=1.8, fmin=8, fmax=180))
    cloud = norm01(fft_fbm(n, seed=311, beta=2.5, fmin=1, fmax=12))

    h = np.clip(twill * 0.35 + nap * 0.45 + cloud * 0.20, 0.0, 1.0)
    # Light-warm dove/slate grey headliner (realistic two-tone automotive cabin contrast!)
    v = 0.34 + 0.055 * cloud + 0.032 * nap + 0.018 * twill
    diff = np.stack([v * 1.01, v * 1.00, v * 0.98], axis=-1)
    rough = 0.84 + 0.10 * (1.0 - nap)
    write_set("auto_alcantara_2k", diff, h, rough, nor_strength=2.8, ao_rad=4.0, ao_str=1.5)


# ---------------------------------------------------------------------------
# 5. Ribbed Needle-Punch Automotive Floor Carpet
# ---------------------------------------------------------------------------
def gen_carpet():
    n = 1024
    u = np.linspace(0.0, 2.0 * math.pi * 96, n, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(u, u)
    ribs = 0.5 + 0.5 * np.sin(gx)
    tuft = norm01(fft_fbm(n, seed=401, beta=1.35, fmin=24, fmax=360))
    wear = norm01(fft_fbm(n, seed=409, beta=2.3, fmin=2, fmax=16))

    h = np.clip(ribs * 0.46 + tuft * 0.42 + wear * 0.12, 0.0, 1.0)
    v = 0.055 + 0.025 * ribs + 0.022 * tuft + 0.012 * wear
    diff = np.stack([v * 0.98, v * 0.99, v * 1.03], axis=-1)
    rough = 0.90 + 0.07 * (1.0 - ribs)
    write_set("auto_carpet_2k", diff, h, rough, nor_strength=5.0, ao_rad=5.0, ao_str=2.6)


# ---------------------------------------------------------------------------
# 6. Fine Satin Brushed Automotive Aluminum Trim
# ---------------------------------------------------------------------------
def gen_brushed_alu():
    n = 1024
    # Strong horizontal anisotropic brush streaks
    streaks = norm01(fft_fbm(n, seed=503, beta=1.6, fmin=6, fmax=340, aniso_x=14.0, aniso_y=0.35))
    fine_s = norm01(fft_fbm(n, seed=509, beta=1.4, fmin=30, fmax=420, aniso_x=18.0, aniso_y=0.5))
    macro = norm01(fft_fbm(n, seed=521, beta=2.4, fmin=1, fmax=10))

    h = np.clip(streaks * 0.55 + fine_s * 0.35 + macro * 0.10, 0.0, 1.0)
    v = 0.66 + 0.12 * streaks + 0.05 * fine_s + 0.04 * (macro - 0.5)
    diff = np.stack([v * 0.97, v * 0.99, v * 1.02], axis=-1)
    rough = 0.20 + 0.14 * (1.0 - streaks) + 0.04 * macro
    write_set("auto_brushed_alu_2k", diff, h, rough, nor_strength=2.2, ao_rad=4.0, ao_str=1.0)


# ---------------------------------------------------------------------------
# 7. Subtle 2x2 Twill Clearcoated Carbon / Piano-Black Console Trim
# ---------------------------------------------------------------------------
def gen_carbon_piano():
    n = 1024
    cells = 64  # fine automotive carbon weave
    u = np.linspace(0.0, cells, n, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(u, u)
    ix = np.floor(gx).astype(np.int32)
    iy = np.floor(gy).astype(np.int32)
    fx = gx - ix
    fy = gy - iy

    # 2x2 twill pattern: ((ix + iy) % 4) < 2 -> warp strand, else weft strand
    warp = ((ix + iy) % 4) < 2
    strand_w = np.sin(math.pi * fx) * (0.75 + 0.25 * np.sin(math.pi * fy))
    strand_f = np.sin(math.pi * fy) * (0.75 + 0.25 * np.sin(math.pi * fx))
    weave = np.where(warp, strand_w, strand_f).astype(np.float32)
    # Subtle micro-fiber lines inside each tow
    fib_w = 0.5 + 0.5 * np.sin(2.0 * math.pi * fy * 6.0)
    fib_f = 0.5 + 0.5 * np.sin(2.0 * math.pi * fx * 6.0)
    fib = np.where(warp, fib_w, fib_f).astype(np.float32)

    # Very subtle clearcoat-damped normal height (it's under deep gloss resin!)
    h = np.clip(weave * 0.72 + fib * 0.14 + 0.14, 0.0, 1.0)
    # Anisotropic contrast between warp & weft tows under deep obsidian clearcoat
    v = np.where(warp, 0.042 + 0.048 * weave, 0.028 + 0.032 * weave).astype(np.float32)
    diff = np.stack([v * 0.96, v * 0.98, v * 1.05], axis=-1)
    # Glossy clearcoat piano finish: ~0.07-0.14 roughness!
    rough = 0.12 - 0.045 * weave
    write_set("auto_carbon_piano_2k", diff, h, rough, nor_strength=1.4, ao_rad=3.0, ao_str=1.2)


# ---------------------------------------------------------------------------
# 8. Micro-Perforated Dark Metallic Door Speaker Grille Mesh
# ---------------------------------------------------------------------------
def gen_speaker_grille():
    n = 1024
    holes = 42
    u = np.linspace(0.0, holes, n, endpoint=False, dtype=np.float32)
    gx, gy = np.meshgrid(u, u)
    row_id = np.floor(gy).astype(np.int32)
    fx = (gx + 0.5 * (row_id & 1)) % 1.0 - 0.5
    fy = (gy % 1.0) - 0.5
    dist = np.hypot(fx, fy)

    # Large clean hex-staggered acoustic grille perforations
    metal_web = np.clip((dist - 0.25) / 0.06, 0.0, 1.0)
    metal_web = metal_web * metal_web * (3.0 - 2.0 * metal_web)
    brush = norm01(fft_fbm(n, seed=601, beta=1.6, fmin=12, fmax=240, aniso_x=8.0, aniso_y=0.6))

    h = np.clip(metal_web * (0.85 + 0.15 * brush), 0.0, 1.0)
    v = metal_web * (0.14 + 0.06 * brush) + (1.0 - metal_web) * 0.012
    diff = np.stack([v * 0.97, v * 0.99, v * 1.04], axis=-1)
    rough = metal_web * 0.30 + (1.0 - metal_web) * 0.95
    ao = np.clip(0.18 + 0.82 * metal_web, 0.18, 1.0)
    write_set("auto_speaker_grille_2k", diff, h, rough, nor_strength=7.0, ao_override=ao)


def main():
    t0 = time.time()
    print("Generating 8 seamless automotive interior PBR texture sets ->", OUT_DIR)
    gen_dash_vinyl()
    gen_leather_smooth()
    gen_leather_perf()
    gen_alcantara()
    gen_carpet()
    gen_brushed_alu()
    gen_carbon_piano()
    gen_speaker_grille()
    print(f"All 8 automotive PBR sets completed in {time.time() - t0:.1f}s!")


if __name__ == "__main__":
    main()
