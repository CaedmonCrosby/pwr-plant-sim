"""Fetch genuine royalty-free real-world Foley recordings (Mixkit + Wikimedia CC0)
and convert/trim/normalize/loop-crossfade them via ffmpeg into crisp 44.1 kHz 16-bit mono WAVs
for EVERY sound effect and ambient loop in PWR Plant Sim."""
import os, re, json, subprocess, urllib.request, urllib.parse, wave
import numpy as np

ROOT = os.path.dirname(os.path.abspath(__file__))
RAW_DIR = os.path.join(ROOT, "audio", "raw_real")
SFX_DIR = os.path.join(ROOT, "audio", "sfx")
AMB_DIR = os.path.join(ROOT, "out", "audio")
os.makedirs(RAW_DIR, exist_ok=True)
os.makedirs(SFX_DIR, exist_ok=True)
os.makedirs(AMB_DIR, exist_ok=True)

HDR = {"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36"}
SR = 44100


def scrape_mixkit_catalog():
    """Accurately parse each Mixkit item-grid__item card so title -> exact preview mp3 URL."""
    cats = [
        "car", "crash", "horn", "explosion", "glass", "footsteps", "ocean", "wind",
        "traffic", "alarm", "beep", "door", "metal", "lock", "click", "punch",
        "radio", "electricity", "factory", "gate", "switch", "siren", "tires", "machine",
    ]
    catalog = {}
    for cat in cats:
        try:
            req = urllib.request.Request(f"https://mixkit.co/free-sound-effects/{cat}/", headers=HDR)
            with urllib.request.urlopen(req, timeout=10) as r:
                html = r.read().decode("utf-8", errors="ignore")
            cards = html.split('class="item-grid__item')
            for card in cards[1:]:
                m_u = re.search(r'data-audio-player-preview-url-value="([^"]+)"', card)
                m_t = re.search(r'item-grid-card__title[^>]*>\s*([^<]+?)\s*<', card)
                if m_u and m_t:
                    title = re.sub(r'\s+', ' ', m_t.group(1)).strip()
                    catalog[title.lower()] = (title, m_u.group(1))
        except Exception as e:
            print(f"  [warn] cat {cat}: {e}")
    print(f"Scraped {len(catalog)} unique Mixkit studio recordings.")
    return catalog


def find_url(catalog, candidates):
    for cand in candidates:
        c = cand.lower()
        if c in catalog:
            return catalog[c]
    for cand in candidates:
        c = cand.lower()
        for k, v in catalog.items():
            if c in k:
                return v
    return None


def download_file(url, dest):
    if os.path.exists(dest) and os.path.getsize(dest) > 512:
        return dest
    req = urllib.request.Request(url, headers=HDR)
    with urllib.request.urlopen(req, timeout=20) as r:
        data = r.read()
    with open(dest, "wb") as f:
        f.write(data)
    return dest


def decode_to_pcm(src_path):
    """Decode any audio file via ffmpeg to float32 mono 44.1kHz numpy array."""
    cmd = ["ffmpeg", "-y", "-v", "error", "-i", src_path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"]
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
    return np.frombuffer(p.stdout, dtype=np.float32).copy()


def save_wav(dest_path, x, peak=0.88):
    x = np.nan_to_num(x.astype(np.float32))
    mx = float(np.max(np.abs(x)))
    if mx > 1e-6:
        x = x * (peak / mx)
    x = np.clip(x, -1.0, 1.0)
    with wave.open(dest_path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767.0).astype("<i2").tobytes())
    print(f"  wrote {os.path.relpath(dest_path, ROOT):38s} {len(x)/SR:5.2f}s  peak={peak:.2f}")


def trim_silence(x, thresh=0.015, pad_pre_ms=5, pad_post_ms=40):
    mx = float(np.max(np.abs(x)))
    if mx < 1e-6:
        return x
    above = np.where(np.abs(x) > mx * thresh)[0]
    if len(above) == 0:
        return x
    i0 = max(0, int(above[0]) - int(SR * pad_pre_ms / 1000))
    i1 = min(len(x), int(above[-1]) + int(SR * pad_post_ms / 1000))
    return x[i0:i1]


