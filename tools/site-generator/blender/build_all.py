"""PWRSite generator, San Onofre (SONGS) edition.

World = real DEM + OSM (hf.py / geo_world.py / terrain.py) in the plant frame (+x towards the Pacific, +y along the coast
towards Unit 3, containment axis x = -20, unit spacing 131.76 m).  The nuclear island is hand built on the real grade
(Z = 10 here = 30 ft MSL, sea level = z 0.9).
"""
import sys, time, json, math, random, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import lib
from lib import *
import hf, kit
from kit import *
import kit2, containment, plant, mcr, siteb, yard, world, nature, terrain, texgen, geo_world

T0 = time.time()
ONLY = os.environ.get("PWR_ONLY", "")


def log(*a):
    print("[%.1fs]" % (time.time() - T0), *a, flush=True)


reset_scene()
Z = 10.0
rng = random.Random(2026)
np_ = __import__('numpy')

if not os.environ.get("PWR_NOTEX"):
    texgen.make_all()
    log("textures")

# ---------------------------------------------------------------- props
siteb.make_props()
nature.make_props()
world.make_cars()
import humans
humans.make_human_props()
log("props", len(PROPS))

manifest = dict(files=[], instances={}, lights=[], notes={})

# ================================================================ TERRAIN (real DEM) with graded road / rail corridors
log("corridors", geo_world.plan_corridors(), "cells", hf.bake_stamps())
terr = terrain.build_terrain()
log("terrain", len(terr), "tiles")

# ================================================================ POWER BLOCK (core)
DY = 65.88            # real SONGS Unit 2 / 3 containment spacing is 131.76 m
HX = 73.0             # turbine hall centre (halls run parallel to the coast)
U1 = MB('PlantUnit1')    # generator "unit 1" = real Unit 3 (+y)
U2 = MB('PlantUnit2')    # real Unit 2 (-y)
CM = MB('PlantCommon')
MCR = MB('PlantMCR')     # dedicated high-detail Level 2 Main Control Room
WT = MB('PlantWater')    # translucent water (separate mesh)

C1 = (-20.0, DY)
C2 = (-20.0, -DY)
containment.build_containment(U1, U1, C1[0], C1[1], 'U1', 1)
containment.build_containment(U2, U2, C2[0], C2[1], 'U2', -1)
log("containment", len(U1.F))
plant.build_aux(U1, C1[0], C1[1], rng, 1)
plant.build_aux(U2, C2[0], C2[1], rng, -1)
log("aux", len(U1.F))
# turbine halls: rotated so the long axis is parallel to the shore, HP end towards the unit centre line
geo_world.local_build(plant.build_turbine, ['PlantUnit1'], [U1], HX, DY, 0.0, 90.0, 0.0, 0.0, rng, 1, False)
geo_world.local_build(plant.build_turbine, ['PlantUnit2'], [U2], HX, -DY, 0.0, -90.0, 0.0, 0.0, rng, -1, False)
log("turbine", len(U1.F))
# Emergency Diesel Generator Buildings positioned cleanly along the West PA edge (x=-64..-50, y=+-97..+-127)
geo_world.local_build(plant.build_diesel, ['PlantUnit1'], [U1], -57.0,  112.0, 0.0, 90.0, 0.0, 0.0, rng)
geo_world.local_build(plant.build_diesel, ['PlantUnit2'], [U2], -57.0, -112.0, 0.0, 90.0, 0.0, 0.0, rng)
plant.build_fuel(CM, WT, 27.0, DY + 44.0, rng)
plant.build_fuel(CM, WT, 27.0, -(DY + 44.0), rng)
plant.build_control(CM, -35.0, 0.0, rng)
mcr_layout = mcr.build_mcr(MCR, -35.0, 0.0, Z, rng)
log("fuel/control", len(CM.F), "mcr", len(MCR.F))
# (SONGS has no tall stack; vents are on the buildings)
for sg in (1, -1):
    plant.build_intake(CM, 252.0, sg * DY, dx=-122.0)
    # the pump house overhangs the shore: piles down to the beach
    for xx in (108.0, 118.0, 128.0, 138.0):
        for yy in (sg * DY - 17.0, sg * DY + 17.0):
            zg = hf.h1(xx, yy)
            cyl(CM, xx, yy, zg - 1.0, 0.9, Z + 0.2 - zg + 1.0, 12, 'concrete')
# Main Steam Isolation Valve (MSIV) concrete enclosures + steam (4 per unit) and feedwater (2 per unit) pipe bridges into Turbine Halls
for sg in (1, -1):
    cy = sg * DY
    yend = cy - sg * 38.5
    # Concrete MSIV valve house nestled cleanly in the exterior alley between Aux east wall and Turbine Hall west wall (x=51.0)
    msiv_y = cy - sg * 16.0
    shell(CM, 47.0, msiv_y, 6.8, 14.0, Z, 18.5, 0.55, 'concrete', 0.0,
          ops=[O('S' if sg > 0 else 'N', 0, 2.4, 2.6)], parapet=0.8, floor_mat='concrete_worn')
    sign(CM, "UNIT %d MSIV & FEEDWATER VAULT" % (3 if sg > 0 else 2),
         47.0, msiv_y - sg * 7.06, Z + 14.0, 6.2, 0.44, -90.0 if sg > 0 else 90.0,
         bg='paint_black', fg='paint_yellow', border='paint_yellow')
    for k in range(4):
        ys = cy - sg * 18.0 + (k - 1.5) * 1.4
        tube(CM, catmull([(49.0, ys, Z + 16.0), (52.5, ys, Z + 16.2), (62.0, (ys + yend) / 2.0, Z + 17.0), (HX + (k - 1.5) * 0.5, yend, Z + 17.6)], 3), 0.44, 14, 'steel_insulation')
        # Structural steel pipe-bridge bents outside Turbine Hall west wall
        box(CM, 50.3, (ys + yend) * 0.5, Z, 0.40, 0.40, 16.8, 'steel_dark')
    for k in range(2):
        ys = cy - sg * 8.0 + (k - 0.5) * 3.0
        tube(CM, [(49.0, ys, Z + 12.0), (62.0, ys, Z + 12.0), (66.0, ys, Z + 5.0)], 0.32, 12, 'steel')
