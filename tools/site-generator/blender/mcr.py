"""Authentic San Onofre (SONGS) Units 2 & 3 Combustion Engineering Main Control Room.

Builds Level 2 of the Shared Control Building (crx0=-47..crx1=-8, cry0=-17..cry1=+17, zc=21.0 m)
as a dedicated high-detail architectural + 3D control-board mesh (`PlantMCR`), and returns a
structured layout dict (`mcr_layout`) with exact bay coordinates/orientations for C++ interactive
controls & live PWR simulation binding.
"""
import math
from lib import *
from kit import light

# 9 authentic Combustion Engineering (SONGS 2x4) Main Control Board bays per unit
BAYS = [
    ("CR-50", "ESFAS / SAFETY INJ",   "esfas"),
    ("CR-52", "CVCS / BORON",         "cvcs"),
    ("CR-54", "RCS & RC PUMPS",       "rcs"),
    ("CR-56", "REACTOR & CEA RODS",   "reactor"),
    ("CR-58", "PRESSURIZER",          "pzr"),
    ("CR-60", "STEAM GEN & FEED",     "sg"),
    ("CR-62", "TURBINE & GEN",        "turbine"),
    ("CR-64", "CONDENSER / CIRC",     "cond"),
    ("CR-66", "4.16KV / EDG ELEC",    "elec"),
]


def _tf_pt(ox, oy, oz, yaw, lx, ly, lz):
    """Transform local bay coordinates (+X outward toward operator, +Y right along bay, +Z up) to world."""
    c, s = math.cos(yaw), math.sin(yaw)
    return (ox + lx * c - ly * s, oy + lx * s + ly * c, oz + lz)


def _quad_local(mb, ox, oy, oz, yaw, pts, mat, smooth=False):
    wpts = [_tf_pt(ox, oy, oz, yaw, p[0], p[1], p[2]) for p in pts]
    mb.face(wpts, mat, smooth=smooth)


def _box_local(mb, ox, oy, oz, yaw, lx, ly, lz, sx, sy, sz, mat):
    """Axis-aligned box in local bay coordinates (bottom centered at lx, ly, lz)."""
    wx, wy, wz = _tf_pt(ox, oy, oz, yaw, lx, ly, lz)
    box(mb, wx, wy, wz, sx, sy, sz, mat, rot=yaw)


def _pistol_switch(mb, ox, oy, oz, yaw, lx, ly, lz, lamp_mat='mcr_led_red', lamp2_mat='mcr_led_green', angle_deg=0.0):
    """3D nuclear pistol-grip rotary switch + chrome escutcheon + red/green status indicator lamps."""
    # Dark escutcheon base plate
    _box_local(mb, ox, oy, oz, yaw, lx, ly, lz, 0.055, 0.055, 0.012, 'mcr_bench_dark')
    # Metallic collar stem
    _box_local(mb, ox, oy, oz, yaw, lx, ly, lz + 0.012, 0.018, 0.018, 0.024, 'mcr_trim_alum')
    # Contoured black pistol-grip handle bar
    a = yaw + math.radians(angle_deg)
    wx, wy, wz = _tf_pt(ox, oy, oz, yaw, lx, ly, lz + 0.036)
    box(mb, wx, wy, wz, 0.018, 0.056, 0.022, 'paint_black', rot=a)
    # Status indicator lamps directly above/behind switch on sloped bench
    _box_local(mb, ox, oy, oz, yaw, lx - 0.052, ly - 0.016, lz + 0.014, 0.016, 0.016, 0.014, lamp_mat)
    _box_local(mb, ox, oy, oz, yaw, lx - 0.052, ly + 0.016, lz + 0.014, 0.016, 0.016, 0.014, lamp2_mat)


def _guarded_trip_button(mb, ox, oy, oz, yaw, lx, ly, lz):
    """Iconic twin-guarded red REACTOR / TURBINE TRIP pushbutton with yellow/black flip safety cage."""
    # Yellow/black hazard bezel
    _box_local(mb, ox, oy, oz, yaw, lx, ly, lz, 0.095, 0.095, 0.016, 'mcr_hazard_yellow')
    # Raised protective side guards
    _box_local(mb, ox, oy, oz, yaw, lx, ly - 0.042, lz + 0.016, 0.088, 0.010, 0.042, 'mcr_hazard_yellow')
    _box_local(mb, ox, oy, oz, yaw, lx, ly + 0.042, lz + 0.016, 0.088, 0.010, 0.042, 'mcr_hazard_yellow')
    # Glowing red mushroom/square trip button
    _box_local(mb, ox, oy, oz, yaw, lx, ly, lz + 0.016, 0.052, 0.052, 0.034, 'mcr_led_red')


def _pushbutton(mb, ox, oy, oz, yaw, lx, ly, lz, mat='mcr_led_amber'):
    """Backlit square illuminated nuclear control pushbutton."""
    _box_local(mb, ox, oy, oz, yaw, lx, ly, lz, 0.034, 0.034, 0.010, 'paint_black')
    _box_local(mb, ox, oy, oz, yaw, lx, ly, lz + 0.010, 0.024, 0.024, 0.012, mat)


def _edgewise_meter(mb, ox, oy, oz, yaw, lx, ly, lz, h=0.22, w=0.055, level=0.55, alarm_top=True):
    """Vertical edgewise analog bar meter (bezel, white scale face, red alarm band, dark pointer needle)."""
    # Recessed black bezel housing
    _box_local(mb, ox, oy, oz, yaw, lx + 0.012, ly, lz, 0.028, w + 0.014, h + 0.014, 'paint_black')
    # Crisp white graduated scale face
    _box_local(mb, ox, oy, oz, yaw, lx + 0.024, ly, lz + 0.007, 0.006, w - 0.004, h - 0.004, 'mcr_dial_face')
    # High/low red alarm band on edge of scale
    if alarm_top:
        _box_local(mb, ox, oy, oz, yaw, lx + 0.028, ly + w * 0.25, lz + h * 0.78, 0.005, w * 0.24, h * 0.20, 'paint_red')
    # Pointer needle bar at reading `level` (0..1)
    nz = lz + 0.018 + (h - 0.036) * level
    _box_local(mb, ox, oy, oz, yaw, lx + 0.031, ly, nz, 0.006, w * 0.85, 0.010, 'paint_red')


