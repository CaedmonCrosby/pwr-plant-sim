"""High-craft 44.1 kHz studio SFX & Portal 2-inspired UI sound generator for PWR Sim.

Outputs 44100 Hz 16-bit mono PCM WAV files into tools/site-generator/audio/sfx/.
Every sound uses physically modeled modal resonances, multi-band shaped noise,
biquad filtering, soft saturation, and subtle acoustic room tails — replacing
primitive single-sine procedural beeps across the entire game.
"""
import math
import os
import wave
import numpy as np

SR = 44100
ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "audio", "sfx")
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(20261223)


def _fft_filter(x, gain_fn):
    n = len(x)
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    X *= gain_fn(f)
    return np.fft.irfft(X, n)


def lp(x, fc, order=4):
    return _fft_filter(x, lambda f: 1.0 / np.sqrt(1.0 + (f / max(fc, 1.0)) ** (2 * order)))


def hp(x, fc, order=2):
    return _fft_filter(x, lambda f: 1.0 / np.sqrt(1.0 + (max(fc, 1.0) / np.maximum(f, 1e-3)) ** (2 * order)))


def bp(x, f_lo, f_hi, order=3):
    return lp(hp(x, f_lo, order), f_hi, order)


def pink(n):
    w = rng.standard_normal(n)
    X = np.fft.rfft(w)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    f[0] = f[1] if len(f) > 1 else 1.0
    X /= np.sqrt(f)
    return np.fft.irfft(X, n)


def brown(n):
    w = rng.standard_normal(n)
    X = np.fft.rfft(w)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    f[0] = f[1] if len(f) > 1 else 1.0
    X /= f
    return np.fft.irfft(X, n)


def add_room_tail(x, wet=0.14, decay_ms=95.0):
    """Subtle early-reflection studio/industrial acoustic tail (no muddy reverb)."""
    n = len(x)
    pad = int(SR * decay_ms / 1000.0 * 2.2)
    y = np.zeros(n + pad, dtype=np.float64)
    y[:n] = x
    taps = [(0.007, 0.42), (0.013, -0.34), (0.021, 0.28), (0.033, -0.22), (0.049, 0.16), (0.071, 0.10)]
    tail = np.zeros_like(y)
    for dt_s, g in taps:
        d = int(dt_s * SR)
        if d < pad:
            tail[d : d + n] += x * g
    tail = lp(tail, 3800.0, 2)
    return y + tail * wet