# condensate / demin tanks with climbable caged ladders
for (x, y, r, h, m) in ((22.0, 28.0, 7.0, 13.0, 'steel'), (22.0, -28.0, 7.0, 13.0, 'steel')):
    tank_v(CM, x, y, Z, r, h, m, dome_top=True, seg=28, ladder=False)
    register_ladder(CM, x - r - 0.14, y, Z, Z + h, 180.0, cage=True)
    light(x + r + 3, y, Z + 5, 2200.0, 1200.0, (1.0, 0.88, 0.68), night=True)
# radwaste + hot machine shop (walkable), between the units
rw = (24.0, 0.0)
shell(CM, rw[0], rw[1], 44.0, 30.0, Z, 18.0, 0.7, 'concrete', 0.0, ops=[O('W', 0, 4.0, 4.5), O('S', 8, 3.0, 3.2), O('N', -8, 3.0, 3.2)], parapet=1.0)
for k, kind in enumerate(['tanks', 'pumps', 'hx', 'valves']):
    xa = rw[0] - 21.0 + k * 10.5
    kit2.fill_room(CM, kind, xa, rw[1] - 13.5, xa + 10.0, rw[1] + 13.5, Z, 18.0, rng)
log("common")

# ================================================================ PROTECTED AREA + SECURITY
SEC = MB('Security')
PAX0, PAY = -66.0, 148.0
east = lambda y: min(112.0, float(hf.pad_east_x(y)) - 2.0)
fz = lambda x, y: Z
ys_ = [float(v) for v in np_.arange(-PAY, PAY + 0.1, 12.0)]
E_in = [(east(y), y) for y in ys_]
E_out = [(east(y) + 3.0, y * 1.0 + (3.0 if y > 0 else -3.0)) for y in ys_]
# inner PA fence (razor wire) with clean gaps for vehicle sally port (x -48..-32) and SAF (x -18..-2)
siteb.fence_poly(SEC, [(-2.0, -PAY)] + E_in + [(PAX0, PAY), (PAX0, -PAY), (-48.0, -PAY)], fz, 3.4, razor=True, closed=False)
siteb.fence_poly(SEC, [(-32.0, -PAY), (-18.0, -PAY)], fz, 3.4, razor=True, closed=False)
# outer isolation-zone fence (also breaks cleanly around SAF x=-18..-2 so zero fence crosses SAF!)
siteb.fence_poly(SEC, [(-2.0, -PAY - 3.0)] + E_out + [(-60.0, PAY + 3.0)], fz, 3.0, razor=False, closed=False)
siteb.fence_poly(SEC, [(-32.0, -PAY - 3.0), (-18.0, -PAY - 3.0)], fz, 3.0, razor=False, closed=False)
siteb.fence_poly(SEC, [(-48.0, -PAY - 3.0), (-60.0, -PAY - 3.0)], fz, 3.0, razor=False, closed=False)
for (tx, ty) in ((PAX0 + 4, -PAY - 6), (PAX0 + 4, PAY + 6), (east(-PAY) - 2, -PAY - 6), (east(PAY) - 2, PAY + 6), (30.0, -PAY - 6), (30.0, PAY + 6)):
    siteb.guard_tower(SEC, tx, ty)
# Security Access Facility sits ON the PA fence line (y=-148, spanning y=-161..-135, x=-18..-2) — 100% SOUTH of the access road!
geo_world.local_build(siteb.saf, ['Security'], [SEC], -10.0, -148.0, 0.0, 90.0, 0.0, 0.0, rng)
# vehicle sally port: gate house, barriers, jersey chicane (clear of SAF and road!)
shell(SEC, -26.0, -153.0, 7.0, 4.0, Z, 3.2, 0.2, 'concrete', 0.0, ops=[O('W', 0, 2.2, 1.3, sill=0.9, glass='glass_blue'), O('S', 0, 1.0, 2.1), O('N', 0, 2.0, 1.2, sill=0.9, glass='glass_blue')], parapet=0.3, floor_mat='tile_floor')
box(SEC, -26.0, -153.0, Z + 3.2, 11.0, 7.0, 0.35, 'paint_white')
for dx in (-4.0, 4.0):
    box(SEC, -26.0, -153.0 + dx * 1.2, Z, 0.5, 0.5, 4.2, 'paint_yellow')