def _round_dial(mb, ox, oy, oz, yaw, lx, ly, lz, r=0.068, needle_ang=0.35):
    """Round analog pressure/MWe/RPM dial gauge mounted on the vertical instrument face."""
    # Dark cylindrical bezel protruding along +X local
    _box_local(mb, ox, oy, oz, yaw, lx + 0.014, ly, lz - r, 0.028, r * 2.08, r * 2.08, 'paint_black')
    _box_local(mb, ox, oy, oz, yaw, lx + 0.028, ly, lz - r * 0.88, 0.006, r * 1.76, r * 1.76, 'mcr_dial_face')
    # Red pointer needle
    ny = ly + math.sin(needle_ang) * r * 0.35
    nz = lz + math.cos(needle_ang) * r * 0.35
    _box_local(mb, ox, oy, oz, yaw, lx + 0.033, ny, nz - 0.006, 0.005, r * 0.75, 0.011, 'paint_red')
    _box_local(mb, ox, oy, oz, yaw, lx + 0.035, ly, lz - 0.010, 0.008, 0.020, 0.020, 'paint_black')


def _strip_chart_recorder(mb, ox, oy, oz, yaw, lx, ly, lz, w=0.28, h=0.24):
    """Multi-pen paper strip-chart recorder (recessed frame, grid paper roll, colored ink traces)."""
    _box_local(mb, ox, oy, oz, yaw, lx + 0.018, ly, lz, 0.038, w + 0.024, h + 0.024, 'paint_black')
    _box_local(mb, ox, oy, oz, yaw, lx + 0.034, ly, lz + 0.016, 0.006, w - 0.012, h - 0.020, 'mcr_paper_chart')
    # Top scale rail + colored ink pens
    _box_local(mb, ox, oy, oz, yaw, lx + 0.038, ly, lz + h - 0.024, 0.008, w - 0.016, 0.016, 'mcr_trim_alum')
    for k, pm in enumerate(('paint_red', 'paint_blue', 'paint_green')):
        py = ly - w * 0.28 + k * w * 0.26
        _box_local(mb, ox, oy, oz, yaw, lx + 0.039, py, lz + 0.022, 0.004, 0.007, h - 0.055, pm)


def _crt_monitor(mb, ox, oy, oz, yaw, lx, ly, lz, w=0.36, h=0.28, mat='mcr_crt_green'):
    """Recessed CRT / SPDS telemetry screen mounted inside the vertical control panel."""
    _box_local(mb, ox, oy, oz, yaw, lx + 0.015, ly, lz, 0.036, w + 0.04, h + 0.04, 'mcr_bench_dark')
    _box_local(mb, ox, oy, oz, yaw, lx + 0.032, ly, lz + 0.020, 0.006, w, h, mat)
    # Small status bezel buttons below CRT
    for k in range(5):
        _box_local(mb, ox, oy, oz, yaw, lx + 0.033, ly - w * 0.36 + k * w * 0.18, lz + 0.005, 0.008, 0.020, 0.010, 'mcr_trim_alum')


