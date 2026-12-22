"""High-Resolution (2048x2048) Seamless PBR Texture Suite Generator for PWR Plant Simulator.

Generates photographic-grade seamless PBR maps (Albedo `_diff.png`, Normal `_nor.png`,
Roughness `_rough.png`, Ambient Occlusion `_ao.png`) for all nuclear industrial materials:
  1. concrete_formwork_2k    - Architectural poured concrete with form seams, tie-cones & rain streaks
  2. concrete_epoxy_floor_2k - Troweled industrial nuclear floor with joints, scuff sheen & wear
  3. steel_liner_blue_2k     - Welded steel containment liner with raised weld seams & marine epoxy
  4. steel_brushed_2k        - Anisotropic brushed stainless / machined steel with scratches & seams
  5. steel_dark_iron_2k      - Forged dark structural steel with mill-scale pitting & oil sheen
  6. aluminum_lagging_2k     - Thermal pipe/vessel aluminum jacketing with lock-seams & brushed grain
  7. diamond_plate_2k        - Heavy industrial raised diamond-plate steel decking with worn ridges
  8. industrial_enamel_blue_2k - Hammertone turbine/motor heavy industrial blue-grey enamel
  9. safety_paint_yellow_2k  - Scuffed OSHA industrial safety-yellow painted steel
 10. corrugated_cladding_2k  - Deep trapezoidal ribbed galvanized industrial siding with fasteners
 11. mcr_enamel_sage_2k      - Vintage nuclear control-board sage-green baked hammertone enamel
 12. acoustic_ceiling_2k     - Perforated fissured acoustic ceiling tiles with T-bar shadow reveals
 13. carpet_tech_2k          - Low-static modular dark-slate technical control-room carpet tiles
 14. asphalt_hq_2k           - Coastal weathered asphalt with mineral aggregate & tar-crack seams
 15. wood_walnut_2k          - Satin-finished walnut wood grain with fine open-pore normal detail
 16. brick_industrial_2k     - Weathered industrial masonry brick with recessed mortar & spalling

All noise uses exact periodic 2D FFT spectral synthesis so every texture tiles 100% seamlessly.
"""
import os
import sys
import time
import math
import numpy as np
from PIL import Image

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tex", "pbr2k")
os.makedirs(OUT_DIR, exist_ok=True)

N = 2048  # 2K resolution for razor-sharp close-up fidelity


# ---------------------------------------------------------------------------
# Fast Vectorized Seamless 2D FFT Spectral Noise & Filters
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
    """Zero-mean, unit-std seamless 2D fractional Brownian motion via periodic FFT."""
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
    """Exact periodic Gaussian blur via 2D FFT."""
    n = img.shape[0]
    fx, fy, r = _freq_grid(n)
    k = np.exp(-2.0 * (math.pi ** 2) * ((r / n) ** 2) * (sigma_px ** 2)).astype(np.float32)
    return np.fft.ifft2(np.fft.fft2(img) * k).real.astype(np.float32)


def norm01(a, lo_pct=1.0, hi_pct=99.0):
    lo, hi = np.percentile(a, [lo_pct, hi_pct])
    if hi - lo < 1e-6:
        return np.full_like(a, 0.5, dtype=np.float32)
    return np.clip((a - lo) / (hi - lo), 0.0, 1.0).astype(np.float32)


def height_to_normal_dx(h, strength=4.0):
    """Compute Unreal Engine (DirectX tangent-space, +Y down) normal map from seamless heightfield h in [0,1]."""
    # Periodic Sobel derivatives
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
    # DirectX/UE tangent space: R = -dh/dx, G = +dh/dy (so tops of raised features catch light from above!), B = +1
    nx = -hx
    ny = hy
    nz = np.ones_like(h, dtype=np.float32)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([nx * inv * 0.5 + 0.5, ny * inv * 0.5 + 0.5, nz * inv * 0.5 + 0.5], axis=-1)
    return np.clip(rgb, 0.0, 1.0)


def height_to_ao(h, radius_px=12.0, strength=2.6):
    """Cavity ambient occlusion from seamless heightfield: darkens grooves, pits, seams & valleys."""
    avg = fft_blur(h, radius_px)
    cav = np.clip((avg - h) * strength, 0.0, 0.72)
    avg2 = fft_blur(h, radius_px * 3.0)
    cav2 = np.clip((avg2 - h) * (strength * 0.45), 0.0, 0.45)
    return np.clip(1.0 - cav - cav2, 0.22, 1.0).astype(np.float32)


def save_suite(name, diff_rgb, h_field, rough, nor_strength=5.0, ao_radius=10.0, ao_strength=2.5, ao_override=None):
    t0 = time.time()
    nor = height_to_normal_dx(h_field, strength=nor_strength)
    ao = ao_override if ao_override is not None else height_to_ao(h_field, radius_px=ao_radius, strength=ao_strength)
    diff_u8 = np.clip(diff_rgb * 255.0 + 0.5, 0, 255).astype(np.uint8)
    nor_u8 = np.clip(nor * 255.0 + 0.5, 0, 255).astype(np.uint8)
    rough_u8 = np.clip(rough * 255.0 + 0.5, 0, 255).astype(np.uint8)
    ao_u8 = np.clip(ao * 255.0 + 0.5, 0, 255).astype(np.uint8)
    Image.fromarray(diff_u8, "RGB").save(os.path.join(OUT_DIR, f"{name}_diff.png"), optimize=False, compress_level=4)
    Image.fromarray(nor_u8, "RGB").save(os.path.join(OUT_DIR, f"{name}_nor.png"), optimize=False, compress_level=4)
    Image.fromarray(rough_u8, "L").save(os.path.join(OUT_DIR, f"{name}_rough.png"), optimize=False, compress_level=4)
    Image.fromarray(ao_u8, "L").save(os.path.join(OUT_DIR, f"{name}_ao.png"), optimize=False, compress_level=4)
    print(f"  [ok] {name:<28s} ({N}x{N} x4 maps, {time.time() - t0:.1f}s)", flush=True)