# Motorized Sally Port barrier cabinets, traffic signals, catch forks & arms are spawned at runtime by APWRGateArm!
# Vehicle anti-ram bollards along perimeter south of road (breaks cleanly for Sally Port & SAF!)
siteb.vehicle_barriers(SEC, -64.0, -162.4, -49.0, -162.4)
siteb.vehicle_barriers(SEC, -30.0, -162.4, -19.5, -162.4)
siteb.vehicle_barriers(SEC,   0.0, -162.4, 100.0, -162.4)
for x in range(-60, 100, 30):
    place('camera_pole', x, PAY + 5.0, Z, 0.0)
    place('camera_pole', x, -PAY - 5.0, Z, 0.0)
for y in range(-130, 131, 30):
    place('camera_pole', PAX0 - 2.0, y, Z, 90.0)
for y in ys_[::3]:
    place('camera_pole', east(y) - 1.0, y, Z, 90.0)
log("security")

# ================================================================ SITE BUILDINGS (plant yard)
SB = MB('SiteBuildings')
ASP = MB('SiteRoads')
MRK = MB('SiteMarkings')
# 230 kV switchyard on the mesa bench (OSM substation polygon: x -164..-99, y -139..149)
geo_world.local_build(siteb.switchyard, ['SiteBuildings'], [SB], -131.5, 5.0, hf.PAD2['z'] - Z, 90.0, 0.0, 0.0, 286.0, 58.0, rng)
# ISFSI (dry cask storage) at the real location
geo_world.local_build(siteb.isfsi, ['SiteBuildings'], [SB], -3.0, -314.0, hf.PAD3['z'] - Z, 0.0, 0.0, 0.0, rng)
# north-strip support buildings (their doors face the plant road to the south)
geo_world.local_build(siteb.fire_station, ['SiteBuildings'], [SB], 43.0, -182.0, 0.0, 180.0, 0.0, 0.0, rng)
geo_world.local_build(siteb.warehouse, ['SiteBuildings'], [SB], 82.0, -186.0, 0.0, 180.0, 0.0, 0.0, 44.0, 26.0, rng, 0.0, 10.0)
# south strip: training building + fuel-oil tank farm
siteb.office_building(SB, -20.0, 184.0, 48.0, 18.0, floors=3, fh=4.2, wall='plaster_grey', rot=0.0, kind='training', rng=rng)
siteb.tank_farm(SB, 40.0, 170.0, rng)
# warning sirens
for (sx_, sy_) in ((-72.0, -172.0), (100.0, -168.0), (-72.0, 170.0), (70.0, 190.0)):
    cyl(SB, sx_, sy_, Z, 0.25, 12.0, 8, 'steel_dark')
    box(SB, sx_, sy_, Z + 12.0, 1.4, 1.4, 0.9, 'paint_white')
# Continuous contiguous concrete retaining seawall from seabed (-3.0m) up to parapet (Z+1.15m) — ZERO gaps or overhangs!
_sw_ys = [float(v) for v in np_.arange(-208.0, 208.1, 4.0)]
_sw_pts = [(float(hf.pad_east_x(y)) - 0.6, y) for y in _sw_ys]
for _i in range(len(_sw_pts) - 1):
    x0_, y0_ = _sw_pts[_i]
    x1_, y1_ = _sw_pts[_i + 1]
    # Solid lower retaining wall footing from Z = -3.0 up to Z + 0.05 (battered outward toward ocean)
    SB.face([(x0_ - 1.2, y0_, -3.0), (x1_ - 1.2, y1_, -3.0), (x1_ - 1.2, y1_, Z + 0.05), (x0_ - 1.2, y0_, Z + 0.05)], 'concrete')
    SB.face([(x1_ + 1.4, y1_, -3.0), (x0_ + 1.4, y0_, -3.0), (x0_ + 0.45, y0_, Z + 0.05), (x1_ + 0.45, y1_, Z + 0.05)], 'concrete')
    SB.face([(x0_ - 1.2, y0_, Z + 0.05), (x1_ - 1.2, y1_, Z + 0.05), (x1_ + 0.45, y1_, Z + 0.05), (x0_ + 0.45, y0_, Z + 0.05)], 'concrete')
    # Upper seawall parapet wall (Z + 0.05 to Z + 1.15, continuous with zero vertical seams)
    SB.face([(x0_ - 0.35, y0_, Z + 0.05), (x1_ - 0.35, y1_, Z + 0.05), (x1_ - 0.35, y1_, Z + 1.15), (x0_ - 0.35, y0_, Z + 1.15)], 'concrete')
    SB.face([(x1_ + 0.40, y1_, Z + 0.05), (x0_ + 0.40, y0_, Z + 0.05), (x0_ + 0.40, y0_, Z + 1.15), (x1_ + 0.40, y1_, Z + 1.15)], 'concrete')
    SB.face([(x0_ - 0.35, y0_, Z + 1.15), (x1_ - 0.35, y1_, Z + 1.15), (x1_ + 0.40, y1_, Z + 1.15), (x0_ + 0.40, y0_, Z + 1.15)], 'concrete_new')
# End return wing walls closing North (-208) and South (+208) seawall ends cleanly into the pad
for _end_x, _end_y in (_sw_pts[0], _sw_pts[-1]):
    box(SB, _end_x - 3.5, _end_y, -3.0, 9.0, 1.4, Z + 4.15, 'concrete')