def _build_benchboard_bay(mb, ox, oy, oz, yaw, width, code, title, sys_kind, unit_num, bay_idx, rng):
    """Build ONE full-profile authentic CE/SONGS nuclear main control board bay!

    Local bay coordinates:
      +X : forward toward the operator
      +Y : right along the bay width (-hw .. +hw)
      +Z : vertical from MCR floor (0 .. 2.54 m)
    """
    hw = width * 0.50

    # --- 1) Solid structural cabinet body (recessed kickplate, knee cabinet, back housing)
    # Recessed dark steel toe-kick (z = 0.00 .. 0.14)
    _box_local(mb, ox, oy, oz, yaw, -0.34, 0.0, 0.00, 0.72, width * 0.99, 0.14, 'mcr_bench_dark')
    # Lower front knee cabinet (z = 0.14 .. 0.84, protruding forward to x=+0.08)
    _box_local(mb, ox, oy, oz, yaw, -0.32, 0.0, 0.14, 0.84, width * 1.00, 0.70, 'mcr_panel_sage')
    # Front access door seams + chrome handle + ventilation grille
    _box_local(mb, ox, oy, oz, yaw, 0.105, -hw * 0.02, 0.18, 0.008, width * 0.88, 0.60, 'mcr_panel_sage')
    _box_local(mb, ox, oy, oz, yaw, 0.112, -hw * 0.32, 0.66, 0.014, 0.09, 0.016, 'mcr_trim_alum')
    _box_local(mb, ox, oy, oz, yaw, 0.112,  hw * 0.32, 0.66, 0.014, 0.09, 0.016, 'mcr_trim_alum')
    for g in range(4):
        _box_local(mb, ox, oy, oz, yaw, 0.110, 0.0, 0.24 + g * 0.032, 0.006, width * 0.56, 0.012, 'mcr_bench_dark')

    # Rear vertical enclosure cabinet (z = 0.84 .. 2.12, back at x = -0.74 .. x = -0.02)
    _box_local(mb, ox, oy, oz, yaw, -0.39, 0.0, 0.84, 0.70, width * 1.00, 1.28, 'mcr_panel_sage')
    # Dark vertical panel divider strips between bays
    for sg in (-1.0, 1.0):
        _box_local(mb, ox, oy, oz, yaw, -0.03, sg * (hw - 0.012), 0.14, 0.06, 0.022, 1.98, 'mcr_bench_dark')

    # --- 2) SLOPED OPERATOR BENCHBOARD DESK (x = +0.00 -> +0.58, z = 1.04 -> 0.86, 17 deg slope!)
    # Build true angled desk prism with custom quads so the slope is crisp & authentic!
    # Front lip at x=+0.58, z=0.84..0.88; back join at x=-0.02, z=1.06
    p_fl_b = (0.58, -hw, 0.82); p_fr_b = (0.58, hw, 0.82)
    p_fl_t = (0.58, -hw, 0.87); p_fr_t = (0.58, hw, 0.87)
    p_bl_t = (-0.02, -hw, 1.06); p_br_t = (-0.02, hw, 1.06)
    p_bl_b = (-0.02, -hw, 0.82); p_br_b = (-0.02, hw, 0.82)
    # Sloped top writing/control surface
    _quad_local(mb, ox, oy, oz, yaw, [p_bl_t, p_fl_t, p_fr_t, p_br_t], 'mcr_bench_charcoal')
    # Front beveled aluminum armrest lip
    _quad_local(mb, ox, oy, oz, yaw, [p_fl_b, p_fr_b, p_fr_t, p_fl_t], 'mcr_trim_alum')
    # Underside knee clearance panel
    _quad_local(mb, ox, oy, oz, yaw, [p_bl_b, p_br_b, p_fr_b, p_fl_b], 'mcr_bench_dark')
    # Left & right side cheeks of sloped bench
    _quad_local(mb, ox, oy, oz, yaw, [p_bl_b, p_fl_b, p_fl_t, p_bl_t], 'mcr_panel_sage')
    _quad_local(mb, ox, oy, oz, yaw, [p_fr_b, p_br_b, p_br_t, p_fr_t], 'mcr_panel_sage')

    # Helper to compute exact Z on the sloped bench at local lx in [0.02..0.54]
    def bench_z(lx):
        t = (lx - (-0.02)) / 0.60
        return 1.06 + (0.87 - 1.06) * t

    # --- 3) ANGLED OVERHEAD ANNUNCIATOR ALARM LIGHTBOX HOOD (z = 2.08 .. 2.54, canted 22 deg down!)
    # Top overhang reaches x=+0.28 at z=2.54; bottom meets panel at x=-0.02 at z=2.10
    ah_bl = (-0.02, -hw, 2.10); ah_br = (-0.02, hw, 2.10)
    ah_tl = (0.24,  -hw, 2.52); ah_tr = (0.24,  hw, 2.52)
    ah_back_tl = (-0.74, -hw, 2.52); ah_back_tr = (-0.74, hw, 2.52)
    ah_back_bl = (-0.74, -hw, 2.10); ah_back_br = (-0.74, hw, 2.10)
    # Dark bezel hood surround (top, back, sides)
    _quad_local(mb, ox, oy, oz, yaw, [ah_back_tl, ah_tl, ah_tr, ah_back_tr], 'mcr_bench_dark')
    _quad_local(mb, ox, oy, oz, yaw, [ah_back_br, ah_back_bl, ah_back_tl, ah_back_tr], 'mcr_panel_sage')
    _quad_local(mb, ox, oy, oz, yaw, [ah_back_bl, ah_bl, ah_tl, ah_back_tl], 'mcr_bench_dark')
    _quad_local(mb, ox, oy, oz, yaw, [ah_br, ah_back_br, ah_back_tr, ah_tr], 'mcr_bench_dark')
    # Cant face backing
    _quad_local(mb, ox, oy, oz, yaw, [ah_bl, ah_br, ah_tr, ah_tl], 'paint_black')

    # Real 3D grid of backlit annunciator alarm windows (4 rows x 7 cols = 28 tiles per bay!)
    rows, cols = 4, 7
    margin_y = 0.06
    usable_w = width - 2 * margin_y
    tile_w = usable_w / cols
    for r in range(rows):
        v0 = 0.10 + (r / rows) * 0.82
        v1 = 0.10 + ((r + 0.82) / rows) * 0.82
        # Interpolate along canted hood face + offset 1.2 cm proud of dark grid backing
        lx0 = -0.02 + 0.26 * v0 + 0.012
        lz0 =  2.10 + 0.42 * v0
        lx1 = -0.02 + 0.26 * v1 + 0.012
        lz1 =  2.10 + 0.42 * v1
        for c_i in range(cols):
            y0 = -hw + margin_y + c_i * tile_w + 0.008
            y1 = -hw + margin_y + (c_i + 1) * tile_w - 0.008
            # Realistic steady-state 100% power annunciator pattern (mostly off standby, a few lit status/caution!)
            roll = rng.random()
            if sys_kind == "reactor" and r == 3 and c_i in (2, 3):
                tmat = 'mcr_tile_white'
            elif roll < 0.035:
                tmat = 'mcr_tile_red'
            elif roll < 0.11:
                tmat = 'mcr_tile_amber'
            elif roll < 0.19:
                tmat = 'mcr_tile_white'
            elif roll < 0.24:
                tmat = 'mcr_tile_green'
            else:
                tmat = 'mcr_tile_off'
            _quad_local(mb, ox, oy, oz, yaw, [
                (lx0, y0, lz0), (lx0, y1, lz0), (lx1, y1, lz1), (lx1, y0, lz1)
            ], tmat)

    # --- 4) BAY NAMEPLATE HEADER BAR directly below annunciator hood (z = 1.98 .. 2.09)
    hx, hy, hz = _tf_pt(ox, oy, oz, yaw, -0.03, 0.0, 1.97)
    sign(mb, "U%d %s  %s" % (unit_num, code, title), hx, hy, hz, width * 0.92, 0.115,
         math.degrees(yaw), bg='paint_black', fg='paint_white', border='mcr_trim_alum', depth=0.02)

    # --- 5) POPULATE SLOPED BENCHBOARD CONTROLS & MIMIC FLOW LINES per Nuclear System!
    # Mimic piping header strip across benchboard
    mimic_mat = {
        "esfas":   'paint_red',
        "cvcs":    'paint_blue',
        "rcs":     'paint_red',
        "reactor": 'mcr_hazard_yellow',
        "pzr":     'paint_red',
        "sg":      'paint_blue',
        "turbine": 'mcr_trim_alum',
        "cond":    'paint_blue',
        "elec":    'mcr_hazard_yellow',
    }.get(sys_kind, 'mcr_trim_alum')
    _box_local(mb, ox, oy, oz, yaw, 0.16, 0.0, bench_z(0.16), 0.014, width * 0.86, 0.006, mimic_mat)

    # Row of pistol-grip rotary control switches (back & front rows on sloped bench)
    if sys_kind == "reactor":
        # Twin GUARDED RED REACTOR TRIP pushbuttons on left & right of center!
        _guarded_trip_button(mb, ox, oy, oz, yaw, 0.36, -0.34, bench_z(0.36))
        _guarded_trip_button(mb, ox, oy, oz, yaw, 0.36,  0.34, bench_z(0.36))
        # Center CEA Rod Withdrawal / Insertion rotary pistol-grip + Mode selector
        _pistol_switch(mb, ox, oy, oz, yaw, 0.34, 0.0, bench_z(0.34), 'mcr_led_amber', 'mcr_led_green', 0.0)
        # Rod Group Select backlit pushbuttons (7 CEA groups!)
        for k in range(7):
            py = -0.36 + k * 0.12
            _pushbutton(mb, ox, oy, oz, yaw, 0.10, py, bench_z(0.10), 'mcr_led_green' if k < 5 else 'mcr_led_amber')
        # Back row secondary controls
        for k in range(4):
            py = -0.36 + k * 0.24
            _pistol_switch(mb, ox, oy, oz, yaw, 0.22, py, bench_z(0.22), 'mcr_led_red', 'mcr_led_green', -30.0 if k % 2 else 30.0)
    elif sys_kind == "turbine":
        # Guarded TURBINE TRIP button + Main Generator breaker + Governor controls
        _guarded_trip_button(mb, ox, oy, oz, yaw, 0.36, -0.36, bench_z(0.36))
        for k in range(4):
            py = -0.14 + k * 0.18
            _pistol_switch(mb, ox, oy, oz, yaw, 0.34, py, bench_z(0.34), 'mcr_led_red', 'mcr_led_green', 25.0)
        for k in range(5):
            py = -0.38 + k * 0.19
            _pistol_switch(mb, ox, oy, oz, yaw, 0.14, py, bench_z(0.14), 'mcr_led_red', 'mcr_led_green', -25.0)
    elif sys_kind == "esfas":
        # Twin guarded SIAS / CSAS / MSIS ESFAS actuation switches!
        for k in range(3):
            py = -0.34 + k * 0.34
            _guarded_trip_button(mb, ox, oy, oz, yaw, 0.36, py, bench_z(0.36))
        for k in range(5):
            py = -0.38 + k * 0.19
            _pistol_switch(mb, ox, oy, oz, yaw, 0.14, py, bench_z(0.14), 'mcr_led_green', 'mcr_led_red', -30.0)
    else:
        # 2 crisp rows of pistol-grip pump/valve/breaker switches + backlit status buttons!
        for k in range(5):
            py = -0.40 + k * 0.20
            l1 = 'mcr_led_red' if rng.random() < 0.72 else 'mcr_led_green'
            l2 = 'mcr_led_green' if l1 == 'mcr_led_red' else 'mcr_led_red'
            _pistol_switch(mb, ox, oy, oz, yaw, 0.35, py, bench_z(0.35), l1, l2, 30.0 if l1 == 'mcr_led_red' else -30.0)
        for k in range(4):
            py = -0.33 + k * 0.22
            _pistol_switch(mb, ox, oy, oz, yaw, 0.14, py, bench_z(0.14), 'mcr_led_red', 'mcr_led_green', 20.0)
        for k in range(6):
            py = -0.38 + k * 0.15
            _pushbutton(mb, ox, oy, oz, yaw, 0.48, py, bench_z(0.48), 'mcr_led_green' if k % 2 == 0 else 'mcr_led_amber')

    # --- 6) POPULATE VERTICAL INSTRUMENT PANEL (z = 1.08 .. 1.94, face at x = -0.04)
    fx = -0.04
    if sys_kind == "reactor":
        # Center Core Protection Calculator (CPC) CRT + CEA Rod Position Indicator vertical bars + Power Range Chart!
        _crt_monitor(mb, ox, oy, oz, yaw, fx, -0.26, 1.56, 0.38, 0.28, 'mcr_crt_green')
        _strip_chart_recorder(mb, ox, oy, oz, yaw, fx, 0.26, 1.56, 0.30, 0.26)
        # 7 vertical CEA Rod Bank Position edgewise bar meters across lower vertical face!
        for k in range(7):
            py = -0.42 + k * 0.14
            lvl = 0.88 if k < 4 else (0.72 if k == 4 else 0.95)
            _edgewise_meter(mb, ox, oy, oz, yaw, fx, py, 1.15, 0.30, 0.055, lvl, True)
    elif sys_kind in ("rcs", "pzr", "sg"):
        # High-density analog edgewise level/temp/pressure meters + strip-chart recorder + SPDS CRT!
        for k in range(6):
            py = -0.42 + k * 0.168
            _edgewise_meter(mb, ox, oy, oz, yaw, fx, py, 1.58, 0.26, 0.062, rng.uniform(0.45, 0.72), True)
        _strip_chart_recorder(mb, ox, oy, oz, yaw, fx, -0.26, 1.16, 0.30, 0.25)
        _crt_monitor(mb, ox, oy, oz, yaw, fx, 0.24, 1.16, 0.34, 0.25, 'mcr_crt_cyan')
    elif sys_kind in ("turbine", "elec"):
        # Row of classic round analog dials (MWe, MVAR, kV, Hz, Syncroscope, Turbine RPM!) + edgewise meters
        for k in range(4):
            py = -0.38 + k * 0.25
            _round_dial(mb, ox, oy, oz, yaw, fx, py, 1.72, 0.075, rng.uniform(-0.8, 0.8))
        for k in range(4):
            py = -0.38 + k * 0.25
            _round_dial(mb, ox, oy, oz, yaw, fx, py, 1.46, 0.068, rng.uniform(-0.8, 0.8))
        _crt_monitor(mb, ox, oy, oz, yaw, fx, -0.22, 1.12, 0.34, 0.22, 'mcr_crt_green')
        _strip_chart_recorder(mb, ox, oy, oz, yaw, fx, 0.26, 1.12, 0.26, 0.22)
    else:
        # Mix of edgewise meters, round pressure dials, and status light matrix
        for k in range(5):
            py = -0.40 + k * 0.20
            _edgewise_meter(mb, ox, oy, oz, yaw, fx, py, 1.56, 0.28, 0.060, rng.uniform(0.35, 0.75), True)
        for k in range(3):
            py = -0.32 + k * 0.32
            _round_dial(mb, ox, oy, oz, yaw, fx, py, 1.30, 0.072, rng.uniform(-0.7, 0.7))
        # Illuminated status indicator matrix along lower panel
        for k in range(8):
            py = -0.42 + k * 0.12
            _box_local(mb, ox, oy, oz, yaw, fx + 0.015, py, 1.12, 0.022, 0.055, 0.035,
                       'mcr_led_green' if k % 3 != 0 else 'mcr_led_amber')