def _coords(n=N):
    u = np.linspace(0.0, 1.0, n, endpoint=False, dtype=np.float32)
    return np.meshgrid(u, u)


# ---------------------------------------------------------------------------
# 1. Architectural Nuclear Formwork Concrete (seams, tie-cones, rain streaks)
# ---------------------------------------------------------------------------
def gen_concrete_formwork():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 101, beta=2.4, fmin=1.0, fmax=40.0))
    med = norm01(fft_fbm(N, 102, beta=1.9, fmin=8.0, fmax=180.0))
    fine = norm01(fft_fbm(N, 103, beta=1.3, fmin=60.0, fmax=800.0))
    pores = (fft_fbm(N, 104, beta=0.6, fmin=90.0, fmax=700.0) < -2.0).astype(np.float32)
    # 2x4 formwork panel grid
    nx_p, ny_p = 2, 4
    pu = (U * nx_p) % 1.0
    pv = (V * ny_p) % 1.0
    pix = np.floor(U * nx_p).astype(np.int32)
    piy = np.floor(V * ny_p).astype(np.int32)
    rng = np.random.default_rng(105)
    panel_tone = rng.uniform(0.93, 1.06, (ny_p, nx_p)).astype(np.float32)[piy, pix]
    # Recessed beveled formwork seams
    du = np.minimum(pu, 1.0 - pu)
    dv = np.minimum(pv, 1.0 - pv)
    seam_u = np.clip(1.0 - du / 0.0055, 0.0, 1.0)
    seam_v = np.clip(1.0 - dv / 0.009, 0.0, 1.0)
    seam = np.maximum(seam_u, seam_v)
    # Circular recessed tie-rod cone holes (2x2 per panel) + faint rust/water drip below each
    cone = np.zeros((N, N), dtype=np.float32)
    drip = np.zeros((N, N), dtype=np.float32)
    for cy_f in (0.25, 0.75):
        for cx_f in (0.22, 0.78):
            dx = (pu - cx_f) / nx_p
            dy = (pv - cy_f) / ny_p
            d = np.hypot(dx, dy)
            cone = np.maximum(cone, np.clip(1.0 - d / 0.011, 0.0, 1.0))
            # Subtle vertical drip stain below each tie-cone
            in_drip_x = np.exp(-((dx / 0.012) ** 2))
            below = np.clip((dy - 0.005) / 0.14, 0.0, 1.0)
            in_drip_y = np.where((dy > 0.005) & (dy < 0.16), (1.0 - below) ** 1.4, 0.0)
            drip = np.maximum(drip, in_drip_x * in_drip_y)
    # Vertical coastal rain weathering streaks
    streaks = norm01(fft_fbm(N, 106, beta=2.2, fmin=3.0, fmax=120.0, aniso_x=4.5, aniso_y=0.45))
    h = 0.62 + 0.10 * (macro - 0.5) + 0.12 * (med - 0.5) + 0.09 * (fine - 0.5)
    h -= 0.14 * pores + 0.34 * seam + 0.42 * cone
    h = np.clip(h, 0.0, 1.0)
    # Warm architectural California limestone-concrete palette (never muddy yellow, never sterile white)
    base = np.array([0.62, 0.60, 0.56], dtype=np.float32)
    tone = panel_tone * (0.86 + 0.22 * macro + 0.12 * (med - 0.5) + 0.06 * (fine - 0.5))
    tone *= (1.0 - 0.14 * (1.0 - streaks))
    diff = base[None, None, :] * tone[..., None]
    # Darken seams, tie-cones & subtle rust-brown drips
    diff *= (1.0 - 0.36 * seam - 0.44 * cone - 0.18 * pores)[..., None]
    diff[..., 0] = np.clip(diff[..., 0] * (1.0 - 0.12 * drip) + 0.03 * drip, 0.0, 1.0)
    diff[..., 1] = np.clip(diff[..., 1] * (1.0 - 0.20 * drip), 0.0, 1.0)
    diff[..., 2] = np.clip(diff[..., 2] * (1.0 - 0.26 * drip), 0.0, 1.0)
    rough = np.clip(0.76 + 0.14 * (1.0 - macro) + 0.09 * (fine - 0.5) + 0.12 * seam + 0.12 * cone, 0.52, 0.97)
    save_suite("concrete_formwork_2k", diff, h, rough, nor_strength=7.5, ao_radius=10.0, ao_strength=3.0)


