"""Westinghouse-style 4-loop PWR reactor containment (outside + fully walkable inside)."""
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


def build_containment(ext, inn, cx, cy, tag='U1', mirror=1):
    """ext = exterior mesh builder; inn = interior (equipment, floors) builder."""
    rng = random.Random(7 if mirror > 0 else 11)
    # ---- foundation / basemat
    cyl(ext, cx, cy, Z - 4.0, RO + 1.8, 4.0, 56, 'concrete', cap_top=False)
    cyl(inn, cx, cy, Z - 0.35, RI + 0.2, 0.35, 56, 'concrete_worn', cap_top=True)
    # ---- cylindrical wall with personnel airlock opening (west, 180deg) and equipment hatch plug (225)
    door_seg = {SEG // 2}          # segment index centred ~ 180+3.75
    for i in range(SEG):
        a0 = 2 * math.pi * i / SEG
        a1 = 2 * math.pi * (i + 1) / SEG
        if i in door_seg:
            ring_seg(ext, cx, cy, Z + 3.2, RI, RO, SPRING - 3.2, a0, a1, 'concrete', cap_bot=True, in_mat='plaster_grey')
        else:
            ring_seg(ext, cx, cy, Z, RI, RO, SPRING, a0, a1, 'concrete', in_mat='plaster_grey',
                     cap0=((i - 1) % SEG) in door_seg, cap1=((i + 1) % SEG) in door_seg)
    # (the door_seg low piece above is a solid stub removed by overwriting: rebuild jambs)
    # horizontal lift lines & ring girder
    for k in range(1, 8):
        cyl(ext, cx, cy, Z + k * 5.6, RO + 0.035, 0.18, 56, 'concrete_worn', cap_top=False)
    cyl(ext, cx, cy, Z + SPRING - 1.6, RO + 0.5, 1.6, 56, 'concrete', cap_top=True)
    # buttresses (3 tendon buttresses at 60, 180?, 300)
    for a in (ang(70), ang(190), ang(310)):
        bx, by = cx + (RO + 0.0) * math.cos(a), cy + (RO + 0.0) * math.sin(a)
        box(ext, bx, by, Z, 3.4, 1.8, SPRING + 3.0, 'concrete', rot=a + math.pi / 2)
    # exterior dome
    dome(ext, cx, cy, Z + SPRING, RO, SEG, 12, 'concrete', squash=0.55)
    dome(inn, cx, cy, Z + SPRING, RI, SEG, 12, 'plaster_grey', squash=0.55, inward=True)
    top = Z + SPRING + RO * 0.55
    # lightning rods + dome vent + aviation light
    for dx, dy in ((0, 0), (3, 2), (-3, 2), (0, -4)):
        strut(ext, (cx + dx, cy + dy, top - 0.4), (cx + dx, cy + dy, top + 4.5), 0.06, 'steel')
    cyl(ext, cx, cy, top - 0.6, 0.8, 1.0, 12, 'steel_dark')
    # ---- personnel airlock (west)  walkable steel tunnel through the wall
    ax = cx - (RO + 3.6)
    airlock = MB('al')
    shell(ext, cx - RI - 1.0 - 1.9, cy - 1.47, 8.8, 3.6, Z, 3.4, 0.18, 'steel_paint_green', 0.0,
          ops=[O('E', 0, 2.2, 2.4), O('W', 0, 2.2, 2.4)], roof=True, floor_mat='metal_plate')
    ceiling_lights(inn, cx - RI - 5.0, cy - 0.6, cx - RI + 1.5, cy + 0.6, Z + 3.3, 2, 1, lm=False)
    # lintel & jambs over door seg already in wall: add stub wall under lintel region as jambs
    # equipment hatch (outside, 225deg): barrel + bolted cover
    ah = ang(225)
    hx, hy = cx + (RO + 0.0) * math.cos(ah), cy + (RO + 0.0) * math.sin(ah)
    tube(ext, [(hx, hy, Z + 8.0), (hx + 1.4 * math.cos(ah), hy + 1.4 * math.sin(ah), Z + 8.0)], 3.2, 24, 'steel_paint_green')
    tube(ext, [(hx + 1.4 * math.cos(ah), hy + 1.4 * math.sin(ah), Z + 8.0), (hx + 1.6 * math.cos(ah), hy + 1.6 * math.sin(ah), Z + 8.0)], 2.7, 24, 'steel_dark')
    # ======================================================================= INTERIOR
    # crane wall (secondary shield), doors at 0,90,180,270 deg
    CR_IN, CR_OUT = 15.5, 16.7
    n = 64
    for i in range(n):
        a0 = 2 * math.pi * i / n
        a1 = 2 * math.pi * (i + 1) / n
        am = (a0 + a1) / 2
        door = any(abs(((math.degrees(am) - d + 180) % 360) - 180) < 5.2 for d in DOORS)
        if door:
            ring_seg(inn, cx, cy, Z + 3.0, CR_IN, CR_OUT, DECK - 3.0, a0, a1, 'concrete', cap_bot=True, in_mat='concrete')
        else:
            ring_seg(inn, cx, cy, Z, CR_IN, CR_OUT, DECK, a0, a1, 'concrete', in_mat='concrete')
    for d in DOORS:
        for sgn in (-1, 1):
            a = ang(d + sgn * 5.5)
            ring_seg(inn, cx, cy, Z, CR_IN, CR_OUT, 3.2, a, a + 1e-4, 'concrete', cap0=True, cap1=True, cap_top=False)
    # operating deck with holes
    loops = [90, 270]
    S = []
    for d in loops:
        u = (math.cos(ang(d)), math.sin(ang(d)))
        S.append((cx + SGR * u[0], cy + SGR * u[1]))
    PZR = (cx - 8.0 * 1.0 if mirror > 0 else cx + 8.0, cy)   # pressurizer location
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
    # mezzanine ring in annulus (grating-look steel), skipping stair sector & door arcs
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
    # handrails on mezzanine inner edge
    pts = [(cx + 16.9 * math.cos(ang(a)), cy + 16.9 * math.sin(ang(a))) for a in range(0, 361, 6) if not (stair_a0 - 6 <= a <= stair_a1 + 6)]
    rail_line(inn, [p for p in pts if True], Z + MEZ, 'paint_yellow', post=3.0)
    # curved concrete stairs ground -> deck along the annulus (250->350 deg)
    helical_stairs(inn, cx, cy, 19.6, 1.9, ang(stair_a0), ang(stair_a1), Z, Z + DECK, 0.18)
    # deck rails around holes (SG holes / cavity)
    rail_line(inn, [(cx - 5.2, cy - 4.6), (cx + 5.2, cy - 4.6), (cx + 5.2, cy + 4.6), (cx - 5.2, cy + 4.6)], Z + DECK, closed=True)
    for (sx_, sy_) in S:
        rail_line(inn, [(sx_ - SGH, sy_ - SGH), (sx_ + SGH, sy_ - SGH), (sx_ + SGH, sy_ + SGH), (sx_ - SGH, sy_ + SGH)], Z + DECK, closed=True)
    # stair-side deck guard
    arc = [(cx + 17.2 * math.cos(ang(a)), cy + 17.2 * math.sin(ang(a))) for a in range(int(stair_a0) - 2, int(stair_a1) + 3, 4)]
    rail_line(inn, arc, Z + DECK, post=2.5)
    # ---- reactor cavity concrete (primary shield) + refuel cavity + shield plugs
    ring_seg(inn, cx, cy, Z, 3.15, 5.3, 12.8, 0, 2 * math.pi, 'concrete') if False else None
    for i in range(32):
        a0 = 2 * math.pi * i / 32
        a1 = 2 * math.pi * (i + 1) / 32
        ring_seg(inn, cx, cy, Z, 3.15, 5.3, 13.0, a0, a1, 'concrete', in_mat='concrete')
    box2(inn, cx - 5.2, cy - 4.6, cx - 4.6, cy + 4.6, Z + 13, Z + DECK, 'concrete')
    box2(inn, cx + 4.6, cy - 4.6, cx + 5.2, cy + 4.6, Z + 13, Z + DECK, 'concrete')
    box2(inn, cx - 5.2, cy - 4.6, cx + 5.2, cy - 4.0, Z + 13, Z + DECK, 'concrete')
    box2(inn, cx - 5.2, cy + 4.0, cx + 5.2, cy + 4.6, Z + 13, Z + DECK, 'concrete')
    box2(inn, cx - 5.2, cy - 4.6, cx + 5.2, cy + 4.6, Z + 12.8, Z + 13.0, 'concrete', bottom=True)
    # ---- Combustion Engineering 2x4 NSSS (RPV head, 2 SGs, 4 RCPs, pressurizer, SITs)
    ce_nsss.build(inn, ext, cx, cy, Z, DECK, RI, mirror)
    # fan coolers & ductwork in annulus
    for d in (60, 120, 200, 240, 285 if False else 20):
        a = ang(d)
        x_, y_ = cx + 19.5 * math.cos(a), cy + 19.5 * math.sin(a)
        box(inn, x_, y_, Z + MEZ + 0.2, 3.0, 2.2, 2.6, 'steel_paint_blue', rot=a + math.pi / 2)
        cyl(inn, x_, y_, Z + MEZ + 2.8, 0.9, 0.25, 14, 'steel_dark')
    # containment spray ring in the dome + header
    hr = Z + SPRING + 6.0
    ring = [(cx + 13.0 * math.cos(ang(a)), cy + 13.0 * math.sin(ang(a)), hr) for a in range(0, 361, 15)]
    tube(inn, ring, 0.2, 8, 'steel', caps=False)
    ring2 = [(cx + 7.0 * math.cos(ang(a)), cy + 7.0 * math.sin(ang(a)), hr + 4.5) for a in range(0, 361, 15)]
    tube(inn, ring2, 0.15, 8, 'steel', caps=False)
    for a in range(0, 360, 30):
        strut(inn, (cx + 13.0 * math.cos(ang(a)), cy + 13.0 * math.sin(ang(a)), hr), (cx + 7.0 * math.cos(ang(a)), cy + 7.0 * math.sin(ang(a)), hr + 4.5), 0.12, 'steel')
        for q in range(2):
            nx_ = cx + (13.0 - q * 0.4) * math.cos(ang(a + 7)); ny_ = cy + 13.0 * math.sin(ang(a + 7))
            cyl(inn, nx_, ny_, hr - 0.4, 0.05, 0.4, 6, 'steel')
    # ---- polar crane (runway at springline radius 21 m, two girders + trolley + hook)
    zc = Z + SPRING - 1.2
    runway = [(cx + 21.0 * math.cos(ang(a)), cy + 21.0 * math.sin(ang(a)), zc) for a in range(0, 361, 6)]
    tube(inn, runway, 0.35, 6, 'steel_dark', caps=False)
    for a in range(0, 360, 15):
        x_, y_ = cx + 21.5 * math.cos(ang(a)), cy + 21.5 * math.sin(ang(a))
        box(inn, x_, y_, zc - 1.2, 0.6, 0.6, 1.3, 'steel_dark', rot=ang(a))
    ca = ang(160 if mirror > 0 else 20)  # crane parked orientation
    c_, s_ = math.cos(ca), math.sin(ca)
    for off in (-1.6, 1.6):
        a_ = (cx - 21 * c_ - s_ * off, cy - 21 * s_ + c_ * off, zc + 0.35)
        b_ = (cx + 21 * c_ - s_ * off, cy + 21 * s_ + c_ * off, zc + 0.35)
        strut(inn, a_, b_, 1.0, 'paint_yellow', 1.8)
    for sgn in (-1, 1):
        ex, ey = cx + sgn * 21 * c_, cy + sgn * 21 * s_
        box(inn, ex, ey, zc - 0.3, 1.2, 4.0, 1.4, 'steel_dark', rot=ca + math.pi / 2)
    box(inn, cx + 3 * c_, cy + 3 * s_, zc + 1.2, 4.0, 3.6, 1.8, 'steel_paint_blue', rot=ca)
    strut(inn, (cx + 3 * c_, cy + 3 * s_, zc + 1.2), (cx + 3 * c_, cy + 3 * s_, zc - 9.0), 0.1, 'steel_dark')
    box(inn, cx + 3 * c_, cy + 3 * s_, zc - 10.0, 1.0, 0.7, 1.0, 'paint_yellow')
    box(inn, cx - 17 * c_ - 1.6 * (-s_), cy - 17 * s_ + 1.6 * c_, zc - 2.5, 3.0, 3.0, 2.4, 'steel_paint_green', rot=ca)   # operator cab
    # lights
    for a in range(0, 360, 30):
        x_, y_ = cx + 19.5 * math.cos(ang(a)), cy + 19.5 * math.sin(ang(a))
        box(inn, x_, y_, Z + MEZ - 0.6, 0.6, 0.15, 0.1, 'lamp')
        box(inn, x_, y_, Z + DECK - 0.5, 0.6, 0.15, 0.1, 'lamp')
        if a % 60 == 0:
            light(x_, y_, Z + MEZ - 1.0, 2000.0, 1100.0, (1.0, 0.95, 0.85))
            light(x_, y_, Z + DECK - 1.0, 2400.0, 1300.0, (1.0, 0.95, 0.85))
    for a in range(0, 360, 60):
        x_, y_ = cx + 10.0 * math.cos(ang(a)), cy + 10.0 * math.sin(ang(a))
        light(x_, y_, Z + 18.0, 5000.0, 1600.0, (1.0, 0.95, 0.88))
        light(x_, y_, Z + 40.0, 8000.0, 2600.0, (1.0, 0.95, 0.9))
        box(inn, x_, y_, Z + DECK + 3.0 if False else Z + 38.0, 1.4, 0.25, 0.12, 'lamp')
    light(cx, cy, Z + DECK + 4.0, 8000.0, 2200.0, (1.0, 0.96, 0.9))
    light(cx - 19.0, cy, Z + 3.0, 2200.0, 900.0, (1.0, 0.95, 0.85))
    light(cx - 19.0, cy + 5, Z + 3.0, 2200.0, 900.0, (1.0, 0.95, 0.85))
    light(cx - 12.0, cy, Z + 6.0, 3000.0, 1400.0, (1.0, 0.95, 0.85))
    light(cx, cy, Z + 6.0, 3000.0, 1400.0, (1.0, 0.95, 0.85))
    return dict(airlock=(cx - RI - 4.0, cy), top=top)