def _office_chair(mb, x, y, z, yaw=0.0):
    """Ergonomic 5-caster rolling nuclear operator swivel chair."""
    # Center pneumatic column
    cyl(mb, x, y, z + 0.06, 0.032, 0.38, 8, 'paint_black')
    # 5-star caster base
    for k in range(5):
        a = yaw + k * (2.0 * math.pi / 5.0)
        ex, ey = x + math.cos(a) * 0.30, y + math.sin(a) * 0.30
        box(mb, (x + ex) * 0.5, (y + ey) * 0.5, z + 0.05, 0.30, 0.04, 0.03, 'paint_black', rot=a)
        cyl(mb, ex, ey, z, 0.025, 0.05, 6, 'rubber')
    # Seat cushion
    box(mb, x, y, z + 0.44, 0.48, 0.48, 0.08, 'mcr_chair_fabric', rot=yaw)
    # Armrests
    c, s = math.cos(yaw), math.sin(yaw)
    for sg in (-1.0, 1.0):
        ax, ay = x - sg * s * 0.25, y + sg * c * 0.25
        box(mb, ax, ay, z + 0.52, 0.04, 0.04, 0.16, 'paint_black', rot=yaw)
        box(mb, ax, ay, z + 0.67, 0.30, 0.06, 0.03, 'rubber', rot=yaw)
    # Contoured backrest (behind seat in -local X)
    bx, by = x - c * 0.23, y - s * 0.23
    box(mb, bx, by, z + 0.50, 0.07, 0.44, 0.54, 'mcr_chair_fabric', rot=yaw)