# ---------------------------------------------------------------------------
# 2. Industrial Troweled / Epoxy Nuclear Plant Floor
# ---------------------------------------------------------------------------
def gen_concrete_epoxy_floor():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 201, beta=2.5, fmin=1.0, fmax=36.0))
    med = norm01(fft_fbm(N, 202, beta=1.8, fmin=10.0, fmax=160.0))
    fine = norm01(fft_fbm(N, 203, beta=1.1, fmin=70.0, fmax=800.0))
    scuff = norm01(fft_fbm(N, 204, beta=1.9, fmin=6.0, fmax=140.0, aniso_x=0.4, aniso_y=3.2))
    # Expansion joint saw-cuts (2x2 slabs)
    pu, pv = (U * 2.0) % 1.0, (V * 2.0) % 1.0
    du = np.minimum(pu, 1.0 - pu)
    dv = np.minimum(pv, 1.0 - pv)
    joint = np.maximum(np.clip(1.0 - du / 0.004, 0.0, 1.0), np.clip(1.0 - dv / 0.004, 0.0, 1.0))
    h = 0.65 + 0.07 * (macro - 0.5) + 0.08 * (med - 0.5) + 0.06 * (fine - 0.5) - 0.45 * joint
    h = np.clip(h, 0.0, 1.0)
    # Cool industrial slate-grey sealed concrete floor
    base = np.array([0.41, 0.42, 0.41], dtype=np.float32)
    tone = 0.84 + 0.24 * macro + 0.10 * (med - 0.5) + 0.05 * (fine - 0.5) - 0.09 * (scuff - 0.5)
    diff = np.clip(base[None, None, :] * tone[..., None] * (1.0 - 0.48 * joint)[..., None], 0.0, 1.0)
    # Realistic gloss/matte variation from sealed traffic lanes + dusty edges + rough joints
    rough = np.clip(0.46 + 0.28 * (1.0 - macro) + 0.14 * scuff + 0.08 * (fine - 0.5) + 0.30 * joint, 0.26, 0.94)
    save_suite("concrete_epoxy_floor_2k", diff, h, rough, nor_strength=5.0, ao_radius=8.0, ao_strength=2.8)


# ---------------------------------------------------------------------------
# 3. Containment Welded Blue-Steel Inner Liner (`cont_liner_blue`)
# ---------------------------------------------------------------------------
def gen_steel_liner_blue():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 301, beta=2.4, fmin=1.0, fmax=40.0))
    orange_peel = norm01(fft_fbm(N, 302, beta=1.3, fmin=45.0, fmax=450.0))
    streaks = norm01(fft_fbm(N, 303, beta=2.1, fmin=4.0, fmax=120.0, aniso_x=5.0, aniso_y=0.35))
    # 4x4 welded steel liner plates with raised weld beads!
    nx_p, ny_p = 4, 4
    pu, pv = (U * nx_p) % 1.0, (V * ny_p) % 1.0
    pix = np.floor(U * nx_p).astype(np.int32)
    piy = np.floor(V * ny_p).astype(np.int32)
    rng = np.random.default_rng(304)
    plate_var = rng.uniform(0.94, 1.06, (ny_p, nx_p)).astype(np.float32)[piy, pix]
    du = np.minimum(pu, 1.0 - pu)
    dv = np.minimum(pv, 1.0 - pv)
    weld_wobble = 0.0018 * fft_fbm(N, 305, beta=1.5, fmin=30.0, fmax=220.0)
    weld_u = np.exp(-(((du + weld_wobble) / 0.008) ** 2))
    weld_v = np.exp(-(((dv + weld_wobble) / 0.008) ** 2))
    weld = np.maximum(weld_u, weld_v)
    # Subtle weld-ripple scallops along weld lines
    ripple = 0.5 + 0.5 * np.sin((U + V) * 2.0 * math.pi * 160.0)
    weld_h = weld * (0.75 + 0.25 * ripple)
    # Plate oil-canning slight pillowing
    pillow = np.sin(pu * math.pi) * np.sin(pv * math.pi)
    h = 0.45 + 0.06 * pillow + 0.06 * (macro - 0.5) + 0.04 * (orange_peel - 0.5) + 0.26 * weld_h
    h = np.clip(h, 0.0, 1.0)
    # Authentic industrial nuclear containment marine-blue epoxy paint
    base = np.array([0.16, 0.34, 0.52], dtype=np.float32)
    tone = plate_var * (0.86 + 0.24 * macro - 0.10 * (1.0 - streaks))
    diff = base[None, None, :] * tone[..., None]
    # Slightly darker/grittier epoxy buildup along weld beads
    diff = np.clip(diff * (1.0 - 0.14 * weld)[..., None], 0.0, 1.0)
    rough = np.clip(0.36 + 0.20 * (1.0 - macro) + 0.16 * weld + 0.06 * (orange_peel - 0.5), 0.22, 0.78)
    save_suite("steel_liner_blue_2k", diff, h, rough, nor_strength=6.5, ao_radius=9.0, ao_strength=2.2)


