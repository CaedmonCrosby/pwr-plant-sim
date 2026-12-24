"""Museum-Grade San Onofre (SONGS Units 2 & 3) Level 2 Main Control Room (`PlantMCR`).

Walkable, richly detailed nuclear power station Main Control Room built to match the
exact choreographed Reactor Operator & Senior Reactor Operator (SRO) positions:
  - Dual mirrored horseshoe main control boards (Unit 2 South, Unit 3 North) with:
      * Vintage sage-green hammertone steel vertical panels + charcoal angled benchboards
      * Sloped control aprons packed with J-handle switches, valve status jewels & guarded red SCRAM buttons
      * Analog edgewise & circular dial gauges, dual-pen strip-chart recorders & glowing CRT/SCADA monitors
      * Upper canted backlit Annunciator Alarm Tile Matrices (amber, white, green, red & dark tiles)
      * Bold labeled bays (REACTOR / CEA RODS, PRIMARY RCS & PZR, STEAM GEN / FW, TURBINE / GEN, ESF / EDG)
  - Raised SRO & STA Command Island overlooking both units with walnut U-desk, multi-monitor SCADA,
    red NRC ENS hotline phone & color-coded Emergency Operating Procedure (EOP) binder racks
  - Full-height East Wall Illuminated Plant Overview Mimic Wall (Units 2 & 3 reactor-to-230kV grid diagram)
  - Back-panel Engineered Safety Features (ESF) & Electrical Distribution cabinets along N/S perimeter
  - Glass-walled Shift Manager Office (NW) & Procedure Library / Shift Turnover Conference Alcove (SW)
  - Ergonomic wheeled operator chairs, "AT-THE-CONTROLS" safety-yellow floor perimeter, acoustic T-bar ceiling
    and calibrated non-glare troffer + indirect console lighting.
"""
import math
import random
from lib import *
from kit import light