rr = random.Random(21)
for i in range(int(412.0 / 3.2)):
    y = -206.0 + i * 3.2
    xe = float(hf.pad_east_x(y))
    for row in range(2):
        xx = xe + 1.6 + row * 3.0 + rr.uniform(-0.6, 0.6)
        zz = hf.h1(xx, y)
        place('rock_' + rr.choice('abc'), xx, y + rr.uniform(-1.0, 1.0), zz - 0.3, rr.uniform(0, 360), rr.uniform(1.4, 2.4))
log("site buildings", len(SB.F))

# Protected Area Inside-Plant Campus (internal paved roads, covered green walkways, wayfinding gantries,
# overhead pipe bridges, Central GSU transformer bay, RCA checkpoints, utility carts, gas cages & floodlights!)
yard.build_protected_area_yard(SB, ASP, MRK, rng)
log("protected area yard", len(SB.F))

# parking lots (north strip) + plant roads
# visitor / employee lots: one double-stall block each, clear of the rail spur (x = -76) and of the arrival plaza
world.DRIVABLE = True
world.parking_lot(ASP, MRK, -68.0, -201.0, -30.0, -183.0, rng, z=Z, fill=0.45, lights=False)
world.parking_lot(ASP, MRK, 2.0, -201.0, 26.0, -183.0, rng, z=Z, fill=0.35, lights=False)
# Parked cars cleanly in dedicated off-road north pull-out bays (y=-176.5, 100% clear of road lanes & bulbs!)
for (cx_, cy_, ca_) in (
    (-34.0, -176.5, 0.0), (-24.0, -176.5, 0.0), (-14.0, -176.5, 0.0),
    (  6.0, -176.5, 180.0), (16.0, -176.5, 180.0), (26.0, -176.5, 180.0),
):
    world.place_car(cx_, cy_, Z + 0.05, ca_, rng)
world.DRIVABLE = False


def proad(pts, w=9.0, kind='plant', flat=Z, sidewalk=False):
    world.road(ASP, MRK, pts, w, kind, 6.0, 0.04, flat=flat, sidewalk=sidewalk)


# graded access road from the mesa service road down to the plant (smooth Catmull spline matching hf.CUTS corridor,
# smoothly blended into exact Z + 0.04 at (-84, -168) with ZERO cliff step!)
_ac_ctrl = [(-162.0, -250.0), (-124.0, -238.0), (-102.0, -214.0), (-88.0, -189.0), (-84.0, -168.0)]
world.road(ASP, MRK, [(p[0], p[1]) for p in catmull(_ac_ctrl, 6)], 8.2, 'plant', 3.0, 0.075, flat=None, sidewalk=False, swin=5, end_z=Z + 0.04)
proad([(-84.0, -168.0), (-60.0, -168.0), (-40.0, -168.0), (40.0, -168.0), (104.0, -168.0)], 9.6)
# Pedestrian crosswalk across main access road right into SAF North entrance plaza!
yard._crosswalk(MRK, -10.0, -168.0, w=3.6, span=8.8, rot=math.pi / 2, z=Z + 0.064)
# Wide smooth turn-around bulbs (R=11.5 m, AI turn radius 8.2 m, seated slightly below proad top -> ZERO Z-fighting!)
BULB_W, BULB_E = (-66.0, -168.0), (102.0, -168.0)
for (bx_, by_) in (BULB_W, BULB_E):
    cyl(ASP, bx_, by_, Z - 0.015, 11.5, 0.050, 44, 'asphalt', top_mat='asphalt')
    for k_ in range(28):
        a_ = 2 * math.pi * k_ / 28
        box(MRK, bx_ + 11.1 * math.cos(a_), by_ + 11.1 * math.sin(a_), Z + 0.056, 0.9, 0.14, 0.008, 'road_line_white', rot=a_ + math.pi / 2)
_xs = list(np_.arange(BULB_W[0] + 4.0, BULB_E[0] - 3.0, 5.0))
_east = [(x, -168.0 - 2.4) for x in _xs]
_west = [(x, -168.0 + 2.4) for x in reversed(_xs)]
_e_bulb = [(BULB_E[0] + 8.2 * math.cos(a), BULB_E[1] + 8.2 * math.sin(a)) for a in np_.linspace(-math.pi / 2, math.pi / 2, 12)]
_w_bulb = [(BULB_W[0] + 8.2 * math.cos(a), BULB_W[1] + 8.2 * math.sin(a)) for a in np_.linspace(math.pi / 2, 3 * math.pi / 2, 12)]
PLANT_LOOP = [(round(x, 2), round(y, 2), Z + 0.05) for (x, y) in (_east + _e_bulb + _west + _w_bulb)]
# on-site rail spur along the inland side of the plant (real: x = -77..-68, y = -100..160)
log("roads")

# street lighting, hydrants, bits (strictly clear of SAF x=-20..0, Sally Port x=-48..-32, and BULB_W at (-66,-168)!)
for x in (-52.0, -28.0, 2.0, 32.0, 62.0, 92.0):
    place('lamp_post', x, -174.5, Z, -90.0)
for x in (-52.0, 12.0, 42.0, 72.0):
    place('lamp_post', x, -161.8, Z, 90.0)
for x in (-60.0, -36.0, -12.0, 14.0):
    place('lamp_post', x, -184.0, Z, 90.0)            # lot lighting on the lot edge
