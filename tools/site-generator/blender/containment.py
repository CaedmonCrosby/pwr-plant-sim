"""PWR Reactor Containment Building (Unit 2 & Unit 3 — outside + fully walkable high-realism inside).

Matches real PWR cutaway architecture:
  - Reinforced concrete shield building exterior with post-tensioning tendon buttresses & ring girder
  - Industrial steel-blue painted inner steel containment liner (`cont_liner_blue`) with welded
    circumferential stiffener rings and vertical liner seams (matching nuclear cutaway references)
  - Heavy cylindrical bolted Personnel Airlock with pressure bulkhead framing & handwheels
  - Concrete secondary shield (crane wall) with clear labeled entries, stainless-steel lined refueling
    canal opening straight down onto the bolted RPV head + visible CRDM rods + lower reactor vessel
  - Refueling Manipulator Bridge Crane on canal rails + 450-ton yellow Polar Crane with access ladder
  - Clearly labeled NSSS components (RPV, Steam Generators A/B, RCPs, Pressurizer, SITs) & catwalks
  - Climbable industrial ladders (registered via `register_ladder`) & balanced non-clipping lighting
"""
import math, random
from lib import *
from kit import *
from kit2 import *
import ce_nsss

Z = 10.0
RI, RO = 22.86, 24.06
SPRING = 44.0          # cylinder height above pad
DECK = 22.0            # operating floor
MEZ = 11.0
DOORS = (0, 180, 40, 320)
SGR = 11.4
SGH = 4.1
SEG = 48


def ang(deg):
    return math.radians(deg)


def _highbay_pendant(mb, x, y, z_ceil, drop=1.4, mat_lens='lamp_mh'):
    """3D industrial nuclear high-bay pendant luminaire: steel conduit stem, ballast box, conical reflector bell & glowing lens."""
    z_bell = z_ceil - drop
    cyl(mb, x, y, z_bell + 0.55, 0.03, max(0.25, drop - 0.55), 8, 'steel_dark', cap_top=True)
    cyl(mb, x, y, z_bell + 0.30, 0.14, 0.28, 12, 'steel_dark', cap_top=True)
    cyl(mb, x, y, z_bell + 0.04, 0.38, 0.28, 16, 'steel_galv', r_top=0.15, cap_top=True)
    cyl(mb, x, y, z_bell,        0.34, 0.04, 16, mat_lens, cap_top=True)


def _catwalk_platform(mb, x0, y0, x1, y1, z, rmat='paint_yellow', rails=('N', 'S', 'E', 'W')):
    """Industrial steel diamond-plate maintenance catwalk with I-beam perimeter stringers, toe-boards & OSHA railings."""
    box2(mb, x0, y0, x1, y1, z - 0.14, z, 'steel_dark', bottom=True)
    box2(mb, x0 + 0.04, y0 + 0.04, x1 - 0.04, y1 - 0.04, z, z + 0.03, 'metal_plate', bottom=False)
    # 12 cm steel kick-plate / toe-board + two-bar OSHA safety rail on requested edges
    edges = {
        'S': ((x0, y0 + 0.04), (x1, y0 + 0.04)),
        'N': ((x0, y1 - 0.04), (x1, y1 - 0.04)),
        'W': ((x0 + 0.04, y0), (x0 + 0.04, y1)),
        'E': ((x1 - 0.04, y0), (x1 - 0.04, y1)),
    }
    for side in rails:
        if side not in edges:
            continue
        p0, p1 = edges[side]
        rail_line(mb, [p0, p1], z + 0.03, mat=rmat, h=1.08, post=1.8)
        strut(mb, (p0[0], p0[1], z + 0.09), (p1[0], p1[1], z + 0.09), 0.055, rmat)


def _ram_stand(mb, x, y, z, yaw_deg=0.0):
    """Nuclear Radiation Area Monitor (RAM) pedestal with NEMA enclosure, digital readout & amber warning beacon."""
    loc = MB("ram")
    cyl(loc, 0.0, 0.0, 0.0, 0.18, 0.06, 12, 'steel_dark', cap_top=True)
    cyl(loc, 0.0, 0.0, 0.06, 0.035, 1.55, 8, 'paint_yellow', cap_top=True)
    box(loc, 0.04, 0.0, 1.05, 0.22, 0.34, 0.42, 'mcr_panel_sage')
    box(loc, 0.155, 0.0, 1.24, 0.015, 0.22, 0.12, 'mcr_crt_green')
    cyl(loc, 0.0, 0.0, 1.62, 0.07, 0.12, 10, 'mcr_led_amber', cap_top=True)
    mb.merge(loc, x, y, z, math.radians(yaw_deg))