def _console_bay(mb, cx, cy, z0, yaw_deg, width=2.55, label="RCS CONTROL", rng=None):
    """Build one complete detailed nuclear benchboard control bay in local frame (+X = front facing operator)."""
    if rng is None:
        rng = random.Random(42)
    loc = MB("mcr_bay")
    W = width
    # ---- 1) Heavy steel base kickplate & lower cabinet body (x: -0.95..+0.05)
    box2(loc, -0.95, -W * 0.5, 0.02, W * 0.5, 0.0, 0.14, 'mcr_bench_dark')
    box2(loc, -0.95, -W * 0.5, 0.08, W * 0.5, 0.14, 0.86, 'mcr_panel_sage')
    # ---- 2) Protruding sloped operator benchboard desk apron (x: +0.08..+0.62, z: 0.82..1.04)
    # Build sloped benchtop as solid stepped/angled slab with dark charcoal work surface & brushed aluminum nosing
    box2(loc, -0.95, -W * 0.5, 0.62, W * 0.5, 0.78, 0.86, 'mcr_bench_dark')
    # Sloped upper control apron (4-sided wedge rising from z=0.86 at x=0.62 to z=1.10 at x=0.06)
    p00 = (0.62, -W * 0.5 + 0.02, 0.86)
    p01 = (0.62,  W * 0.5 - 0.02, 0.86)
    p11 = (0.06,  W * 0.5 - 0.02, 1.12)
    p10 = (0.06, -W * 0.5 + 0.02, 1.12)
    loc.face([p00, p01, p11, p10], 'mcr_bench_charcoal')
    # Side cheeks of bench apron
    for sy_s, rev in ((-W * 0.5 + 0.02, False), (W * 0.5 - 0.02, True)):
        pts_c = [(0.62, sy_s, 0.86), (0.06, sy_s, 1.12), (0.06, sy_s, 0.86)]
        loc.face(pts_c[::-1] if rev else pts_c, 'mcr_panel_sage')
    # Brushed aluminum front wrist-rest rail
    box2(loc, 0.60, -W * 0.5, 0.65, W * 0.5, 0.83, 0.88, 'mcr_trim_alum')

    # Populate sloped benchboard with authentic J-handle pistol-grip switches, indicator jewels & guarded trip buttons!
    n_cols = max(5, int(W / 0.24))
    for ic in range(n_cols):
        yy = -W * 0.43 + (ic + 0.5) * (W * 0.86 / n_cols)
        for ir, (frac_x, kind) in enumerate(((0.22, 'switch'), (0.55, 'switch'), (0.82, 'lamp'))):
            xx = 0.62 - frac_x * 0.54
            zz = 0.86 + frac_x * 0.25
            if kind == 'switch':
                # Switch escutcheon plate + black pistol-grip J-handle + twin red/green valve position jewels above
                box(loc, xx, yy, zz + 0.004, 0.065, 0.065, 0.012, 'mcr_trim_alum')
                box(loc, xx, yy, zz + 0.016, 0.022, 0.052, 0.042, 'paint_black', rot=math.radians(rng.choice([-35, 0, 35])))
                box(loc, xx - 0.055, yy - 0.018, zz + 0.026, 0.018, 0.018, 0.016, 'mcr_led_red' if rng.random() < 0.45 else 'mcr_led_green')
                box(loc, xx - 0.055, yy + 0.018, zz + 0.026, 0.018, 0.018, 0.016, 'mcr_led_green' if rng.random() < 0.55 else 'mcr_led_amber')
            else:
                # Top row backlit pushbuttons / guarded scram button on select bays
                if ic == 0 and ("REACTOR" in label or "TURBINE" in label):
                    # Guarded red SCRAM / TRIP pushbutton inside yellow flip shroud!
                    box(loc, xx, yy, zz + 0.005, 0.08, 0.08, 0.035, 'mcr_hazard_yellow')
                    cyl(loc, xx, yy, zz + 0.015, 0.024, 0.032, 10, 'mcr_led_red', cap_top=True)
                else:
                    lm = rng.choice(['mcr_led_green', 'mcr_led_green', 'mcr_led_amber', 'mcr_led_red', 'mcr_led_blue'])
                    box(loc, xx, yy, zz + 0.008, 0.032, 0.042, 0.018, lm)

    # ---- 3) Vertical Main Instrument Panel (x: -0.95..+0.08, z: 1.10..2.12)
    box2(loc, -0.95, -W * 0.5, 0.08, W * 0.5, 1.10, 2.12, 'mcr_panel_sage')
    # Vertical brushed-aluminum bay divider strips
    for sy_d in (-W * 0.5 + 0.015, W * 0.5 - 0.015):
        box(loc, 0.085, sy_d, 1.10, 0.02, 0.03, 1.02, 'mcr_trim_alum')
    # Horizontal instrument section sub-trim
    box(loc, 0.085, 0.0, 1.62, 0.018, W - 0.06, 0.024, 'mcr_trim_alum')

    # Populate Upper Vertical Face (z: 1.68..2.04) with analog dial gauges, edgewise vertical meters & digital LED readouts
    # Clean 1.8 cm+ layer separation between panel (0.08), bezel (0.105), dial face (0.125), and pointer/bar (0.142) -> ZERO Z-fighting!
    n_inst = max(4, int(W / 0.36))
    for k in range(n_inst):
        yy = -W * 0.42 + (k + 0.5) * (W * 0.84 / n_inst)
        if k % 3 == 0:
            # Square recessed black bezel + glowing white circular dial gauge + pointer needle
            box(loc, 0.095, yy, 1.72, 0.030, 0.22, 0.24, 'mcr_bench_dark')       # front at 0.110
            box(loc, 0.119, yy, 1.75, 0.016, 0.17, 0.18, 'mcr_dial_face')        # 0.111..0.127
            box(loc, 0.135, yy, 1.83, 0.012, 0.014, 0.075, 'paint_red', rot=0.0) # 0.129..0.141
        elif k % 3 == 1:
            # Dual vertical edgewise bar-graph meters with luminous green/amber bars
            for dy_m in (-0.06, 0.06):
                box(loc, 0.095, yy + dy_m, 1.70, 0.030, 0.09, 0.28, 'mcr_bench_dark')
                box(loc, 0.119, yy + dy_m, 1.72, 0.016, 0.055, 0.23, 'mcr_dial_face')
                bar_h = rng.uniform(0.08, 0.19)
                box(loc, 0.135, yy + dy_m, 1.73, 0.012, 0.022, bar_h, 'mcr_led_green' if bar_h < 0.16 else 'mcr_led_amber')
        else:
            # Digital Process Indicator readout box
            box(loc, 0.095, yy, 1.74, 0.030, 0.24, 0.18, 'mcr_bench_dark')
            box(loc, 0.120, yy, 1.78, 0.016, 0.18, 0.09, rng.choice(['mcr_crt_green', 'mcr_crt_cyan', 'mcr_led_amber']))

    # Populate Lower Vertical Face (z: 1.18..1.58) with CRT/SCADA Plant Process Monitor + Dual-Pen Strip Chart Recorders!
    # Left: glowing Plant Process Computer CRT/LCD monitor
    box(loc, 0.100, -W * 0.23, 1.22, 0.040, 0.56, 0.36, 'mcr_bench_dark')         # front at 0.120
    box(loc, 0.131, -W * 0.23, 1.25, 0.016, 0.48, 0.29, rng.choice(['mcr_crt_cyan', 'mcr_crt_green'])) # 0.123..0.139
    # Right: two nuclear paper strip-chart recorders with illuminated paper windows!
    for yc in (W * 0.12, W * 0.34):
        box(loc, 0.100, yc, 1.22, 0.040, 0.32, 0.34, 'mcr_bench_dark')            # front at 0.120
        box(loc, 0.131, yc, 1.25, 0.016, 0.25, 0.27, 'mcr_paper_chart')           # 0.123..0.139
        # Trace ink lines cleanly proud of chart paper (0.141..0.151)
        box(loc, 0.146, yc - 0.04, 1.26, 0.010, 0.008, 0.24, 'paint_red')
        box(loc, 0.146, yc + 0.04, 1.26, 0.010, 0.008, 0.24, 'paint_blue')

    # ---- 4) Upper Canted Backlit Annunciator Alarm Lightbox Hood (z: 2.12..2.68, overhangs forward +0.28 m!)
    box2(loc, -0.95, -W * 0.5, 0.28, W * 0.5, 2.12, 2.68, 'mcr_bench_dark')
    box2(loc, 0.282, -W * 0.5, 0.325, W * 0.5, 2.64, 2.70, 'mcr_trim_alum')
    # 3 rows x 8 columns of backlit annunciator alarm windows cleanly proud of hood face (0.284..0.312 -> ZERO Z-fighting!)
    a_cols = max(6, int(W / 0.28))
    a_rows = 3
    tw = (W - 0.18) / a_cols
    th = 0.14
    for r in range(a_rows):
        zz = 2.18 + r * (th + 0.025)
        for c in range(a_cols):
            yy = -W * 0.5 + 0.09 + (c + 0.5) * tw
            rv = rng.random()
            if rv < 0.62:
                tm = 'mcr_tile_off'
            elif rv < 0.80:
                tm = 'mcr_tile_white'
            elif rv < 0.92:
                tm = 'mcr_tile_amber'
            elif rv < 0.985:
                tm = 'mcr_tile_green'
            else:
                tm = 'mcr_tile_red'
            box(loc, 0.298, yy, zz, 0.026, tw - 0.022, th - 0.014, tm)

    # Bold high-contrast bay header placard mounted atop annunciator hood
    sign(loc, label, 0.32, 0.0, 2.86, W - 0.12, 0.28, 0.0, bg='paint_black', fg='paint_yellow', border='mcr_trim_alum')
    mb.merge(loc, cx, cy, z0, math.radians(yaw_deg))


