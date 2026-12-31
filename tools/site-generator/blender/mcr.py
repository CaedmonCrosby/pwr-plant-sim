"""Level 2 Main Control Room (`PlantMCR`).

Shared two-unit pressurized-water-reactor control room, laid out like a real
main control room:
  - Unit 2 (south) and Unit 3 (north) each have an open horseshoe benchboard.
    The long run faces the outer wall. West and east returns wrap the ends.
    The mouth opens onto the center aisle, so the board faces, desks, and
    operators are visible from the aisle and the entrance.
  - Each benchboard has a sloped bench of pistol-grip switches and mimic lines,
    a vertical face of gauges, recorders, and controllers, and annunciator
    tiles across the top.
  - Back panels stand on the walls behind the benchboards: mimics, gauges,
    recorders, and alarm tiles, visible above the boards.
  - Operators sit at desks inside each horseshoe, facing the boards.
  - The shift supervisor desk sits in the center aisle and can see both units.
  - The east wall carries the plant overview mimic.
Controls are visual only. Nothing on these boards is interactive.
"""
import math
import random
from lib import *
from kit import light


# Benchboard section, local frame: +X faces the operator, origin on the floor.
_BACK = -0.62
_NOSE = 0.78
_SLOPE_X0 = 0.12
_BENCH_Z0 = 0.86
_BENCH_Z1 = 1.10


def _slope_z(x):
    """Height of the sloped bench surface at local X."""
    t = (_NOSE - x) / (_NOSE - _SLOPE_X0)
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    return _BENCH_Z0 + t * (_BENCH_Z1 - _BENCH_Z0)


def _disc_x(mb, x, y, z, r, mat, seg=12):
    """Disc in the YZ plane, facing local +X."""
    pts = []
    for i in range(seg):
        a = 2.0 * math.pi * i / seg
        pts.append((x, y + r * math.cos(a), z + r * math.sin(a)))
    mb.face(pts, mat)


def _gauge(mb, x, y, z, r=0.078):
    """Round gauge on a vertical face. Face looks toward local +X."""
    tube(mb, [(x, y, z), (x + 0.022, y, z)], r + 0.016, 12, 'mcr_bench_dark', caps=False)
    tube(mb, [(x + 0.004, y, z), (x + 0.024, y, z)], r + 0.006, 12, 'mcr_trim_alum', caps=False)
    _disc_x(mb, x + 0.026, y, z, r, 'mcr_dial_face', 16)
    for k in range(11):
        a = math.radians(-140.0 + k * 28.0)
        ty = y + math.cos(a) * r * 0.78
        tz = z + math.sin(a) * r * 0.78
        box(mb, x + 0.030, ty, tz, 0.004, 0.006, 0.016, 'paint_black')
    box(mb, x + 0.032, y, z - 0.006, 0.005, 0.010, r * 0.72, 'paint_black')
    box(mb, x + 0.032, y + r * 0.22, z + r * 0.18, 0.005, r * 0.34, 0.007, 'paint_red')


def _edge_meter(mb, x, y, z, h=0.22):
    box(mb, x, y, z, 0.028, 0.055, h, 'mcr_bench_dark')
    box(mb, x + 0.016, y, z + 0.012, 0.008, 0.036, h - 0.024, 'mcr_dial_face')
    box(mb, x + 0.022, y, z + 0.03, 0.006, 0.012, h * 0.42, 'paint_black')


def _recorder(mb, x, y, z, w=0.16, h=0.28):
    box(mb, x, y, z, 0.030, w, h, 'mcr_bench_dark')
    box(mb, x + 0.018, y, z + 0.02, 0.008, w - 0.03, h - 0.04, 'mcr_paper_chart')
    box(mb, x + 0.024, y - w * 0.16, z + 0.04, 0.004, 0.008, h - 0.08, 'paint_red')
    box(mb, x + 0.024, y + w * 0.16, z + 0.04, 0.004, 0.008, h - 0.08, 'steel_paint_blue')


def _screen(mb, x, y, z, w=0.28, h=0.20, mat='mcr_crt_cyan'):
    box(mb, x, y, z, 0.034, w, h, 'mcr_bench_dark')
    box(mb, x + 0.020, y, z + 0.018, 0.008, w - 0.04, h - 0.036, mat)


def _lamp(mb, x, y, z, mat):
    box(mb, x, y, z, 0.016, 0.028, 0.028, mat)


def _pistol(mb, x, y, z, rng, trip=False):
    """Pistol-grip switch standing on the bench. z is the bench surface."""
    box(mb, x, y, z, 0.078, 0.078, 0.014, 'mcr_trim_alum')
    cyl(mb, x, y, z + 0.014, 0.014, 0.034, 8, 'steel_dark', cap_top=True)
    if trip:
        box(mb, x, y, z + 0.014, 0.086, 0.086, 0.012, 'mcr_hazard_yellow')
        cyl(mb, x, y, z + 0.048, 0.022, 0.030, 8, 'mcr_led_red', cap_top=True)
        return
    handle = 'paint_red' if rng.random() < 0.42 else 'paint_black'
    # Upright pistol grip, turned only a little, like the bench switches in a real room.
    ang = math.radians(rng.choice((-18, -8, 0, 0, 8, 18)))
    cyl(mb, x, y, z + 0.014, 0.012, 0.028, 8, 'steel_dark', cap_top=True)
    box(mb, x, y, z + 0.040, 0.024, 0.030, 0.062, handle, rot=ang)
    box(mb, x, y, z + 0.098, 0.034, 0.046, 0.016, handle, rot=ang)
    _lamp(mb, x - 0.055, y - 0.030, z + 0.014,
          'mcr_led_red' if rng.random() < 0.35 else 'mcr_led_green')
    _lamp(mb, x - 0.055, y + 0.030, z + 0.014,
          'mcr_led_green' if rng.random() < 0.65 else 'mcr_led_amber')