def build_containment(ext, inn, cx, cy, tag='U1', mirror=1):
    """ext = exterior mesh builder; inn = interior (equipment, floors) builder."""
    unit_name = "UNIT 3" if mirror > 0 else "UNIT 2"
    # ---- Foundation / Basemat
    cyl(ext, cx, cy, Z - 4.0, RO + 1.8, 4.0, 56, 'concrete', cap_top=False)
    cyl(inn, cx, cy, Z - 0.35, RI + 0.2, 0.35, 56, 'concrete_worn', cap_top=True)

    # ---- Cylindrical outer concrete shield wall + industrial blue-steel inner containment liner!
    door_seg = {SEG // 2}          # segment centred at ~183.75 deg (West Personnel Airlock)
    for i in range(SEG):
        a0 = 2 * math.pi * i / SEG
        a1 = 2 * math.pi * (i + 1) / SEG
        if i in door_seg:
            ring_seg(ext, cx, cy, Z + 3.4, RI, RO, SPRING - 3.4, a0, a1, 'concrete', cap_bot=True, in_mat='cont_liner_blue')
        else:
            ring_seg(ext, cx, cy, Z, RI, RO, SPRING, a0, a1, 'concrete', in_mat='cont_liner_blue',
                     cap0=((i - 1) % SEG) in door_seg, cap1=((i + 1) % SEG) in door_seg)

    # Exterior horizontal concrete pour lift lines & ring girder
    for k in range(1, 8):
        cyl(ext, cx, cy, Z + k * 5.6, RO + 0.035, 0.18, 56, 'concrete_worn', cap_top=False)
    cyl(ext, cx, cy, Z + SPRING - 1.6, RO + 0.5, 1.6, 56, 'concrete', cap_top=True)
    # 3 Post-tensioning tendon buttresses (70, 190, 310 deg)
    for a in (ang(70), ang(190), ang(310)):
        bx, by = cx + RO * math.cos(a), cy + RO * math.sin(a)
        box(ext, bx, by, Z, 3.4, 1.8, SPRING + 3.0, 'concrete', rot=a + math.pi / 2)

    # Interior welded horizontal stiffener rings & vertical liner seams on the blue steel liner!
    for z_ring in (Z + 5.5, Z + MEZ + 0.2, Z + 16.5, Z + DECK + 0.3, Z + 28.0, Z + 34.0, Z + 39.5):
        pts_r = [(cx + (RI - 0.10) * math.cos(ang(a)), cy + (RI - 0.10) * math.sin(ang(a)), z_ring)
                 for a in range(0, 361, 10)]
        tube(inn, pts_r, 0.11, 6, 'steel_dark', caps=False)
    for a_deg in range(0, 360, 24):
        if abs(a_deg - 180) < 12:
            continue
        ar = ang(a_deg)
        box(inn, cx + (RI - 0.08) * math.cos(ar), cy + (RI - 0.08) * math.sin(ar),
            Z + 0.2, 0.14, 0.14, SPRING - 1.6, 'steel_dark', rot=ar)

    # Exterior Concrete Dome + Interior Steel-Blue Liner Dome
    dome(ext, cx, cy, Z + SPRING, RO, SEG, 12, 'concrete', squash=0.55)
    dome(inn, cx, cy, Z + SPRING, RI, SEG, 12, 'cont_liner_blue', squash=0.55, inward=True)
    top = Z + SPRING + RO * 0.55
    # Lightning rods + dome vent + glowing FAA red aviation obstruction beacons
    for dx, dy in ((0, 0), (3, 2), (-3, 2), (0, -4)):
        strut(ext, (cx + dx, cy + dy, top - 0.4), (cx + dx, cy + dy, top + 4.5), 0.06, 'steel')
        cyl(ext, cx + dx, cy + dy, top + 4.5, 0.24, 0.34, 10, 'led_red_big', cap_top=True)
    cyl(ext, cx, cy, top - 0.6, 0.8, 1.0, 12, 'steel_dark')
    light(cx, cy, top + 5.2, 1800.0, 1400.0, (1.0, 0.08, 0.06), night=True)

    # ---- Heavy Cylindrical Steel Personnel Airlock (West, 180 deg) — walkable bulkhead tunnel!
    al_x0 = cx - RO - 3.6
    al_x1 = cx - RI + 1.2
    al_xm = 0.5 * (al_x0 + al_x1)
    al_len = al_x1 - al_x0
    al_y = cy - 1.47
    # Outer cylindrical steel pressure lock barrel around the walkable floor/walls
    shell(ext, al_xm, al_y, al_len, 3.6, Z, 3.3, 0.22, 'steel_dark', 0.0,
          ops=[O('E', 0, 2.4, 2.5), O('W', 0, 2.4, 2.5)], roof=True, floor_mat='metal_plate')
    # Heavy bolted steel pressure bulkhead collars at both ends + open swing doors pinned to side!
    for ex_c, sgn_c in ((al_x0, -1.0), (al_x1, 1.0)):
        box(ext, ex_c, al_y, Z, 0.36, 4.1, 0.22, 'paint_yellow')        # yellow safety threshold sill
        box(ext, ex_c, al_y - 1.85, Z, 0.36, 0.35, 3.35, 'steel_galv')  # heavy left jamb
        box(ext, ex_c, al_y + 1.85, Z, 0.36, 0.35, 3.35, 'steel_galv')  # heavy right jamb
        box(ext, ex_c, al_y, Z + 2.55, 0.38, 4.05, 0.82, 'steel_galv')  # header bulkhead
        # Open round-cornered steel airlock door leaf pinned flat along south inner jamb + latching handwheel
        box(ext, ex_c - sgn_c * 0.85, al_y - 1.50, Z + 0.08, 1.55, 0.14, 2.38, 'steel_paint_blue')
        cyl(ext, ex_c - sgn_c * 0.85, al_y - 1.38, Z + 1.25, 0.24, 0.06, 12, 'paint_yellow', cap_top=True)
    # Airlock interior steel ceiling lamps + pressure equalization gauge
    box(inn, al_xm, al_y, Z + 3.16, 2.6, 0.35, 0.06, 'lamp')
    light(al_xm, al_y, Z + 2.85, 1150.0, 650.0, (1.0, 0.96, 0.90))
    sign(ext, "%s CONTAINMENT  —  PERSONNEL AIRLOCK" % unit_name, al_x0 - 0.22, al_y, Z + 3.05, 3.8, 0.38,
         180.0, bg='paint_yellow', fg='paint_black', border='paint_black')

    # Equipment Hatch (outside, 225 deg): thick bolted pressure barrel
    ah = ang(225)
    hx, hy = cx + RO * math.cos(ah), cy + RO * math.sin(ah)
    tube(ext, [(hx, hy, Z + 8.0), (hx + 1.6 * math.cos(ah), hy + 1.6 * math.sin(ah), Z + 8.0)], 3.25, 24, 'steel_dark')
    tube(ext, [(hx + 1.6 * math.cos(ah), hy + 1.6 * math.sin(ah), Z + 8.0),
               (hx + 1.85 * math.cos(ah), hy + 1.85 * math.sin(ah), Z + 8.0)], 2.85, 24, 'steel_galv')

    # ======================================================================= INTERIOR ARCHITECTURE
    # Secondary Shield (Crane Wall): 1.2 m reinforced concrete cylinder with 4 wide arched/framed entries
    CR_IN, CR_OUT = 15.5, 16.7
    n = 64
    for i in range(n):
        a0 = 2 * math.pi * i / n
        a1 = 2 * math.pi * (i + 1) / n
        am = (a0 + a1) / 2
        door = any(abs(((math.degrees(am) - d + 180) % 360) - 180) < 5.5 for d in DOORS)
        if door:
            ring_seg(inn, cx, cy, Z + 3.2, CR_IN, CR_OUT, DECK - 3.2, a0, a1, 'concrete', cap_bot=True, in_mat='concrete')
        else:
            ring_seg(inn, cx, cy, Z, CR_IN, CR_OUT, DECK, a0, a1, 'concrete', in_mat='concrete')
    for d in DOORS:
        for sgn in (-1, 1):
            a = ang(d + sgn * 5.6)
            ring_seg(inn, cx, cy, Z, CR_IN, CR_OUT, 3.2, a, a + 1e-4, 'concrete', cap0=True, cap1=True, cap_top=False)
        # Yellow safety header strip over every crane-wall entry + directional placard
        ad = ang(d)
        px_d, py_d = cx + (CR_OUT + 0.08) * math.cos(ad), cy + (CR_OUT + 0.08) * math.sin(ad)
        sign(inn, "%s PRIMARY SHIELD — NSSS LOOP AREA" % unit_name, px_d, py_d, Z + 3.55, 3.2, 0.36,
             d, bg='paint_yellow', fg='paint_black', border='paint_black')

    # ---- Operating Deck (Z + DECK = 32.0 m) with clear cut-outs for Refueling Canal, SG-A & SG-B, and Helical Stairs
    loops = [90, 270]
    S = [(cx + SGR * math.cos(ang(d)), cy + SGR * math.sin(ang(d))) for d in loops]
    stair_a0, stair_a1 = 248.0, 352.0

    def excl(x, y):
        if abs(x - cx) < 5.2 and abs(y - cy) < 4.6:
            return True
        for (sx_, sy_) in S:
            if abs(x - sx_) < SGH and abs(y - sy_) < SGH:
                return True
        r = math.hypot(x - cx, y - cy)
        a = math.degrees(math.atan2(y - cy, x - cx)) % 360
        if r > 17.2 and stair_a0 - 2 <= a <= stair_a1 + 1:
            return True
        return False

    disc_slab(inn, cx, cy, RI, Z + DECK, 0.7, 'concrete_worn', excl)

    # ---- Annulus Mezzanine Ring (Z + MEZ = 21.0 m) — checkered steel grating + columns + yellow guardrails
    def excl_m(x, y):
        r = math.hypot(x - cx, y - cy)
        if r < 16.7 or r > RI:
            return True
        a = math.degrees(math.atan2(y - cy, x - cx)) % 360
        if stair_a0 - 4 <= a <= stair_a1 + 4:
            return True
        return False

    disc_slab(inn, cx, cy, RI, Z + MEZ, 0.2, 'metal_plate', excl_m, cell=1.0)
    for a in range(0, 360, 30):
        if stair_a0 - 8 <= a <= stair_a1 + 8:
            continue
        x_, y_ = cx + 19.3 * math.cos(ang(a)), cy + 19.3 * math.sin(ang(a))
        cyl(inn, x_, y_, Z, 0.35, MEZ - 0.2, 10, 'steel_dark', cap_top=True)

    # Handrails on mezzanine inner edge (split cleanly around stair opening so no bar shoots across gap)
    pts_m1 = [(cx + 16.9 * math.cos(ang(a)), cy + 16.9 * math.sin(ang(a))) for a in range(0, int(stair_a0) - 5, 6)]
    pts_m2 = [(cx + 16.9 * math.cos(ang(a)), cy + 16.9 * math.sin(ang(a))) for a in range(int(stair_a1) + 6, 361, 6)]
    if len(pts_m1) > 1:
        rail_line(inn, pts_m1, Z + MEZ, 'paint_yellow', post=3.0)
    if len(pts_m2) > 1:
        rail_line(inn, pts_m2, Z + MEZ, 'paint_yellow', post=3.0)

    # ---- Curved Annulus Stairs (Ground Z -> Mezzanine -> Operating Deck Z + DECK)
    helical_stairs(inn, cx, cy, 19.6, 1.9, ang(stair_a0), ang(stair_a1), Z, Z + DECK, 0.18)

    # Operating Deck Yellow Safety Guardrails around Refueling Canal, SG Wells & Stairwell
    rail_line(inn, [(cx - 5.2, cy - 4.6), (cx + 5.2, cy - 4.6), (cx + 5.2, cy + 4.6), (cx - 5.2, cy + 4.6)], Z + DECK, closed=True)
    for (sx_, sy_) in S:
        rail_line(inn, [(sx_ - SGH, sy_ - SGH), (sx_ + SGH, sy_ - SGH), (sx_ + SGH, sy_ + SGH), (sx_ - SGH, sy_ + SGH)], Z + DECK, closed=True)
    arc = [(cx + 17.2 * math.cos(ang(a)), cy + 17.2 * math.sin(ang(a))) for a in range(int(stair_a0) - 2, int(stair_a1) + 3, 4)]
    rail_line(inn, arc, Z + DECK, post=2.5)

    # ---- Stainless-Steel Lined Primary Shield Wall & Open Refueling Cavity (lets you see RPV + CRDMs clearly!)
    for i in range(32):
        a0 = 2 * math.pi * i / 32
        a1 = 2 * math.pi * (i + 1) / 32
        ring_seg(inn, cx, cy, Z, 3.35, 5.30, 12.8, a0, a1, 'concrete', in_mat='steel_galv')
    # Upper rectangular refueling canal walls (stainless steel inner liner + concrete backing!)
    box2(inn, cx - 5.2, cy - 4.6, cx - 4.6, cy + 4.6, Z + 12.8, Z + DECK, 'concrete')
    box2(inn, cx + 4.6, cy - 4.6, cx + 5.2, cy + 4.6, Z + 12.8, Z + DECK, 'concrete')
    box2(inn, cx - 5.2, cy - 4.6, cx + 5.2, cy - 4.0, Z + 12.8, Z + DECK, 'concrete')
    box2(inn, cx - 5.2, cy + 4.0, cx + 5.2, cy + 4.6, Z + 12.8, Z + DECK, 'concrete')
    # Stainless liner cladding inside refueling canal walls
    box2(inn, cx - 4.60, cy - 4.0, cx - 4.52, cy + 4.0, Z + 12.8, Z + DECK, 'steel_galv')
    box2(inn, cx + 4.52, cy - 4.0, cx + 4.60, cy + 4.0, Z + 12.8, Z + DECK, 'steel_galv')
    box2(inn, cx - 4.60, cy - 4.0, cx + 4.60, cy - 3.92, Z + 12.8, Z + DECK, 'steel_galv')
    box2(inn, cx - 4.60, cy + 3.92, cx + 4.60, cy + 4.0, Z + 12.8, Z + DECK, 'steel_galv')
    # Canal floor apron AROUND the circular RPV opening (NOT sealing off the RPV cavity!)
    for (fx0, fy0, fx1, fy1) in (
        (cx - 4.6, cy - 4.0, cx - 3.2, cy + 4.0),
        (cx + 3.2, cy - 4.0, cx + 4.6, cy + 4.0),
        (cx - 3.2, cy - 4.0, cx + 3.2, cy - 3.2),
        (cx - 3.2, cy + 3.2, cx + 3.2, cy + 4.0),
    ):
        box2(inn, fx0, fy0, fx1, fy1, Z + 12.75, Z + 13.0, 'steel_galv', bottom=True)

    # ---- Refueling Manipulator Bridge Crane on rails along the canal edge (upgraded with glazed cab, winches & strobe!)
    for sy_r in (cy - 4.9, cy + 4.9):
        box(inn, cx, sy_r, Z + DECK + 0.04, 12.4, 0.14, 0.12, 'steel_dark')
    br_x = cx + 4.2
    for dx_g in (-0.65, 0.65):
        box(inn, br_x + dx_g, cy, Z + DECK + 0.45, 0.24, 10.4, 0.52, 'paint_yellow')
        # Wheel bogie trucks on both rails
        for sy_r in (cy - 4.9, cy + 4.9):
            box(inn, br_x + dx_g, sy_r, Z + DECK + 0.14, 0.58, 0.34, 0.34, 'steel_dark')
    box(inn, br_x, cy, Z + DECK + 0.96, 1.55, 10.1, 0.08, 'metal_plate')
    rail_line(inn, [(br_x - 0.78, cy - 4.7), (br_x - 0.78, cy + 4.7)], Z + DECK + 1.02, mat='paint_yellow', h=1.05)
    rail_line(inn, [(br_x + 0.78, cy - 4.7), (br_x + 0.78, cy + 4.7)], Z + DECK + 1.02, mat='paint_yellow', h=1.05)
    # Operator enclosed aluminum-framed glazed control cab (4 corner mullions + clear glass + interior desk, glowing telemetry & chair!)
    box(inn, br_x, cy - 2.2, Z + DECK + 1.04, 1.45, 1.85, 0.96, 'steel_paint_blue')
    for dx_m in (-0.68, 0.68):
        for dy_m in (-0.88, 0.88):
            box(inn, br_x + dx_m, cy - 2.2 + dy_m, Z + DECK + 2.00, 0.08, 0.08, 1.20, 'mcr_trim_alum')
    # Wrap-around clear observation glazing panels on all 4 sides (thin panes so interior console reads cleanly!)
    for dx_g in (-0.68, 0.68):
        box(inn, br_x + dx_g, cy - 2.2, Z + DECK + 2.00, 0.03, 1.66, 1.14, 'glass')
    for dy_g in (-0.88, 0.88):
        box(inn, br_x, cy - 2.2 + dy_g, Z + DECK + 2.00, 1.26, 0.03, 1.14, 'glass')
    box(inn, br_x, cy - 2.2, Z + DECK + 3.20, 1.54, 1.94, 0.14, 'steel_galv')
    box(inn, br_x, cy - 2.5, Z + DECK + 3.34, 0.72, 0.68, 0.28, 'steel_dark')  # cab roof HVAC unit
    # Interior control desk, glowing XY coordinate monitor & operator stool inside glazed cab
    box(inn, br_x - 0.34, cy - 2.2, Z + DECK + 1.55, 0.45, 1.30, 0.42, 'mcr_bench_charcoal')
    box(inn, br_x - 0.44, cy - 2.2, Z + DECK + 2.00, 0.05, 0.78, 0.42, 'mcr_crt_cyan')
    cyl(inn, br_x + 0.22, cy - 2.2, Z + DECK + 1.25, 0.22, 0.10, 12, 'mcr_chair_fabric', cap_top=True)
    cyl(inn, br_x, cy - 2.2, Z + DECK + 3.34, 0.09, 0.20, 10, 'mcr_led_amber', cap_top=True)
    # Festoon power cable loops draping along the manipulator bridge girder
    for fk in range(4):
        fy0 = cy - 4.4 + fk * 2.1
        pts_f = [(br_x + 0.88, fy0 + 2.1 * (j / 6.0), Z + DECK + 0.92 - 0.42 * math.sin(math.pi * j / 6.0)) for j in range(7)]
        tube(inn, pts_f, 0.032, 6, 'cable', caps=False)
    # Hoist drum & vertical stainless refueling mast with guide rollers
    tube(inn, [(br_x - 0.45, cy + 0.8, Z + DECK + 1.55), (br_x + 0.45, cy + 0.8, Z + DECK + 1.55)], 0.36, 14, 'steel_dark')
    cyl(inn, br_x, cy + 0.8, Z + DECK - 2.2, 0.20, 5.6, 14, 'steel_galv', cap_top=True)
    cyl(inn, br_x, cy + 0.8, Z + DECK - 2.4, 0.28, 0.32, 14, 'paint_yellow', cap_top=True)

    # ---- Operating Deck Outage & Maintenance Dressing (RPV Head Stand, Stud Tensioner Rack, Laydown Mat, Rad Stanchions & Gauge Racks!)
    zd = Z + DECK
    # 1) RPV Closure Head Storage Stand (West-South Operating Deck — yellow/steel bolted circular outage pedestal!)
    hx_s, hy_s = cx - 10.6, cy - 8.6
    box(inn, hx_s, hy_s, zd + 0.01, 6.2, 6.2, 0.03, 'hazard_stripe')
    box(inn, hx_s, hy_s, zd + 0.04, 5.6, 5.6, 0.03, 'metal_plate')
    for k_h in range(8):
        ah_s = k_h * math.pi / 4.0
        px_h, py_h = hx_s + 2.15 * math.cos(ah_s), hy_s + 2.15 * math.sin(ah_s)
        box(inn, px_h, py_h, zd + 0.07, 0.42, 0.42, 1.85, 'paint_yellow', rot=ah_s)
        box(inn, px_h, py_h, zd + 1.92, 0.48, 0.48, 0.10, 'steel_dark', rot=ah_s)
    ring_seg(inn, hx_s, hy_s, zd + 1.98, 1.92, 2.38, 0.22, 0.0, 2.0 * math.pi, 'steel_dark', cap_top=True, cap_bot=True)
    ring_seg(inn, hx_s, hy_s, zd + 2.20, 1.98, 2.32, 0.08, 0.0, 2.0 * math.pi, 'rubber', cap_top=True)

    # 2) RPV Stud Tensioner & Long-Handle Fuel Inspection Tool Rack (West-North Operating Deck)
    tx_r, ty_r = cx - 11.4, cy + 8.4
    box(inn, tx_r, ty_r, zd + 0.02, 3.6, 1.4, 0.12, 'steel_dark')
    for dx_r in (-1.5, 1.5):
        box(inn, tx_r + dx_r, ty_r, zd + 0.14, 0.14, 0.14, 2.4, 'paint_yellow')
    box(inn, tx_r, ty_r, zd + 2.45, 3.3, 0.18, 0.16, 'paint_yellow')
    for k_t in range(4):
        sx_t = tx_r - 1.05 + k_t * 0.70
        cyl(inn, sx_t, ty_r, zd + 0.14, 0.18, 1.35, 12, 'steel_paint_blue', cap_top=True)
        cyl(inn, sx_t, ty_r, zd + 1.49, 0.09, 0.55, 10, 'steel_galv', cap_top=True)

    # 3) Bolted Equipment-Hatch Laydown Mat, Outage Cribbing & Rolling Red Tool Chest (East-South Deck)
    lx_m, ly_m = cx + 10.4, cy - 8.2
    box(inn, lx_m, ly_m, zd + 0.01, 5.8, 4.4, 0.025, 'hazard_stripe')
    box(inn, lx_m, ly_m, zd + 0.035, 5.2, 3.8, 0.035, 'metal_plate')
    for ck in range(3):
        box(inn, lx_m - 1.3, ly_m - 0.8 + ck * 0.65, zd + 0.07, 1.8, 0.24, 0.24, 'wood_dark')
        box(inn, lx_m - 1.3, ly_m - 0.8 + ck * 0.65, zd + 0.31, 1.8, 0.24, 0.24, 'wood')
    # Rolling red industrial mechanics tool chest
    box(inn, lx_m + 1.6, ly_m + 0.9, zd + 0.15, 1.25, 0.62, 1.08, 'paint_red')
    box(inn, lx_m + 1.6, ly_m + 0.9, zd + 1.23, 1.28, 0.66, 0.05, 'steel_dark')
    for dr in range(5):
        box(inn, lx_m + 1.6, ly_m + 0.58, zd + 0.28 + dr * 0.18, 1.12, 0.03, 0.025, 'steel_galv')

    # 4) Local Containment Pressure / Sump-Level / H2 Analyzer Instrument Rack (East-North Deck)
    gx_r, gy_r = cx + 11.2, cy + 8.2
    box(inn, gx_r, gy_r, zd + 0.02, 2.6, 0.72, 0.12, 'steel_dark')
    for dx_g in (-1.15, 1.15):
        box(inn, gx_r + dx_g, gy_r, zd + 0.14, 0.09, 0.09, 2.05, 'steel_galv')
    box(inn, gx_r, gy_r, zd + 1.15, 2.38, 0.22, 0.85, 'mcr_panel_sage')
    for ig in range(4):
        xx_g = gx_r - 0.78 + ig * 0.52
        cyl(inn, xx_g, gy_r - 0.13, zd + 1.55, 0.11, 0.04, 12, 'mcr_dial_face', cap_top=True)
        tube(inn, [(xx_g, gy_r + 0.08, zd + 0.14), (xx_g, gy_r + 0.08, zd + 1.30)], 0.025, 6, 'steel_galv')
    box(inn, gx_r, gy_r - 0.13, zd + 1.98, 1.85, 0.04, 0.22, 'paint_yellow')

    # 5) Yellow-and-Black Radiation-Zone Stanchions & Rope Barriers flanking Refueling Canal approaches
    for row_pts in (
        [(cx - 6.8, cy - 6.2), (cx - 6.8, cy - 2.2), (cx - 6.8, cy + 2.2), (cx - 6.8, cy + 6.2)],
        [(cx + 6.8, cy - 6.2), (cx + 6.8, cy - 2.2), (cx + 6.8, cy + 2.2), (cx + 6.8, cy + 6.2)],
    ):
        for (px_s, py_s) in row_pts:
            cyl(inn, px_s, py_s, zd + 0.01, 0.18, 0.05, 10, 'rubber', cap_top=True)
            cyl(inn, px_s, py_s, zd + 0.06, 0.032, 0.96, 8, 'paint_yellow', cap_top=True)
            cyl(inn, px_s, py_s, zd + 0.45, 0.035, 0.14, 8, 'paint_black', cap_top=True)
        for i_r in range(len(row_pts) - 1):
            a_p, b_p = row_pts[i_r], row_pts[i_r + 1]
            r_pts = [(a_p[0] + (b_p[0] - a_p[0]) * (k / 5.0),
                      a_p[1] + (b_p[1] - a_p[1]) * (k / 5.0),
                      zd + 0.92 - 0.16 * math.sin(math.pi * k / 5.0)) for k in range(6)]
            tube(inn, r_pts, 0.018, 6, 'paint_yellow', caps=False)

    # ---- Submerged / Recessed Quartz Refueling Cavity Floodlights (dramatic blue-white glow on RPV flange!)
    for (fx_q, fy_q) in ((cx - 4.46, cy - 2.0), (cx - 4.46, cy + 2.0), (cx + 4.46, cy - 2.0), (cx + 4.46, cy + 2.0)):
        box(inn, fx_q, fy_q, Z + 16.5, 0.12, 0.48, 0.36, 'steel_dark')
        box(inn, fx_q + (0.06 if fx_q < cx else -0.06), fy_q, Z + 16.55, 0.03, 0.38, 0.26, 'lamp_mh')

    # ---- Multi-Level Structural Maintenance Catwalks (SG Manway Platforms, Pressurizer Top Deck & Loop Gallery!)
    # 1) Steam Generator A (+Y) & B (-Y) Operating-Deck Maintenance Bridges & Valve Access Platforms
    for (sx_, sy_), s_dir in zip(S, (1.0, -1.0)):
        # Platform wrapping east/west side of each SG upper shell at Z + DECK - 1.5
        _catwalk_platform(inn, sx_ - SGH + 0.2, sy_ - 1.4, sx_ - 3.65, sy_ + 1.4, Z + DECK - 0.1, rails=('N', 'S', 'E'))
        _catwalk_platform(inn, sx_ + 3.65, sy_ - 1.4, sx_ + SGH - 0.2, sy_ + 1.4, Z + DECK - 0.1, rails=('N', 'S', 'W'))
        # Mid-elevation SG manway & snubber service catwalk at Z + 15.8 (connected to crane wall)
        _catwalk_platform(inn, sx_ - 5.2, sy_ - 1.2, sx_ - 2.6, sy_ + 1.2, Z + 15.8, rails=('N', 'S', 'W'))
        # Support brackets down to crane wall
        for dy_s in (-1.0, 1.0):
            strut(inn, (sx_ - 5.0, sy_ + dy_s, Z + 13.6), (sx_ - 2.8, sy_ + dy_s, Z + 15.7), 0.10, 'steel_dark')
    # 2) Pressurizer Upper Safety-Valve Inspection Catwalk at Z + 18.2 (wraps Pressurizer at cx-11.2, cy+1.0)
    _catwalk_platform(inn, cx - 14.8, cy - 1.8, cx - 9.0, cy - 0.7, Z + 18.2, rails=('S', 'W', 'E'))
    _catwalk_platform(inn, cx - 14.8, cy + 2.7, cx - 9.0, cy + 3.8, Z + 18.2, rails=('N', 'W', 'E'))
    _catwalk_platform(inn, cx - 14.8, cy - 0.7, cx - 13.2, cy + 2.7, Z + 18.2, rails=('W',))
    for cx_p in (cx - 14.6, cx - 9.2):
        cyl(inn, cx_p, cy - 1.6, Z + 0.0, 0.16, 18.2, 8, 'steel_dark', cap_top=True)
        cyl(inn, cx_p, cy + 3.6, Z + 0.0, 0.16, 18.2, 8, 'steel_dark', cap_top=True)
    # Climbable caged ladder up to Pressurizer relief-valve catwalk!
    register_ladder(inn, cx - 9.0, cy - 1.6, Z, Z + 18.2, yaw_deg=180.0, cage=True)

    # 3) Hazard chevron striping & Radiation Area Monitor stands on Operating Deck & Annulus Entry
    box(inn, cx - 16.75, cy, Z + 3.22, 0.12, 3.6, 0.24, 'hazard_stripe')
    _ram_stand(inn, cx - 17.8, cy - 3.6, Z + 0.02, yaw_deg=180.0)
    _ram_stand(inn, cx - 7.5,  cy - 4.8, Z + DECK + 0.02, yaw_deg=-45.0)
    _ram_stand(inn, cx + 7.5,  cy + 4.8, Z + DECK + 0.02, yaw_deg=135.0)

    # ---- Unmistakable Operating Deck Equipment Identification Signs!
    sign(inn, "%s  REACTOR PRESSURE VESSEL & CRDM HEAD" % unit_name,
         cx - 5.25, cy, Z + DECK + 1.55, 5.2, 0.46, 180.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')
    sign(inn, "%s  REACTOR CAVITY — REFUELLING CANAL" % unit_name,
         cx + 5.25, cy, Z + DECK + 1.55, 5.2, 0.46,   0.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')

    # ---- Combustion Engineering 2x4 NSSS (RPV + CRDM array + Lower Vessel, 2 SGs, 4 RCPs, Pressurizer, SITs)
    ce_nsss.build(inn, ext, cx, cy, Z, DECK, RI, mirror)

    # ---- Annulus Tiered Galvanized Cable Tray Galleries & Auxiliary Stainless Pipe Runs along Crane Wall!
    for z_ct in (Z + 4.4, Z + 8.8, Z + 14.5):
        pts_ct = [(cx + (CR_OUT + 0.42) * math.cos(ang(a)), cy + (CR_OUT + 0.42) * math.sin(ang(a)), z_ct)
                  for a in range(15, 238, 12)]
        tube(inn, pts_ct, 0.14, 6, 'steel_galv', caps=False)
        pts_cb = [(cx + (CR_OUT + 0.42) * math.cos(ang(a)), cy + (CR_OUT + 0.42) * math.sin(ang(a)), z_ct + 0.12)
                  for a in range(15, 238, 12)]
        tube(inn, pts_cb, 0.09, 6, 'cable', caps=False)

    # ---- Containment Fan Coolers & Bolted HVAC Spiral/Rectangular Ductwork in Annulus Mezzanine
    for d in (60, 120, 200, 240, 20):
        a = ang(d)
        x_, y_ = cx + 19.5 * math.cos(a), cy + 19.5 * math.sin(a)
        box(inn, x_, y_, Z + MEZ + 0.2, 3.0, 2.2, 2.6, 'steel_paint_blue', rot=a + math.pi / 2)
        cyl(inn, x_, y_, Z + MEZ + 2.8, 0.9, 0.25, 14, 'steel_dark')
        # Supply plenum duct dropping vertically with bolted flange collars!
        xd, yd = cx + 21.4 * math.cos(a), cy + 21.4 * math.sin(a)
        box(inn, xd, yd, Z + 3.0, 1.05, 1.05, MEZ - 0.5, 'steel_galv', rot=a)
        for zf_d in (Z + 4.5, Z + 7.5, Z + 10.5):
            box(inn, xd, yd, zf_d, 1.22, 1.22, 0.12, 'steel_dark', rot=a)

    # ---- Containment Spray Header Rings in the Upper Dome
    hr = Z + SPRING + 6.0
    ring = [(cx + 13.0 * math.cos(ang(a)), cy + 13.0 * math.sin(ang(a)), hr) for a in range(0, 361, 15)]
    tube(inn, ring, 0.2, 8, 'steel', caps=False)
    ring2 = [(cx + 7.0 * math.cos(ang(a)), cy + 7.0 * math.sin(ang(a)), hr + 4.5) for a in range(0, 361, 15)]
    tube(inn, ring2, 0.15, 8, 'steel', caps=False)
    for a in range(0, 360, 30):
        strut(inn, (cx + 13.0 * math.cos(ang(a)), cy + 13.0 * math.sin(ang(a)), hr),
              (cx + 7.0 * math.cos(ang(a)), cy + 7.0 * math.sin(ang(a)), hr + 4.5), 0.12, 'steel')

    # ---- 450-Ton Yellow Polar Crane (runway ring at springline radius 21.0 m, double box-girders, trolley, hook, cab)
    zc = Z + SPRING - 1.2
    runway = [(cx + 21.0 * math.cos(ang(a)), cy + 21.0 * math.sin(ang(a)), zc) for a in range(0, 361, 6)]
    tube(inn, runway, 0.35, 6, 'steel_dark', caps=False)
    for a in range(0, 360, 15):
        x_, y_ = cx + 21.5 * math.cos(ang(a)), cy + 21.5 * math.sin(ang(a))
        box(inn, x_, y_, zc - 1.2, 0.6, 0.6, 1.3, 'steel_dark', rot=ang(a))
    ca = ang(160 if mirror > 0 else 20)
    c_, s_ = math.cos(ca), math.sin(ca)
    for off in (-1.6, 1.6):
        a_ = (cx - 21 * c_ - s_ * off, cy - 21 * s_ + c_ * off, zc + 0.35)
        b_ = (cx + 21 * c_ - s_ * off, cy + 21 * s_ + c_ * off, zc + 0.35)
        strut(inn, a_, b_, 1.0, 'paint_yellow', 1.8)
    for sgn in (-1, 1):
        ex, ey = cx + sgn * 21 * c_, cy + sgn * 21 * s_
        box(inn, ex, ey, zc - 0.3, 1.2, 4.0, 1.4, 'steel_dark', rot=ca + math.pi / 2)
    box(inn, cx + 3 * c_, cy + 3 * s_, zc + 1.2, 4.0, 3.6, 1.8, 'steel_paint_blue', rot=ca)
    # Multi-cable sheave lines + heavy hazard-striped main hook block
    for d_cb in (-0.32, 0.32):
        strut(inn, (cx + 3 * c_ + d_cb * s_, cy + 3 * s_ - d_cb * c_, zc + 1.2),
              (cx + 3 * c_ + d_cb * s_, cy + 3 * s_ - d_cb * c_, zc - 9.0), 0.05, 'steel_dark')
    box(inn, cx + 3 * c_, cy + 3 * s_, zc - 10.0, 1.15, 0.85, 1.15, 'hazard_stripe', rot=ca)
    box(inn, cx - 17 * c_ + 1.6 * s_, cy - 17 * s_ + 1.6 * c_, zc - 2.5, 3.0, 3.0, 2.4, 'steel_paint_green', rot=ca)
    sign(inn, "450 TON POLAR CRANE  —  %s" % unit_name,
         cx - 2.5 * s_, cy + 2.5 * c_, zc + 0.45, 7.6, 0.65, math.degrees(ca) + 90.0,
         bg='paint_black', fg='paint_yellow', border='paint_yellow')

    # ---- Climbable Industrial Caged Ladders (Ground -> Mezzanine -> Operating Deck -> Polar Crane Catwalk!)
    la1 = ang(215)
    register_ladder(inn, cx + (CR_OUT + 0.16) * math.cos(la1), cy + (CR_OUT + 0.16) * math.sin(la1),
                    Z, Z + MEZ, 215.0, cage=True)
    la2 = ang(145)
    register_ladder(inn, cx + (CR_OUT + 0.16) * math.cos(la2), cy + (CR_OUT + 0.16) * math.sin(la2),
                    Z + MEZ, Z + DECK, 145.0, cage=True)
    la3 = ang(210)
    register_ladder(inn, cx + (RI - 0.25) * math.cos(la3), cy + (RI - 0.25) * math.sin(la3),
                    Z + DECK, zc, 30.0, cage=True)

    # ---- Balanced 3D High-Bay Industrial Luminaires (conical metal-halide bells + cool reactor cavity glow!)
    for a in range(0, 360, 45):
        x_, y_ = cx + 19.5 * math.cos(ang(a)), cy + 19.5 * math.sin(ang(a))
        _highbay_pendant(inn, x_, y_, Z + MEZ - 0.2, drop=0.85, mat_lens='lamp_mh')
        _highbay_pendant(inn, x_, y_, Z + DECK - 0.2, drop=0.85, mat_lens='lamp_mh')
        if a % 90 == 0:
            light(x_, y_, Z + MEZ - 1.3, 1400.0, 1050.0, (1.0, 0.96, 0.90))
            light(x_, y_, Z + DECK - 1.3, 1600.0, 1150.0, (1.0, 0.96, 0.90))
    # High-bay Operating Deck & Dome industrial pendants hanging from polar-crane level
    for a in range(0, 360, 60):
        x_, y_ = cx + 12.2 * math.cos(ang(a + 30)), cy + 12.2 * math.sin(ang(a + 30))
        _highbay_pendant(inn, x_, y_, Z + SPRING - 1.5, drop=4.2, mat_lens='lamp_mh')
        if a % 120 == 0:
            light(x_, y_, Z + 36.5, 4200.0, 2600.0, (0.98, 0.97, 0.94))
            light(x_, y_, Z + 16.5, 2400.0, 1400.0, (1.0, 0.95, 0.88))
    # Hero lighting over RPV head & dramatic cool-blue quartz floodlight down in the lower reactor cavity!
    light(cx, cy, Z + DECK + 7.5, 4600.0, 2200.0, (0.98, 0.97, 0.94), shadow=True)
    light(cx, cy, Z + 12.0, 2800.0, 1200.0, (0.28, 0.72, 1.0))   # dramatic reactor-cavity quartz blue glow!
    light(cx - 19.0, cy - 1.4, Z + 3.2, 1500.0, 850.0, (1.0, 0.95, 0.88))
    light(cx - 12.0, cy, Z + 6.5, 1900.0, 1200.0, (1.0, 0.94, 0.86))
    return dict(airlock=(cx - RI - 4.0, cy), top=top)