def _operator_chair(mb, x, y, z0, yaw_deg=0.0):
    """Sculpted ergonomic high-back nuclear control room swivel chair (contoured waterfall cushion, lumbar back, headrest, chrome gas lift & casters)."""
    loc = MB("mcr_chair")
    # Chrome pneumatic center column + heavy 5-star angled aluminum spider base with hooded dual-wheel casters
    cyl(loc, 0.0, 0.0, 0.09, 0.032, 0.34, 10, 'steel_galv', cap_top=True)
    cyl(loc, 0.0, 0.0, 0.14, 0.044, 0.14, 10, 'paint_black', cap_top=True)
    for k in range(5):
        a = 2.0 * math.pi * k / 5.0
        ca, sa = math.cos(a), math.sin(a)
        strut(loc, (0.0, 0.0, 0.115), (0.31 * ca, 0.31 * sa, 0.062), 0.022, 'steel_dark')
        cyl(loc, 0.31 * ca, 0.31 * sa, 0.004, 0.028, 0.056, 8, 'rubber', cap_top=True)
        box(loc, 0.31 * ca, 0.31 * sa, 0.048, 0.058, 0.042, 0.022, 'steel_dark', rot=a)
    # Tilt-mechanism housing under seat
    box(loc, -0.02, 0.0, 0.39, 0.22, 0.18, 0.055, 'steel_dark')
    # Contoured multi-part seat pan with rounded front waterfall knee-bolster & side bolsters
    box(loc, -0.01, 0.0, 0.435, 0.44, 0.48, 0.068, 'mcr_chair_fabric')
    tube(loc, [(0.21, -0.22, 0.465), (0.21, 0.22, 0.465)], 0.034, 8, 'mcr_chair_fabric')
    for sy_b in (-0.23, 0.23):
        box(loc, -0.01, sy_b, 0.455, 0.42, 0.05, 0.055, 'mcr_chair_fabric')
    # Curved steel spine bracket + contoured lumbar backrest + upper shoulder bolster + headrest pillow
    strut(loc, (-0.12, 0.0, 0.41), (-0.24, 0.0, 0.56), 0.032, 'steel_dark')
    box(loc, -0.22, 0.0, 0.50, 0.075, 0.44, 0.28, 'mcr_chair_fabric')
    box(loc, -0.24, 0.0, 0.76, 0.070, 0.42, 0.28, 'mcr_chair_fabric')
    box(loc, -0.21, 0.0, 0.59, 0.045, 0.36, 0.10, 'mcr_chair_fabric')  # lumbar pillow
    box(loc, -0.23, 0.0, 1.06, 0.065, 0.28, 0.13, 'leather_dark')      # upholstered headrest
    for sx_h in (-0.07, 0.07):
        cyl(loc, -0.24, sx_h, 1.01, 0.010, 0.07, 6, 'steel_galv', cap_top=True)
    # T-shaped adjustable steel armrests with padded leather caps
    for sy_a in (-0.27, 0.27):
        box(loc, -0.02, sy_a, 0.46, 0.045, 0.036, 0.22, 'steel_dark')
        box(loc, 0.02, sy_a, 0.675, 0.31, 0.068, 0.036, 'leather_dark')
    mb.merge(loc, x, y, z0, math.radians(yaw_deg))


def _desk_phone_and_binders(mb, x, y, z_top, yaw_deg=0.0):
    """Realistic MCR desk telephone, operator headset stand, open EOP procedure binder, clipboard & coffee mug."""
    loc = MB("mcr_props")
    # Industrial multi-line desk phone with angled keypad bezel & curved handset
    box(loc, 0.0, -0.24, 0.0, 0.22, 0.20, 0.065, 'paint_black')
    box(loc, -0.04, -0.24, 0.065, 0.08, 0.16, 0.035, 'mcr_bench_dark')
    box(loc, 0.02, -0.24, 0.066, 0.09, 0.11, 0.012, 'mcr_crt_cyan')
    box(loc, -0.08, -0.24, 0.082, 0.055, 0.23, 0.038, 'paint_black')
    # Open Emergency Operating Procedure (EOP) 3-ring binder with white pages & red cover
    box(loc, 0.02, 0.18, 0.0, 0.32, 0.48, 0.018, 'paint_red')
    box(loc, 0.02, 0.07, 0.018, 0.28, 0.20, 0.020, 'paint_white')
    box(loc, 0.02, 0.29, 0.018, 0.28, 0.20, 0.020, 'paint_white')
    cyl(loc, 0.02, 0.18, 0.018, 0.012, 0.26, 6, 'steel_galv', cap_top=True)
    # Ceramic plant-logo coffee mug
    cyl(loc, -0.14, 0.48, 0.0, 0.044, 0.105, 12, 'paint_white', cap_top=True)
    cyl(loc, -0.14, 0.48, 0.095, 0.036, 0.012, 10, 'wood_dark', cap_top=True)
    # Operator communications headset resting beside binder
    box(loc, -0.14, -0.02, 0.0, 0.08, 0.08, 0.015, 'steel_dark')
    cyl(loc, -0.14, -0.02, 0.015, 0.010, 0.22, 8, 'steel_galv', cap_top=True)
    box(loc, -0.14, -0.02, 0.22, 0.04, 0.16, 0.03, 'paint_black')
    for dy_e in (-0.075, 0.075):
        cyl(loc, -0.14, -0.02 + dy_e, 0.14, 0.036, 0.045, 10, 'leather_dark', cap_top=True)
    mb.merge(loc, x, y, z_top, math.radians(yaw_deg))