for x in range(-60, 91, 24):
    place('lamp_post', x, PAY + 3.5, Z, 90.0)
    if not (-48.0 <= x <= 2.0):
        place('lamp_post', x, -PAY - 4.0, Z, -90.0)
for y in range(-140, 141, 24):
    place('lamp_post', PAX0 - 3.0, y, Z, 0.0)
for k in range(22):
    hx_ = -60.0 + k * 8.0
    if not (-48.0 <= hx_ <= 2.0):
        place('hydrant', hx_, PAY - 1.0 if k % 2 else -PAY + 1.0, Z, 0.0)
# arrival plaza (player spawn): concrete apron, kerb, flags, entrance monument, benches, planters
PLX0, PLX1, PLY0, PLY1 = -66.0, -40.0, -182.0, -173.5
box2(ASP, PLX0, PLY0, PLX1, PLY1, Z + 0.02, Z + 0.10, 'concrete_new', top='concrete_new', bottom=False)
for (ax_, ay_, bx_, by_) in ((PLX0, PLY0, PLX1, PLY0 + 0.25), (PLX0, PLY1 - 0.25, PLX1, PLY1), (PLX0, PLY0, PLX0 + 0.25, PLY1), (PLX1 - 0.25, PLY0, PLX1, PLY1)):
    box2(ASP, ax_, ay_, bx_, by_, Z + 0.10, Z + 0.28, 'concrete')
mx_ = 0.5 * (PLX0 + PLX1)
# monument wall with the plant name (readable from the spawn point, which looks +y)
box2(SB, mx_ - 5.5, PLY1 - 1.6, mx_ + 5.5, PLY1 - 0.6, Z + 0.10, Z + 0.35, 'concrete')
box2(SB, mx_ - 5.0, PLY1 - 1.3, mx_ + 5.0, PLY1 - 0.9, Z + 0.35, Z + 2.2, 'concrete_new', top='concrete')
sign(SB, "SAN ONOFRE", mx_, PLY1 - 1.3, Z + 1.30, 8.4, 0.62, -90.0, bg='steel_dark', fg='paint_white')
sign(SB, "NUCLEAR GENERATING STATION", mx_, PLY1 - 1.3, Z + 0.62, 8.4, 0.46, -90.0, bg='steel_dark', fg='paint_white')
for k, fx in enumerate((-63.5, -62.0, -60.5)):
    cyl(SB, fx, PLY0 + 1.2, Z + 0.1, 0.07, 9.0, 8, 'steel')
    box(SB, fx + 0.55, PLY0 + 1.2, Z + 7.3, 1.1, 0.02, 0.7, ('paint_red', 'paint_white', 'paint_blue')[k])
for bx in (-57.0, -49.0):
    place('bench', bx, PLY0 + 1.6, Z + 0.1, 90.0)
for k in range(3):
    box2(SB, PLX1 + 0.2, PLY0 + 1.0 + k * 3.2, PLX1 + 1.6, PLY0 + 2.6 + k * 3.2, Z, Z + 0.5, 'concrete')
    place('palm_' + 'ab'[k % 2], PLX1 + 0.9, PLY0 + 1.8 + k * 3.2, Z + 0.45, rng.uniform(0, 360), 0.9)
for k in range(12):
    px_ = -34.0 + k * 11.0
    if (-55.0 <= px_ <= 5.0) or (27.0 <= px_ <= 60.0):
        continue
    place('palm_' + 'ab'[k % 2], px_, -176.5, Z, rng.uniform(0, 360), rng.uniform(0.95, 1.15))

# ---- Exterior North & South Strip Industrial Aprons, Laydown Yards, Fleet Parking & Bluff Chaparral ----
# 1) North Strip (y = -204..-173): paved Fire Station turnout & Warehouse loading/laydown aprons (eliminates bare tan dirt!)
box2(ASP, 27.0, -203.0, 106.0, -172.8, Z - 0.45, Z + 0.025, 'concrete_worn', top='concrete_worn', bottom=False)
box2(ASP, -76.0, -204.0, 27.5, -172.8, Z - 0.45, Z + 0.015, 'asphalt', top='asphalt', bottom=False)
# Fire Station bright red-bordered emergency apparatus turnout pad (x=31..55, y=-174..-168.5)
box2(MRK, 32.0, -177.2, 54.0, -172.6, Z + 0.025, Z + 0.038, 'concrete_new', top='concrete_new', bottom=False)
box(MRK, 43.0, -172.9, Z + 0.040, 22.0, 0.25, 0.008, 'paint_red')
# Warehouse loading dock staging containers, dumpsters, Jersey barriers & parked service fleet
for (cx_, cy_, rot_, cname) in (
    (101.0, -196.0,  90.0, 'container_blue'),
    (101.0, -189.0,  90.0, 'container_grey'),
    ( 60.5, -197.5,   0.0, 'container_green'),
    ( 67.5, -197.5,   0.0, 'container_red'),
    ( 57.5, -189.0,  90.0, 'dumpster'),
    ( 57.5, -185.0,  90.0, 'dumpster'),
):
    place(cname, cx_, cy_, Z + 0.025, rot_)
for jx in range(-66, 102, 10):
    place('jersey', float(jx), -203.5, Z + 0.02, 0.0)
for (vx, vy, va) in ((33.5, -196.0, 90.0), (37.5, -196.0, 90.0), (63.0, -176.5, 180.0), (72.0, -176.5, 180.0), (88.0, -176.5, 180.0)):
    world.place_car(vx, vy, Z + 0.04, va, rng)