def fade_edges(x, fade_in_ms=4, fade_out_ms=25):
    x = x.copy()
    fi = min(len(x) // 4, int(SR * fade_in_ms / 1000))
    fo = min(len(x) // 3, int(SR * fade_out_ms / 1000))
    if fi > 1:
        x[:fi] *= np.linspace(0.0, 1.0, fi, dtype=np.float32)
    if fo > 1:
        x[-fo:] *= np.linspace(1.0, 0.0, fo, dtype=np.float32)
    return x


def make_seamless_loop(x, max_sec=24.0, xfade_sec=1.5):
    n_max = int(max_sec * SR)
    if len(x) > n_max:
        x = x[:n_max]
    xf = min(len(x) // 4, int(xfade_sec * SR))
    if xf > 100:
        w = np.linspace(0.0, 1.0, xf, dtype=np.float32)
        out = x[:-xf].copy()
        out[:xf] = out[:xf] * w + x[-xf:] * (1.0 - w)
        return out
    return x


def slice_transients(x, count=4, win_sec=0.22, pre_sec=0.015, min_gap_sec=0.28):
    """Extract N individual real transient events (e.g. individual footsteps or Geiger clicks) from a recording."""
    win_n = int(win_sec * SR)
    pre_n = int(pre_sec * SR)
    gap_n = int(min_gap_sec * SR)
    # Envelope via short moving RMS
    env_n = max(16, int(0.008 * SR))
    env = np.sqrt(np.convolve(x * x, np.ones(env_n, dtype=np.float32) / env_n, mode="same"))
    peaks = []
    work = env.copy()
    for _ in range(count * 3):
        idx = int(np.argmax(work))
        if work[idx] < float(np.max(env)) * 0.22:
            break
        peaks.append(idx)
        a = max(0, idx - gap_n)
        b = min(len(work), idx + gap_n)
        work[a:b] = 0.0
    peaks.sort()
    slices = []
    for p in peaks[:count]:
        a = max(0, p - pre_n)
        b = min(len(x), a + win_n)
        seg = fade_edges(x[a:b], fade_in_ms=2, fade_out_ms=25)
        if len(seg) > int(0.02 * SR):
            slices.append(seg)
    while len(slices) < count and slices:
        # Slight pitch-shifted resample fallback if recording had fewer than count distinct hits
        src = slices[len(slices) % len(slices)]
        rate = 0.94 + 0.04 * len(slices)
        idx_r = np.linspace(0, len(src) - 1, int(len(src) / rate))
        slices.append(fade_edges(np.interp(idx_r, np.arange(len(src)), src).astype(np.float32), 2, 20))
    return slices[:count]


def fetch_wikimedia_geiger():
    """Fetch authentic Wikimedia Commons real Geiger-Müller counter recording (KCl)."""
    api = "https://commons.wikimedia.org/w/api.php?" + urllib.parse.urlencode({
        "action": "query", "titles": "File:Geiger counter sound KCl.oga",
        "prop": "imageinfo", "iiprop": "url", "format": "json"
    })
    try:
        with urllib.request.urlopen(urllib.request.Request(api, headers=HDR), timeout=10) as r:
            data = json.loads(r.read().decode())
        pages = data.get("query", {}).get("pages", {})
        for p in pages.values():
            ii = p.get("imageinfo", [])
            if ii and "url" in ii[0]:
                dest = os.path.join(RAW_DIR, "wm_geiger.oga")
                download_file(ii[0]["url"], dest)
                return decode_to_pcm(dest)
    except Exception as e:
        print(f"  [warn] Wikimedia geiger: {e}")
    return None


def main():
    cat = scrape_mixkit_catalog()

    def get_pcm(key, candidates):
        hit = find_url(cat, candidates)
        if not hit:
            print(f"  [MISS] {key} (tried {candidates})")
            return None
        title, url = hit
        ext = os.path.splitext(url.split("?")[0])[1] or ".mp3"
        dest = os.path.join(RAW_DIR, f"{key}{ext}")
        download_file(url, dest)
        print(f"  [OK]   {key:24s} <- '{title}'")
        return decode_to_pcm(dest)

    # 1. AMBIENT LOOPS (out/audio/) — 100% real-world outdoor/industrial recordings!
    x = get_pcm("ocean", ["Sea coast breaking waves", "Close sea waves loop", "Sea waves loop"])
    if x is not None:
        save_wav(os.path.join(AMB_DIR, "pwr_ocean.wav"), make_seamless_loop(x, 26.0, 2.0), peak=0.82)

    x = get_pcm("wind", ["Wind blowing ambience", "Breeze through the trees", "Wind in the forest"])
    if x is not None:
        save_wav(os.path.join(AMB_DIR, "pwr_wind.wav"), make_seamless_loop(x, 22.0, 2.0), peak=0.72)

    x = get_pcm("traffic", ["Road traffic sound", "City traffic background ambience", "Urban ambience with traffic"])
    if x is not None:
        save_wav(os.path.join(AMB_DIR, "pwr_traffic.wav"), make_seamless_loop(x, 24.0, 2.0), peak=0.75)

    x = get_pcm("plant_hum", ["Low electricity humming", "Machine activation short", "Subway interior ambience"])
    if x is not None:
        save_wav(os.path.join(AMB_DIR, "pwr_plant_hum.wav"), make_seamless_loop(x, 14.0, 1.2), peak=0.68)
        # Also save a soft filtered MCR HVAC / server-room loop
        X = np.fft.rfft(x)
        f = np.fft.rfftfreq(len(x), 1.0 / SR)
        X *= 1.0 / (1.0 + (f / 900.0) ** 2)
        hvac = np.fft.irfft(X, len(x)).astype(np.float32)
        save_wav(os.path.join(SFX_DIR, "sfx_mcr_hvac.wav"), make_seamless_loop(hvac, 12.0, 1.2), peak=0.52)

    # 2. VEHICLE FOLEY (audio/sfx/)
    oneshots = [
        ("sfx_car_door_close.wav",  ["Car door slam", "Slamming a door"], 0.65, 0.90),
        ("sfx_car_door_open.wav",   ["Gate latch click", "Door key in door lock", "Quick lock sound"], 0.45, 0.80),
        ("sfx_car_horn_sedan.wav",  ["Classic car horn", "Car horn", "Small car horn"], 0.85, 0.82),
        ("sfx_car_horn_truck.wav",  ["Truck horn", "Car double horn"], 1.10, 0.86),
        ("sfx_car_crash_heavy.wav", ["Truck crash with explosion", "Dramatic metal explosion impact", "Factory metal hard hit"], 1.45, 0.94),
        ("sfx_car_crash_light.wav", ["Factory metal hard hit", "Metal hammer hit"], 0.55, 0.85),
        ("sfx_car_explosion_0.wav", ["Car explosion debris", "Explosion with rocks debris", "Explosion hit"], 2.80, 0.96),
        ("sfx_car_explosion_1.wav", ["Explosion hit", "Underground explosion impact echo", "Distant explosion"], 2.60, 0.96),
        ("sfx_glass_shatter_0.wav", ["Glass break with hammer thud", "Glass hitting a metal"], 0.95, 0.90),
        ("sfx_glass_shatter_1.wav", ["Glass hitting a metal", "Glass break with hammer thud"], 0.85, 0.88),
        ("sfx_pole_snap.wav",       ["Collapsing structure", "Heavy sword smashes metal", "Metal hammer hit"], 0.85, 0.88),
        ("sfx_tire_screech.wav",    ["Car tire screech", "Tires screech", "Car brake", "Fast car drive by"], 1.20, 0.84),
        # Security, Detention & Gate Arm
        ("sfx_badge_accept.wav",    ["Electronic lock success beeps", "Positive interface beep"], 0.45, 0.76),
        ("sfx_badge_deny.wav",      ["System beep buzzer fail", "Alarm digital clock beep"], 0.55, 0.78),
        ("sfx_metal_detect.wav",    ["Shop scanner beeps", "Alert alarm", "Alarm clock beep"], 0.85, 0.82),
        ("sfx_zone_alarm.wav",      ["Facility alarm sound", "Classic alarm", "Alert alarm"], 1.80, 0.84),
        ("sfx_police_siren_wail.wav", ["Police siren US", "Police siren"], 3.50, 0.82),
        ("sfx_police_siren_yelp.wav", ["Police siren", "Emergency car arrival"], 3.00, 0.82),
        ("sfx_cuff_lock.wav",       ["Gear metallic lock sound", "Shut and lock", "Gear lock sound"], 0.50, 0.84),
        ("sfx_cuff_unlock.wav",     ["Gear fast lock tap", "Quick lock sound", "Safe lock"], 0.45, 0.82),
        ("sfx_cell_door_close.wav", ["Prison metal door close", "Heavy sliding door"], 1.40, 0.90),
        ("sfx_cell_door_open.wav",  ["Heavy sliding door", "Prison metal door close"], 1.35, 0.86),
        ("sfx_cell_bars_rattle.wav",["Metal tool drop", "Metal hammer hit"], 0.85, 0.86),
        ("sfx_gate_motor.wav",      ["Machine activation short", "Heavy sliding door", "Mechanical technology movements"], 1.80, 0.78),
        ("sfx_gate_snap.wav",       ["Factory metal hard hit", "Heavy sword smashes metal"], 0.75, 0.92),
        # Gear & Combat
        ("sfx_flashlight_click.wav",["On or off light switch tap", "Light switch sound", "Quick switch click"], 0.16, 0.82),
        ("sfx_punch_thud_0.wav",    ["Impact of a strong punch", "Hard and quick punch"], 0.35, 0.90),
        ("sfx_punch_thud_1.wav",    ["Body punch quick hit", "Strong punches to the body"], 0.35, 0.90),
        ("sfx_radio_ptt_on.wav",    ["Metal button radio ping", "Radio static fx"], 0.28, 0.74),
        ("sfx_radio_ptt_off.wav",   ["Radio static fx", "Radio noise static and crackles"], 0.24, 0.72),
        # Crisp tactile UI
        ("ui_p2_hover.wav",         ["Quick switch click", "Mouse click close"], 0.09, 0.52),
        ("ui_p2_click.wav",         ["Select click", "Modern technology select"], 0.16, 0.74),
        ("ui_p2_back.wav",          ["Mouse click close", "Cool interface click tone"], 0.14, 0.68),
        ("ui_p2_open.wav",          ["Modern technology select", "Cool interface click tone"], 0.22, 0.72),
        ("ui_p2_close.wav",         ["Mouse click close", "Quick switch click"], 0.18, 0.66),
    ]

    for fname, cands, max_s, pk in oneshots:
        x = get_pcm(os.path.splitext(fname)[0], cands)
        if x is None:
            continue
        x = trim_silence(x)
        if len(x) > int(max_s * SR):
            x = x[:int(max_s * SR)]
        x = fade_edges(x, fade_in_ms=3, fade_out_ms=35)
        save_wav(os.path.join(SFX_DIR, fname), x, peak=pk)

    # 3. REAL FOOTSTEPS (sliced from real recorded walking loops into 4 distinct crisp steps each!)
    step_sources = [
        ("step_concrete", ["Footsteps in a tunnel loop", "Footsteps on heels on the pavement", "Walking on stones loop"], 4, 0.20),
        ("step_dirt",     ["Crunchy road fast walking loop", "Footsteps in the forest ground", "Walking on stones loop"], 4, 0.22),
        ("step_metal",    ["Walking on stones loop", "Metal tool drop", "Footsteps in a tunnel loop"], 4, 0.22),
        ("step_ladder",   ["Metal tool drop", "Gear fast lock tap", "Metal hammer hit"], 3, 0.20),
    ]
    for prefix, cands, cnt, wsec in step_sources:
        x = get_pcm(prefix, cands)
        if x is None:
            continue
        segs = slice_transients(x, count=cnt, win_sec=wsec, pre_sec=0.012, min_gap_sec=0.22)
        for i, seg in enumerate(segs):
            save_wav(os.path.join(SFX_DIR, f"{prefix}_{i}.wav"), seg, peak=0.78)

    # 4. REAL GEIGER-MULLER COUNTER CLICKS (from Wikimedia Commons real KCl tube recording!)
    gx = fetch_wikimedia_geiger()
    if gx is not None:
        gsegs = slice_transients(gx, count=4, win_sec=0.028, pre_sec=0.002, min_gap_sec=0.04)
        for i, seg in enumerate(gsegs):
            save_wav(os.path.join(SFX_DIR, f"sfx_geiger_{i}.wav"), seg, peak=0.84)
        print("  [OK]   Real Wikimedia Geiger-Müller clicks sliced into sfx_geiger_0..3.wav!")

    print("DONE fetching and processing real-world Foley SFX & Ambience!")


if __name__ == "__main__":
    main()