def _wall_clock(mb, x, y, z, yaw_deg=0.0):
    """Large synchronized nuclear station wall clock (brushed bezel, white dial, bold hands, digital UTC strip below)."""
    loc = MB("mcr_clk")
    # Cylindrical bezel & dial facing +X (matches sign() convention for yaw_deg!)
    tube(loc, [(0.0, 0.0, 0.0), (0.055, 0.0, 0.0)], 0.28, 20, 'steel_dark', caps=True)
    tube(loc, [(0.052, 0.0, 0.0), (0.066, 0.0, 0.0)], 0.245, 20, 'mcr_dial_face', caps=True)
    # Center pin + hour, minute & red second hands
    box(loc, 0.069, 0.0, 0.065, 0.008, 0.016, 0.13, 'paint_black')
    box(loc, 0.070, 0.075, 0.0, 0.008, 0.16, 0.014, 'paint_black')
    box(loc, 0.072, -0.055, -0.055, 0.006, 0.14, 0.008, 'paint_red')
    # Red LED synchronized UTC time strip mounted directly underneath analog clock
    box(loc, 0.025, 0.0, -0.36, 0.05, 0.44, 0.11, 'paint_black')
    box(loc, 0.052, 0.0, -0.36, 0.012, 0.36, 0.065, 'mcr_led_red')
    mb.merge(loc, x, y, z, math.radians(yaw_deg))


def _scada_workstation(mb, x, y, z_top, yaw_deg=0.0, triple=False):
    """Multi-monitor backlit nuclear SCADA workstation + keyboard + mouse + procedure binder."""
    loc = MB("scada_ws")
    offsets = (-0.54, 0.0, 0.54) if triple else (-0.28, 0.28)
    for idx, oy in enumerate(offsets):
        ang_m = math.radians(14.0 if oy < -0.1 else (-14.0 if oy > 0.1 else 0.0))
        # Stand + bezel + glowing CRT/LCD screen
        box(loc, -0.12, oy, 0.0, 0.16, 0.18, 0.02, 'mcr_bench_dark')
        box(loc, -0.15, oy, 0.02, 0.04, 0.06, 0.16, 'steel_dark')
        box(loc, -0.12, oy, 0.12, 0.04, 0.50, 0.32, 'mcr_bench_dark', rot=ang_m)
        box(loc, -0.095, oy, 0.145, 0.012, 0.45, 0.27, 'mcr_crt_cyan' if idx % 2 == 0 else 'mcr_crt_green', rot=ang_m)
    # Keyboard & mouse
    box(loc, 0.16, -0.04, 0.0, 0.16, 0.44, 0.022, 'paint_black')
    box(loc, 0.16,  0.26, 0.0, 0.10, 0.065, 0.024, 'paint_black')
    mb.merge(loc, x, y, z_top, math.radians(yaw_deg))


def _horseshoe_unit(mb, unit_num, cy_center, zc, rng):
    """Build one complete 5-bay wrap-around horseshoe control console centered around cy_center.
    Operators stand cleanly inside at x = -32.2..-31.7 facing East/NE/SE; West side stays 100% open!"""
    u_tag = "U%d" % unit_num
    # 5 angled & front bays wrapping cleanly around (-31.7, cy_center):
    #   Bay 0 (NW wing), Bay 1 (NE diagonal), Bay 2 (East Front center), Bay 3 (SE diagonal), Bay 4 (SW wing)
    # Remember: _console_bay local +X faces the operator!
    # At y = cy_center + 4.4 (North wing), operator is South (-Y), so yaw = -90 deg.
    # At x = -28.8 (East center), operator is West (-X), so yaw = 180 deg.
    bays = [
        (-34.2, cy_center + 4.4, -90.0, 2.55, "%s ELECTRICAL / EDG 4.16kV" % u_tag),
        (-30.5, cy_center + 3.4, -135.0, 2.55, "%s STEAM GEN & FEEDWATER" % u_tag),
        (-28.8, cy_center,        180.0, 2.75, "%s REACTOR & CEA RODS" % u_tag),
        (-30.5, cy_center - 3.4,  135.0, 2.55, "%s PRIMARY RCS & PZR" % u_tag),
        (-34.2, cy_center - 4.4,   90.0, 2.55, "%s TURBINE / GENERATOR" % u_tag),
    ]
    for (bx, by, yaw, w, lbl) in bays:
        _console_bay(mb, bx, by, zc + 0.04, yaw, width=w, label=lbl, rng=rng)

    # Rear vertical back-panel safety / relay boards behind the horseshoe (at x = -26.8, facing East toward SRO; clean 2 cm+ step separation!)
    for dy_b, lbl_b in ((-2.4, "%s ENGINEERED SAFETY FEATURES" % u_tag), (2.4, "%s RADIATION & CONTAINMENT MON" % u_tag)):
        box2(mb, -27.20, cy_center + dy_b - 1.9, -26.30, cy_center + dy_b + 1.9, zc + 0.04, zc + 2.48, 'mcr_panel_sage')
        box2(mb, -26.29, cy_center + dy_b - 1.85, -26.24, cy_center + dy_b + 1.85, zc + 1.35, zc + 2.15, 'mcr_bench_dark')
        for ic in range(5):
            yy = cy_center + dy_b - 1.45 + ic * 0.72
            box(mb, -26.21, yy, zc + 1.50, 0.024, 0.48, 0.52, 'mcr_crt_green' if ic % 2 == 0 else 'mcr_dial_face')
        sign(mb, lbl_b, -26.20, cy_center + dy_b, zc + 2.66, 3.6, 0.28, 0.0, bg='paint_black', fg='paint_yellow', border='mcr_trim_alum')

    # Reactor Operator swivel chairs tucked neatly in front of the bays (clear of NPC walking waypoints!)
    _operator_chair(mb, -30.5, cy_center + 1.6, zc + 0.04, yaw_deg=15.0)
    _operator_chair(mb, -30.5, cy_center - 1.6, zc + 0.04, yaw_deg=-15.0)
    _operator_chair(mb, -34.2, cy_center + 2.6, zc + 0.04, yaw_deg=90.0)
    _operator_chair(mb, -34.2, cy_center - 2.6, zc + 0.04, yaw_deg=-90.0)

    # Central Reactor Operator Log / EOP Reference Table tucked cleanly in the horseshoe center-west (leaves wide walkways!)
    box2(mb, -35.1, cy_center - 1.15, -33.7, cy_center + 1.15, zc + 0.04, zc + 0.76, 'mcr_bench_charcoal')
    box2(mb, -35.2, cy_center - 1.22, -33.6, cy_center + 1.22, zc + 0.76, zc + 0.82, 'mcr_desk_walnut')
    _desk_phone_and_binders(mb, -34.4, cy_center - 0.35, zc + 0.82, yaw_deg=0.0)
    # Anti-fatigue black rubber standing mat in front of main reactor & turbine boards
    box(mb, -29.8, cy_center, zc + 0.042, 0.90, 4.4, 0.012, 'rubber')

    # Overhead static Unit MW / Tavg / PZR digital status marquee suspended above the horseshoe center
    box(mb, -31.8, cy_center, zc + 3.45, 0.24, 5.4, 0.52, 'mcr_bench_dark')
    for sy_h in (-2.2, 2.2):
        cyl(mb, -31.8, cy_center + sy_h, zc + 3.96, 0.025, 0.30, 8, 'steel_galv', cap_top=True)
    sign(mb, "UNIT %d   |   1,127 MWe   |   Tavg 582 F   |   PZR 2250 PSIA" % unit_num,
         -31.93, cy_center, zc + 3.71, 5.2, 0.34, 180.0, bg='paint_black', fg='mcr_led_green', border='mcr_trim_alum')
    sign(mb, "UNIT %d   |   1,127 MWe   |   100.0%% RTP   |   MODE 1" % unit_num,
         -31.67, cy_center, zc + 3.71, 5.2, 0.34,   0.0, bg='paint_black', fg='mcr_led_green', border='mcr_trim_alum')

    # Safety-yellow NRC "AT-THE-CONTROLS" floor boundary marking around the horseshoe entrance!
    box(mb, -36.5, cy_center, zc + 0.044, 0.14, 9.2, 0.008, 'mcr_hazard_yellow')
    # Subtle warm/cool task downlight over the horseshoe center
    light(-31.8, cy_center, zc + 3.65, 1350.0, 900.0, (0.96, 0.98, 1.0))