# 2) South Strip (y = +150..+204): paved Training Center & Tank Farm aprons, service road, employee lot & laydown!
box2(ASP, -68.0, 151.0, 105.0, 203.0, Z - 0.45, Z + 0.02, 'concrete_worn', top='concrete_worn', bottom=False)
proad([(-64.0, 159.0), (102.0, 159.0)], 7.6)
world.parking_lot(ASP, MRK, -62.0, 165.0, -45.0, 198.0, rng, z=Z + 0.02, fill=0.55, lights=False)
for (cx_, cy_, rot_, cname) in (
    ( 80.0, 170.0, 90.0, 'container_blue'),
    ( 84.0, 170.0, 90.0, 'container_grey'),
    ( 88.0, 170.0, 90.0, 'container_green'),
    ( 80.0, 180.0,  0.0, 'container_red'),
    ( 88.0, 180.0,  0.0, 'container_grey'),
    ( 76.0, 192.0, 90.0, 'dumpster'),
    ( 80.0, 192.0, 90.0, 'dumpster'),
    (-40.0, 198.0,  0.0, 'dumpster'),
):
    place(cname, cx_, cy_, Z + 0.02, rot_)
for jx in range(-64, 102, 10):
    place('jersey', float(jx), 202.2, Z + 0.02, 0.0)
for px_ in (-42.0, -30.0, -18.0, -6.0, 6.0, 18.0, 94.0):
    place('palm_' + rng.choice('ab'), px_, 199.5, Z + 0.02, rng.uniform(0, 360), rng.uniform(0.95, 1.2))
for px_ in (-58.0, -30.0, 0.0, 30.0, 60.0, 90.0):
    place('lamp_post', px_, 163.5, Z + 0.02, -90.0)

# 3) Coastal Sagebrush / Chaparral & Sandstone Boulders dressing the bare bluff slopes between switchyard & rail spur + north/south edges!
_brng = random.Random(909)
for _ in range(420):
    bx_ = _brng.uniform(-98.0, -75.0)
    by_ = _brng.uniform(-205.0, 205.0)
    if -245.0 <= by_ <= -160.0 and bx_ < -78.0:
        continue  # keep graded access road corridor 100% clear
    bz_ = hf.h1(bx_, by_)
    if bz_ > Z + 0.8:
        place('shrub_' + _brng.choice('ab'), bx_, by_, bz_ - 0.18, _brng.uniform(0, 360), _brng.uniform(0.85, 1.6))
for _ in range(260):
    # Coastal scrub & grass tufts along east bluff rim (outside seawall) and north/south sandy margins
    by_ = _brng.uniform(-260.0, 260.0)
    bx_ = _brng.uniform(-145.0, -100.0) if abs(by_) > 158.0 else _brng.uniform(106.0, 118.0)
    if -255.0 <= by_ <= -155.0 and -160.0 <= bx_ <= -75.0:
        continue
    bz_ = hf.h1(bx_, by_)
    if bz_ > 3.5:
        place('shrub_' + _brng.choice('ab') if _brng.random() < 0.65 else 'tuft', bx_, by_, bz_ - 0.08, _brng.uniform(0, 360), _brng.uniform(0.85, 1.85))

# ================================================================ REAL WORLD AROUND THE PLANT (OSM + DEM)
res = geo_world.build_all(random.Random(5))
log("geo", res)
nat_inst = sum(len(v) for v in INST.values())
log("instances", nat_inst)


# ================================================================ NIGHT LIGHTING (tagged NightLight in the level) + TRAFFIC DATA
def nlight(x, y, z, i, r, c=(1.0, 0.80, 0.52), spot=None):
    d = dict(x=x, y=y, z=z, i=i, r=r, c=c, s=False, n=1)
    if spot:
        d['sp'] = spot          # (pitch_deg, yaw_blender_deg, outer_cone_deg)
    LIGHTS.append(d)


for (pname_, hh, dxx, ii, rr) in (('lamp_post', 8.9, 1.8, 2600.0, 3600.0), ('lamp_short', 4.4, 0.0, 900.0, 2000.0)):
    for (lx, ly, lz, lrot, ls) in INST.get(pname_, []):
        r_ = math.radians(lrot)
        nlight(lx + dxx * math.cos(r_), ly + dxx * math.sin(r_), lz + hh, ii, rr, spot=(-90.0, 0.0, 78.0))
# containment dome floodlights (up-lighting ring with physical concrete pedestals + glowing HPS flood heads!)
for (ccx, ccy) in (C1, C2):
    for k in range(8):
        a_ = math.radians(k * 45.0 + 22.5)
        fx_, fy_ = ccx + 26.8 * math.cos(a_), ccy + 26.8 * math.sin(a_)
        # Physical concrete bollard pedestal + angled sodium floodlight housing pointing at dome!
        box(CM, fx_, fy_, Z, 0.85, 0.85, 0.55, 'concrete', rot=a_)
        box(CM, fx_, fy_, Z + 0.55, 0.68, 0.52, 0.42, 'steel_dark', rot=a_)
        box(CM, fx_, fy_, Z + 0.96, 0.56, 0.40, 0.06, 'lamp_sodium', rot=a_)
        nlight(fx_, fy_, Z + 1.15, 22000.0, 10500.0, (1.0, 0.78, 0.46), spot=(58.0, math.degrees(a_) + 180.0, 44.0))