def _controller(mb, x, y, z):
    box(mb, x, y, z, 0.030, 0.16, 0.18, 'mcr_bench_dark')
    box(mb, x + 0.018, y, z + 0.10, 0.008, 0.12, 0.05, 'mcr_dial_face')
    box(mb, x + 0.018, y - 0.04, z + 0.03, 0.008, 0.028, 0.022, 'mcr_led_green')
    box(mb, x + 0.018, y + 0.04, z + 0.03, 0.008, 0.028, 0.022, 'mcr_led_amber')
    cyl(mb, x + 0.02, y, z + 0.055, 0.016, 0.018, 8, 'paint_black', cap_top=True)


def _annunciators(mb, x, y0, y1, z0, rows, rng, lit=0.28):
    width = y1 - y0
    cols = max(6, int(width / 0.20))
    tw = width / cols
    th = 0.078
    for r in range(rows):
        zz = z0 + r * (th + 0.010)
        for c in range(cols):
            yy = y0 + (c + 0.5) * tw
            rv = rng.random()
            if rv > lit:
                tm = 'mcr_tile_off'
            elif rv > lit * 0.55:
                tm = 'mcr_tile_white'
            elif rv > lit * 0.28:
                tm = 'mcr_tile_amber'
            elif rv > lit * 0.10:
                tm = 'mcr_tile_green'
            else:
                tm = 'mcr_tile_red'
            box(mb, x, yy, zz, 0.014, tw - 0.014, th - 0.010, tm)
            if tm != 'mcr_tile_off':
                legend = ('RCP', 'SG', 'FW', 'RX', 'MS', 'CV', 'DG', 'KV')[(r + c) % 8]
                ink = 'paint_black' if tm in ('mcr_tile_white', 'mcr_tile_amber', 'mcr_tile_green') else 'paint_white'
                text(mb, legend, x + 0.012, yy, zz + 0.028, 0.028, 0.0, ink)


def _mimic_run(mb, x, y0, y1, z, mat, thick=0.018):
    box(mb, x, (y0 + y1) * 0.5, z, 0.008, abs(y1 - y0), thick, mat)