def _plant_overview_mimic_wall(mb, x_wall, cym, zc):
    """Full-height 16 m backlit Plant Overview Status & Mimic Wall along the East wall (facing West, zero Z-fighting!)."""
    w = 16.0
    # Dark obsidian housing (x_wall-0.34..x_wall) + clean 4-piece aluminum border frame + proud black glass backplane (x_wall-0.385..-0.355)
    box2(mb, x_wall - 0.34, cym - w * 0.5, x_wall, cym + w * 0.5, zc + 0.55, zc + 3.65, 'mcr_bench_dark')
    box2(mb, x_wall - 0.385, cym - w * 0.5 - 0.06, x_wall - 0.345, cym - w * 0.49, zc + 0.55, zc + 3.65, 'mcr_trim_alum')
    box2(mb, x_wall - 0.385, cym + w * 0.49, x_wall - 0.345, cym + w * 0.5 + 0.06, zc + 0.55, zc + 3.65, 'mcr_trim_alum')
    box2(mb, x_wall - 0.385, cym - w * 0.5 - 0.06, x_wall - 0.345, cym + w * 0.5 + 0.06, zc + 0.55, zc + 0.63, 'mcr_trim_alum')
    box2(mb, x_wall - 0.385, cym - w * 0.5 - 0.06, x_wall - 0.345, cym + w * 0.5 + 0.06, zc + 3.57, zc + 3.65, 'mcr_trim_alum')
    # Black glass display backplane cleanly proud of housing at x_wall - 0.375 .. x_wall - 0.345
    box2(mb, x_wall - 0.375, cym - w * 0.48, x_wall - 0.345, cym + w * 0.48, zc + 0.70, zc + 3.30, 'paint_black')
    # Illuminated Unit 2 (South) & Unit 3 (North) stylized PWR NSSS -> Turbine -> 230 kV Grid mimic schematics cleanly at x_wall - 0.405!
    for sgn, u_lbl in ((-1.0, "UNIT 2  —  1,127 MWe  100.0% POWER"), (1.0, "UNIT 3  —  1,127 MWe  100.0% POWER")):
        yc = cym + sgn * 3.8
        box(mb, x_wall - 0.405, yc - 2.2, zc + 1.45, 0.026, 0.85, 1.20, 'mcr_led_blue')
        box(mb, x_wall - 0.405, yc - 1.2, zc + 2.25, 0.026, 1.25, 0.07, 'mcr_led_amber')
        box(mb, x_wall - 0.405, yc - 1.2, zc + 1.65, 0.026, 1.25, 0.07, 'mcr_led_blue')
        box(mb, x_wall - 0.405, yc - 0.3, zc + 1.40, 0.026, 0.65, 1.35, 'mcr_crt_cyan')
        box(mb, x_wall - 0.405, yc + 0.65, zc + 2.45, 0.026, 1.35, 0.07, 'mcr_tile_white')
        box(mb, x_wall - 0.405, yc + 1.55, zc + 1.95, 0.026, 1.10, 0.72, 'mcr_crt_green')
        box(mb, x_wall - 0.405, yc + 2.55, zc + 2.25, 0.026, 0.95, 0.07, 'mcr_led_green')
        box(mb, x_wall - 0.405, yc + 3.05, zc + 1.55, 0.026, 0.32, 1.30, 'mcr_led_green')
        sign(mb, u_lbl, x_wall - 0.425, yc, zc + 3.02, 6.8, 0.34, 180.0, bg='paint_black', fg='mcr_led_green', border='mcr_trim_alum')
    # Central Plant Grid / Seismic / Meteorological digital status strip
    box(mb, x_wall - 0.405, cym, zc + 1.10, 0.026, 1.45, 1.85, 'mcr_crt_cyan')
    sign(mb, "SONGS UNITS 2 & 3  —  INTEGRATED PLANT OVERVIEW", x_wall - 0.425, cym, zc + 3.52, 11.5, 0.38, 180.0,
         bg='paint_black', fg='paint_yellow', border='mcr_trim_alum')