# switchyard bench floodlights: physical galvanized substation masts with balanced warm HPS pools (ZERO white gravel blow-out!)
for gx in (-154.0, -108.0):
    for gy in range(-120, 125, 48):
        sz_ = hf.PAD2['z']
        cyl(SB, gx, float(gy), sz_, 0.16, 11.5, 8, 'steel_galv', r_top=0.09)
        box(SB, gx, float(gy), sz_ + 11.5, 1.2, 0.32, 0.24, 'steel_dark')
        box(SB, gx, float(gy), sz_ + 11.38, 1.0, 0.26, 0.05, 'lamp_sodium')
        nlight(gx, float(gy), sz_ + 11.0, 1800.0, 3400.0, (1.0, 0.80, 0.48), spot=(-90.0, 0.0, 76.0))
# turbine hall + aux wall packs (physical hooded HPS fixtures + warm grazing lights along inland road!)
for gy in range(-130, 131, 26):
    box(CM, 50.6, float(gy), Z + 9.3, 0.55, 0.75, 0.42, 'steel_dark')
    box(CM, 50.6, float(gy), Z + 9.26, 0.42, 0.62, 0.05, 'lamp_sodium')
    nlight(52.0, float(gy), Z + 8.9, 3800.0, 4200.0, (1.0, 0.80, 0.50), spot=(-70.0, 0.0, 72.0))

# ---- Layered Animated Translucent Steam Plumes rising from Turbine Hall Roof Exhaust Vents (in WT mesh -> pwr_water!)
def _add_steam_plume(mb_w, px, py, pz0, h=22.0, w0=2.4, w1=9.5, drift_x=5.5, drift_y=2.0):
    """Crossed double-sided curved vertical vapor ribbons using MI_steam_plume (animated rising translucent steam)."""
    segs = 6
    for ang_deg in (0.0, 62.0, 124.0):
        ca, sa = math.cos(math.radians(ang_deg)), math.sin(math.radians(ang_deg))
        for i in range(segs):
            t0, t1 = i / segs, (i + 1) / segs
            z0_p, z1_p = pz0 + h * t0, pz0 + h * t1
            r0 = 0.5 * (w0 + (w1 - w0) * (t0 ** 0.75))
            r1 = 0.5 * (w0 + (w1 - w0) * (t1 ** 0.75))
            cx0, cy0 = px + drift_x * (t0 ** 1.4), py + drift_y * (t0 ** 1.4)
            cx1, cy1 = px + drift_x * (t1 ** 1.4), py + drift_y * (t1 ** 1.4)
            p00 = (cx0 - r0 * ca, cy0 - r0 * sa, z0_p)
            p01 = (cx0 + r0 * ca, cy0 + r0 * sa, z0_p)
            p11 = (cx1 + r1 * ca, cy1 + r1 * sa, z1_p)
            p10 = (cx1 - r1 * ca, cy1 - r1 * sa, z1_p)
            uv = [(0.0, t0), (1.0, t0), (1.0, t1), (0.0, t1)]
            mb_w.face([p00, p01, p11, p10], 'steam_plume', smooth=True, uvs=uv)
            mb_w.face([p01, p00, p10, p11], 'steam_plume', smooth=True, uvs=uv)

for sg_p in (-1, 1):
    # Turbine Hall condenser air-ejector & gland-seal steam vents rising above ridge monitor (Image #8 warm backlit plumes!)
    _add_steam_plume(WT, HX - 8.5, sg_p * (DY - 26.0), Z + 35.8, h=24.0, w0=2.2, w1=10.5, drift_x=-6.0, drift_y=sg_p * 3.5)
    _add_steam_plume(WT, HX + 8.5, sg_p * (DY + 14.0), Z + 35.8, h=19.0, w0=1.8, w1=8.2,  drift_x=-4.5, drift_y=sg_p * 2.5)
log("night lights", sum(1 for L in LIGHTS if L.get('n')))
# ================================================================ EXPORT
def to_objs(mbs):
    out = []
    for m in mbs:
        if len(m.F) == 0:
            continue
        o = m.to_obj()
        out.append(o)
    return out


core = to_objs([U1, U2, CM, SEC])
mcr_objs = to_objs([MCR])
support = to_objs([SB, ASP])
markings = to_objs([MRK])
outer = to_objs(geo_world.MBS)
water = to_objs([WT])
terr_files = []
for o in terr:
    fn = "pwr_" + o.name.lower()
    export_fbx([o], fn)
    terr_files.append(dict(file=fn, meshes=[o.name], collision='complex', nanite=False))
export_fbx(core, "pwr_core")
export_fbx(mcr_objs, "pwr_mcr")
export_fbx(support, "pwr_support")
if markings:
    export_fbx(markings, "pwr_markings")
# the real-world layer is split into several FBX files so each stays a manageable size
groups = {}
for o in outer:
    key = o.name.split('_')[0]
    groups.setdefault(key, []).append(o)
geo_files = []
for key, lst in groups.items():
    fn = "pwr_geo_" + key.lower()
    export_fbx(lst, fn)
    geo_files.append(dict(file=fn, meshes=[o.name for o in lst], collision='complex' if key in ('GRoad', 'GBld', 'GBridge', 'GFence', 'GRail', 'GTank') else 'none', nanite=False))
    log("geo file", fn, len(lst))