# ---------------------------------------------------------------------------
# 4. Brushed Stainless / Structural Machined Steel
# ---------------------------------------------------------------------------
def gen_steel_brushed():
    U, V = _coords()
    brush = norm01(fft_fbm(N, 401, beta=1.5, fmin=8.0, fmax=750.0, aniso_x=0.18, aniso_y=6.5))
    macro = norm01(fft_fbm(N, 402, beta=2.4, fmin=1.0, fmax=32.0))
    scratches = norm01(fft_fbm(N, 403, beta=1.1, fmin=25.0, fmax=600.0, aniso_x=3.5, aniso_y=0.35))
    # Subtle welded sheet seam
    pu, pv = (U * 2.0) % 1.0, (V * 2.0) % 1.0
    seam = np.maximum(np.clip(1.0 - np.minimum(pu, 1.0 - pu) / 0.0025, 0.0, 1.0),
                      np.clip(1.0 - np.minimum(pv, 1.0 - pv) / 0.0025, 0.0, 1.0))
    h = 0.55 + 0.09 * (brush - 0.5) + 0.04 * (scratches - 0.5) + 0.04 * (macro - 0.5) - 0.22 * seam
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.70, 0.72, 0.74], dtype=np.float32)
    tone = 0.88 + 0.16 * brush + 0.12 * (macro - 0.5) - 0.24 * seam
    diff = np.clip(base[None, None, :] * tone[..., None], 0.0, 1.0)
    rough = np.clip(0.28 + 0.18 * (1.0 - brush) + 0.14 * (1.0 - macro) + 0.18 * seam, 0.14, 0.68)
    save_suite("steel_brushed_2k", diff, h, rough, nor_strength=4.5, ao_radius=7.0, ao_strength=2.0)


# ---------------------------------------------------------------------------
# 5. Dark Forged / Structural Mill-Scale Steel (`steel_dark`)
# ---------------------------------------------------------------------------
def gen_steel_dark_iron():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 501, beta=2.3, fmin=1.0, fmax=45.0))
    scale = norm01(fft_fbm(N, 502, beta=1.5, fmin=20.0, fmax=380.0))
    pits = (fft_fbm(N, 503, beta=0.9, fmin=45.0, fmax=500.0) < -1.85).astype(np.float32)
    rust_m = np.clip((norm01(fft_fbm(N, 504, beta=2.4, fmin=2.0, fmax=60.0)) - 0.66) * 3.0, 0.0, 1.0)
    h = 0.56 + 0.08 * (macro - 0.5) + 0.12 * (scale - 0.5) - 0.20 * pits
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.23, 0.24, 0.26], dtype=np.float32)
    rust = np.array([0.34, 0.19, 0.11], dtype=np.float32)
    tone = 0.82 + 0.28 * macro + 0.14 * (scale - 0.5)
    diff = base[None, None, :] * tone[..., None]
    diff = diff * (1.0 - 0.35 * rust_m)[..., None] + rust[None, None, :] * (0.35 * rust_m)[..., None]
    diff = np.clip(diff * (1.0 - 0.22 * pits)[..., None], 0.0, 1.0)
    rough = np.clip(0.42 + 0.22 * (1.0 - macro) + 0.18 * scale + 0.28 * rust_m, 0.26, 0.90)
    save_suite("steel_dark_iron_2k", diff, h, rough, nor_strength=5.8, ao_radius=8.0, ao_strength=2.4)


# ---------------------------------------------------------------------------
# 6. Thermal Aluminum Pipe & Vessel Lagging (`steel_insulation`)
# ---------------------------------------------------------------------------
def gen_aluminum_lagging():
    U, V = _coords()
    brush = norm01(fft_fbm(N, 601, beta=1.6, fmin=6.0, fmax=650.0, aniso_x=5.0, aniso_y=0.22))
    macro = norm01(fft_fbm(N, 602, beta=2.4, fmin=1.0, fmax=36.0))
    # Horizontal sheet-metal lap-seams (6 panels high) + thin stainless tension straps
    pv = (V * 6.0) % 1.0
    lap_step = np.clip(1.0 - pv / 0.025, 0.0, 1.0)
    lap_groove = np.exp(-((pv / 0.008) ** 2))
    # Subtle micro-corrugation ribs
    rib = 0.5 + 0.5 * np.sin(U * 2.0 * math.pi * 64.0)
    # Stainless tensioning bands at mid-panel
    strap = np.clip(1.0 - np.abs(pv - 0.5) / 0.032, 0.0, 1.0)
    strap = (strap > 0.2).astype(np.float32) * 0.8 + strap * 0.2
    h = 0.50 + 0.05 * (brush - 0.5) + 0.04 * (rib - 0.5) + 0.16 * lap_step - 0.26 * lap_groove + 0.18 * strap
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.78, 0.80, 0.82], dtype=np.float32)
    tone = 0.88 + 0.16 * brush + 0.10 * (macro - 0.5) - 0.28 * lap_groove + 0.06 * strap
    diff = np.clip(base[None, None, :] * tone[..., None], 0.0, 1.0)
    rough = np.clip(0.24 + 0.16 * (1.0 - brush) + 0.12 * (1.0 - macro) + 0.22 * lap_groove - 0.06 * strap, 0.14, 0.62)
    save_suite("aluminum_lagging_2k", diff, h, rough, nor_strength=6.5, ao_radius=8.0, ao_strength=2.5)


