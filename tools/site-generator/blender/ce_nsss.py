"""Combustion Engineering 2x4 nuclear steam supply system layout (San Onofre 2/3 style):
one reactor vessel, two hot legs, two steam generators, four reactor coolant pumps, one pressurizer."""
import math
from lib import *
from kit2 import ring_seg
import equip

SG_R = 11.4          # plan distance RPV -> SG axis
ZN = 6.6             # elevation of the RPV nozzle belt centre-line above the containment floor
PUMP_DX = 6.4        # pump offset across the SG axis
RCP_Z0 = 2.6         # pump casing bottom elevation (see equip.rcp)
SG_ZB = 5.6          # channel head bottom elevation


def _pen(inn, x, y, z, ux, uy, r, L=0.7):
    """Steel penetration sleeve collar around a pipe passing through a concrete wall."""
    s = MB("pen")
    cyl(s, 0, 0, 0, r + 0.22, L, 28, 'steel_dark', cap_top=True, cap_bot=True)
    cyl(s, 0, 0, L - 0.04, r + 0.34, 0.08, 28, 'steel', cap_top=True)
    equip.merge_axis(inn, s, (x - ux * L / 2, y - uy * L / 2, z), (ux, uy, 0.0))


def build(inn, ext, cx, cy, Z, DECK, RI, mirror=1):
    P = lambda x, y, z: (x, y, z)
    # ---- Reactor Pressure Vessel: upper closure head + visible CRDM rods AND lower vessel in cavity!
    equip.place(inn, equip.rpv_head_assembly(), cx, cy, Z + 13.1)
    equip.place(inn, equip.reactor_cavity_vessel(), cx, cy, Z + 13.1)
    # Stainless-steel refueling cavity seal ring around RPV flange
    for i in range(32):
        a0 = 2 * math.pi * i / 32
        a1 = 2 * math.pi * (i + 1) / 32
        ring_seg(inn, cx, cy, Z + 12.75, 3.12, 3.85, 0.25, a0, a1, 'steel_galv', cap_top=True, cap_bot=True)
    # vessel nozzle penetrations through the primary shield (cavity wall radius 5.3)
    nozzles = []     # (angle_deg, kind)
    for d in (90, 270):
        nozzles.append((d, 'hot'))
    for d in (55, 125, 235, 305):
        nozzles.append((d, 'cold'))
    for d, kind in nozzles:
        a = math.radians(d)
        u = (math.cos(a), math.sin(a))
        _pen(inn, cx + 5.3 * u[0], cy + 5.3 * u[1], Z + ZN, u[0], u[1], 0.78 if kind == 'hot' else 0.52)

    sgs = []
    for k, d in enumerate((90, 270)):
        a = math.radians(d)
        u = (math.cos(a), math.sin(a))
        sx, sy = cx + SG_R * u[0], cy + SG_R * u[1]
        sgs.append((sx, sy, u, d))
        sg_lbl = "STEAM GENERATOR A" if k == 0 else "STEAM GENERATOR B"
        # steam generator (local -X = hot-leg inlet faces the reactor)
        equip.place(inn, equip.steam_generator(zb=SG_ZB, feed_deg=(-90 if d == 90 else 90)), sx, sy, Z, rot=a)
        # High-visibility yellow/black industrial identification collar band on SG upper shell (visible from Operating Deck!)
        cyl(inn, sx, sy, Z + DECK + 1.15, 3.53, 0.36, 40, 'paint_yellow', cap_top=False)
        sign(inn, sg_lbl, sx - 3.58, sy, Z + DECK + 1.85, 3.4, 0.42, 180.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')
        sign(inn, sg_lbl, sx + 3.58, sy, Z + DECK + 1.85, 3.4, 0.42,   0.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')
        # ---- hot leg: vessel nozzle -> SG inlet nozzle flange (with ASME red primary hot-leg ID collar bands!)
        p0 = (cx + 5.3 * u[0], cy + 5.3 * u[1], Z + ZN)
        p1 = (sx - 3.0 * u[0], sy - 3.0 * u[1], Z + SG_ZB + 1.0)
        mid = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2, Z + ZN - 0.1)
        equip.pipe(inn, [p0, mid, p1], 0.78, bend=2.0, seg=28, lag=0.08)
        # Red ASME hot-leg ID band around midpoint of hot leg
        ring_hl = MB("hlband")
        cyl(ring_hl, 0, 0, -0.22, 0.88, 0.44, 24, 'paint_red', cap_top=False)
        equip.merge_axis(inn, ring_hl, mid, (u[0], u[1], 0.0))
        # support rod hangers / snubbers on the hot leg
        for f in (0.3, 0.7):
            hx = p0[0] + (p1[0] - p0[0]) * f
            hy = p0[1] + (p1[1] - p0[1]) * f
            hz = Z + ZN - 0.8
            cyl(inn, hx, hy, Z + 0.0, 0.16, hz - Z, 10, 'steel_dark', cap_top=True)
            box(inn, hx, hy, hz - 0.1, 1.2, 1.2, 0.2, 'steel_dark', rot=a)
        # ---- steam outlets (2): up and out toward the east containment wall (yellow ASME main steam ID bands)
        top = Z + SG_ZB + 20.25 + 0.45
        for sgn in (-1, 1):
            yy = sy + sgn * 1.2 * (1 if u[1] > 0 else -1)
            wall_x = cx + math.sqrt(max(1.0, (RI - 0.3) ** 2 - (yy - cy) ** 2))
            equip.pipe(inn, [(sx, yy, top), (sx, yy, Z + 28.0), (wall_x, yy, Z + 28.0)], 0.52, bend=1.6, seg=24, lag=0.09)
            ring_ms = MB("msband")
            cyl(ring_ms, 0, 0, -0.22, 0.63, 0.44, 20, 'paint_yellow', cap_top=False)
            equip.merge_axis(inn, ring_ms, ((sx + wall_x) * 0.5, yy, Z + 28.0), (1.0, 0.0, 0.0))
            _pen(inn, wall_x, yy, Z + 28.0, 1.0, 0.0, 0.52)
            wx = cx + math.sqrt(max(1.0, (RI + 1.3) ** 2 - (yy - cy) ** 2))
            ext_x0 = wx
            equip.pipe(ext, [(ext_x0 - 0.4, yy, Z + 28.0), (ext_x0 + 4.0, yy, Z + 28.0)], 0.6, seg=20, lag=0.08)
        # ---- feedwater: side nozzle east -> wall penetration (below the deck, through the crane wall)
        fy = sy
        zf = Z + SG_ZB + 14.15 + 1.0
        feed_x = sx + 3.7
        wall_x = cx + math.sqrt(max(1.0, (RI - 0.3) ** 2 - (fy - cy) ** 2))
        equip.pipe(inn, [(feed_x, fy, zf), (wall_x, fy, zf)], 0.3, bend=1.5, seg=20, lag=0.06)
        _pen(inn, wall_x, fy, zf, 1.0, 0.0, 0.3)
        wx = cx + math.sqrt(max(1.0, (RI + 1.3) ** 2 - (fy - cy) ** 2))
        equip.pipe(ext, [(wx - 0.4, fy, zf), (wx + 4.0, fy, zf)], 0.34, seg=18, lag=0.06)

        # ---- reactor coolant pumps (2 per SG), suction legs drop from the SG outlets, discharge to the vessel
        for side in (-1, 1):
            t = (-u[1], u[0])
            px, py = sx + side * PUMP_DX * t[0], sy + side * PUMP_DX * t[1]
            equip.place(inn, equip.rcp(), px, py, Z, rot=a - math.pi / 2)
            rcp_id = "RCP-%d%s" % (k + 1, "A" if side < 0 else "B")
            sign(inn, rcp_id, px, py - (1.22 if d == 90 else -1.22), Z + 9.2, 1.7, 0.32,
                 -90.0 if d == 90 else 90.0, bg='paint_black', fg='paint_white', border='paint_yellow')
            # SG outlet nozzle plan position
            ox, oy = sx + side * 0.82 * t[0], sy + side * 0.82 * t[1]
            zo = Z + SG_ZB - 0.45
            suction = [(ox, oy, zo), (ox, oy, Z + 0.75), (px, py, Z + 0.75), (px, py, Z + RCP_Z0 - 0.55)]
            equip.pipe(inn, suction, 0.5, bend=1.2, seg=24, lag=0.07)
            # pump discharge -> RPV cold-leg nozzle (with blue ASME cold-leg band!)
            dd = 2.1
            S0 = (px - u[0] * dd, py - u[1] * dd, Z + RCP_Z0 + 1.0)
            ang_n = {(90, -1): 125, (90, 1): 55, (270, -1): 305, (270, 1): 235}[(d, side)]
            an = math.radians(ang_n)
            M = (cx + 7.4 * math.cos(an), cy + 7.4 * math.sin(an), Z + ZN)
            N = (cx + 5.3 * math.cos(an), cy + 5.3 * math.sin(an), Z + ZN)
            path = [S0, (S0[0], M[1], S0[2]), (M[0], M[1], S0[2]), (M[0], M[1], Z + ZN), N]
            equip.pipe(inn, path, 0.5, bend=1.2, seg=24, lag=0.07)
            ring_cl = MB("clband")
            cyl(ring_cl, 0, 0, -0.18, 0.59, 0.36, 20, 'steel_paint_blue', cap_top=False)
            equip.merge_axis(inn, ring_cl, (M[0], M[1], (S0[2] + Z + ZN) * 0.5), (0.0, 0.0, 1.0))
            cyl(inn, M[0], M[1], Z, 0.14, S0[2] - Z - 0.5, 10, 'steel_dark', cap_top=True)
    # ---- pressurizer + surge line + spray / safety piping + spring safety valves & PORVs + heater conduits!
    pz = (cx - 11.2, cy + 1.0)
    equip.place(inn, equip.pressurizer(), pz[0], pz[1], Z)
    cyl(inn, pz[0], pz[1], Z + 14.5, 1.50, 0.34, 32, 'paint_red', cap_top=False)
    sign(inn, "PRESSURIZER", pz[0] + 1.56, pz[1], Z + 15.2, 2.6, 0.38, 0.0, bg='paint_black', fg='paint_yellow', border='paint_red')
    sign(inn, "PRESSURIZER", pz[0] - 1.56, pz[1], Z + 15.2, 2.6, 0.38, 180.0, bg='paint_black', fg='paint_yellow', border='paint_red')
    # Top 3 Spring-Loaded Safety Valves & 2 Power-Operated Relief Valves (PORVs) with pneumatic diaphragm domes!
    topz = Z + 4.5 + 12.85
    for k_sv in range(3):
        a_sv = k_sv * 2.0 * math.pi / 3.0 + 0.5
        vx = pz[0] + 0.55 * math.cos(a_sv)
        vy = pz[1] + 0.55 * math.sin(a_sv) - 0.2
        cyl(inn, vx, vy, topz + 0.35, 0.14, 0.65, 12, 'paint_red', cap_top=True)
        cyl(inn, vx, vy, topz + 1.00, 0.10, 0.45, 12, 'steel_galv', cap_top=True)
        cyl(inn, vx, vy, topz + 1.45, 0.19, 0.16, 12, 'steel_dark', cap_top=True)
    for sy_pv in (-0.45, 0.45):
        cyl(inn, pz[0] + 0.85, pz[1] + sy_pv, topz + 0.55, 0.13, 0.55, 12, 'steel_paint_blue', cap_top=True)
        cyl(inn, pz[0] + 0.85, pz[1] + sy_pv, topz + 1.12, 0.26, 0.18, 14, 'paint_yellow', cap_top=True)  # pneumatic dome
    # Bottom electrical heater bank terminal boxes & armored power conduit drops
    for k_hb in range(4):
        a_hb = math.radians(35 + 90 * k_hb)
        bx_h = pz[0] + 1.52 * math.cos(a_hb)
        by_h = pz[1] + 1.52 * math.sin(a_hb)
        box(inn, bx_h, by_h, Z + 2.8, 0.32, 0.42, 0.55, 'steel_dark', rot=a_hb)
        tube(inn, [(bx_h, by_h, Z + 2.8), (bx_h + 0.35 * math.cos(a_hb), by_h + 0.35 * math.sin(a_hb), Z + 0.2)], 0.055, 8, 'cable')
    surge = [(pz[0], pz[1], Z + 3.1), (pz[0], cy + 4.8, Z + 3.1), (cx - 2.6, cy + 4.8, Z + 3.1), (cx - 2.6, cy + 4.8, Z + 5.0), (cx - 0.3, cy + 5.9, Z + 5.9)]
    equip.pipe(inn, surge, 0.2, bend=1.5, seg=16, lag=0.05)
    # safety/relief header off the top toward the quench tank
    hdr = [(pz[0] + 0.55, pz[1] - 0.2, topz + 0.6), (pz[0] + 0.55, pz[1] - 0.2, topz + 1.6), (pz[0] - 3.5, pz[1] - 3.0, topz + 1.6), (pz[0] - 3.5, pz[1] - 3.0, Z + 12.0)]
    equip.pipe(inn, hdr, 0.2, bend=1.5, seg=16, lag=0.05)
    # quench tank (horizontal)
    qt = MB("qt")
    equip.lathe(qt, 0, 0, 0, [(0.0, 0.0), (1.2, 0.0), (1.2, 4.5), (0.0, 4.5)], 32, 'steel_insulation')
    equip.merge_axis(inn, qt, (cx - 11.5, cy - 7.5, Z + 1.5), (0, 1, 0))
    for yy in (cy - 6.5, cy - 4.0):
        box(inn, cx - 11.5, yy, Z, 0.5, 0.5, 1.4, 'steel_dark')
    # ---- safety injection tanks (accumulators) in the annulus with injection lines
    for idx_s, deg in enumerate((28, 152, 208, 332)):
        a = math.radians(deg)
        x_, y_ = cx + 19.5 * math.cos(a), cy + 19.5 * math.sin(a)
        equip.place(inn, equip.accumulator(), x_, y_, Z, rot=a + math.pi)
        sign(inn, "SAFETY INJ TANK %d" % (idx_s + 1),
             x_ - 1.82 * math.cos(a), y_ - 1.82 * math.sin(a), Z + 2.8, 2.2, 0.30,
             deg + 180.0, bg='paint_black', fg='paint_white', border='paint_yellow')
        nx_ = x_ - (1.75 + 0.45) * math.cos(a)
        ny_ = y_ - (1.75 + 0.45) * math.sin(a)
        wx_ = cx + 16.9 * math.cos(a)
        wy_ = cy + 16.9 * math.sin(a)
        zz = Z + 7.5
        equip.pipe(inn, [(nx_, ny_, zz), (wx_, wy_, zz)], 0.18, bend=1.5, seg=16, lag=0.0, mat='steel')
        vx, vy = (nx_ + wx_) / 2, (ny_ + wy_) / 2
        equip.place(inn, equip.gate_valve(0.18), vx, vy, zz, rot=a + math.pi)
        _pen(inn, wx_, wy_, zz, -math.cos(a), -math.sin(a), 0.18)
    return sgs