if water:
    export_fbx(water, "pwr_water")
# props
pobjs = []
used = set(INST.keys()) | {k for k in PROPS if k.startswith((
    'car_', 'carb_', 'cardoor_', 'wheel_', 'steerwheel_',
    'hardhat_', 'hair_', 'boots_', 'cap_', 'vest_', 'gear_', 'prop_',
))}
for name, mbp in PROPS.items():
    if name not in used:
        continue
    mbp.name = name
    pobjs.append(mbp.to_obj())
export_fbx(pobjs, "pwr_props")
log("exported props", len(pobjs))

mats = set()
for o in bpy.data.objects:
    for s in o.material_slots:
        mats.add(s.material.name)
manifest['materials'] = sorted(mats)
manifest['instances'] = {k: v for k, v in INST.items()}
manifest['lights'] = LIGHTS
manifest['ladders'] = kit.LADDERS
manifest['cart_spawns'] = yard.CART_SPAWNS
manifest['traffic'] = [dict(pts=[[round(p[0], 2), round(p[1], 2), round(p[2], 2)] for p in tr['pts']], v=round(tr['v'], 2), gap=round(tr['gap'], 1)) for tr in geo_world.TRAFFIC]
manifest['car_meshes'] = sorted(k for k in PROPS if k.startswith('car_') and 'carb_' not in k and not k.startswith('wheel_'))
manifest['vehicles'] = [dict(x=round(v['x'], 2), y=round(v['y'], 2), z=round(v['z'], 2), rot=round(v['rot'], 1), color=v['color'], kind=v['kind']) for v in world.VEHICLES]
import cars as _cars
manifest['vehicle_kinds'] = {k: _cars.vehicle_info(k) for k in _cars.KINDS}
manifest['plant_routes'] = [dict(pts=[[round(p[0], 2), round(p[1], 2), round(p[2], 2)] for p in PLANT_LOOP], v=7.0, gap=55.0)]
manifest['files'] = terr_files + [
    dict(file='pwr_core', meshes=[o.name for o in core], collision='complex', nanite=False),
    dict(file='pwr_mcr', meshes=[o.name for o in mcr_objs], collision='complex', nanite=False),
    dict(file='pwr_support', meshes=[o.name for o in support], collision='complex', nanite=False),
    dict(file='pwr_markings', meshes=[o.name for o in markings], collision='none', nanite=False),
] + geo_files + [
    dict(file='pwr_water', meshes=[o.name for o in water], collision='none', nanite=False),
    dict(file='pwr_props', meshes=[o.name for o in pobjs], collision='none', nanite=False),
]
manifest['mcr_layout'] = mcr_layout
json.dump(mcr_layout, open(os.path.join(OUT, "mcr_layout.json"), "w"), indent=2)
# player spawn: outside the north SAF on the access road, facing the Unit 2 dome
sx0, sy0 = -53.0, -178.0
manifest['spawn'] = dict(x=sx0, y=sy0, z=Z + 0.1, yaw=90.0)
manifest['frame'] = dict(DY=DY, HX=HX, C1=C1, C2=C2, sea_level=hf.SEA_LEVEL)
json.dump(manifest, open(os.path.join(OUT, "manifest.json"), "w"))
log("DONE materials:", sorted(mats))
log("instances:", {k: len(v) for k, v in INST.items()})
log("lights:", len(LIGHTS))


if os.environ.get("PWR_PREVIEW"):
    import preview
    views = {
        "aerial_sea": ((420, -200, 160), (20, 0, 20), 28),
        "aerial_air": ((-300, -330, 140), (-20, 20, 25), 30),
        "plant_from_sea": ((330, 0, 60), (30, 0, 25), 30),
        "cont_front": ((-160, -150, 45), (-20, 70, 30), 30),
        "in_cont_ann": ((-37.0, DY, 12.5), (-20.0, DY + 20, 18.0), 24),
        "in_cont_deck": ((-8.0, DY - 18, 33.0), (-20.0, DY, 38.0), 22),
        "in_turb": ((55.0, DY - 30, 15.0), (73.0, DY + 20, 16.0), 22),
        "in_ctrl": ((-24.0, -12.0, 24.0), (-52.0, 0.0, 23.0), 22),
        "in_fuel": ((10.0, DY + 36, 26.0), (30.0, DY + 44, 25.0), 22),
        "in_aux": ((6.0, DY - 2, 12.0), (28.0, DY, 12.0), 22),
        "gate": ((-110.0, -200.0, 25.0), (-30.0, -160.0, 12.0), 30),
        "gate_top": ((-60.0, -200.0, 260.0), (-60.0, -200.0, 10.0), 40),
        "gate_back": ((-30.0, -150.0, 18.0), (-90.0, -200.0, 8.0), 34),
        "yard_top": ((10.0, 0.0, 420.0), (10.0, 0.0, 10.0), 40),
        "switchyard": ((-60.0, 0.0, 60.0), (-130.0, 5.0, 33.0), 28),
        "isfsi": ((-80.0, -380.0, 25.0), (-3.0, -314.0, 8.0), 30),
    }
    for nm, (eye, tgt, lens) in views.items():
        preview.render(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tmp", "pv_" + nm + ".png"), eye, tgt, lens=lens, res=(960, 540), clip_end=6000)
    log("previews done")