# ---------------------------------------------------------------------------
# 7. Industrial Raised Diamond / Checker Steel Deck Plate (`metal_plate`)
# ---------------------------------------------------------------------------
def gen_diamond_plate():
    U, V = _coords()
    # 16x16 alternating 45° / -45° raised elliptical diamond lugs!
    cells = 16.0
    gu = (U * cells) % 1.0 - 0.5
    gv = (V * cells) % 1.0 - 0.5
    parity = ((np.floor(U * cells).astype(np.int32) + np.floor(V * cells).astype(np.int32)) & 1)
    # Rotate local coords +/- 45 deg
    s2 = 0.70710678
    ru = np.where(parity == 0, (gu + gv) * s2, (gu - gv) * s2)
    rv = np.where(parity == 0, (-gu + gv) * s2, (gu + gv) * s2)
    # Almond / diamond lug profile
    d = np.hypot(ru / 0.34, rv / 0.105)
    lug = np.clip((1.0 - d) * 3.0, 0.0, 1.0)
    lug = lug * lug * (3.0 - 2.0 * lug)
    macro = norm01(fft_fbm(N, 701, beta=2.3, fmin=1.0, fmax=40.0))
    grit = norm01(fft_fbm(N, 702, beta=1.3, fmin=40.0, fmax=600.0))
    h = 0.32 + 0.52 * lug + 0.06 * (macro - 0.5) + 0.05 * (grit - 0.5)
    h = np.clip(h, 0.0, 1.0)
    # Worn shiny steel on raised diamond tops, darker dusty iron in the valleys!
    valley = np.array([0.30, 0.32, 0.34], dtype=np.float32)
    ridge = np.array([0.66, 0.68, 0.71], dtype=np.float32)
    mix = np.clip(lug * 0.85 + 0.15 * macro, 0.0, 1.0)
    diff = valley[None, None, :] * (1.0 - mix[..., None]) + ridge[None, None, :] * mix[..., None]
    diff = np.clip(diff * (0.88 + 0.20 * macro + 0.08 * (grit - 0.5))[..., None], 0.0, 1.0)
    rough = np.clip(0.68 - 0.38 * lug + 0.14 * (1.0 - macro) + 0.06 * (grit - 0.5), 0.22, 0.88)
    save_suite("diamond_plate_2k", diff, h, rough, nor_strength=9.0, ao_radius=8.0, ao_strength=3.2)


# ---------------------------------------------------------------------------
# 8. Hammertone Industrial Machine Enamel (`steel_paint_blue` / turbines / RCPs)
# ---------------------------------------------------------------------------
def gen_industrial_enamel_blue():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 801, beta=2.4, fmin=1.0, fmax=36.0))
    hammer = norm01(fft_fbm(N, 802, beta=1.5, fmin=40.0, fmax=320.0))
    oil = norm01(fft_fbm(N, 803, beta=2.0, fmin=4.0, fmax=90.0, aniso_x=4.0, aniso_y=0.4))
    # Subtle bolted panel seam grid (2x2 heavy machine enclosure panels)
    pu, pv = (U * 2.0) % 1.0, (V * 2.0) % 1.0
    seam = np.maximum(np.clip(1.0 - np.minimum(pu, 1.0 - pu) / 0.004, 0.0, 1.0),
                      np.clip(1.0 - np.minimum(pv, 1.0 - pv) / 0.004, 0.0, 1.0))
    h = 0.55 + 0.09 * (hammer - 0.5) + 0.05 * (macro - 0.5) - 0.34 * seam
    h = np.clip(h, 0.0, 1.0)
    # Rich industrial Westinghouse turbine/RCP blue-slate enamel
    base = np.array([0.21, 0.29, 0.39], dtype=np.float32)
    tone = 0.86 + 0.22 * macro + 0.08 * (hammer - 0.5) - 0.12 * (1.0 - oil)
    diff = np.clip(base[None, None, :] * tone[..., None] * (1.0 - 0.42 * seam)[..., None], 0.0, 1.0)
    rough = np.clip(0.38 + 0.16 * (1.0 - macro) + 0.10 * (hammer - 0.5) - 0.10 * (1.0 - oil) + 0.25 * seam, 0.22, 0.82)
    save_suite("industrial_enamel_blue_2k", diff, h, rough, nor_strength=5.5, ao_radius=8.0, ao_strength=2.4)


# ---------------------------------------------------------------------------
# 9. OSHA Safety Yellow Painted Steel (`paint_yellow` / cranes / rails)
# ---------------------------------------------------------------------------
def gen_safety_paint_yellow():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 901, beta=2.3, fmin=1.0, fmax=40.0))
    peel = norm01(fft_fbm(N, 902, beta=1.3, fmin=55.0, fmax=450.0))
    scuff = np.clip((norm01(fft_fbm(N, 903, beta=1.6, fmin=12.0, fmax=240.0)) - 0.72) * 3.6, 0.0, 1.0)
    h = 0.58 + 0.06 * (peel - 0.5) + 0.05 * (macro - 0.5) - 0.14 * scuff
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.82, 0.65, 0.14], dtype=np.float32)
    grime = np.array([0.28, 0.26, 0.22], dtype=np.float32)
    tone = 0.88 + 0.20 * macro + 0.05 * (peel - 0.5)
    diff = base[None, None, :] * tone[..., None]
    diff = np.clip(diff * (1.0 - 0.45 * scuff)[..., None] + grime[None, None, :] * (0.45 * scuff)[..., None], 0.0, 1.0)
    rough = np.clip(0.36 + 0.18 * (1.0 - macro) + 0.34 * scuff + 0.06 * (peel - 0.5), 0.24, 0.86)
    save_suite("safety_paint_yellow_2k", diff, h, rough, nor_strength=4.5, ao_radius=6.0, ao_strength=1.8)