def _console_bay(mb, cx, cy, z0, yaw_deg, width=2.30, label="REACTOR", rng=None, trip=False, style=0):
    """One benchboard bay. Bays placed edge to edge read as one continuous board."""
    if rng is None:
        rng = random.Random(42)
    loc = MB("mcr_bay")
    W = width
    hw = W * 0.5

    # Cabinet, kick plate, and front
    box2(loc, _BACK, -hw, _NOSE, hw, 0.00, 0.10, 'mcr_bench_dark')
    box2(loc, _BACK, -hw, 0.06, hw, 0.10, 0.78, 'mcr_panel_sage')
    box2(loc, 0.04, -hw + 0.04, 0.08, hw - 0.04, 0.16, 0.70, 'mcr_panel_sage')
    box2(loc, _BACK, -hw, _NOSE, hw, 0.78, 0.84, 'mcr_bench_dark')

    # Sloped bench
    p00 = (_NOSE, -hw + 0.01, _BENCH_Z0)
    p01 = (_NOSE, hw - 0.01, _BENCH_Z0)
    p11 = (_SLOPE_X0, hw - 0.01, _BENCH_Z1)
    p10 = (_SLOPE_X0, -hw + 0.01, _BENCH_Z1)
    loc.face([p00, p01, p11, p10], 'mcr_panel_sage')
    loc.face([(_NOSE, -hw + 0.01, 0.78), (_NOSE, hw - 0.01, 0.78),
              (_NOSE, hw - 0.01, _BENCH_Z0), (_NOSE, -hw + 0.01, _BENCH_Z0)], 'mcr_trim_alum')
    for sy, rev in ((-hw + 0.01, False), (hw - 0.01, True)):
        cheek = [(_NOSE, sy, 0.78), (_SLOPE_X0, sy, 0.78),
                 (_SLOPE_X0, sy, _BENCH_Z1), (_NOSE, sy, _BENCH_Z0)]
        loc.face(cheek[::-1] if rev else cheek, 'mcr_panel_sage')
    box2(loc, _NOSE - 0.03, -hw, _NOSE + 0.025, hw, 0.80, 0.86, 'mcr_trim_alum')

    # Mimic runs broken into system segments, then rows of pistol grips
    mimic_mats = ('paint_red', 'steel_paint_blue', 'mcr_hazard_yellow', 'paint_white')
    for row, frac in enumerate((0.28, 0.52, 0.76)):
        xx = _NOSE - frac * (_NOSE - _SLOPE_X0)
        mat = mimic_mats[(style + row) % len(mimic_mats)]
        segs = 3 if style % 2 == 0 else 2
        seg_w = (W - 0.28) / segs
        for s in range(segs):
            yy = -hw + 0.14 + (s + 0.5) * seg_w
            box(loc, xx, yy, _slope_z(xx) + 0.004, 0.016, seg_w - 0.08, 0.007, mat)
        if row < 2:
            box(loc, xx - 0.04, -hw * 0.15, _slope_z(xx) + 0.004, 0.08, 0.014, 0.007, mat)

    n_cols = max(8, int(W / 0.155))
    span = W - 0.26
    for ic in range(n_cols):
        yy = -hw + 0.13 + (ic + 0.5) * (span / n_cols)
        for frac, kind in ((0.16, 'lamp'), (0.38, 'switch'), (0.60, 'switch'), (0.84, 'switch')):
            xx = _NOSE - frac * (_NOSE - _SLOPE_X0 - 0.04)
            zz = _slope_z(xx)
            if kind == 'switch':
                _pistol(loc, xx, yy, zz, rng, trip=(trip and ic == n_cols // 2 and frac < 0.45))
            else:
                lm = rng.choice(('mcr_led_green', 'mcr_led_green', 'mcr_led_amber',
                                 'mcr_led_red', 'mcr_tile_off', 'mcr_led_blue'))
                _lamp(loc, xx, yy, zz + 0.004, lm)

    # Vertical instrument face
    box2(loc, _BACK, -hw, 0.10, hw, 1.10, 2.16, 'mcr_panel_sage')
    box(loc, 0.112, 0.0, 1.78, 0.012, W - 0.06, 0.014, 'mcr_trim_alum')
    box(loc, 0.112, 0.0, 1.46, 0.012, W - 0.06, 0.014, 'mcr_trim_alum')
    for sy_d in (-hw + 0.012, hw - 0.012):
        box(loc, 0.114, sy_d, 1.10, 0.016, 0.022, 1.06, 'mcr_trim_alum')

    # Mimic piping across the face
    _mimic_run(loc, 0.118, -hw + 0.10, hw - 0.10, 1.78, 'paint_red', 0.016)
    _mimic_run(loc, 0.118, -hw + 0.10, hw - 0.10, 1.50, 'steel_paint_blue', 0.016)
    box(loc, 0.118, -hw * 0.35, 1.50, 0.008, 0.016, 0.30, 'steel_paint_blue')
    box(loc, 0.118, hw * 0.28, 1.48, 0.008, 0.016, 0.32, 'paint_red')

    # Top band: mixed gauges. Adjacent bays do not repeat the same stamp.
    n_top = max(7, int(W / 0.20))
    for k in range(n_top):
        yy = -hw + 0.14 + (k + 0.5) * ((W - 0.28) / n_top)
        kind = (k + style) % 4
        if kind == 0:
            _gauge(loc, 0.112, yy, 1.94, 0.086)
        elif kind == 1:
            _gauge(loc, 0.112, yy, 1.93, 0.062)
        elif kind == 2:
            _edge_meter(loc, 0.112, yy, 1.82, 0.28)
        else:
            _gauge(loc, 0.112, yy, 1.94, 0.074)

    # Middle band: recorders, a few screens, and more gauges
    n_mid = max(4, int(W / 0.36))
    for k in range(n_mid):
        yy = -hw + 0.20 + (k + 0.5) * ((W - 0.40) / n_mid)
        kind = (k + style) % 5
        if kind == 0 and style % 2 == 1:
            _screen(loc, 0.114, yy, 1.52, 0.28, 0.20,
                    'mcr_crt_cyan' if k % 2 == 0 else 'mcr_crt_green')
        elif kind in (1, 3):
            _recorder(loc, 0.114, yy, 1.48, 0.14, 0.28)
        else:
            _gauge(loc, 0.114, yy, 1.58, 0.070)
            _lamp(loc, 0.120, yy, 1.42, 'mcr_led_green' if k % 2 == 0 else 'mcr_led_amber')

    # Lower band: controllers, selectors, lamps
    n_low = max(5, int(W / 0.30))
    for k in range(n_low):
        yy = -hw + 0.16 + (k + 0.5) * ((W - 0.32) / n_low)
        if k % 3 != 2:
            _controller(loc, 0.114, yy, 1.16)
        else:
            box(loc, 0.116, yy, 1.20, 0.022, 0.07, 0.07, 'mcr_bench_dark')
            cyl(loc, 0.132, yy, 1.22, 0.020, 0.020, 8, 'paint_black', cap_top=True)
            box(loc, 0.140, yy, 1.245, 0.008, 0.010, 0.028, 'paint_white')
            _lamp(loc, 0.120, yy - 0.06, 1.18, 'mcr_led_green')
            _lamp(loc, 0.120, yy + 0.06, 1.18, 'mcr_led_red' if k % 2 else 'mcr_led_amber')

    # Annunciator hood
    box2(loc, _BACK, -hw, 0.36, hw, 2.16, 2.68, 'mcr_bench_dark')
    box2(loc, 0.32, -hw, 0.40, hw, 2.64, 2.70, 'mcr_trim_alum')
    _annunciators(loc, 0.372, -hw + 0.05, hw - 0.05, 2.20, 5, rng, lit=0.30)

    sign(loc, label, 0.40, 0.0, 2.72, min(W - 0.06, 2.20), 0.16, 0.0,
         bg='paint_black', fg='paint_white', border='mcr_trim_alum')
    mb.merge(loc, cx, cy, z0, math.radians(yaw_deg))
    return dict(x=cx, y=cy, z=z0, yaw=yaw_deg, width=width, label=label)


def _back_panel(mb, cx, cy, z0, yaw_deg, width, label, rng, mimic=False):
    """Vertical wall panel behind the benchboards."""
    loc = MB("mcr_back")
    W = width
    hw = W * 0.5
    box2(loc, -0.36, -hw, 0.08, hw, 0.00, 0.12, 'mcr_bench_dark')
    box2(loc, -0.36, -hw, 0.06, hw, 0.12, 3.42, 'mcr_panel_sage')
    box2(loc, 0.04, -hw, 0.10, hw, 2.92, 3.40, 'mcr_bench_dark')
    _annunciators(loc, 0.112, -hw + 0.05, hw - 0.05, 2.98, 4, rng, lit=0.26)

    if mimic:
        # Reactor, steam generators, pressurizer, turbine, generator
        box(loc, 0.09, -hw * 0.55, 1.05, 0.02, 0.36, 0.95, 'steel_paint_blue')
        box(loc, 0.09, -hw * 0.18, 1.85, 0.016, 0.70, 0.045, 'paint_red')
        box(loc, 0.09, -hw * 0.18, 1.35, 0.016, 0.70, 0.045, 'steel_paint_blue')
        box(loc, 0.09, -hw * 0.02, 1.15, 0.02, 0.16, 0.70, 'mcr_hazard_yellow')
        box(loc, 0.09, hw * 0.18, 1.00, 0.02, 0.32, 1.05, 'steel_paint_blue')
        box(loc, 0.09, hw * 0.48, 1.70, 0.016, 0.42, 0.045, 'paint_white')
        box(loc, 0.09, hw * 0.62, 1.05, 0.02, 0.34, 0.55, 'mcr_panel_sage')
        box(loc, 0.10, hw * 0.62, 1.18, 0.012, 0.22, 0.22, 'mcr_dial_face')
        for k, yy in enumerate((-hw * 0.62, -hw * 0.28, hw * 0.10, hw * 0.42)):
            _gauge(loc, 0.09, yy, 0.48, 0.07)
            _lamp(loc, 0.10, yy, 0.78, 'mcr_led_green' if k != 2 else 'mcr_led_amber')
        _recorder(loc, 0.09, -hw * 0.05, 2.15, 0.18, 0.32)
        _recorder(loc, 0.09, hw * 0.22, 2.15, 0.18, 0.32)
        _screen(loc, 0.09, hw * 0.55, 2.18, 0.32, 0.24, 'mcr_crt_green')
        for k in range(max(3, int(W / 0.42))):
            yy = -hw + 0.22 + (k + 0.5) * ((W - 0.44) / max(3, int(W / 0.42)))
            _gauge(loc, 0.09, yy, 2.55, 0.06)
    else:
        n = max(4, int(W / 0.34))
        for row, zrow in enumerate((2.28, 1.78, 1.28)):
            for k in range(n):
                yy = -hw + 0.20 + (k + 0.5) * ((W - 0.40) / n)
                kind = (k + row) % 3
                if kind == 0:
                    _gauge(loc, 0.09, yy, zrow + 0.08, 0.075)
                elif kind == 1:
                    _recorder(loc, 0.09, yy, zrow - 0.04, 0.16, 0.28)
                else:
                    _edge_meter(loc, 0.09, yy - 0.04, zrow - 0.02, 0.26)
                    _edge_meter(loc, 0.09, yy + 0.04, zrow - 0.02, 0.26)
        _mimic_run(loc, 0.10, -hw + 0.12, hw - 0.12, 0.92, 'steel_paint_blue', 0.02)
        n_sw = max(5, int(W / 0.28))
        for k in range(n_sw):
            yy = -hw + 0.16 + (k + 0.5) * ((W - 0.32) / n_sw)
            box(loc, 0.09, yy, 0.42, 0.02, 0.08, 0.08, 'mcr_bench_dark')
            cyl(loc, 0.11, yy, 0.44, 0.018, 0.02, 8, 'paint_black', cap_top=True)
            _lamp(loc, 0.10, yy, 0.62, rng.choice(('mcr_led_green', 'mcr_led_amber', 'mcr_led_red')))

    sign(loc, label, 0.12, 0.0, 3.46, min(W - 0.10, 2.8), 0.14, 0.0,
         bg='paint_black', fg='paint_white', border='mcr_trim_alum')
    mb.merge(loc, cx, cy, z0, math.radians(yaw_deg))


def _operator_chair(mb, x, y, z0, yaw_deg=0.0):
    """High-back control-room chair. Local +X is the direction the seat faces."""
    loc = MB("mcr_chair")
    cyl(loc, 0.0, 0.0, 0.09, 0.032, 0.34, 8, 'steel_galv', cap_top=True)
    cyl(loc, 0.0, 0.0, 0.14, 0.044, 0.12, 8, 'paint_black', cap_top=True)
    for k in range(5):
        a = 2.0 * math.pi * k / 5.0
        ca, sa = math.cos(a), math.sin(a)
        strut(loc, (0.0, 0.0, 0.115), (0.31 * ca, 0.31 * sa, 0.062), 0.022, 'steel_dark')
        cyl(loc, 0.31 * ca, 0.31 * sa, 0.004, 0.028, 0.056, 6, 'rubber', cap_top=True)
    box(loc, -0.02, 0.0, 0.39, 0.22, 0.18, 0.055, 'steel_dark')
    box(loc, -0.01, 0.0, 0.435, 0.46, 0.48, 0.07, 'mcr_chair_fabric')
    box(loc, -0.22, 0.0, 0.52, 0.08, 0.44, 0.30, 'mcr_chair_fabric')
    box(loc, -0.24, 0.0, 0.80, 0.07, 0.42, 0.26, 'mcr_chair_fabric')
    box(loc, -0.23, 0.0, 1.06, 0.065, 0.28, 0.12, 'leather_dark')
    for sy_a in (-0.27, 0.27):
        box(loc, -0.02, sy_a, 0.48, 0.05, 0.04, 0.20, 'steel_dark')
        box(loc, 0.02, sy_a, 0.66, 0.30, 0.07, 0.035, 'leather_dark')
    mb.merge(loc, x, y, z0, math.radians(yaw_deg))


def _desk_phone_and_binders(mb, x, y, z_top, yaw_deg=0.0):
    loc = MB("mcr_props")
    box(loc, 0.0, -0.22, 0.0, 0.22, 0.18, 0.06, 'paint_black')
    box(loc, -0.03, -0.22, 0.06, 0.08, 0.14, 0.03, 'mcr_bench_dark')
    box(loc, 0.02, 0.16, 0.0, 0.30, 0.42, 0.016, 'paint_red')
    box(loc, 0.02, 0.06, 0.016, 0.26, 0.18, 0.016, 'paint_white')
    box(loc, 0.02, 0.26, 0.016, 0.26, 0.18, 0.016, 'paint_white')
    cyl(loc, -0.16, 0.40, 0.0, 0.04, 0.10, 8, 'paint_white', cap_top=True)
    mb.merge(loc, x, y, z_top, math.radians(yaw_deg))


def _wall_clock(mb, x, y, z, yaw_deg=0.0):
    loc = MB("mcr_clk")
    tube(loc, [(0.0, 0.0, 0.0), (0.05, 0.0, 0.0)], 0.26, 16, 'steel_dark', caps=True)
    tube(loc, [(0.048, 0.0, 0.0), (0.06, 0.0, 0.0)], 0.22, 16, 'mcr_dial_face', caps=True)
    box(loc, 0.064, 0.0, 0.04, 0.008, 0.014, 0.12, 'paint_black')
    box(loc, 0.065, 0.06, 0.0, 0.008, 0.14, 0.012, 'paint_black')
    mb.merge(loc, x, y, z, math.radians(yaw_deg))


def _scada_workstation(mb, x, y, z_top, yaw_deg=0.0, triple=False):
    loc = MB("scada_ws")
    offsets = (-0.52, 0.0, 0.52) if triple else (-0.28, 0.28)
    for idx, oy in enumerate(offsets):
        box(loc, -0.10, oy, 0.0, 0.14, 0.16, 0.02, 'mcr_bench_dark')
        box(loc, -0.10, oy, 0.10, 0.04, 0.46, 0.30, 'mcr_bench_dark')
        box(loc, -0.075, oy, 0.13, 0.012, 0.42, 0.25,
            'mcr_crt_cyan' if idx % 2 == 0 else 'mcr_crt_green')
    box(loc, 0.16, 0.0, 0.0, 0.14, 0.40, 0.02, 'paint_black')
    mb.merge(loc, x, y, z_top, math.radians(yaw_deg))


def _desk(mb, x0, y0, x1, y1, z0, top='mcr_desk_walnut'):
    box2(mb, x0, y0, x1, y1, z0, z0 + 0.74, 'mcr_bench_charcoal')
    box2(mb, x0 - 0.03, y0 - 0.03, x1 + 0.03, y1 + 0.03, z0 + 0.74, z0 + 0.78, top)


def _desk_rot(mb, x, y, z0, yaw_deg, length, depth=1.02):
    """Desk whose local +X faces the boards, same sense as the operator chair."""
    loc = MB("mcr_desk_rot")
    hd, hl = depth * 0.5, length * 0.5
    box2(loc, -hd, -hl, hd, hl, 0.00, 0.74, 'mcr_bench_charcoal')
    box2(loc, -hd - 0.03, -hl - 0.03, hd + 0.03, hl + 0.03, 0.74, 0.78, 'mcr_desk_walnut')
    mb.merge(loc, x, y, z0, math.radians(yaw_deg))


def _ellipse_xy(cx, cy, rx, ry, theta):
    return cx + rx * math.cos(theta), cy + ry * math.sin(theta)


def _ellipse_inward_yaw(cx, cy, rx, ry, x, y):
    nx = -(x - cx) / (rx * rx)
    ny = -(y - cy) / (ry * ry)
    return math.degrees(math.atan2(ny, nx))


def _place_horseshoe(mb, cx, cy, rx, ry, a0_deg, a1_deg, zc, labels, rng, layout, trips=()):
    """Place touching benchboard bays along an elliptical horseshoe, faces inward."""
    a0 = math.radians(a0_deg)
    a1 = math.radians(a1_deg)
    steps = 64
    length = 0.0
    prev = _ellipse_xy(cx, cy, rx, ry, a0)
    for i in range(1, steps + 1):
        cur = _ellipse_xy(cx, cy, rx, ry, a0 + (a1 - a0) * i / steps)
        length += math.hypot(cur[0] - prev[0], cur[1] - prev[1])
        prev = cur
    n = max(9, int(round(length / 2.18)))
    ends = []
    for i in range(n + 1):
        theta = a0 + (a1 - a0) * i / n
        ends.append((theta, _ellipse_xy(cx, cy, rx, ry, theta)))
    placed = []
    for i in range(n):
        theta = 0.5 * (ends[i][0] + ends[i + 1][0])
        x, y = _ellipse_xy(cx, cy, rx, ry, theta)
        yaw = _ellipse_inward_yaw(cx, cy, rx, ry, x, y)
        width = math.hypot(ends[i + 1][1][0] - ends[i][1][0],
                           ends[i + 1][1][1] - ends[i][1][1]) * 1.12
        label = labels[i % len(labels)]
        bay = _console_bay(mb, x, y, zc, yaw, width=width, label=label, rng=rng,
                           trip=(label in trips), style=i)
        layout['bays'].append(bay)
        placed.append((x, y, yaw, width))
    return placed


def _place_run(mb, centers, fixed, axis, yaw, zc, labels, rng, layout, width, trips=()):
    """Place touching bays. axis 'x' means centers are X and `fixed` is Y."""
    out = []
    for i, c in enumerate(centers):
        cx, cy = (c, fixed) if axis == 'x' else (fixed, c)
        label = labels[i % len(labels)]
        bay = _console_bay(mb, cx, cy, zc, yaw, width=width, label=label, rng=rng,
                           trip=(label in trips), style=i)
        layout['bays'].append(bay)
        out.append(bay)
    return out


def _centers(a0, a1, width):
    span = abs(a1 - a0)
    n = max(1, int(round(span / width)))
    step = (a1 - a0) / n
    w = abs(step)
    return [a0 + (i + 0.5) * step for i in range(n)], w


def _corner(mb, cx, cy, zc, yaw_a, yaw_b):
    """Close the joint where two benchboard runs meet."""
    box(mb, cx, cy, zc, 1.22, 1.22, 2.16, 'mcr_panel_sage')
    box(mb, cx, cy, zc + 2.16, 1.26, 1.26, 0.52, 'mcr_panel_sage')
    box(mb, cx, cy, zc + 2.66, 1.18, 1.18, 0.05, 'mcr_trim_alum')
    for yaw in (yaw_a, yaw_b):
        loc = MB("mcr_corner_face")
        _gauge(loc, 0.64, -0.22, 1.78, 0.07)
        _gauge(loc, 0.64, 0.22, 1.78, 0.07)
        _recorder(loc, 0.64, 0.0, 1.28, 0.18, 0.28)
        _annunciators(loc, 0.66, -0.50, 0.50, 2.22, 4, random.Random(int(abs(cx) * 10 + abs(cy))), lit=0.22)
        mb.merge(loc, cx, cy, zc, math.radians(yaw))


def _unit_boards(mb, unit, zc, rng, layout, south=True):
    """One curved horseshoe, open toward the center aisle so the board faces show."""
    tag = "UNIT %d" % unit
    sgn = -1.0 if south else 1.0
    yaw_main = 90.0 if south else -90.0
    cx, cy = -26.8, sgn * 6.35
    rx, ry = 14.15, 7.35
    if south:
        a0, a1 = 172.0, 368.0
    else:
        a0, a1 = 8.0, 172.0

    labels_main = [
        "%s ELECTRICAL" % tag, "%s DIESEL GEN" % tag, "%s 4 kV" % tag,
        "%s TURBINE" % tag, "%s GENERATOR" % tag, "%s FEEDWATER" % tag,
        "%s STEAM GEN" % tag, "%s REACTOR" % tag, "%s ROD CONTROL" % tag,
        "%s COOLANT" % tag, "%s PRESSURIZER" % tag, "%s CHEM & VOL" % tag,
        "%s ESF" % tag, "%s CONTAINMENT" % tag, "%s NIS" % tag, "%s HVAC" % tag,
    ]
    trips = ("%s REACTOR" % tag, "%s TURBINE" % tag)
    placed = _place_horseshoe(mb, cx, cy, rx, ry, a0, a1, zc, labels_main, rng, layout, trips)

    # Cap the open ends so the aisle does not see a raw cabinet side
    for end in (placed[0], placed[-1]):
        ex, ey, eyaw, ew = end
        # Step outward, opposite the inward face, and face the aisle
        ox = ex - 0.95 * math.cos(math.radians(eyaw))
        oy = ey - 0.95 * math.sin(math.radians(eyaw))
        yaw_cap = 90.0 if south else -90.0
        _back_panel(mb, ox, oy, zc, yaw_cap, 1.35, tag, rng, mimic=True)

    # Back panels on the outer wall, behind the horseshoe
    y_back = sgn * 16.62
    xb, wb = _centers(-43.6, -10.6, 2.85)
    back_labels = ["%s ESF A" % tag, "%s ESF B" % tag, "%s 4.16 kV" % tag,
                   "%s 480 V" % tag, "%s PPS" % tag, "%s RMS" % tag, "%s HVAC" % tag]
    for i, bx in enumerate(xb):
        _back_panel(mb, bx, y_back, zc, yaw_main, wb - 0.04, back_labels[i % len(back_labels)],
                    rng, mimic=(i % 2 == 0))

    if south:
        yb, wb_e = _centers(-15.0, -6.2, 2.70)
    else:
        yb, wb_e = _centers(6.2, 15.0, 2.70)
    for i, by in enumerate(yb):
        _back_panel(mb, -8.30, by, zc, 180.0, wb_e - 0.04,
                    "%s BACKUP" % tag, rng, mimic=(i % 2 == 1))

    # Desks and chairs follow the curve, inside the horseshoe, facing the boards
    desk_rx, desk_ry = rx - 2.55, ry - 2.35
    chair_rx, chair_ry = rx - 3.45, ry - 3.15
    n_desk = 5
    chairs = []
    for i in range(n_desk):
        theta = math.radians(a0 + (a1 - a0) * (i + 0.5) / n_desk)
        dx, dy = _ellipse_xy(cx, cy, desk_rx, desk_ry, theta)
        inward = _ellipse_inward_yaw(cx, cy, desk_rx, desk_ry, dx, dy)
        face = inward + 180.0
        _desk_rot(mb, dx, dy, zc, face, length=4.4, depth=1.05)
        if i in (1, 3):
            _scada_workstation(mb, dx, dy, zc + 0.78, yaw_deg=face, triple=True)
        else:
            _desk_phone_and_binders(mb, dx, dy, zc + 0.78, yaw_deg=face)
        chx, chy = _ellipse_xy(cx, cy, chair_rx, chair_ry, theta)
        _operator_chair(mb, chx, chy, zc, yaw_deg=face)
        chairs.append((chx, chy, face))
        # Second chair beside the desk, shifted along the curve
        theta2 = theta + math.radians(7.5 if south else -7.5)
        chx2, chy2 = _ellipse_xy(cx, cy, chair_rx, chair_ry, theta2)
        inward2 = _ellipse_inward_yaw(cx, cy, chair_rx, chair_ry, chx2, chy2)
        _operator_chair(mb, chx2, chy2, zc, yaw_deg=inward2 + 180.0)
    layout.setdefault('chairs', []).extend(chairs)

    box(mb, cx, sgn * 4.35, zc + 0.002, 26.0, 0.10, 0.012, 'paint_red')

    # Fill inside each horseshoe. Radius is centimetres and must reach the floor.
    down = [-90.0, 0.0, 78.0]
    light(cx - 7.0, cy + sgn * 1.2, zc + 3.15, 90.0, 900.0, (1.0, 0.98, 0.94), spot=down)
    light(cx + 7.0, cy + sgn * 1.2, zc + 3.15, 90.0, 900.0, (1.0, 0.98, 0.94), spot=down)
    light(cx, cy - sgn * 2.4, zc + 3.20, 100.0, 900.0, (1.0, 0.97, 0.92), spot=down)
    light(cx, sgn * 3.4, zc + 3.15, 80.0, 900.0, (1.0, 0.98, 0.94), spot=down)


def _east_mimic(mb, zc):
    """Plant overview on the east wall, facing the entrance and the supervisor."""
    x = -8.32
    box2(mb, x - 0.18, -3.35, x + 0.18, 3.35, zc + 0.20, zc + 3.62, 'mcr_panel_sage')
    box2(mb, x - 0.22, -3.20, x - 0.16, 3.20, zc + 0.55, zc + 3.15, 'mcr_panel_sage')
    for sgn, tag in ((-1.0, "UNIT 2"), (1.0, "UNIT 3")):
        yc = sgn * 1.62
        # Drawn on the west face. Local mimic uses world Y as the horizontal axis.
        # Vessel, loops, steam generator, pressurizer, turbine, generator
        cyl(mb, x - 0.28, yc - 1.15, zc + 1.05, 0.26, 1.20, 12, 'steel_paint_blue', cap_top=True)
        box(mb, x - 0.26, yc - 0.55, zc + 2.12, 0.03, 1.05, 0.07, 'paint_red')
        box(mb, x - 0.26, yc - 0.55, zc + 1.42, 0.03, 1.05, 0.07, 'steel_paint_blue')
        cyl(mb, x - 0.28, yc - 0.08, zc + 1.15, 0.10, 0.95, 10, 'mcr_hazard_yellow', cap_top=True)
        cyl(mb, x - 0.28, yc + 0.42, zc + 0.98, 0.24, 1.35, 12, 'steel_paint_blue', cap_top=True)
        box(mb, x - 0.26, yc + 0.95, zc + 2.12, 0.03, 0.62, 0.07, 'paint_white')
        box(mb, x - 0.26, yc + 1.18, zc + 1.50, 0.03, 0.07, 0.70, 'paint_white')
        box(mb, x - 0.26, yc + 1.38, zc + 1.22, 0.04, 0.62, 0.42, 'mcr_bench_charcoal')
        cyl(mb, x - 0.30, yc + 1.38, zc + 1.28, 0.16, 0.22, 10, 'mcr_trim_alum', cap_top=True)
        for k, yy in enumerate((yc - 1.05, yc - 0.35, yc + 0.40, yc + 1.15)):
            box(mb, x - 0.26, yy, zc + 0.68, 0.02, 0.18, 0.18,
                'mcr_led_green' if k != 2 else 'mcr_led_amber')
        sign(mb, tag, x - 0.28, yc, zc + 2.78, 1.8, 0.18, 180.0,
             bg='paint_black', fg='paint_white', border='mcr_trim_alum')
    sign(mb, "PLANT OVERVIEW", x - 0.28, 0.0, zc + 3.22, 3.0, 0.20, 180.0,
         bg='paint_black', fg='paint_yellow', border='mcr_trim_alum')
    _wall_clock(mb, x - 0.26, -2.85, zc + 3.05, yaw_deg=180.0)
    _wall_clock(mb, x - 0.26, 2.85, zc + 3.05, yaw_deg=180.0)


def _west_panels(mb, zc, rng):
    """Instrument panels on the west wall, either side of the entrance."""
    for sgn in (-1.0, 1.0):
        ys, ww = _centers(sgn * 15.2, sgn * 5.3, 2.70)
        tag = "UNIT 2" if sgn < 0 else "UNIT 3"
        for i, cy in enumerate(ys):
            _back_panel(mb, -43.55, cy, zc, 0.0, ww - 0.04,
                        "%s AUX" % tag, rng, mimic=(i % 2 == 0))


def build_mcr(mb, cx=-35.0, cy=0.0, z0=10.0, rng=None):
    """Build the walkable Level 2 Main Control Room."""
    if rng is None:
        rng = random.Random(2026)
    sx, sy = 56.0, 36.0
    x0, x1 = cx - sx / 2.0, cx + sx / 2.0
    y0, y1 = cy - sy / 2.0, cy + sy / 2.0
    zc = z0 + 11.0
    ceil_h = 4.20

    crx0, crx1 = x0 + 16.0, x1 - 1.0
    cry0, cry1 = y0 + 1.0, y1 - 1.0
    cym = 0.0

    layout = dict(
        floor_z=zc,
        bounds=[crx0, cry0, crx1, cry1],
        spawn_control=dict(x=-35.0, y=0.0, z=zc + 1.1, yaw_blender=0.0),
        bays=[],
    )

    box2(mb, crx0, cry0, crx1, cry1, zc, zc + 0.04, 'mcr_carpet_slate')

    for (ax, ay, bx, by) in (
        (crx0, cry0, crx1, cry0),
        (crx0, cry1, crx1, cry1),
        (crx1, cry0, crx1, cry1),
    ):
        box2(mb, min(ax, bx) - 0.04, min(ay, by) - 0.04,
             max(ax, bx) + 0.04, max(ay, by) + 0.04, zc, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, crx0 - 0.02, cry0, crx1, cry0 + 0.06, zc + 0.04, zc + 0.16, 'mcr_bench_dark')
    box2(mb, crx0 - 0.02, cry1 - 0.06, crx1, cry1, zc + 0.04, zc + 0.16, 'mcr_bench_dark')

    # West entry wall and double doors, kept open
    box2(mb, crx0 - 0.16, cry0, crx0 + 0.16, -4.2, zc, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, crx0 - 0.16, 4.2, crx0 + 0.16, cry1, zc, zc + ceil_h, 'mcr_wall_acoustic')
    for sg in (-1.0, 1.0):
        ya = min(sg * 4.2, sg * 1.65)
        yb = max(sg * 4.2, sg * 1.65)
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc, zc + 1.05, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.04, ya + 0.06, crx0 + 0.04, yb - 0.06, zc + 1.05, zc + 2.55, 'glass')
    box2(mb, crx0 - 0.16, -1.65, crx0 + 0.16, 1.65, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
    box(mb, crx0, -1.65, zc, 0.36, 0.10, 2.55, 'mcr_bench_dark')
    box(mb, crx0, 1.65, zc, 0.36, 0.10, 2.55, 'mcr_bench_dark')
    box(mb, crx0, 0.00, zc + 2.52, 0.36, 3.40, 0.10, 'mcr_bench_dark')
    box(mb, crx0 + 0.65, -1.48, zc + 0.02, 1.30, 0.07, 2.46, 'steel_dark', rot=math.radians(12.0))
    box(mb, crx0 + 0.65, 1.48, zc + 0.02, 1.30, 0.07, 2.46, 'steel_dark', rot=math.radians(-12.0))
    sign(mb, "MAIN CONTROL ROOM", crx0 + 0.18, 0.0, zc + 3.15, 6.4, 0.36, 0.0,
         bg='paint_black', fg='paint_white', border='mcr_trim_alum')

    zf = zc + 0.04
    _unit_boards(mb, 2, zf, rng, layout, south=True)
    _unit_boards(mb, 3, zf, rng, layout, south=False)
    _east_mimic(mb, zf)
    _west_panels(mb, zf, rng)

    # Shift supervisor desk in the center aisle, facing the overview
    _desk(mb, -28.4, -1.25, -26.4, 1.25, zc)
    _scada_workstation(mb, -27.3, -0.45, zc + 0.78, yaw_deg=0.0, triple=True)
    _desk_phone_and_binders(mb, -27.3, 0.75, zc + 0.78, yaw_deg=0.0)
    box(mb, -27.1, 0.15, zc + 0.78, 0.16, 0.16, 0.07, 'paint_red')
    _operator_chair(mb, -29.4, -0.40, zc, yaw_deg=0.0)
    _operator_chair(mb, -29.4, 0.55, zc, yaw_deg=0.0)
    for ib, bmat in enumerate(('paint_red', 'paint_red', 'mcr_hazard_yellow', 'steel_paint_blue', 'paint_white')):
        box(mb, -26.8, -0.85 + ib * 0.16, zc + 0.78, 0.22, 0.07, 0.28, bmat)

    # Procedure racks at the west end of each horseshoe, clear of the aisle and the doors
    for sgn, yy in ((-1.0, -9.15), (1.0, 9.15)):
        box(mb, -39.4, yy, zc + 0.04, 1.35, 0.42, 1.85, 'mcr_bench_dark')
        for sh in (0.35, 0.80, 1.25):
            box(mb, -39.4, yy, zc + sh, 1.15, 0.28, 0.26,
                rng.choice(('paint_red', 'steel_paint_blue', 'mcr_hazard_yellow', 'paint_white')))

    _wall_clock(mb, crx0 + 0.20, 0.0, zc + 3.55, yaw_deg=0.0)

    # Ceiling grid and troffers
    box2(mb, crx0, cry0, crx1, cry1, zc + ceil_h, zc + ceil_h + 0.12, 'mcr_ceil_tile', bottom=True)
    gx = crx0 + 1.2
    while gx < crx1 - 0.3:
        box(mb, gx, cym, zc + ceil_h - 0.035, 0.04, cry1 - cry0 - 0.15, 0.04, 'mcr_trim_alum')
        gx += 1.8
    gy = cry0 + 1.2
    while gy < cry1 - 0.3:
        box(mb, (crx0 + crx1) * 0.5, gy, zc + ceil_h - 0.035, crx1 - crx0 - 0.15, 0.04, 0.04, 'mcr_trim_alum')
        gy += 1.8

    down = [-90.0, 0.0, 80.0]
    nx, ny = 8, 9
    for ix in range(nx):
        lx = crx0 + 2.6 + ix * ((crx1 - crx0 - 5.2) / (nx - 1))
        for iy in range(ny):
            ly = cry0 + 2.0 + iy * ((cry1 - cry0 - 4.0) / (ny - 1))
            box(mb, lx, ly, zc + ceil_h - 0.05, 1.55, 0.55, 0.04, 'mcr_bench_dark')
            box(mb, lx, ly, zc + ceil_h - 0.065, 1.42, 0.44, 0.018, 'mcr_lamp')
            # Downward fixture under each troffer, including the center aisle.
            light(lx, ly, zc + 3.55, 42.0, 900.0, (1.0, 0.97, 0.93), spot=down)

    return layout