def fade_ends(x, in_ms=1.5, out_ms=8.0):
    n = len(x)
    y = x.copy()
    ni = min(n // 3, int(SR * in_ms / 1000.0))
    no = min(n // 3, int(SR * out_ms / 1000.0))
    if ni > 1:
        y[:ni] *= np.linspace(0.0, 1.0, ni)
    if no > 1:
        y[-no:] *= np.linspace(1.0, 0.0, no)
    return y


def norm_save(name, x, peak=0.88):
    x = np.asarray(x, dtype=np.float64)
    x = x - np.mean(x)
    m = np.max(np.abs(x)) + 1e-12
    x = np.clip(x / m * peak, -1.0, 1.0)
    path = os.path.join(OUT, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767.0).astype("<i2").tobytes())


def modal_ping(t, freqs, amps, decays, phase_jitter=0.0):
    s = np.zeros_like(t)
    for f, a, d in zip(freqs, amps, decays):
        ph = rng.uniform(0, phase_jitter) if phase_jitter > 0 else 0.0
        s += a * np.sin(2.0 * np.pi * f * t + ph) * np.exp(-t * d)
    return s


# ============================================================================
# 1. PORTAL 2-AUTHENTIC UI SOUND SUITE
# Crisp Aperture Laboratories tactile micro-mechanical relays, dry ceramic/glass
# precision clicks, warm subtle low-mid detents, and airy panel slide whooshes.
# ============================================================================
def gen_portal2_ui():
    # Hover: iconic Portal 2 crisp dry precision tick (22 ms, restrained & tactile)
    t = np.arange(int(0.028 * SR)) / SR
    imp = bp(rng.standard_normal(len(t)), 1600, 6800, 2) * np.exp(-t * 320.0)
    body = modal_ping(t, [1480.0, 2960.0, 4620.0], [0.45, 0.32, 0.18], [210.0, 290.0, 380.0])
    sig = fade_ends(imp * 0.55 + body * 0.45, 0.4, 4.0)
    norm_save("ui_p2_hover", sig, peak=0.42)

    # Click / Select: clean Aperture two-stage mechanical switch + warm resonant confirm
    t = np.arange(int(0.095 * SR)) / SR
    latch1 = bp(rng.standard_normal(len(t)), 1400, 5800, 2) * np.exp(-t * 280.0)
    t2 = np.maximum(t - 0.011, 0.0)
    gate2 = (t >= 0.011).astype(np.float64)
    latch2 = modal_ping(t2, [340.0, 680.0, 1720.0, 2580.0], [0.55, 0.35, 0.28, 0.14], [42.0, 65.0, 110.0, 160.0]) * gate2
    sig = fade_ends(add_room_tail(latch1 * 0.42 + latch2 * 0.72, wet=0.10, decay_ms=45.0), 0.3, 12.0)
    norm_save("ui_p2_click", sig, peak=0.68)

    # Back / Cancel: downward muted double detent (Aperture release)
    t = np.arange(int(0.085 * SR)) / SR
    c1 = modal_ping(t, [920.0, 1840.0], [0.35, 0.18], [160.0, 220.0])
    t2 = np.maximum(t - 0.018, 0.0)
    gate2 = (t >= 0.018).astype(np.float64)
    c2 = modal_ping(t2, [260.0, 520.0], [0.55, 0.25], [58.0, 92.0]) * gate2
    click = bp(rng.standard_normal(len(t)), 900, 3400, 2) * np.exp(-t * 240.0) * 0.3
    sig = fade_ends(c1 * 0.45 + c2 * 0.65 + click, 0.4, 10.0)
    norm_save("ui_p2_back", sig, peak=0.58)

    # Panel Open: sleek magnetic/pneumatic glass slide + soft detent settle
    t = np.arange(int(0.18 * SR)) / SR
    env = np.sin(np.pi * np.clip(t / 0.15, 0.0, 1.0)) ** 1.4
    whoosh = bp(pink(len(t)), 350, 2600, 2) * env * 0.40
    t_end = np.maximum(t - 0.115, 0.0)
    settle = modal_ping(t_end, [420.0, 1260.0, 2240.0], [0.42, 0.26, 0.14], [75.0, 140.0, 210.0]) * (t >= 0.115)
    sig = fade_ends(whoosh + settle * 0.65, 2.0, 18.0)
    norm_save("ui_p2_open", sig, peak=0.52)

    # Panel Close: reverse low-pass slide + soft mechanical latch
    t = np.arange(int(0.14 * SR)) / SR
    env = np.sin(np.pi * np.clip(t / 0.12, 0.0, 1.0)) ** 1.5
    whoosh = bp(pink(len(t)), 220, 1750, 2) * env * 0.38
    t_end = np.maximum(t - 0.088, 0.0)
    settle = modal_ping(t_end, [290.0, 870.0], [0.45, 0.18], [90.0, 150.0]) * (t >= 0.088)
    sig = fade_ends(whoosh + settle * 0.55, 2.0, 15.0)
    norm_save("ui_p2_close", sig, peak=0.48)

    # Tab / Toggle switch: sharp clean industrial rocker snap
    t = np.arange(int(0.055 * SR)) / SR
    snap = bp(rng.standard_normal(len(t)), 1800, 6200, 2) * np.exp(-t * 260.0) * 0.5
    tone = modal_ping(t, [620.0, 1550.0, 3100.0], [0.42, 0.30, 0.16], [85.0, 150.0, 240.0])
    norm_save("ui_p2_tab", fade_ends(snap + tone * 0.65, 0.4, 8.0), peak=0.56)

    # Slider tick: delicate rotary encoder notch
    t = np.arange(int(0.018 * SR)) / SR
    tick = bp(rng.standard_normal(len(t)), 2200, 7500, 2) * np.exp(-t * 420.0) * 0.45
    tone = modal_ping(t, [2100.0, 4200.0], [0.35, 0.18], [320.0, 450.0])
    norm_save("ui_p2_slider", fade_ends(tick + tone * 0.45, 0.3, 3.0), peak=0.35)


# ============================================================================
# 2. FOOTSTEPS (Concrete/Tile, Metal Grating/Stairs, Dirt/Gravel, Metal Ladder)
# ============================================================================
def gen_footsteps():
    for v in range(4):
        # Concrete / industrial boot heel-toe
        t = np.arange(int(0.145 * SR)) / SR
        f0 = rng.uniform(72.0, 94.0)
        heel = np.sin(2.0 * np.pi * (f0 * np.exp(-t * 14.0)) * t) * np.exp(-t * 42.0) * 0.55
        scuff = bp(pink(len(t)), 450.0, 3400.0, 2) * np.exp(-t * 58.0) * 0.52
        t2 = np.maximum(t - rng.uniform(0.032, 0.044), 0.0)
        toe_gate = (t >= 0.032).astype(np.float64)
        toe = bp(pink(len(t)), 700.0, 4800.0, 2) * np.exp(-t2 * 85.0) * toe_gate * 0.32
        sig = fade_ends(add_room_tail(heel + scuff + toe, wet=0.10, decay_ms=50.0), 0.8, 12.0)
        norm_save(f"step_concrete_{v}", sig, peak=0.68)

        # Metal grating / industrial steel stairs
        t = np.arange(int(0.175 * SR)) / SR
        base = rng.uniform(265.0, 330.0)
        ring = modal_ping(
            t,
            [base, base * 2.13, base * 3.47, base * 5.11],
            [0.36, 0.28, 0.20, 0.12],
            [24.0, 32.0, 46.0, 68.0],
            phase_jitter=0.4,
        )
        impact = bp(rng.standard_normal(len(t)), 600.0, 5200.0, 2) * np.exp(-t * 72.0) * 0.45
        thump = np.sin(2.0 * np.pi * 115.0 * t) * np.exp(-t * 36.0) * 0.40
        sig = fade_ends(add_room_tail(ring * 0.52 + impact + thump, wet=0.14, decay_ms=70.0), 0.6, 15.0)
        norm_save(f"step_metal_{v}", sig, peak=0.72)

        # Dirt / coastal gravel crunch
        t = np.arange(int(0.165 * SR)) / SR
        crunch = bp(rng.standard_normal(len(t)), 850.0, 6500.0, 2)
        grain = np.abs(lp(rng.standard_normal(len(t)), 140.0, 2))
        env = np.exp(-t * 28.0) * (0.4 + 0.6 * np.sin(np.pi * np.clip(t / 0.12, 0.0, 1.0)))
        thud = lp(brown(len(t)), 180.0, 2) * np.exp(-t * 34.0) * 0.55
        sig = fade_ends(crunch * grain * env * 1.4 + thud, 1.2, 16.0)
        norm_save(f"step_dirt_{v}", sig, peak=0.65)

    for v in range(3):
        # Metal ladder rung grip/boot clank
        t = np.arange(int(0.16 * SR)) / SR
        f0 = rng.uniform(380.0, 460.0)
        ring = modal_ping(t, [f0, f0 * 2.41, f0 * 4.18, f0 * 6.3], [0.42, 0.30, 0.18, 0.10], [28.0, 38.0, 56.0, 82.0])
        clank = bp(rng.standard_normal(len(t)), 900.0, 6000.0, 2) * np.exp(-t * 95.0) * 0.45
        norm_save(f"step_ladder_{v}", fade_ends(ring * 0.65 + clank, 0.5, 14.0), peak=0.72)


# ============================================================================
# 3. VEHICLES, EXPLOSIONS, CRASHES, GLASS, HORNS, SIRENS & BREAKABLE POLES
# ============================================================================
def gen_vehicle_sfx():
    # Multi-stage cinematic Car Explosion (2 distinct variants, 3.2 s!)
    for v in range(2):
        dur = 3.2
        n = int(dur * SR)
        t = np.arange(n) / SR
        # Stage 1: blistering supersonic crack (0..45 ms)
        crack = hp(rng.standard_normal(n), 600.0, 2) * np.exp(-t * 95.0) * 1.35
        # Stage 2: chest-thumping sub-bass shockwave sweeping 92 Hz -> 26 Hz
        f_sub = 26.0 + 68.0 * np.exp(-t * 7.5)
        phase = 2.0 * np.pi * np.cumsum(f_sub) / SR
        sub = np.sin(phase) * np.exp(-t * 2.4) * 1.45
        # Stage 3: billowing fireball roar (filtered brown/pink noise with turbulent modulation)
        turb = 0.65 + 0.35 * lp(rng.standard_normal(n), 9.0, 2)
        roar_lo = lp(brown(n), 280.0, 3) * np.exp(-t * 1.55) * turb * 1.6
        roar_mid = bp(pink(n), 180.0, 1850.0, 2) * (1.0 - np.exp(-t * 48.0)) * np.exp(-t * 1.95) * turb * 1.15
        # Stage 4: delayed metallic shrapnel & falling debris clatter (0.28s .. 2.6s)
        debris = np.zeros(n)
        for _ in range(18):
            t0 = rng.uniform(0.22, 2.35)
            idx = int(t0 * SR)
            mlen = min(int(0.18 * SR), n - idx)
            if mlen > 64:
                td = np.arange(mlen) / SR
                fm = rng.uniform(520.0, 3400.0)
                ping = modal_ping(td, [fm, fm * 1.73, fm * 2.89], [0.5, 0.3, 0.15], [32.0, 48.0, 70.0])
                amp = rng.uniform(0.05, 0.22) * math.exp(-t0 * 0.55)
                debris[idx : idx + mlen] += ping * amp
        # Stage 5: distant canyon echo / rumble
        raw = crack + sub + roar_lo + roar_mid + debris
        mix = np.tanh(raw * 0.82)
        mix = add_room_tail(mix, wet=0.22, decay_ms=260.0)[:n]
        norm_save(f"sfx_car_explosion_{v}", fade_ends(mix, 0.5, 180.0), peak=0.96)

    # Heavy vehicle crash crunch
    t = np.arange(int(0.85 * SR)) / SR
    thud = np.sin(2.0 * np.pi * (85.0 * np.exp(-t * 8.0) + 32.0) * t) * np.exp(-t * 7.5) * 1.1
    crunch = bp(pink(len(t)), 240.0, 3800.0, 2) * np.exp(-t * 9.0) * (0.7 + 0.3 * np.sin(2 * np.pi * 24.0 * t))
    metal = modal_ping(t, [310.0, 690.0, 1420.0, 2850.0], [0.4, 0.32, 0.22, 0.14], [14.0, 18.0, 26.0, 38.0])
    mix = np.tanh((thud + crunch * 1.1 + metal * 0.55) * 0.9)
    norm_save("sfx_car_crash_heavy", fade_ends(add_room_tail(mix, 0.16, 120.0), 0.5, 45.0), peak=0.92)

    # Light fender-bender bump
    t = np.arange(int(0.38 * SR)) / SR
    thud = np.sin(2.0 * np.pi * (110.0 * np.exp(-t * 14.0) + 48.0) * t) * np.exp(-t * 16.0) * 0.9
    crunch = bp(pink(len(t)), 300.0, 2600.0, 2) * np.exp(-t * 22.0) * 0.65
    norm_save("sfx_car_crash_light", fade_ends(np.tanh((thud + crunch) * 0.85), 0.5, 25.0), peak=0.82)

    # Glass shatter (2 variants with crisp falling shards)
    for v in range(2):
        n = int(0.75 * SR)
        t = np.arange(n) / SR
        burst = bp(rng.standard_normal(n), 2400.0, 12000.0, 2) * np.exp(-t * 28.0) * 0.85
        shards = np.zeros(n)
        for _ in range(32):
            t0 = rng.uniform(0.0, 0.52)
            idx = int(t0 * SR)
            ml = min(int(0.09 * SR), n - idx)
            if ml > 32:
                ts = np.arange(ml) / SR
                f1 = rng.uniform(3600.0, 9800.0)
                shards[idx : idx + ml] += np.sin(2.0 * np.pi * f1 * ts) * np.exp(-ts * rng.uniform(45.0, 110.0)) * rng.uniform(0.06, 0.20)
        norm_save(f"sfx_glass_shatter_{v}", fade_ends(burst + shards, 0.4, 35.0), peak=0.86)

    # Car Door Open (handle unlatch + mechanical spring release)
    t = np.arange(int(0.26 * SR)) / SR
    click1 = bp(rng.standard_normal(len(t)), 1400.0, 5600.0, 2) * np.exp(-t * 160.0) * 0.65
    t2 = np.maximum(t - 0.055, 0.0)
    clunk = modal_ping(t2, [195.0, 490.0, 1650.0], [0.55, 0.35, 0.22], [38.0, 55.0, 115.0]) * (t >= 0.055)
    norm_save("sfx_car_door_open", fade_ends(click1 + clunk, 0.4, 18.0), peak=0.78)

    # Car Door Close (solid modern German/American steel door thump + double latch)
    t = np.arange(int(0.32 * SR)) / SR
    latch = bp(rng.standard_normal(len(t)), 1200.0, 4800.0, 2) * np.exp(-t * 120.0) * 0.45
    t2 = np.maximum(t - 0.018, 0.0)
    g2 = (t >= 0.018).astype(np.float64)
    thump = (np.sin(2.0 * np.pi * (82.0 * np.exp(-t2 * 18.0) + 42.0) * t2) * np.exp(-t2 * 22.0) * 1.1
             + bp(brown(len(t)), 60.0, 420.0, 2) * np.exp(-t2 * 24.0) * 0.75) * g2
    seal = modal_ping(t2, [230.0, 520.0, 1380.0], [0.32, 0.20, 0.12], [32.0, 48.0, 88.0]) * g2
    norm_save("sfx_car_door_close", fade_ends(np.tanh((latch + thump + seal) * 0.9), 0.4, 24.0), peak=0.88)

    # Dual-tone Fiamme / Bosch passenger car horn (400 Hz + 500 Hz brassy horn reed)
    t = np.arange(int(0.65 * SR)) / SR
    gate = np.clip(t / 0.022, 0, 1) * np.clip((0.65 - t) / 0.055, 0, 1)
    horn = np.zeros_like(t)
    for f0 in (400.0, 502.0):
        for h in range(1, 11):
            horn += (1.0 / (h ** 0.85)) * np.sin(2.0 * np.pi * f0 * h * t + h * 0.3)
    horn = bp(np.tanh(horn * 0.28), 320.0, 3600.0, 2) * gate
    norm_save("sfx_car_horn_sedan", fade_ends(add_room_tail(horn, 0.10, 60.0), 1.0, 15.0), peak=0.80)

    # Deep air/truck horn (277 Hz + 349 Hz)
    t = np.arange(int(0.75 * SR)) / SR
    gate = np.clip(t / 0.035, 0, 1) * np.clip((0.75 - t) / 0.08, 0, 1)
    horn = np.zeros_like(t)
    for f0 in (277.0, 349.0):
        for h in range(1, 12):
            horn += (1.0 / (h ** 0.8)) * np.sin(2.0 * np.pi * f0 * h * t)
    horn = bp(np.tanh(horn * 0.32), 200.0, 2900.0, 2) * gate
    norm_save("sfx_car_horn_truck", fade_ends(add_room_tail(horn, 0.12, 80.0), 1.0, 20.0), peak=0.84)

    # Authentic CHP / Police Interceptor Wail Siren (seamless 4.0 s loop)
    dur = 4.0
    n = int(dur * SR)
    t = np.arange(n) / SR
    # Classic Wheeler/Federal Signal SmartSiren sweep: 630 Hz <-> 1520 Hz
    sweep = 0.5 - 0.5 * np.cos(2.0 * np.pi * t / dur)
    freq = 630.0 + 890.0 * (sweep ** 0.85)
    ph = 2.0 * np.pi * np.cumsum(freq) / SR
    siren = np.sin(ph) * 0.65 + np.sin(2 * ph) * 0.25 + np.sin(3 * ph) * 0.18 + np.sin(4 * ph) * 0.09
    siren = bp(np.tanh(siren * 1.15), 480.0, 4200.0, 2)
    norm_save("sfx_police_siren_wail", siren, peak=0.78)

    # Authentic Police Yelp Siren (rapid chase mode, seamless 2.0 s loop = 6 cycles)
    dur = 2.0
    n = int(dur * SR)
    t = np.arange(n) / SR
    sweep = 0.5 - 0.5 * np.cos(2.0 * np.pi * 3.0 * t)
    freq = 660.0 + 880.0 * sweep
    ph = 2.0 * np.pi * np.cumsum(freq) / SR
    yelp = np.sin(ph) * 0.65 + np.sin(2 * ph) * 0.28 + np.sin(3 * ph) * 0.20
    yelp = bp(np.tanh(yelp * 1.25), 500.0, 4400.0, 2)
    norm_save("sfx_police_siren_yelp", yelp, peak=0.80)

    # Breakable pole / sign snap & metallic clatter
    t = np.arange(int(0.65 * SR)) / SR
    snap = bp(rng.standard_normal(len(t)), 450.0, 5200.0, 2) * np.exp(-t * 32.0) * 0.85
    shear = modal_ping(t, [240.0, 580.0, 1290.0, 2680.0], [0.55, 0.38, 0.28, 0.18], [14.0, 18.0, 26.0, 40.0])
    t2 = np.maximum(t - 0.24, 0.0)
    bounce = modal_ping(t2, [215.0, 540.0, 1180.0], [0.35, 0.25, 0.15], [22.0, 30.0, 45.0]) * (t >= 0.24)
    norm_save("sfx_pole_snap", fade_ends(np.tanh((snap + shear + bounce) * 0.85), 0.5, 35.0), peak=0.88)


# ============================================================================
# 4. CHARACTER, SECURITY, DETENTION, BADGE READER, RADIO & FACILITY SFX
# ============================================================================
def gen_facility_sfx():
    # Tactical flashlight rubberized click switch
    t = np.arange(int(0.055 * SR)) / SR
    c1 = bp(rng.standard_normal(len(t)), 1600.0, 7200.0, 2) * np.exp(-t * 280.0) * 0.65
    t2 = np.maximum(t - 0.014, 0.0)
    c2 = modal_ping(t2, [1950.0, 3900.0], [0.35, 0.22], [180.0, 260.0]) * (t >= 0.014)
    norm_save("sfx_flashlight_click", fade_ends(c1 + c2, 0.3, 6.0), peak=0.68)

    # Punch / body impact (2 variants)
    for v in range(2):
        t = np.arange(int(0.24 * SR)) / SR
        f0 = rng.uniform(95.0, 120.0)
        thud = np.sin(2.0 * np.pi * (f0 * np.exp(-t * 16.0) + 38.0) * t) * np.exp(-t * 19.0) * 1.05
        slap = bp(pink(len(t)), 350.0, 3200.0, 2) * np.exp(-t * 36.0) * 0.65
        norm_save(f"sfx_punch_thud_{v}", fade_ends(np.tanh((thud + slap) * 0.9), 0.4, 18.0), peak=0.88)

    # Handcuff steel ratchet lock (3 crisp teeth clicks)
    t = np.arange(int(0.42 * SR)) / SR
    sig = np.zeros_like(t)
    for dt_s, g in [(0.015, 0.8), (0.095, 0.95), (0.175, 1.0), (0.245, 0.72)]:
        tc = np.maximum(t - dt_s, 0.0)
        m = (t >= dt_s).astype(np.float64)
        sig += (modal_ping(tc, [2850.0, 4920.0, 7400.0], [0.45, 0.38, 0.22], [110.0, 145.0, 210.0])
                + bp(rng.standard_normal(len(t)), 2500, 9000, 2) * np.exp(-tc * 220.0) * 0.35) * m * g
    norm_save("sfx_cuff_lock", fade_ends(sig, 0.3, 18.0), peak=0.82)

    # Handcuff key turn + shackle spring unlock
    t = np.arange(int(0.38 * SR)) / SR
    k1 = modal_ping(t, [2300.0, 4100.0], [0.35, 0.25], [130.0, 190.0])
    t2 = np.maximum(t - 0.125, 0.0)
    k2 = modal_ping(t2, [1820.0, 3680.0, 6200.0], [0.55, 0.42, 0.26], [75.0, 105.0, 160.0]) * (t >= 0.125)
    norm_save("sfx_cuff_unlock", fade_ends(k1 + k2, 0.3, 18.0), peak=0.80)

    # Heavy steel cell door slide open / close + bolt slam
    for opening in (True, False):
        t = np.arange(int(0.95 * SR)) / SR
        slide_env = np.sin(np.pi * np.clip(t / 0.72, 0.0, 1.0)) ** 0.8
        rail = bp(pink(len(t)), 180.0, 2200.0, 2) * slide_env * 0.42
        scrape = modal_ping(t, [340.0, 810.0], [0.14, 0.10], [3.5, 5.0]) * slide_env
        t_bolt = 0.04 if opening else 0.70
        tb = np.maximum(t - t_bolt, 0.0)
        bolt = (modal_ping(tb, [145.0, 390.0, 1180.0, 2450.0], [0.75, 0.48, 0.32, 0.18], [18.0, 28.0, 52.0, 85.0])
                + bp(rng.standard_normal(len(t)), 300.0, 3500.0, 2) * np.exp(-tb * 48.0) * 0.55) * (t >= t_bolt)
        mix = add_room_tail(np.tanh((rail + scrape + bolt) * 0.85), 0.18, 120.0)
        norm_save("sfx_cell_door_open" if opening else "sfx_cell_door_close", fade_ends(mix, 1.0, 35.0), peak=0.88)

    # Steel cell bar rattle
    t = np.arange(int(0.55 * SR)) / SR
    sig = np.zeros_like(t)
    for dt_s, g in [(0.01, 1.0), (0.11, 0.78), (0.21, 0.90), (0.31, 0.55)]:
        tb = np.maximum(t - dt_s, 0.0)
        sig += modal_ping(tb, [320.0, 745.0, 1590.0, 3120.0], [0.55, 0.42, 0.30, 0.16], [20.0, 28.0, 42.0, 68.0]) * (t >= dt_s) * g
    norm_save("sfx_cell_bars_rattle", fade_ends(add_room_tail(sig, 0.16, 90.0), 0.5, 25.0), peak=0.84)

    # HID Proximity Badge Card Reader Accept (crisp double chirp) & Deny (low triple buzz)
    t = np.arange(int(0.28 * SR)) / SR
    g1 = ((t >= 0.0) & (t < 0.075)).astype(np.float64)
    g2 = ((t >= 0.105) & (t < 0.21)).astype(np.float64)
    acc = (np.sin(2.0 * np.pi * 2480.0 * t) * g1 + np.sin(2.0 * np.pi * 3120.0 * t) * g2) * 0.7
    norm_save("sfx_badge_accept", fade_ends(acc, 1.5, 10.0), peak=0.68)

    t = np.arange(int(0.52 * SR)) / SR
    den = np.zeros_like(t)
    for a, b in [(0.0, 0.11), (0.16, 0.27), (0.32, 0.47)]:
        m = ((t >= a) & (t < b)).astype(np.float64)
        den += (np.sin(2.0 * np.pi * 380.0 * t) + 0.45 * np.sin(2.0 * np.pi * 760.0 * t) + 0.25 * np.sin(2.0 * np.pi * 1140.0 * t)) * m
    norm_save("sfx_badge_deny", fade_ends(np.tanh(den * 0.6), 1.5, 15.0), peak=0.74)

    # Nuclear Plant Restricted Zone Alarm Klaxon (industrial 2-tone alternating pulse, 1.6 s)
    t = np.arange(int(1.6 * SR)) / SR
    f = np.where((t % 0.40) < 0.20, 680.0, 510.0)
    ph = 2.0 * np.pi * np.cumsum(f) / SR
    klax = np.tanh((np.sin(ph) + 0.45 * np.sin(2 * ph) + 0.30 * np.sin(3 * ph)) * 1.1)
    klax = bp(klax, 380.0, 3200.0, 2)
    norm_save("sfx_zone_alarm", fade_ends(add_room_tail(klax, 0.18, 120.0), 4.0, 25.0), peak=0.78)

    # Motorola Radio PTT squelch chirp (start & end)
    t = np.arange(int(0.11 * SR)) / SR
    chirp = np.sin(2.0 * np.pi * np.where(t < 0.04, 1480.0, 1980.0) * t) * np.exp(-t * 28.0) * 0.5
    hiss = bp(rng.standard_normal(len(t)), 500.0, 3400.0, 2) * np.exp(-t * 32.0) * 0.35
    norm_save("sfx_radio_ptt_on", fade_ends(chirp + hiss, 1.0, 10.0), peak=0.65)

    t = np.arange(int(0.08 * SR)) / SR
    sq = bp(rng.standard_normal(len(t)), 600.0, 3600.0, 2) * np.exp(-t * 48.0) * 0.65
    norm_save("sfx_radio_ptt_off", fade_ends(sq, 0.5, 10.0), peak=0.58)

    # Mechanical office keyboard typing burst (for Detention Officer clearance computer!)
    n = int(1.8 * SR)
    t = np.arange(n) / SR
    kb = np.zeros(n)
    cur = 0.05
    while cur < 1.68:
        idx = int(cur * SR)
        kl = min(int(0.032 * SR), n - idx)
        if kl > 16:
            tk = np.arange(kl) / SR
            f1 = rng.uniform(1600.0, 2800.0)
            key = bp(rng.standard_normal(kl), 1200.0, 6800.0, 2) * np.exp(-tk * 260.0) * 0.55 + np.sin(2 * np.pi * f1 * tk) * np.exp(-tk * 220.0) * 0.35
            kb[idx : idx + kl] += key * rng.uniform(0.65, 1.0)
        cur += rng.uniform(0.075, 0.165)
    norm_save("sfx_keyboard_type", fade_ends(kb, 2.0, 20.0), peak=0.62)


# ============================================================================
# 5. CONTROL ROOM ELEVATOR SFX (Otis/Schindler real-life chimes, doors, motor)
# ============================================================================
def gen_elevator_sfx():
    # Warm two-tone brass tubular arrival chime (G5 -> E5, iconic real elevator ding-dong)
    t = np.arange(int(1.65 * SR)) / SR
    n1 = modal_ping(t, [784.0, 1568.0, 2352.0, 3136.0], [0.68, 0.24, 0.09, 0.04], [2.4, 4.2, 6.8, 10.0])
    t2 = np.maximum(t - 0.34, 0.0)
    n2 = modal_ping(t2, [659.25, 1318.5, 1977.8, 2637.0], [0.72, 0.24, 0.09, 0.04], [2.2, 4.0, 6.4, 9.5]) * (t >= 0.34)
    chime = add_room_tail(n1 + n2, wet=0.16, decay_ms=140.0)
    norm_save("sfx_elev_chime", fade_ends(chime, 1.5, 65.0), peak=0.78)

    # Elevator stainless steel bi-parting doors open / close (motor hum + smooth track glide + rubber bumper)
    for opening in (True, False):
        t = np.arange(int(1.45 * SR)) / SR
        env = np.sin(np.pi * np.clip(t / 1.30, 0.0, 1.0)) ** 0.7
        motor = (np.sin(2.0 * np.pi * 120.0 * t) * 0.28 + np.sin(2.0 * np.pi * 240.0 * t) * 0.14) * env
        track = bp(pink(len(t)), 240.0, 2400.0, 2) * env * 0.34
        t_bump = 0.05 if opening else 1.28
        tb = np.maximum(t - t_bump, 0.0)
        bump = modal_ping(tb, [95.0, 210.0, 680.0], [0.55, 0.30, 0.14], [26.0, 38.0, 75.0]) * (t >= t_bump)
        norm_save("sfx_elev_door_open" if opening else "sfx_elev_door_close",
                  fade_ends(motor + track + bump * 0.75, 4.0, 40.0), peak=0.72)

    # Smooth DC traction elevator motor loop (seamless 4.0 s)
    dur = 4.0
    n = int(dur * SR)
    t = np.arange(n) / SR
    hum = (np.sin(2.0 * np.pi * 60.0 * t) * 0.35
           + np.sin(2.0 * np.pi * 120.0 * t) * 0.25
           + np.sin(2.0 * np.pi * 180.0 * t) * 0.12
           + np.sin(2.0 * np.pi * 310.0 * t) * 0.08)
    air = bp(pink(n), 90.0, 750.0, 2) * 0.28
    sig = hum + air
    xf = int(0.4 * SR)
    sig[:xf] = sig[:xf] * np.linspace(0, 1, xf) + sig[-xf:] * np.linspace(1, 0, xf)
    norm_save("sfx_elev_motor_loop", sig[:-xf], peak=0.58)

    # Elevator stainless illuminated call button click
    t = np.arange(int(0.065 * SR)) / SR
    click = bp(rng.standard_normal(len(t)), 1500.0, 6200.0, 2) * np.exp(-t * 240.0) * 0.55
    tone = modal_ping(t, [1120.0, 2240.0], [0.35, 0.22], [115.0, 170.0])
    norm_save("sfx_elev_button", fade_ends(click + tone * 0.6, 0.4, 8.0), peak=0.68)


if __name__ == "__main__":
    gen_portal2_ui()
    gen_footsteps()
    gen_vehicle_sfx()
    gen_facility_sfx()
    gen_elevator_sfx()
    wavs = sorted(f for f in os.listdir(OUT) if f.endswith(".wav"))
    print(f"Generated {len(wavs)} studio 44.1 kHz SFX WAVs in {OUT}")
