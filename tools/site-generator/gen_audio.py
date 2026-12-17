"""Procedural ambient audio (no external assets): surf, wind, transformer/turbine hum, distant freeway.
Writes 16-bit mono 44.1 kHz WAVs to out/audio/. Usage: python gen_audio.py"""
import os, wave
import numpy as np

SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out", "audio")
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(7)


def lp(x, fc):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1.0 / SR)
    X *= 1.0 / (1.0 + (f / fc) ** 4)
    return np.fft.irfft(X, len(x))


def hp(x, fc):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1.0 / SR)
    X *= (f / fc) ** 2 / (1.0 + (f / fc) ** 2)
    return np.fft.irfft(X, len(x))


def pink(n):
    w = rng.standard_normal(n)
    X = np.fft.rfft(w)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    f[0] = f[1]
    X /= np.sqrt(f)
    return np.fft.irfft(X, n)


def norm(x, peak=0.8):
    return x / (np.max(np.abs(x)) + 1e-9) * peak


def save(name, x):
    x = np.clip(x, -1, 1)
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print("wrote", name, len(x) / SR, "s")


# ---- ocean: three 11 s swell cycles with a crash (rising wash then long hiss decay) over a constant surf bed
D = 33.0
n = int(D * SR)
t = np.arange(n) / SR
bed = lp(pink(n), 2500) * 0.35
swell = np.zeros(n)
for k in range(3):
    t0 = 1.5 + k * 11.0 + rng.uniform(-0.5, 0.5)
    env = np.where(t < t0, 0.0, 0.0)
    a = np.clip((t - t0) / 2.4, 0, 1) ** 2
    d = np.exp(-np.clip(t - (t0 + 2.4), 0, None) / 3.2)
    e = a * np.where(t >= t0 + 2.4, d, 1.0) * (t >= t0)
    swell += e * (0.7 + 0.3 * rng.random())
crash = lp(pink(n), 4500) * swell
rumble = lp(rng.standard_normal(n), 220) * swell * 4.0
ocean = bed * (0.45 + 0.4 * lp(rng.standard_normal(n), 0.4) / 0.2 * 0.0 + 0.2 * swell) + crash * 1.2 + rumble * 0.5
ocean = ocean[: n]
# loop crossfade 1 s
xf = SR
ocean[:xf] = ocean[:xf] * np.linspace(0, 1, xf) + ocean[-xf:] * np.linspace(1, 0, xf)
ocean = ocean[:-xf]
save("pwr_ocean.wav", norm(ocean, 0.85))

# ---- wind: slow-gusting band-limited noise
n = int(24 * SR)
g = lp(rng.standard_normal(n), 0.35)
g = (g - g.min()) / (g.max() - g.min())
w = hp(lp(pink(n), 900), 60) * (0.35 + 0.9 * g)
xf = SR
w[:xf] = w[:xf] * np.linspace(0, 1, xf) + w[-xf:] * np.linspace(1, 0, xf)
save("pwr_wind.wav", norm(w[:-xf], 0.7))

# ---- plant hum: 60/120/180/240 Hz transformer hum + turbine-hall broadband whoosh (exact integer cycles)
n = int(10 * SR)
t = np.arange(n) / SR
hum = 0.5 * np.sin(2 * np.pi * 60 * t) + 0.9 * np.sin(2 * np.pi * 120 * t) + 0.45 * np.sin(2 * np.pi * 180 * t + 0.7) + 0.35 * np.sin(2 * np.pi * 240 * t + 1.1) + 0.12 * np.sin(2 * np.pi * 360 * t)
turb = hp(lp(pink(n), 3500), 400) * 0.12
vent = lp(pink(n), 700) * 0.25
x = hum * 0.35 + turb + vent
x[:2000] *= np.linspace(0, 1, 2000)
save("pwr_plant_hum.wav", norm(x, 0.6))

# ---- distant freeway: broadband road noise with slow swells + occasional pass-bys
n = int(30 * SR)
t = np.arange(n) / SR
road = hp(lp(pink(n), 1800), 120)
sw = 0.55 + 0.35 * np.sin(2 * np.pi * t / 7.0) * np.sin(2 * np.pi * t / 3.1 + 1.0)
pas = np.zeros(n)
for _ in range(6):
    c = rng.uniform(1, 29)
    pas += np.exp(-((t - c) / 0.9) ** 2) * rng.uniform(0.3, 0.9)
x = road * (sw + pas)
xf = SR
x[:xf] = x[:xf] * np.linspace(0, 1, xf) + x[-xf:] * np.linspace(1, 0, xf)
save("pwr_traffic.wav", norm(x[:-xf], 0.7))