# ---------------------------------------------------------------------------
# 10. Deep Trapezoidal Corrugated Galvanized Cladding (`corrugated`)
# ---------------------------------------------------------------------------
def gen_corrugated_cladding():
    U, V = _coords()
    # 16 deep trapezoidal box-rib corrugations vertically along U
    phase = (U * 16.0) % 1.0
    rib = np.clip(np.minimum(phase * 6.0, (1.0 - phase) * 6.0) - 0.8, 0.0, 1.0)
    # Horizontal sheet overlap every 0.5 V + subtle screw heads on flats
    pv = (V * 2.0) % 1.0
    lap = np.exp(-((pv / 0.006) ** 2))
    macro = norm01(fft_fbm(N, 1001, beta=2.4, fmin=1.0, fmax=36.0))
    streaks = norm01(fft_fbm(N, 1002, beta=2.1, fmin=4.0, fmax=110.0, aniso_x=4.5, aniso_y=0.35))
    grain = norm01(fft_fbm(N, 1003, beta=1.2, fmin=50.0, fmax=550.0))
    h = 0.25 + 0.56 * rib + 0.05 * (macro - 0.5) + 0.04 * (grain - 0.5) - 0.14 * lap
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.62, 0.65, 0.68], dtype=np.float32)
    tone = (0.84 + 0.18 * rib) * (0.88 + 0.18 * macro - 0.10 * (1.0 - streaks)) * (1.0 - 0.25 * lap)
    diff = np.clip(base[None, None, :] * tone[..., None], 0.0, 1.0)
    rough = np.clip(0.34 + 0.20 * (1.0 - macro) + 0.14 * (1.0 - streaks) + 0.06 * (grain - 0.5), 0.20, 0.78)
    save_suite("corrugated_cladding_2k", diff, h, rough, nor_strength=10.5, ao_radius=12.0, ao_strength=3.0)


# ---------------------------------------------------------------------------
# 11. Vintage Nuclear Control-Board Sage Hammertone Enamel (`mcr_panel_sage`)
# ---------------------------------------------------------------------------
def gen_mcr_enamel_sage():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 1101, beta=2.4, fmin=1.0, fmax=36.0))
    hammer = norm01(fft_fbm(N, 1102, beta=1.4, fmin=55.0, fmax=420.0))
    # Clean instrument bay vertical seam lines (4 bays wide)
    pu = (U * 4.0) % 1.0
    seam = np.clip(1.0 - np.minimum(pu, 1.0 - pu) / 0.0035, 0.0, 1.0)
    h = 0.56 + 0.07 * (hammer - 0.5) + 0.03 * (macro - 0.5) - 0.26 * seam
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.48, 0.54, 0.49], dtype=np.float32)
    tone = 0.92 + 0.12 * macro + 0.06 * (hammer - 0.5) - 0.34 * seam
    diff = np.clip(base[None, None, :] * tone[..., None], 0.0, 1.0)
    rough = np.clip(0.34 + 0.12 * (1.0 - macro) + 0.08 * (hammer - 0.5) + 0.24 * seam, 0.22, 0.72)
    save_suite("mcr_enamel_sage_2k", diff, h, rough, nor_strength=4.2, ao_radius=6.0, ao_strength=2.0)


# ---------------------------------------------------------------------------
# 12. Perforated Acoustic Ceiling Tiles (`mcr_ceil_tile`)
# ---------------------------------------------------------------------------
def gen_acoustic_ceiling():
    U, V = _coords()
    pu, pv = (U * 4.0) % 1.0, (V * 4.0) % 1.0
    du = np.minimum(pu, 1.0 - pu)
    dv = np.minimum(pv, 1.0 - pv)
    tbar = np.maximum(np.clip(1.0 - du / 0.018, 0.0, 1.0), np.clip(1.0 - dv / 0.018, 0.0, 1.0))
    fissure = (fft_fbm(N, 1201, beta=0.8, fmin=50.0, fmax=600.0, aniso_x=0.6, aniso_y=2.2) < -1.65).astype(np.float32)
    stipple = norm01(fft_fbm(N, 1202, beta=1.0, fmin=120.0, fmax=900.0))
    h = 0.62 + 0.06 * (stipple - 0.5) - 0.28 * fissure * (1.0 - tbar) + 0.18 * tbar
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.85, 0.85, 0.82], dtype=np.float32)
    diff = base[None, None, :] * (0.94 + 0.08 * stipple - 0.24 * fissure * (1.0 - tbar))[..., None]
    diff = diff * (1.0 - 0.18 * tbar)[..., None]
    diff = np.clip(diff, 0.0, 1.0)
    rough = np.clip(0.88 - 0.42 * tbar + 0.08 * fissure, 0.35, 0.96)
    save_suite("acoustic_ceiling_2k", diff, h, rough, nor_strength=5.0, ao_radius=6.0, ao_strength=2.2)