def build_mcr(mb, cx=-35.0, cy=0.0, z0=10.0, rng=None):
    """Build the complete, walkable, high-detail San Onofre Level 2 Main Control Room inside Control Building."""
    if rng is None:
        rng = random.Random(2026)
    sx, sy = 56.0, 36.0
    x0, x1 = cx - sx / 2.0, cx + sx / 2.0   # -63.0 .. -7.0
    y0, y1 = cy - sy / 2.0, cy + sy / 2.0   # -18.0 .. +18.0
    zc = z0 + 11.0                          #  21.0 m (Level 2 floor)
    ceil_h = 4.20                           #  25.20 m ceiling

    crx0, crx1 = x0 + 16.0, x1 - 1.0        # -47.0 .. -8.0 (39.0 m long)
    cry0, cry1 = y0 + 1.0,  y1 - 1.0        # -17.0 .. +17.0 (34.0 m wide)
    cym = (cry0 + cry1) * 0.5               #   0.0

    layout = dict(
        floor_z=zc,
        bounds=[crx0, cry0, crx1, cry1],
        spawn_control=dict(x=-44.8, y=0.0, z=zc + 1.1, yaw_blender=0.0),
        bays=[],
    )

    # ================================================================ 1) FLOOR & PERIMETER WALLS
    box2(mb, crx0, cry0, crx1, cry1, zc, zc + 0.04, 'mcr_carpet_slate')
    # Technical raised-floor tile walkway border around perimeter & central east-west aisle
    box2(mb, crx0 + 0.1, cry0 + 0.1, crx1 - 0.1, cry0 + 1.4, zc + 0.04, zc + 0.050, 'tile_floor')
    box2(mb, crx0 + 0.1, cry1 - 1.4, crx1 - 0.1, cry1 - 0.1, zc + 0.04, zc + 0.050, 'tile_floor')
    box2(mb, crx1 - 1.8, cry0 + 0.1, crx1 - 0.1, cry1 - 0.1, zc + 0.04, zc + 0.050, 'tile_floor')
    box2(mb, crx0 + 0.1, -2.0, -24.0, 2.0, zc + 0.04, zc + 0.048, 'tile_floor')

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

    for px in (-41.0, -33.0, -25.0, -17.0, -9.5):
        box(mb, px, cry0 + 0.16, zc + 0.04, 0.45, 0.24, ceil_h - 0.04, 'mcr_wall_acoustic')
        box(mb, px, cry1 - 0.16, zc + 0.04, 0.45, 0.24, ceil_h - 0.04, 'mcr_wall_acoustic')
    for py in (-10.0, -3.5, 3.5, 10.0):
        box(mb, crx1 - 0.16, py, zc + 0.04, 0.24, 0.45, ceil_h - 0.04, 'mcr_wall_acoustic')

    # ================================================================ 2) WEST SECURITY ENTRY PARTITION & OPEN DOUBLE DOORS
    box2(mb, crx0 - 0.16, cry0, crx0 + 0.16, -4.2, zc, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, crx0 - 0.16,  4.2, crx0 + 0.16, cry1, zc, zc + ceil_h, 'mcr_wall_acoustic')
    for sg in (-1.0, 1.0):
        ya = min(sg * 4.2, sg * 1.65)
        yb = max(sg * 4.2, sg * 1.65)
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc, zc + 1.05, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.16, ya, crx0 + 0.16, yb, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
        box2(mb, crx0 - 0.04, ya + 0.06, crx0 + 0.04, yb - 0.06, zc + 1.05, zc + 2.55, 'glass')
        for ym in (ya, (ya + yb) * 0.5, yb):
            box(mb, crx0, ym, zc + 1.05, 0.14, 0.08, 1.50, 'mcr_trim_alum')
    box2(mb, crx0 - 0.16, -1.65, crx0 + 0.16, 1.65, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
    box(mb, crx0, -1.65, zc, 0.36, 0.10, 2.55, 'mcr_bench_dark')
    box(mb, crx0,  1.65, zc, 0.36, 0.10, 2.55, 'mcr_bench_dark')
    box(mb, crx0,  0.00, zc + 2.52, 0.36, 3.40, 0.10, 'mcr_bench_dark')
    box(mb, crx0 + 0.65, -1.48, zc + 0.02, 1.30, 0.07, 2.46, 'steel_dark', rot=math.radians(12.0))
    box(mb, crx0 + 0.65,  1.48, zc + 0.02, 1.30, 0.07, 2.46, 'steel_dark', rot=math.radians(-12.0))
    for dx_r in (-0.20, 0.20):
        box(mb, crx0 + dx_r, -1.88, zc + 1.18, 0.06, 0.12, 0.20, 'paint_black')
        box(mb, crx0 + dx_r + (0.035 if dx_r > 0 else -0.035), -1.88, zc + 1.32, 0.015, 0.04, 0.025, 'mcr_led_green')

    sign(mb, "MAIN CONTROL ROOM", crx0 - 0.17, 0.0, zc + 3.25, 8.2, 0.56, 180.0, bg='paint_black', fg='paint_white', border='mcr_hazard_yellow')
    sign(mb, "UNITS 2 & 3  —  LEVEL 2", crx0 - 0.17, 0.0, zc + 2.75, 6.4, 0.34, 180.0, bg='paint_black', fg='mcr_hazard_yellow')
    sign(mb, "MAIN CONTROL ROOM  —  UNITS 2 & 3", crx0 + 0.17, 0.0, zc + 3.25, 8.6, 0.50, 0.0, bg='paint_black', fg='paint_white', border='mcr_trim_alum')

    # ================================================================ 3) UNIT 2 & UNIT 3 HORSESHOE CONTROL BOARDS
    _horseshoe_unit(mb, 2, -8.8, zc, rng)
    _horseshoe_unit(mb, 3,  8.8, zc, rng)

    # ================================================================ 4) RAISED SRO & STA COMMAND ISLAND (x = -23.0 .. -16.0)
    # Kept cleanly clear of SRO standing waypoint (-21.2, 0.0) & exit (-25.2, 0.0)!
    box2(mb, -22.6, -4.4, -15.6, 4.4, zc + 0.04, zc + 0.12, 'mcr_bench_dark')
    box2(mb, -22.5, -4.3, -15.7, 4.3, zc + 0.12, zc + 0.135, 'mcr_carpet_slate')
    # Subtle yellow nosing strip around raised SRO dais
    box(mb, -22.62, 0.0, zc + 0.125, 0.08, 8.8, 0.015, 'mcr_hazard_yellow')

    # U-Shaped Satin Walnut & Charcoal SRO Command Desk positioned at x = -19.5 .. -16.5 (leaves x=-21.2 open!)
    zt = zc + 0.135
    # Main east-facing/west-facing walnut command console
    box2(mb, -19.2, -3.4, -18.2, 3.4, zt, zt + 0.76, 'mcr_bench_charcoal')
    box2(mb, -19.3, -3.5, -18.1, 3.5, zt + 0.76, zt + 0.82, 'mcr_desk_walnut')
    # North & South return wings
    for sy_w in (-3.1, 3.1):
        box2(mb, -21.0, sy_w - 0.42, -19.2, sy_w + 0.42, zt, zt + 0.76, 'mcr_bench_charcoal')
        box2(mb, -21.1, sy_w - 0.48, -19.2, sy_w + 0.48, zt + 0.76, zt + 0.82, 'mcr_desk_walnut')
    # Triple-monitor SCADA workstation + dual-monitor STA workstation + Red NRC ENS hotline phone!
    _scada_workstation(mb, -18.7, -1.6, zt + 0.82, yaw_deg=180.0, triple=True)
    _scada_workstation(mb, -18.7,  1.6, zt + 0.82, yaw_deg=180.0, triple=True)
    # Red NRC Emergency Notification System (ENS) hotline phone + colored EOP binder rack + operator props!
    box(mb, -18.8, 0.0, zt + 0.82, 0.22, 0.20, 0.09, 'paint_red')
    box(mb, -18.8, 0.0, zt + 0.91, 0.06, 0.24, 0.04, 'paint_red')
    _desk_phone_and_binders(mb, -20.1, 3.1, zt + 0.82, yaw_deg=90.0)
    for ib, bmat in enumerate(('paint_red', 'paint_red', 'mcr_hazard_yellow', 'mcr_hazard_yellow', 'steel_paint_blue', 'steel_paint_blue', 'paint_white')):
        box(mb, -20.2 + ib * 0.11, -3.1, zt + 0.82, 0.075, 0.26, 0.31, bmat)
    # SRO & STA executive swivel chairs
    _operator_chair(mb, -17.3, -1.5, zt, yaw_deg=180.0)
    _operator_chair(mb, -17.3,  1.5, zt, yaw_deg=180.0)
    sign(mb, "SHIFT SUPERVISOR (SRO) COMMAND", -19.32, 0.0, zt + 0.48, 3.8, 0.26, 180.0, bg='paint_black', fg='paint_yellow', border='mcr_trim_alum')

    # Synchronized Station Wall Clocks (East Mimic Wall flanks + West Entry Header)
    _wall_clock(mb, crx1 - 0.18, -11.5, zc + 3.05, yaw_deg=180.0)
    _wall_clock(mb, crx1 - 0.18,  11.5, zc + 3.05, yaw_deg=180.0)
    _wall_clock(mb, crx0 + 0.18,   0.0, zc + 3.82, yaw_deg=  0.0)

    # ================================================================ 5) EAST WALL ILLUMINATED PLANT OVERVIEW MIMIC WALL
    _plant_overview_mimic_wall(mb, crx1 - 0.10, cym, zc)

    # ================================================================ 6) PERIMETER AUXILIARY CABINETS, SHIFT MANAGER OFFICE & PROCEDURE LIBRARY
    # North & South perimeter auxiliary instrumentation / protection relay racks (x = -24..-12, clean 2 cm+ layer offsets!)
    for sgn, p_lbl in ((-1.0, "UNIT 2 PLANT PROTECTION SYSTEM (PPS)"), (1.0, "UNIT 3 PLANT PROTECTION SYSTEM (PPS)")):
        yw = cry0 + 0.85 if sgn < 0 else cry1 - 0.85
        yaw_p = 90.0 if sgn < 0 else -90.0
        for kx in range(5):
            rx = -23.5 + kx * 2.4
            box(mb, rx, yw, zc + 0.05, 2.25, 0.95, 2.25, 'mcr_panel_sage')
            box(mb, rx, yw - sgn * 0.495, zc + 1.35, 1.85, 0.032, 0.65, 'mcr_bench_dark')
            for il in range(6):
                box(mb, rx - 0.75 + il * 0.30, yw - sgn * 0.525, zc + 1.65, 0.08, 0.020, 0.06,
                    'mcr_led_green' if il != 3 else 'mcr_led_amber')
        sign(mb, p_lbl, -18.7, yw - sgn * 0.54, zc + 2.52, 7.6, 0.32, yaw_p, bg='paint_black', fg='paint_white', border='mcr_trim_alum')

    # NW Corner: Glass-walled Shift Manager Office (x = -46.6..-39.5, y = +9.2..+16.6)
    box2(mb, -39.6, 9.2, -39.4, 16.8, zc + 0.04, zc + 1.05, 'mcr_wall_acoustic')
    box2(mb, -39.6, 9.2, -39.4, 16.8, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, -39.53, 9.3, -39.47, 16.7, zc + 1.05, zc + 2.55, 'glass')
    for ym_o in (9.3, 11.15, 13.0, 14.85, 16.7):
        box(mb, -39.50, ym_o, zc + 1.05, 0.14, 0.07, 1.50, 'mcr_trim_alum')
    box2(mb, -46.8, 9.1, -42.0, 9.3, zc + 0.04, zc + 1.05, 'mcr_wall_acoustic')
    box2(mb, -46.8, 9.1, -42.0, 9.3, zc + 2.55, zc + ceil_h, 'mcr_wall_acoustic')
    box2(mb, -46.7, 9.17, -42.1, 9.23, zc + 1.05, zc + 2.55, 'glass')
    for xm_o in (-46.7, -44.4, -42.1):
        box(mb, xm_o, 9.20, zc + 1.05, 0.07, 0.14, 1.50, 'mcr_trim_alum')
    # Walnut desk, chair, desk props & wall whiteboard inside Shift Manager Office
    box2(mb, -44.2, 13.0, -42.4, 15.2, zc + 0.04, zc + 0.78, 'mcr_desk_walnut')
    _scada_workstation(mb, -43.3, 14.1, zc + 0.78, yaw_deg=0.0, triple=False)
    _desk_phone_and_binders(mb, -43.3, 13.3, zc + 0.78, yaw_deg=0.0)
    _operator_chair(mb, -44.6, 14.1, zc + 0.04, yaw_deg=0.0)
    box(mb, -43.2, 16.74, zc + 1.25, 2.8, 0.04, 1.25, 'mcr_trim_alum')
    box(mb, -43.2, 16.69, zc + 1.29, 2.68, 0.025, 1.13, 'paint_white')
    sign(mb, "SHIFT MANAGER OFFICE", -39.35, 13.0, zc + 2.82, 4.4, 0.30, 0.0, bg='paint_black', fg='paint_white', border='mcr_trim_alum')

    # SW Corner: Technical Reference Library, EOP Shelving, Coffee Credenza & Shift Turnover Table (x = -46.5..-39.5, y = -16.6..-9.2)
    box2(mb, -44.8, -14.0, -41.4, -11.4, zc + 0.04, zc + 0.76, 'mcr_bench_charcoal')
    box2(mb, -44.9, -14.1, -41.3, -11.3, zc + 0.76, zc + 0.82, 'mcr_desk_walnut')
    _desk_phone_and_binders(mb, -43.1, -12.7, zc + 0.82, yaw_deg=0.0)
    for cy_t in (-13.4, -12.0):
        _operator_chair(mb, -45.4, cy_t, zc + 0.04, yaw_deg=0.0)
        _operator_chair(mb, -40.8, cy_t, zc + 0.04, yaw_deg=180.0)
    # Crew Coffee & Hydration Credenza against west partition wall (x = -46.4, y = -9.6..-7.4)
    box2(mb, -46.7, -9.8, -45.9, -7.4, zc + 0.04, zc + 0.88, 'mcr_bench_charcoal')
    box2(mb, -46.75, -9.85, -45.85, -7.35, zc + 0.88, zc + 0.93, 'mcr_desk_walnut')
    cyl(mb, -46.25, -9.2, zc + 0.93, 0.14, 0.44, 14, 'steel_galv', cap_top=True)  # stainless coffee urn
    cyl(mb, -46.25, -8.6, zc + 0.93, 0.14, 0.44, 14, 'steel_galv', cap_top=True)  # hot water urn
    box(mb, -46.25, -7.9, zc + 0.93, 0.34, 0.36, 0.50, 'paint_white')             # chilled water dispenser
    cyl(mb, -46.25, -7.9, zc + 1.43, 0.13, 0.38, 12, 'glass_blue', cap_top=True)  # 5-gal water jug
    # Procedure bookcase along south wall
    for bx_s in (-45.0, -42.6, -40.2):
        box(mb, bx_s, cry0 + 0.55, zc + 0.05, 2.1, 0.55, 2.20, 'mcr_bench_dark')
        for sh_z in (0.45, 0.95, 1.45, 1.90):
            box(mb, bx_s, cry0 + 0.62, zc + sh_z, 1.9, 0.35, 0.32, rng.choice(['paint_red', 'steel_paint_blue', 'mcr_hazard_yellow', 'paint_white']))
    sign(mb, "TECHNICAL SPECIFICATIONS & EOP LIBRARY", -42.6, cry0 + 0.86, zc + 2.48, 6.8, 0.32, 90.0, bg='paint_black', fg='paint_yellow', border='mcr_trim_alum')

    # ================================================================ 7) DROPPED 3D ACOUSTIC GRID CEILING & EVEN LIGHTING
    # Clean non-overlapping vertical offsets: ceiling slab zc+ceil_h..+0.12, T-bars strictly below at zc+ceil_h-0.045..-0.005, troffers below T-bars!
    box2(mb, crx0, cry0, crx1, cry1, zc + ceil_h, zc + ceil_h + 0.12, 'mcr_ceil_tile', bottom=True)
    gx = crx0 + 1.5
    while gx < crx1 - 0.4:
        box(mb, gx, cym, zc + ceil_h - 0.042, 0.045, cry1 - cry0 - 0.2, 0.036, 'mcr_trim_alum')
        gx += 2.6
    gy = cry0 + 1.5
    while gy < cry1 - 0.4:
        box(mb, (crx0 + crx1) * 0.5, gy, zc + ceil_h - 0.042, crx1 - crx0 - 0.2, 0.045, 0.036, 'mcr_trim_alum')
        gy += 2.6

    # Recessed LED ceiling troffer housings + calibrated soft-white MCR lighting (no glare, zero Z-fighting!)
    for ix in range(5):
        lx = crx0 + 4.5 + ix * 7.5
        for iy in range(4):
            ly = cry0 + 4.5 + iy * 8.3
            box(mb, lx, ly, zc + ceil_h - 0.075, 1.80, 0.65, 0.030, 'mcr_bench_dark')
            box(mb, lx, ly, zc + ceil_h - 0.100, 1.66, 0.52, 0.020, 'lamp')
    for lx in (-42.0, -30.0, -18.5, -11.5):
        for ly in (-10.0, 0.0, 10.0):
            if lx == -30.0 and abs(ly) > 5.0:
                continue  # horseshoe task lights already cover (-31.8, +/-8.8)
            light(lx, ly, zc + ceil_h - 0.65, 1050.0, 1200.0, (1.0, 0.96, 0.90))

    return layout