def _ro_workstation(mb, x, y, z, yaw, label):
    """Reactor Operator island console desk with dual SPDS monitors, keyboards, EOP binders & red ENS phone."""
    c, s = math.cos(yaw), math.sin(yaw)
    P = lambda lx, ly: (x + lx * c - ly * s, y + lx * s + ly * c)

    # Walnut/steel desk body (1.05 m deep x 2.60 m wide x 0.76 m high)
    box(mb, x, y, z + 0.71, 1.06, 2.64, 0.05, 'mcr_desk_walnut', rot=yaw)
    # Left & right drawer pedestals
    for sg in (-1.0, 1.0):
        px, py = P(0.0, sg * 1.02)
        box(mb, px, py, z, 0.96, 0.52, 0.71, 'mcr_bench_dark', rot=yaw)
        for d in range(3):
            hx, hy = P(-0.49, sg * 1.02)
            box(mb, hx, hy, z + 0.16 + d * 0.20, 0.02, 0.18, 0.02, 'mcr_trim_alum', rot=yaw)
    # Modesty panel facing the boards
    mx, my = P(0.46, 0.0)
    box(mb, mx, my, z + 0.08, 0.04, 2.50, 0.63, 'mcr_panel_sage', rot=yaw)

    # Dual widescreen SPDS telemetry monitors (angled toward operator sitting on -X side!)
    for sg, mmat in ((-0.50, 'mcr_crt_cyan'), (0.50, 'mcr_crt_green')):
        sx, sy = P(0.20, sg)
        box(mb, sx, sy, z + 0.76, 0.14, 0.18, 0.03, 'paint_black', rot=yaw)
        box(mb, sx, sy, z + 0.79, 0.05, 0.06, 0.14, 'paint_black', rot=yaw)
        box(mb, sx, sy, z + 0.88, 0.04, 0.62, 0.36, 'paint_black', rot=yaw)
        fx, fy = P(0.175, sg)
        box(mb, fx, fy, z + 0.90, 0.01, 0.57, 0.31, mmat, rot=yaw)
        # Keyboard + mouse
        kx, ky = P(-0.14, sg)
        box(mb, kx, ky, z + 0.76, 0.16, 0.44, 0.02, 'mcr_bench_dark', rot=yaw)

    # Red NRC Emergency Notification System (ENS) phone on center of desk!
    rx, ry = P(0.12, 0.0)
    box(mb, rx, ry, z + 0.76, 0.18, 0.18, 0.07, 'paint_red', rot=yaw)
    box(mb, rx, ry, z + 0.83, 0.06, 0.22, 0.04, 'paint_red', rot=yaw)

    # EOP / Technical Specification red & blue binders standing at desk edge
    for k, bm in enumerate(('paint_red', 'paint_red', 'paint_blue', 'paint_yellow')):
        bx, by = P(0.22, 1.04 + k * 0.065)
        box(mb, bx, by, z + 0.76, 0.24, 0.05, 0.31, bm, rot=yaw)

    # Coffee mug
    cx_, cy_ = P(-0.22, -0.98)
    cyl(mb, cx_, cy_, z + 0.76, 0.042, 0.10, 10, 'paint_white')

    # Front desk plaque
    px, py = P(0.50, 0.0)
    sign(mb, label, px, py, z + 0.50, 1.5, 0.16, math.degrees(yaw), bg='paint_black', fg='paint_white', depth=0.02)

    # Two rolling operator chairs tucked neatly on the operator (-X) side
    for sg in (-0.52, 0.52):
        chx, chy = P(-0.78, sg)
        _office_chair(mb, chx, chy, z, yaw)


def _safeguards_rack(mb, x, y, z, yaw, count, unit_label):
    """Row of full-height vertical RPS / ESFAS / Plant Protection System steel instrumentation cabinets."""
    c, s = math.cos(yaw), math.sin(yaw)
    # Row extends along local +Y (right)
    step = 0.92
    start_y = -0.5 * (count - 1) * step
    for i in range(count):
        ly = start_y + i * step
        wx = x - ly * s
        wy = y + ly * c
        # Cabinet chassis (0.82 m deep x 0.88 m wide x 2.30 m tall)
        box(mb, wx, wy, z, 0.82, 0.88, 2.30, 'steel_paint_blue', rot=yaw)
        # Front bezel trim + recessed status panel
        fx = wx + 0.42 * c
        fy = wy + 0.42 * s
        box(mb, fx, fy, z + 0.12, 0.02, 0.78, 2.06, 'mcr_bench_dark', rot=yaw)
        # Upper telemetry CRT or meter rack
        if i % 2 == 0:
            box(mb, wx + 0.435 * c, wy + 0.435 * s, z + 1.52, 0.015, 0.56, 0.36, 'mcr_crt_green', rot=yaw)
        else:
            for m in range(4):
                oy_m = -0.26 + m * 0.17
                mx = wx + 0.435 * c - oy_m * s
                my = wy + 0.435 * s + oy_m * c
                box(mb, mx, my, z + 1.56, 0.018, 0.09, 0.28, 'mcr_dial_face', rot=yaw)
        # Row of status LEDs
        for q in range(6):
            oy_q = -0.28 + q * 0.11
            qx = wx + 0.438 * c - oy_q * s
            qy = wy + 0.438 * s + oy_q * c
            lm = 'mcr_led_green' if (i + q) % 4 != 0 else ('mcr_led_amber' if q % 2 == 0 else 'mcr_led_red')
            box(mb, qx, qy, z + 1.24, 0.016, 0.032, 0.032, lm, rot=yaw)
        # Lower ventilation louvers
        for g in range(5):
            box(mb, wx + 0.432 * c, wy + 0.432 * s, z + 0.26 + g * 0.08, 0.012, 0.62, 0.03, 'paint_black', rot=yaw)

    # Overhead rack header banner
    sign(mb, unit_label, x + 0.44 * c, y + 0.44 * s, z + 2.34, min(6.2, count * step * 0.85), 0.28,
         math.degrees(yaw), bg='steel_paint_blue', fg='paint_white', border='mcr_trim_alum', depth=0.04)