# ---------------------------------------------------------------------------
# 13. Low-Static Technical Control Room Carpet Tiles (`mcr_carpet_slate`)
# ---------------------------------------------------------------------------
def gen_carpet_tech():
    U, V = _coords()
    tx = np.floor(U * 4.0).astype(np.int32)
    ty = np.floor(V * 4.0).astype(np.int32)
    alt = ((tx + ty) & 1)
    pu, pv = (U * 4.0) % 1.0, (V * 4.0) % 1.0
    seam = np.maximum(np.clip(1.0 - np.minimum(pu, 1.0 - pu) / 0.005, 0.0, 1.0),
                      np.clip(1.0 - np.minimum(pv, 1.0 - pv) / 0.005, 0.0, 1.0))
    w_x = norm01(fft_fbm(N, 1301, beta=1.0, fmin=80.0, fmax=800.0, aniso_x=0.3, aniso_y=3.5))
    w_y = norm01(fft_fbm(N, 1302, beta=1.0, fmin=80.0, fmax=800.0, aniso_x=3.5, aniso_y=0.3))
    weave = np.where(alt == 0, w_x, w_y)
    macro = norm01(fft_fbm(N, 1303, beta=2.4, fmin=1.0, fmax=24.0))
    h = 0.55 + 0.14 * (weave - 0.5) - 0.25 * seam
    h = np.clip(h, 0.0, 1.0)
    base = np.array([0.19, 0.22, 0.27], dtype=np.float32)
    tile_s = np.where(alt == 0, 1.03, 0.96).astype(np.float32)
    diff = np.clip(base[None, None, :] * (tile_s * (0.86 + 0.22 * weave + 0.10 * (macro - 0.5)) * (1.0 - 0.28 * seam))[..., None], 0.0, 1.0)
    rough = np.clip(0.90 + 0.07 * (1.0 - weave), 0.80, 0.98)
    save_suite("carpet_tech_2k", diff, h, rough, nor_strength=4.5, ao_radius=6.0, ao_strength=1.8)


# ---------------------------------------------------------------------------
# 14. Weathered Coastal Plant Asphalt (`asphalt`)
# ---------------------------------------------------------------------------
def gen_asphalt_hq():
    U, V = _coords()
    macro = norm01(fft_fbm(N, 1401, beta=2.4, fmin=1.0, fmax=32.0))
    agg1 = norm01(fft_fbm(N, 1402, beta=0.7, fmin=70.0, fmax=820.0))
    agg2 = norm01(fft_fbm(N, 1403, beta=1.3, fmin=25.0, fmax=320.0))
    # Subtle hairline tar-sealed cracks (ridge of zero-crossing of low-freq fbm)
    c_raw = np.abs(fft_fbm(N, 1404, beta=2.3, fmin=2.0, fmax=42.0))
    crack = np.clip(1.0 - c_raw / 0.035, 0.0, 1.0)
    tar = np.clip(1.0 - c_raw / 0.11, 0.0, 1.0) * 0.65
    h = 0.52 + 0.18 * (agg1 - 0.5) + 0.12 * (agg2 - 0.5) + 0.06 * (macro - 0.5) - 0.34 * crack
    h = np.clip(h, 0.0, 1.0)
    # Sun-baked California grey-charcoal asphalt with mineral aggregate salt-and-pepper flecks
    base = np.array([0.22, 0.22, 0.23], dtype=np.float32)
    speck = np.clip((agg1 - 0.72) * 3.5, 0.0, 1.0) * 0.16
    tone = 0.80 + 0.28 * macro + 0.16 * (agg2 - 0.5)
    diff = base[None, None, :] * tone[..., None] + speck[..., None]
    # Dark glossy tar ribbon along cracks
    diff = diff * (1.0 - 0.58 * tar)[..., None]
    diff = np.clip(diff, 0.0, 1.0)
    rough = np.clip(0.74 + 0.16 * (1.0 - macro) + 0.08 * (agg1 - 0.5) - 0.38 * tar, 0.32, 0.96)
    save_suite("asphalt_hq_2k", diff, h, rough, nor_strength=7.0, ao_radius=7.0, ao_strength=2.5)


# ---------------------------------------------------------------------------
# 15. Satin Walnut Wood (`mcr_desk_walnut` / `wood`)
# ---------------------------------------------------------------------------
def gen_wood_walnut():
    U, V = _coords()
    warp = fft_fbm(N, 1501, beta=2.5, fmin=1.0, fmax=22.0, aniso_x=0.35, aniso_y=2.5)
    rings = 0.5 + 0.5 * np.sin((V * 18.0 + 0.65 * warp) * 2.0 * math.pi)
    rings = rings ** 0.75
    pores = norm01(fft_fbm(N, 1502, beta=1.0, fmin=55.0, fmax=720.0, aniso_x=0.18, aniso_y=5.5))
    h = 0.56 + 0.07 * (rings - 0.5) + 0.08 * (pores - 0.5)
    h = np.clip(h, 0.0, 1.0)
    dark = np.array([0.22, 0.12, 0.06], dtype=np.float32)
    light = np.array([0.46, 0.29, 0.16], dtype=np.float32)
    diff = dark[None, None, :] * (1.0 - rings[..., None]) + light[None, None, :] * rings[..., None]
    diff = np.clip(diff * (0.90 + 0.18 * pores)[..., None], 0.0, 1.0)
    rough = np.clip(0.32 + 0.14 * (1.0 - rings) + 0.12 * (1.0 - pores), 0.20, 0.58)
    save_suite("wood_walnut_2k", diff, h, rough, nor_strength=3.6, ao_radius=5.0, ao_strength=1.5)


