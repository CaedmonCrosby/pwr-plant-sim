"""Clean architectural Main Control Room shell (Level 2 of the Shared Control Building).

Builds ONLY the room itself (floor, perimeter walls, dropped 3D acoustic T-bar grid ceiling,
calibrated non-glitching overhead lighting, and west security entry vestibule with glass sidelights
and open double doors) — ZERO control panels, boards, consoles, or desks.
"""
import math
from lib import *
from kit import light


def build_mcr(mb, cx=-35.0, cy=0.0, z0=10.0, rng=None):
    """Build the clean, empty architectural Level 2 Main Control Room inside the Control Building."""
    sx, sy = 56.0, 36.0
    x0, x1 = cx - sx / 2.0, cx + sx / 2.0   # -63.0 .. -7.0
    y0, y1 = cy - sy / 2.0, cy + sy / 2.0   # -18.0 .. +18.0
    zc = z0 + 11.0                          #  21.0 m (Level 2 floor)
    ceil_h = 4.20                           #  25.20 m ceiling

    crx0, crx1 = x0 + 16.0, x1 - 1.0        # -47.0 .. -8.0 (39.0 m long)
    cry0, cry1 = y0 + 1.0,  y1 - 1.0        # -17.0 .. +17.0 (34.0 m wide)
    cym = (cry0 + cry1) * 0.5               #  0.0

    layout = dict(
        floor_z=zc,
        bounds=[crx0, cry0, crx1, cry1],
        spawn_control=dict(x=-44.8, y=0.0, z=zc + 1.1, yaw_blender=0.0),
        bays=[],
    )

    # ================================================================ 1) FLOOR & PERIMETER WALLS
    # Clean low-static slate control room floor
    box2(mb, crx0, cry0, crx1, cry1, zc, zc + 0.04, 'mcr_carpet_slate')
    # Subtle raised technical-floor border strip around perimeter walls
    box2(mb, crx0 + 0.1, cry0 + 0.1, crx1 - 0.1, cry0 + 1.4, zc + 0.04, zc + 0.052, 'tile_floor')
    box2(mb, crx0 + 0.1, cry1 - 1.4, crx1 - 0.1, cry1 - 0.1, zc + 0.04, zc + 0.052, 'tile_floor')
    box2(mb, crx1 - 1.4, cry0 + 0.1, crx1 - 0.1, cry1 - 0.1, zc + 0.04, zc + 0.052, 'tile_floor')

    # Interior perimeter acoustic wall panels + rubber baseboard + aluminum chair-rail trim
    for (ax, ay, bx, by, base_off_x, base_off_y) in (
        (crx0, cry0, crx1, cry0,  0.0,  0.04),
        (crx0, cry1, crx1, cry1,  0.0, -0.04),
        (crx1, cry0, crx1, cry1, -0.04, 0.0),
    ):
        box2(mb, min(ax, bx) - 0.04, min(ay, by) - 0.04, max(ax, bx) + 0.04, max(ay, by) + 0.04, zc, zc + ceil_h, 'mcr_wall_acoustic')
        box2(mb, min(ax, bx) + base_off_x - 0.03, min(ay, by) + base_off_y - 0.03,
             max(ax, bx) + base_off_x + 0.03, max(ay, by) + base_off_y + 0.03, zc + 0.04, zc + 0.18, 'mcr_bench_dark')
        box2(mb, min(ax, bx) + base_off_x - 0.02, min(ay, by) + base_off_y - 0.02,
             max(ax, bx) + base_off_x + 0.02, max(ay, by) + base_off_y + 0.02, zc + 1.08, zc + 1.14, 'mcr_trim_alum')

    # Subtle structural acoustic pilasters along north, south & east walls so the empty room has real depth
    for px in (-41.0, -33.0, -25.0, -17.0, -9.5):
        box(mb, px, cry0 + 0.16, zc + 0.04, 0.45, 0.24, ceil_h - 0.04, 'mcr_wall_acoustic')
        box(mb, px, cry1 - 0.16, zc + 0.04, 0.45, 0.24, ceil_h - 0.04, 'mcr_wall_acoustic')
    for py in (-10.0, -3.5, 3.5, 10.0):
        box(mb, crx1 - 0.16, py, zc + 0.04, 0.24, 0.45, ceil_h - 0.04, 'mcr_wall_acoustic')

    # ================================================================ 2) WEST SECURITY ENTRY PARTITION & OPEN DOUBLE DOORS
    box2(mb, crx0 - 0.16, cry0, crx0 + 0.16, -4.2, zc, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, crx0 - 0.16,  4.2, crx0 + 0.16, cry1, zc, zc + ceil_h, 'mcr_wall_acoustic')
    # Glass sidelights flanking the wide security doorway (-4.2..-1.65 and +1.65..+4.2)
    for sg in (-1.0, 1.0):
        ya = min(sg * 4.2, sg * 1.65)
        yb = max(sg * 4.2, sg * 1.65)
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc, zc + 1.05, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.04, ya + 0.06, crx0 + 0.04, yb - 0.06, zc + 1.05, zc + 2.55, 'glass')
        for ym in (ya, (ya + yb) * 0.5, yb):
            box(mb, crx0, ym, zc + 1.05, 0.14, 0.08, 1.50, 'mcr_trim_alum')
    # Header above wide security doorway (-1.65 .. +1.65)
    box2(mb, crx0 - 0.16, -1.65, crx0 + 0.16, 1.65, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
    # Steel door frame + propped-open double security doors (walkable!)
    box(mb, crx0, -1.65, zc, 0.36, 0.10, 2.55, 'mcr_bench_dark')
    box(mb, crx0,  1.65, zc, 0.36, 0.10, 2.55, 'mcr_bench_dark')
    box(mb, crx0,  0.00, zc + 2.52, 0.36, 3.40, 0.10, 'mcr_bench_dark')
    box(mb, crx0 + 0.65, -1.48, zc + 0.02, 1.30, 0.07, 2.46, 'steel_dark', rot=math.radians(12.0))
    box(mb, crx0 + 0.65,  1.48, zc + 0.02, 1.30, 0.07, 2.46, 'steel_dark', rot=math.radians(-12.0))
    # Badge readers flanking doorway
    for dx_r in (-0.20, 0.20):
        box(mb, crx0 + dx_r, -1.88, zc + 1.18, 0.06, 0.12, 0.20, 'paint_black')
        box(mb, crx0 + dx_r + (0.035 if dx_r > 0 else -0.035), -1.88, zc + 1.32, 0.015, 0.04, 0.025, 'mcr_led_green')

    # High-contrast entry plaques (outside facing stairwell AND inside)
    sign(mb, "MAIN CONTROL ROOM", crx0 - 0.17, 0.0, zc + 3.25, 8.2, 0.56, 180.0, bg='paint_black', fg='paint_white', border='mcr_hazard_yellow')
    sign(mb, "UNITS 2 & 3  —  LEVEL 2", crx0 - 0.17, 0.0, zc + 2.75, 6.4, 0.34, 180.0, bg='paint_black', fg='mcr_hazard_yellow')
    sign(mb, "MAIN CONTROL ROOM  —  UNITS 2 & 3", crx0 + 0.17, 0.0, zc + 3.25, 8.6, 0.50, 0.0, bg='paint_black', fg='paint_white', border='mcr_trim_alum')

    # ================================================================ 3) DROPPED 3D ACOUSTIC GRID CEILING & EVEN LIGHTING
    box2(mb, crx0, cry0, crx1, cry1, zc + ceil_h, zc + ceil_h + 0.12, 'mcr_ceil_tile', bottom=True)
    # Recessed 3D aluminum T-bar ceiling grid (2.6 m bays)
    gx = crx0 + 1.5
    while gx < crx1 - 0.4:
        box(mb, gx, cym, zc + ceil_h - 0.04, 0.045, cry1 - cry0 - 0.2, 0.045, 'mcr_trim_alum')
        gx += 2.6
    gy = cry0 + 1.5
    while gy < cry1 - 0.4:
        box(mb, (crx0 + crx1) * 0.5, gy, zc + ceil_h - 0.04, crx1 - crx0 - 0.2, 0.045, 0.045, 'mcr_trim_alum')
        gy += 2.6

    # Recessed LED ceiling troffer housings + 8 cleanly spaced non-overlapping lights (zero Lumen flicker!)
    for ix in range(5):
        lx = crx0 + 4.5 + ix * 7.5
        for iy in range(4):
            ly = cry0 + 4.5 + iy * 8.3
            box(mb, lx, ly, zc + ceil_h - 0.055, 1.80, 0.65, 0.045, 'mcr_bench_dark')
            box(mb, lx, ly, zc + ceil_h - 0.070, 1.66, 0.52, 0.02, 'lamp')
    for lx in (-40.0, -28.0, -16.0):
        for ly in (-9.0, 9.0):
            light(lx, ly, zc + ceil_h - 0.55, 1450.0, 1450.0, (1.0, 0.97, 0.92))

    return layout