def build_mcr(mb, cx=-35.0, cy=0.0, z0=10.0, rng=None):
    """Build the complete Level 2 Main Control Room inside the Control Building.

    Returns a layout dictionary (`mcr_layout`) with exact bay world coordinates & orientations
    so Milestone 2 C++ interactive panel/sim systems can bind cleanly to every bay.
    """
    if rng is None:
        rng = __import__('random').Random(2026)

    sx, sy = 56.0, 36.0
    x0, x1 = cx - sx / 2.0, cx + sx / 2.0   # -63.0 .. -7.0
    y0, y1 = cy - sy / 2.0, cy + sy / 2.0   # -18.0 .. +18.0
    zc = z0 + 11.0                          #  21.0 m (Level 2 floor)
    ceil_h = 4.15                           #  25.15 m ceiling

    crx0, crx1 = x0 + 16.0, x1 - 1.0        # -47.0 .. -8.0 (39.0 m)
    cry0, cry1 = y0 + 1.0,  y1 - 1.0        # -17.0 .. +17.0 (34.0 m)
    cym = (cry0 + cry1) * 0.5               # 0.0

    layout = dict(
        floor_z=zc,
        bounds=[crx0, cry0, crx1, cry1],
        spawn_control=dict(x=-44.8, y=0.0, z=zc + 1.1, yaw_blender=0.0),
        bays=[],
    )

    # ================================================================ 1) FLOOR, WALLS, SECURITY VESTIBULE
    # Low-static slate control room carpet
    box2(mb, crx0, cry0, crx1, cry1, zc, zc + 0.04, 'mcr_carpet_slate')
    # Raised technical computer-floor walkway tiles behind the rear safeguards racks
    box2(mb, crx0 + 0.1, cry0 + 0.1, crx1 - 0.1, cry0 + 1.8, zc + 0.04, zc + 0.055, 'tile_floor')
    box2(mb, crx0 + 0.1, cry1 - 1.8, crx1 - 0.1, cry1 - 0.1, zc + 0.04, zc + 0.055, 'tile_floor')

    # West Security Entry Partition Wall at x = crx0 (-47.0) with open double-leaf security doors!
    # Left solid wall (-17 .. -4.2) & Right solid wall (+4.2 .. +17)
    box2(mb, crx0 - 0.16, cry0, crx0 + 0.16, -4.2, zc, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, crx0 - 0.16,  4.2, crx0 + 0.16, cry1, zc, zc + ceil_h, 'mcr_wall_acoustic')
    # Glass viewing sidelights flanking the security doorway (-4.2..-1.65 and +1.65..+4.2)
    for sg in (-1.0, 1.0):
        ya = min(sg * 4.2, sg * 1.65)
        yb = max(sg * 4.2, sg * 1.65)
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc, zc + 1.05, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc + 2.50, zc + ceil_h, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.04, ya + 0.06, crx0 + 0.04, yb - 0.06, zc + 1.05, zc + 2.50, 'glass')
        # Aluminum mullions
        for ym in (ya, (ya + yb) * 0.5, yb):
            box(mb, crx0, ym, zc + 1.05, 0.14, 0.08, 1.45, 'mcr_trim_alum')
    # Header above wide security doorway (-1.65 .. +1.65, z = 2.50 .. 4.15)
    box2(mb, crx0 - 0.16, -1.65, crx0 + 0.16, 1.65, zc + 2.50, zc + ceil_h, 'mcr_wall_acoustic')
    # Dark steel door jambs + propped-open double security leaves (walkable!)
    box(mb, crx0, -1.65, zc, 0.36, 0.10, 2.50, 'mcr_bench_dark')
    box(mb, crx0,  1.65, zc, 0.36, 0.10, 2.50, 'mcr_bench_dark')
    box(mb, crx0,  0.00, zc + 2.48, 0.36, 3.40, 0.10, 'mcr_bench_dark')
    # Doors swung 78 deg open into the MCR so the player walks straight through!
    box(mb, crx0 + 0.65, -1.48, zc + 0.02, 1.30, 0.07, 2.42, 'steel_dark', rot=math.radians(12.0))
    box(mb, crx0 + 0.65,  1.48, zc + 0.02, 1.30, 0.07, 2.42, 'steel_dark', rot=math.radians(-12.0))
    # Badge reader keypad + glowing green ACCESS GRANTED LED on both sides of doorway!
    for dx_r in (-0.20, 0.20):
        box(mb, crx0 + dx_r, -1.88, zc + 1.18, 0.06, 0.12, 0.20, 'paint_black')
        box(mb, crx0 + dx_r + (0.035 if dx_r > 0 else -0.035), -1.88, zc + 1.32, 0.015, 0.04, 0.025, 'mcr_led_green')

    # Entry overhead plaques (facing both stairwell AND inside MCR)
    sign(mb, "MAIN CONTROL ROOM", crx0 - 0.17, 0.0, zc + 3.20, 8.2, 0.56, 180.0, bg='paint_black', fg='paint_white', border='mcr_hazard_yellow')
    sign(mb, "SONGS UNITS 2 & 3  —  AUTHORIZED PERSONNEL ONLY", crx0 - 0.17, 0.0, zc + 2.70, 8.2, 0.34, 180.0, bg='paint_black', fg='mcr_hazard_yellow')
    sign(mb, "MAIN CONTROL ROOM  —  UNITS 2 & 3", crx0 + 0.17, 0.0, zc + 3.20, 8.6, 0.50, 0.0, bg='paint_black', fg='paint_white', border='mcr_trim_alum')

    # Interior perimeter acoustic wall panels + rubber baseboard + aluminum chair-rail trim
    for (ax, ay, bx, by, base_off_x, base_off_y) in (
        (crx0, cry0, crx1, cry0, 0.0,  0.04),
        (crx0, cry1, crx1, cry1, 0.0, -0.04),
        (crx1, cry0, crx1, cry1, -0.04, 0.0),
    ):
        box2(mb, min(ax, bx) - 0.04, min(ay, by) - 0.04, max(ax, bx) + 0.04, max(ay, by) + 0.04, zc, zc + ceil_h, 'mcr_wall_acoustic')
        box2(mb, min(ax, bx) + base_off_x - 0.03, min(ay, by) + base_off_y - 0.03,
             max(ax, bx) + base_off_x + 0.03, max(ay, by) + base_off_y + 0.03, zc + 0.04, zc + 0.18, 'mcr_bench_dark')
        box2(mb, min(ax, bx) + base_off_x - 0.02, min(ay, by) + base_off_y - 0.02,
             max(ax, bx) + base_off_x + 0.02, max(ay, by) + base_off_y + 0.02, zc + 1.05, zc + 1.11, 'mcr_trim_alum')

    # ================================================================ 2) DROPPED 3D ACOUSTIC GRID CEILING & TROFFERS
    # Clean ceiling slab
    box2(mb, crx0, cry0, crx1, cry1, zc + ceil_h, zc + ceil_h + 0.12, 'mcr_ceil_tile', bottom=True)
    # Recessed 3D aluminum T-bar ceiling grid (2.4 m main runners & cross tees)
    gx = crx0 + 1.2
    while gx < crx1 - 0.4:
        box(mb, gx, cym, zc + ceil_h - 0.04, 0.045, cry1 - cry0 - 0.2, 0.045, 'mcr_trim_alum')
        gx += 2.4
    gy = cry0 + 1.2
    while gy < cry1 - 0.4:
        box(mb, (crx0 + crx1) * 0.5, gy, zc + ceil_h - 0.04, crx1 - crx0 - 0.2, 0.045, 0.045, 'mcr_trim_alum')
        gy += 2.4

    # Recessed luminous fluorescent/LED troffer light panels + calibrated non-glare interior lights!
    for ix in range(7):
        lx = crx0 + 3.0 + ix * 5.4
        for iy in range(5):
            ly = cry0 + 3.4 + iy * 6.8
            box(mb, lx, ly, zc + ceil_h - 0.06, 1.80, 0.65, 0.05, 'mcr_bench_dark')
            box(mb, lx, ly, zc + ceil_h - 0.075, 1.66, 0.52, 0.02, 'lamp')
            if ix % 2 == 0 and iy % 2 == 0:
                light(lx, ly, zc + ceil_h - 0.45, 1650.0, 1300.0, (1.0, 0.96, 0.90))

    # ================================================================ 3) TWO AUTHENTIC CE 9-BAY HORSESHOE BENCHBOARDS
    # Unit 2 (-Y, north) and Unit 3 (+Y, south) — concave operating faces open WEST toward the entrance!
    for unit_num, cy_u in ((2, -8.8), (3, +8.8)):
        ux = -35.8
        R = 5.40
        n_bays = len(BAYS)
        # Curve from -92 deg to +92 deg (apex at +X east, open mouth facing -X west!)
        a0, a1 = -92.0, 92.0
        step_deg = (a1 - a0) / n_bays
        chord = 2.0 * R * math.sin(math.radians(step_deg * 0.5)) * 1.03

        # Yellow "AT-THE-CONTROLS" floor safety boundary line ringing the horseshoe!
        for seg in range(18):
            sa = math.radians(a0 - 8.0 + (seg + 0.5) * (a1 - a0 + 16.0) / 18.0)
            bx = ux + (R - 1.55) * math.cos(sa)
            by = cy_u + (R - 1.55) * math.sin(sa)
            box(mb, bx, by, zc + 0.042, 0.10, 0.72, 0.008, 'mcr_hazard_yellow', rot=sa)
        # Straight closing yellow line across the west mouth of the operating zone
        box2(mb, ux - 0.9, cy_u - 3.9, ux - 0.8, cy_u + 3.9, zc + 0.042, zc + 0.050, 'mcr_hazard_yellow')

        # Overhead unit identification header suspended cleanly above each horseshoe
        sign(mb, "UNIT %d  —  MAIN CONTROL BOARD" % unit_num, ux + 1.2, cy_u, zc + 3.35, 6.2, 0.48, 180.0,
             bg='mcr_panel_sage', fg='paint_white', border='mcr_hazard_yellow', depth=0.06)

        for bi, (code, title, sys_kind) in enumerate(BAYS):
            ang_deg = a0 + (bi + 0.5) * step_deg
            ang = math.radians(ang_deg)
            bx = ux + R * math.cos(ang)
            by = cy_u + R * math.sin(ang)
            # Inward normal facing operator at (ux, cy_u)
            yaw = ang + math.pi
            _build_benchboard_bay(mb, bx, by, zc + 0.04, yaw, chord, code, title, sys_kind, unit_num, bi, rng)
            layout['bays'].append(dict(
                unit=unit_num, bay_index=bi, code=code, title=title, system=sys_kind,
                x=round(bx, 3), y=round(by, 3), z=round(zc + 0.04, 3),
                yaw_blender_deg=round(math.degrees(yaw), 2),
                ue_x=round(bx * 100.0, 1), ue_y=round(-by * 100.0, 1), ue_z=round((zc + 0.04) * 100.0, 1),
                ue_yaw=round(-math.degrees(yaw), 2),
            ))

        # Clean finished steel end-cap pillars at both ends of the horseshoe
        for end_a in (a0, a1):
            ea = math.radians(end_a)
            ex = ux + R * math.cos(ea)
            ey = cy_u + R * math.sin(ea)
            _box_local(mb, ex, ey, zc + 0.04, ea + math.pi, -0.15, 0.0, 0.0, 1.18, 0.14, 2.52, 'mcr_bench_dark')

        # Reactor Operator (RO) Command Desk inside the horseshoe mouth, facing EAST (+X) into the boards!
        _ro_workstation(mb, ux - 2.6, cy_u, zc + 0.04, 0.0, "UNIT %d REACTOR OPERATOR" % unit_num)

        # Focused soft overhead task light right over the operator bay
        light(ux + 1.2, cy_u, zc + 3.45, 1900.0, 1100.0, (1.0, 0.98, 0.93))

    # ================================================================ 4) REAR SAFEGUARDS / RPS / ESFAS RACKS
    # Unit 2 RPS/ESFAS/CPC row along north wall (y = -16.1, facing +Y south into room)
    _safeguards_rack(mb, -33.5, cry0 + 0.95, zc + 0.055, math.radians(90.0), 12, "UNIT 2  —  RPS / ESFAS / CORE PROTECTION")
    # Unit 3 RPS/ESFAS/CPC row along south wall (y = +16.1, facing -Y north into room)
    _safeguards_rack(mb, -33.5, cry1 - 0.95, zc + 0.055, math.radians(-90.0), 12, "UNIT 3  —  RPS / ESFAS / CORE PROTECTION")

    # STA (Shift Technical Advisor) & Work Control Desks behind each horseshoe (east of curve, x=-25.5)
    for unit_num, cy_u in ((2, -10.5), (3, +10.5)):
        _ro_workstation(mb, -24.5, cy_u, zc + 0.04, math.pi, "UNIT %d STA / WORK CONTROL" % unit_num)

    # ================================================================ 5) SHIFT SUPERVISOR GLASS COMMAND OFFICE
    # Centered on x = -23.5 .. -16.5, y = -3.8 .. +3.8 — looking straight west into BOTH horseshoes!
    sx0, sx1, sy0, sy1 = -23.5, -16.5, -3.8, +3.8
    # Slightly raised command carpet floor (10 cm platform)
    box2(mb, sx0, sy0, sx1, sy1, zc + 0.04, zc + 0.12, 'carpet')
    # Aluminum-framed glass observation walls with 1.6 m wide open west doorway (-0.8 .. +0.8)!
    for (wa, wb, is_x, gap) in (
        ((sx0, sy0), (sx0, sy1), False, (-0.85, 0.85)),  # West front wall with central open door
        ((sx1, sy0), (sx1, sy1), False, None),           # East wall
        ((sx0, sy0), (sx1, sy0), True,  None),           # North wall
        ((sx0, sy1), (sx1, sy1), True,  None),           # South wall
    ):
        segs = []
        if gap is not None:
            segs.append((wa[1], gap[0]))
            segs.append((gap[1], wb[1]))
            # Door header
            box2(mb, sx0 - 0.06, gap[0], sx0 + 0.06, gap[1], zc + 2.35, zc + 3.10, 'mcr_trim_alum')
        elif is_x:
            segs.append((wa[0], wb[0]))
        else:
            segs.append((wa[1], wb[1]))
        for (p0, p1) in segs:
            if is_x:
                box2(mb, p0, wa[1] - 0.06, p1, wa[1] + 0.06, zc + 0.12, zc + 1.05, 'mcr_panel_sage')
                box2(mb, p0, wa[1] - 0.03, p1, wa[1] + 0.03, zc + 1.05, zc + 3.05, 'glass')
                box2(mb, p0, wa[1] - 0.06, p1, wa[1] + 0.06, zc + 3.02, zc + 3.12, 'mcr_trim_alum')
            else:
                box2(mb, wa[0] - 0.06, p0, wa[0] + 0.06, p1, zc + 0.12, zc + 1.05, 'mcr_panel_sage')
                box2(mb, wa[0] - 0.03, p0, wa[0] + 0.03, p1, zc + 1.05, zc + 3.05, 'glass')
                box2(mb, wa[0] - 0.06, p0, wa[0] + 0.06, p1, zc + 3.02, zc + 3.12, 'mcr_trim_alum')
    # Corner aluminum posts
    for px_c in (sx0, sx1):
        for py_c in (sy0, sy1):
            box(mb, px_c, py_c, zc + 0.12, 0.14, 0.14, 3.02, 'mcr_trim_alum')

    sign(mb, "SHIFT SUPERVISOR  —  SRO COMMAND", sx0 - 0.08, 0.0, zc + 2.55, 5.2, 0.36, 180.0,
         bg='paint_black', fg='paint_white', border='mcr_hazard_yellow', depth=0.04)
    # Executive SRO desk inside facing WEST toward both units!
    _ro_workstation(mb, -19.2, 0.0, zc + 0.12, math.pi, "SHIFT SUPERVISOR (SRO)")
    # Status whiteboard on east glass/wall inside SRO office
    box(mb, sx1 - 0.18, 0.0, zc + 1.25, 0.04, 3.4, 1.35, 'mcr_dial_face')
    box(mb, sx1 - 0.16, 0.0, zc + 1.22, 0.06, 3.5, 0.05, 'mcr_trim_alum')
    light(-19.8, 0.0, zc + 3.45, 1600.0, 950.0, (1.0, 0.97, 0.92))

    # ================================================================ 6) EAST WALL: LARGE PLANT OVERVIEW MIMIC DISPLAY
    # Giant wall-mounted Units 2 & 3 Plant Status Overview Wall at x = crx1 - 0.25 (-8.25)
    ox_w = crx1 - 0.28
    box(mb, ox_w + 0.12, 0.0, zc + 0.95, 0.24, 15.2, 2.85, 'mcr_bench_dark')
    # 3 giant seamless live-telemetry overview screens (Unit 2 | Shared Grid/Switchyard | Unit 3)
    for k, (sy_c, smat, stitle) in enumerate((
        (-4.8, 'mcr_crt_cyan',  "UNIT 2  —  1120 MWe  |  RCS 2235 PSIG"),
        ( 0.0, 'mcr_crt_green', "230KV SWITCHYARD  |  GRID 60.00 HZ"),
        ( 4.8, 'mcr_crt_cyan',  "UNIT 3  —  1120 MWe  |  RCS 2235 PSIG"),
    )):
        box(mb, ox_w - 0.02, sy_c, zc + 1.15, 0.04, 4.45, 2.15, smat)
        sign(mb, stitle, ox_w - 0.05, sy_c, zc + 3.38, 4.35, 0.28, 180.0, bg='paint_black', fg='paint_white', depth=0.03)
    sign(mb, "SONGS UNITS 2 & 3  —  PLANT OVERVIEW", ox_w - 0.08, 0.0, zc + 3.74, 9.5, 0.36, 180.0,
         bg='mcr_bench_dark', fg='mcr_hazard_yellow', depth=0.04)

    # Large wall-mounted Digital UTC / Plant Clocks on north & south walls
    for sy_clk, yaw_clk in ((cry0 + 0.16, 90.0), (cry1 - 0.16, -90.0)):
        sign(mb, "UTC  12:00:00", -20.0, sy_clk, zc + 3.15, 2.8, 0.56, yaw_clk,
             bg='paint_black', fg='mcr_led_red', border='mcr_trim_alum', depth=0.08)

    # ================================================================ 7) CREW KITCHENETTE (NE) & EOP / SCBA LIBRARY (SE)
    # NE Crew Kitchenette (x = -14.0 .. -8.4, y = -16.2 .. -12.0)
    box(mb, -11.2, -16.1, zc + 0.04, 4.8, 0.78, 0.90, 'mcr_panel_sage')
    box(mb, -11.2, -16.1, zc + 0.94, 4.85, 0.82, 0.05, 'mcr_trim_alum')
    # Coffee maker, microwave & mini-fridge
    box(mb, -12.6, -16.1, zc + 0.99, 0.36, 0.36, 0.42, 'paint_black')
    box(mb, -11.4, -16.1, zc + 0.99, 0.62, 0.42, 0.36, 'mcr_trim_alum')
    box(mb,  -8.9, -16.0, zc + 0.04, 0.85, 0.85, 1.75, 'paint_white')
    # Small crew break table + 2 chairs
    cyl(mb, -11.2, -13.5, zc + 0.04, 0.08, 0.72, 10, 'mcr_bench_dark')
    cyl(mb, -11.2, -13.5, zc + 0.76, 0.72, 0.05, 18, 'mcr_desk_walnut')
    _office_chair(mb, -12.2, -13.5, zc + 0.04, 0.0)
    _office_chair(mb, -10.2, -13.5, zc + 0.04, math.pi)
    sign(mb, "CREW KITCHENETTE", -11.2, -16.85, zc + 2.20, 3.4, 0.30, 90.0, bg='paint_black', fg='paint_white', depth=0.04)

    # SE Emergency Procedures (EOP / AOP) Bookshelves + SCBA Breathing-Air Lockers!
    for k in range(3):
        bx_s = -13.5 + k * 1.9
        box(mb, bx_s, 16.2, zc + 0.04, 1.65, 0.46, 2.15, 'mcr_bench_dark')
        for sh in range(4):
            # Colored EOP/AOP procedure binders lined up on shelves
            for b_i in range(10):
                bmat_s = ('paint_red', 'paint_blue', 'paint_yellow', 'paint_white')[(sh + b_i) % 4]
                box(mb, bx_s - 0.68 + b_i * 0.15, 16.12, zc + 0.28 + sh * 0.46, 0.10, 0.30, 0.34, bmat_s)
    # Yellow SCBA Emergency Breathing-Air Cabinets & Red Fire Extinguishers
    for k in range(2):
        box(mb, -8.8, 12.6 + k * 1.3, zc + 0.04, 0.58, 0.96, 1.95, 'mcr_hazard_yellow')
    for fy in (-1.8, 1.8):
        cyl(mb, crx0 + 0.32, fy * 2.5, zc + 0.95, 0.09, 0.55, 10, 'paint_red')
    sign(mb, "EOP / TECHNICAL SPECS & SCBA", -11.6, 16.85, zc + 2.35, 5.2, 0.30, -90.0, bg='paint_black', fg='mcr_hazard_yellow', depth=0.04)

    return layout