# ---------------------------------------------------------------------------
# 16. Woven Industrial Cotton/Nomex Workwear Twill (`cloth_*` uniforms)
# ---------------------------------------------------------------------------
def gen_fabric_twill():
    U, V = _coords()
    # Crisp 2/2 diagonal twill rib (128 ribs/tile) + fine perpendicular yarn crossings
    diag = 0.5 + 0.5 * np.sin((U + V) * 2.0 * math.pi * 128.0)
    warp = 0.5 + 0.5 * np.sin(U * 2.0 * math.pi * 256.0)
    weft = 0.5 + 0.5 * np.sin(V * 2.0 * math.pi * 256.0)
    weave = 0.52 * diag + 0.24 * warp + 0.24 * weft
    # Subtle soft cloth fold/crease variation so uniforms look like real worn workwear
    folds = norm01(fft_fbm(N, 1601, beta=2.4, fmin=2.0, fmax=26.0, aniso_x=0.7, aniso_y=1.5))
    fuzz = norm01(fft_fbm(N, 1602, beta=1.0, fmin=90.0, fmax=900.0))
    # Subtle vertical stitched seam line at U=0.5 for tailored uniform shirt/trouser realism
    seam_d = np.abs(U - 0.5)
    seam = np.exp(-((seam_d / 0.0032) ** 2))
    h = 0.50 + 0.20 * (weave - 0.5) + 0.14 * (folds - 0.5) + 0.06 * (fuzz - 0.5) - 0.22 * seam
    h = np.clip(h, 0.0, 1.0)
    # Neutral light-grey albedo designed to be tinted cleanly by uniform MI Tint parameter!
    tone = (0.82 + 0.16 * weave + 0.12 * (folds - 0.5) + 0.05 * (fuzz - 0.5)) * (1.0 - 0.22 * seam)
    diff = np.clip(np.stack([tone, tone, tone], axis=-1), 0.0, 1.0)
    rough = np.clip(0.86 + 0.08 * (1.0 - weave) + 0.04 * fuzz, 0.78, 0.97)
    save_suite("fabric_twill_2k", diff, h, rough, nor_strength=5.2, ao_radius=5.0, ao_strength=1.8)


# ---------------------------------------------------------------------------
# 17. ANSI Class-2 High-Visibility Safety Vest Micro-Mesh (`hivis_yellow`)
# ---------------------------------------------------------------------------
def gen_fabric_hivis_mesh():
    U, V = _coords()
    # Breathable hexagonal/staggered safety-vest micro-mesh eyelets (48x48 cells)
    cx = (U * 48.0) % 1.0 - 0.5
    row = np.floor(V * 48.0).astype(np.int32)
    cx_s = ((U * 48.0 + 0.5 * (row & 1)) % 1.0) - 0.5
    cy = (V * 48.0) % 1.0 - 0.5
    d = np.hypot(cx_s, cy * 1.15)
    pore = np.clip((0.30 - d) * 6.5, 0.0, 1.0)
    strand = 1.0 - pore
    knit = 0.5 + 0.5 * np.sin((U - V) * 2.0 * math.pi * 192.0)
    macro = norm01(fft_fbm(N, 1701, beta=2.3, fmin=2.0, fmax=32.0))
    h = 0.24 + 0.56 * strand + 0.08 * (knit - 0.5) * strand + 0.08 * (macro - 0.5)
    h = np.clip(h, 0.0, 1.0)
    # Vibrant ANSI safety lime-yellow on mesh strands, darker recessed backing in eyelets
    hi = np.array([0.82, 0.94, 0.14], dtype=np.float32)
    lo = np.array([0.36, 0.44, 0.06], dtype=np.float32)
    mix = np.clip(strand * 0.85 + 0.15 * knit, 0.0, 1.0)
    diff = lo[None, None, :] * (1.0 - mix[..., None]) + hi[None, None, :] * mix[..., None]
    diff = np.clip(diff * (0.90 + 0.18 * macro)[..., None], 0.0, 1.0)
    rough = np.clip(0.76 + 0.14 * pore + 0.06 * (1.0 - knit), 0.64, 0.94)
    save_suite("fabric_hivis_mesh_2k", diff, h, rough, nor_strength=7.5, ao_radius=6.0, ao_strength=2.8)


ALL_SUITES = {
    "concrete_formwork_2k": gen_concrete_formwork,
    "concrete_epoxy_floor_2k": gen_concrete_epoxy_floor,
    "steel_liner_blue_2k": gen_steel_liner_blue,
    "steel_brushed_2k": gen_steel_brushed,
    "steel_dark_iron_2k": gen_steel_dark_iron,
    "aluminum_lagging_2k": gen_aluminum_lagging,
    "diamond_plate_2k": gen_diamond_plate,
    "industrial_enamel_blue_2k": gen_industrial_enamel_blue,
    "safety_paint_yellow_2k": gen_safety_paint_yellow,
    "corrugated_cladding_2k": gen_corrugated_cladding,
    "mcr_enamel_sage_2k": gen_mcr_enamel_sage,
    "acoustic_ceiling_2k": gen_acoustic_ceiling,
    "carpet_tech_2k": gen_carpet_tech,
    "asphalt_hq_2k": gen_asphalt_hq,
    "wood_walnut_2k": gen_wood_walnut,
    "fabric_twill_2k": gen_fabric_twill,
    "fabric_hivis_mesh_2k": gen_fabric_hivis_mesh,
}


def main():
    t0 = time.time()
    wanted = sys.argv[1:] if len(sys.argv) > 1 else list(ALL_SUITES.keys())
    print(f"=== Generating {len(wanted)} seamless {N}x{N} PBR texture suites into {OUT_DIR} ===", flush=True)
    for k in wanted:
        ALL_SUITES[k]()
    print(f"=== Done ({len(wanted) * 4} 2K PBR maps in {time.time() - t0:.1f}s) ===", flush=True)


if __name__ == "__main__":
    main()
