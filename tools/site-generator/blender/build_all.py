import sys, time, json, math, random, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import lib
from lib import *
import hf, kit
from kit import *
import kit2, containment, plant, siteb, world, nature, terrain, texgen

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
log("props", len(PROPS))

objs_core, objs_support, objs_outer, objs_props = [], [], [], []
manifest = dict(files=[], instances={}, lights=[], notes={})


def rounded_rect(x0, y0, x1, y1, r=14.0, n=5):
    pts = []
    for (cx, cy, a0) in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        for k in range(n + 1):
            a = math.radians(a0 + 90.0 * k / n)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    pts.append(pts[0])
    return pts


# ================================================================ TERRAIN
terr = terrain.build_terrain()
log("terrain")

# ================================================================ POWER BLOCK (core)
U1 = MB('PlantUnit1')
U2 = MB('PlantUnit2')
CM = MB('PlantCommon')
WT = MB('PlantWater')   # translucent water (separate mesh)

C1 = (-20.0, 80.0)
C2 = (-20.0, -80.0)
containment.build_containment(U1, U1, C1[0], C1[1], 'U1', 1)
containment.build_containment(U2, U2, C2[0], C2[1], 'U2', -1)
log("containment", len(U1.F))
plant.build_aux(U1, C1[0], C1[1], rng, 1)
plant.build_aux(U2, C2[0], C2[1], rng, -1)
log("aux", len(U1.F))
plant.build_turbine(U1, 125.0, C1[1], rng, 1)
plant.build_turbine(U2, 125.0, C2[1], rng, -1)
log("turbine", len(U1.F))
plant.build_diesel(U1, -65.0, 128.0, rng)
plant.build_diesel(U2, -65.0, -128.0, rng)
plant.build_fuel(CM, WT, 27.0, 124.0, rng)
plant.build_fuel(CM, WT, 27.0, -124.0, rng)
plant.build_control(CM, -35.0, 0.0, rng)
log("fuel/control", len(CM.F))
plant.build_stack(CM, 62.0, 0.0, 100.0)
plant.build_intake(CM, 252.0, 116.0)
plant.build_intake(CM, 252.0, -116.0)
# steam / feedwater pipe bridges aux -> turbine hall (4 MS + 2 FW each)
for cy in (C1[1], C2[1]):
    for k in range(4):
        yy = cy + (k - 1.5) * 1.4
        tube(CM, [(49.0, yy, Z + 16.0), (64.0, yy, Z + 16.0)], 0.42, 12, 'steel_insulation')
    for k in range(2):
        yy = cy + (k - 0.5) * 3.0 + 8.0
        tube(CM, [(49.0, yy, Z + 12.0), (64.0, yy, Z + 12.0)], 0.3, 10, 'steel')
    for x in (53.0, 58.0, 63.0):
        box(CM, x, cy, Z, 0.8, 8.0, 16.3 - 0.0, 'concrete') if False else None
        for sgn in (-1, 1):
            box(CM, x, cy + sgn * 4.2, Z, 0.8, 0.8, 15.4, 'steel_dark')
        box(CM, x, cy, Z + 15.4, 0.8, 9.0, 0.5, 'steel_dark')
# tanks inside PA
for (x, y, r, h, m) in ((-52.0, 44.0, 8.0, 16.0, 'steel_paint_blue'), (-52.0, -44.0, 8.0, 16.0, 'steel_paint_blue'), (22.0, 28.0, 7.0, 13.0, 'steel'), (22.0, -28.0, 7.0, 13.0, 'steel')):
    tank_v(CM, x, y, Z, r, h, m, dome_top=True, seg=28)
    light(x + r + 3, y, Z + 5, 3000.0, 1200.0)
# radwaste + hot machine shop (walkable)
rw = (150.0, 0.0)
shell(CM, rw[0], rw[1], 44.0, 30.0, Z, 18.0, 0.7, 'concrete', 0.0, ops=[O('W', 0, 4.0, 4.5), O('S', 8, 3.0, 3.2), O('N', -8, 3.0, 3.2)], parapet=1.0)
for k, kind in enumerate(['tanks', 'pumps', 'hx', 'valves']):
    xa = rw[0] - 21.0 + k * 10.5
    kit2.fill_room(CM, kind, xa, rw[1] - 13.5, xa + 10.0, rw[1] + 13.5, Z, 18.0, rng)
log("common")

# ================================================================ PROTECTED AREA, SECURITY
SEC = MB('Security')
PA = (-80.0, -150.0, 230.0, 150.0)
# protected area double fence (gap for SAF on west side)
fz = lambda x, y: Z
x0, y0, x1, y1 = PA
siteb.fence_poly(SEC, [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, -17.0)], fz, 3.4, razor=True, closed=False)
siteb.fence_poly(SEC, [(x0, -43.0), (x0, y0)], fz, 3.4, razor=True, closed=False)
siteb.fence_poly(SEC, [(x0 - 4, y0 - 4), (x1 + 4, y0 - 4), (x1 + 4, y1 + 4), (x0 - 4, y1 + 4), (x0 - 4, -17.0)], fz, 3.0, razor=False, closed=False)
siteb.fence_poly(SEC, [(x0 - 4, -43.0), (x0 - 4, y0 - 4)], fz, 3.0, razor=False, closed=False)
# owner controlled area fence along plateau
siteb.fence_poly(SEC, [(-262.0, -217.0), (284.0, -217.0), (284.0, 217.0), (-262.0, 217.0), (-262.0, -34.0)], fz, 2.6, razor=True, closed=False)
siteb.fence_poly(SEC, [(-262.0, -46.0), (-262.0, -217.0)], fz, 2.6, razor=True, closed=False)
# towers on PA corners
for (tx, ty) in ((x0 - 8, y0 - 8), (x1 + 8, y0 - 8), (x1 + 8, y1 + 8), (x0 - 8, y1 + 8), ((x0 + x1) / 2, y0 - 8), ((x0 + x1) / 2, y1 + 8)):
    siteb.guard_tower(SEC, tx, ty)
# SAF at PA west gate
siteb.saf(SEC, -96.0, -30.0, rng)
# main gate house / vehicle sally port
shell(SEC, -255.0, -46.0, 7.0, 4.0, Z, 3.2, 0.2, 'concrete', 0.0, ops=[O('N', 0, 2.2, 1.3, sill=0.9, glass='glass_blue'), O('S', 0, 1.0, 2.1), O('E', 0, 2.0, 1.2, sill=0.9, glass='glass_blue')], parapet=0.3, floor_mat='tile_floor')
box(SEC, -255.0, -46.0, Z + 3.2, 11.0, 7.0, 0.35, 'paint_white')
for dx in (-5.0, 5.0):
    box(SEC, -255.0 + dx, -40.0, Z, 0.5, 0.5, 4.5, 'paint_yellow')
for k in range(2):
    strut(SEC, (-262.5, -35.0 + k * 0.0, Z + 1.1), (-257.0, -35.0, Z + 1.1), 0.12, 'paint_red') if False else None
box(SEC, -255.0, -38.0, Z + 0.0, 0.5, 0.5, 1.1, 'steel_dark')
strut(SEC, (-255.0, -38.0, Z + 1.0), (-255.0, -43.0, Z + 1.0), 0.14, 'paint_red')
box(SEC, -255.0, -34.0, Z, 0.5, 0.5, 1.1, 'steel_dark')
# jersey barrier chicane + bollard lines placed as instances
for k in range(8):
    place('jersey', -245.0 + k * 3.0, -36.0, Z, 0.0)
    place('jersey', -245.0 + k * 3.0, -44.0, Z, 0.0)
siteb.vehicle_barriers(SEC, -94.0, -162.0, 242.0, -162.0)
siteb.vehicle_barriers(SEC, -94.0, 162.0, 242.0, 162.0) if False else None
for x in range(-90, 241, 30):
    place('camera_pole', x, 156.0, Z, 0.0)
    place('camera_pole', x, -156.0, Z, 0.0)
for y in range(-140, 141, 30):
    place('camera_pole', -86.0, y, Z, 90.0) if abs(y + 30) > 20 else None
    place('camera_pole', 236.0, y, Z, 90.0)
log("security")

# ================================================================ SITE BUILDINGS
SB = MB('SiteBuildings')
ASP = MB('SiteRoads')
MRK = MB('SiteMarkings')
siteb.office_building(SB, -150.0, 90.0, 64.0, 24.0, floors=3, fh=4.2, wall='plaster_white', rot=0.0, kind='office', rng=rng)
siteb.office_building(SB, -150.0, 140.0, 48.0, 18.0, floors=2, fh=4.2, wall='brick', rot=0.0, kind='training', rng=rng)
siteb.office_building(SB, -170.0, -90.0, 42.0, 18.0, floors=2, fh=4.2, wall='plaster_grey', rot=0.0, kind='office', rng=rng)   # EOF
siteb.office_building(SB, -225.0, -120.0, 30.0, 18.0, floors=1, fh=5.0, wall='plaster_tan', rot=0.0, kind='visitor', rng=rng)   # visitors centre
siteb.warehouse(SB, -120.0, -190.0, 60.0, 30.0, rng, 0.0, 10.0)
siteb.warehouse(SB, -45.0, -190.0, 60.0, 30.0, rng, 0.0, 10.0)
siteb.warehouse(SB, 30.0, -190.0, 50.0, 32.0, rng, 0.0, 12.0)    # maintenance shop
siteb.fire_station(SB, 100.0, -190.0, rng)
siteb.tank_farm(SB, -200.0, -180.0, rng)
siteb.isfsi(SB, 172.0, -190.0, rng)
siteb.switchyard(SB, 70.0, 190.0, 260.0, 44.0, rng)
# helipad & met tower
cyl(SB, -215.0, 190.0, Z, 11.0, 0.15, 36, 'concrete_new', cap_top=True)
cyl(SB, -215.0, 190.0, Z + 0.15, 9.5, 0.02, 36, 'paint_yellow', cap_top=True)
cyl(SB, -215.0, 190.0, Z + 0.17, 8.5, 0.02, 36, 'concrete_new', cap_top=True)
box(SB, -218.0, 190.0, Z + 0.19, 1.0, 6.0, 0.01, 'paint_white')
box(SB, -212.0, 190.0, Z + 0.19, 1.0, 6.0, 0.01, 'paint_white')
box(SB, -215.0, 190.0, Z + 0.19, 5.0, 1.0, 0.01, 'paint_white')
kit.lattice_mast(SB, -240.0, 150.0, Z, 60.0, 2.2, 1.0, 'paint_red', n=15, bar=0.1)
for k in range(1, 6):
    kit.lattice_mast(SB, -240.0, 150.0, Z + k * 10.0 - 4.0, 4.0, 1.6, 1.6, 'paint_white', n=1, bar=0.12)
# warning siren poles
for (sx_, sy_) in ((-250.0, 100.0), (260.0, 60.0), (260.0, -60.0), (0.0, -210.0)):
    cyl(SB, sx_, sy_, Z, 0.25, 12.0, 8, 'steel_dark')
    box(SB, sx_, sy_, Z + 12.0, 1.4, 1.4, 0.9, 'paint_white')
log("site buildings", len(SB.F))

# parking lots
pass
world.parking_lot(ASP, MRK, -256.0, -20.0, -196.0, 110.0, rng, z=Z, fill=0.75, carports=True)
world.parking_lot(ASP, MRK, -190.0, 22.0, -110.0, 68.0, rng, z=Z, fill=0.6)
world.parking_lot(ASP, MRK, -250.0, -195.0, -205.0, -140.0, rng, z=Z, fill=0.4) if False else None
world.parking_lot(ASP, MRK, -210.0, -150.0, -140.0, -115.0, rng, z=Z, fill=0.5)
world.parking_lot(ASP, MRK, -195.0, -88.0, -150.0, -52.0, rng, z=Z, fill=0.5) if False else None

# plateau roads
def proad(pts, w=9.0, kind='plant', flat=Z, sidewalk=False):
    world.road(ASP, MRK, pts, w, kind, 6.0, 0.04, flat=flat, sidewalk=sidewalk)

proad([(-262.0, -40.0), (-200.0, -40.0), (-130.0, -40.0), (-112.0, -40.0)], 10.0)
proad(rounded_rect(-92.0, -162.0, 242.0, 162.0, 16.0), 9.0)
proad([(-92.0, 100.0), (-92.0, 150.0), (-92.0, 176.0)], 8.0)
proad([(-130.0, -40.0), (-130.0, 15.0), (-130.0, 60.0)], 8.0)
proad([(-130.0, -40.0), (-130.0, -80.0), (-130.0, -120.0), (-130.0, -165.0), (-130.0, -175.0)], 8.0)
proad([(-262.0, 125.0), (-200.0, 118.0), (-125.0, 115.0), (-92.0, 118.0)], 8.0)
proad([(-92.0, -162.0), (-92.0, -172.0), (40.0, -174.0), (172.0, -170.0), (242.0, -162.0)], 8.0)
proad([(-92.0, 170.0), (70.0, 168.0), (230.0, 170.0)], 8.0)
proad([(242.0, 0.0), (270.0, 0.0), (270.0, 160.0), (290.0, 185.0)], 8.0)
proad([(-140.0, -164.0), (-140.0, -175.0), (-60.0, -175.0)], 7.0) if False else None
# access road + coast highway + rail
hy = [(-560.0, -880.0), (-545.0, -600.0), (-515.0, -300.0), (-490.0, -40.0), (-505.0, 250.0), (-548.0, 560.0), (-600.0, 880.0)]
world.road(ASP, MRK, hy, 18.0, 'highway', 8.0, 0.05)
world.road(ASP, MRK, [(-490.0, -40.0), (-420.0, -42.0), (-340.0, -38.0), (-262.0, -40.0)], 10.0, 'plant', 8.0, 0.05)
world.road(ASP, MRK, [(-540.0, -520.0), (-420.0, -520.0)], 12.0, 'street', 8.0, 0.05)
log("roads")

# town
TWN = MB('Town')
world.town(ASP, MRK, TWN, rng)
log("town", len(TWN.F))

# harbour + breakwaters
HRB = MB('Harbour')
world.harbour(HRB, WT, rng)
log("harbour")

# power lines + rail
PWL = MB('PowerLines')
world.transmission_line(PWL, [(-100.0, 235.0), (-250.0, 360.0), (-400.0, 480.0), (-600.0, 610.0), (-820.0, 720.0), (-1040.0, 810.0)], rng)
world.transmission_line(PWL, [(-30.0, -238.0), (-120.0, -330.0), (-300.0, -420.0)], rng) if False else None
RL = MB('Rail')
world.railway(RL, [(-470.0, -880.0), (-455.0, -600.0), (-440.0, -300.0), (-445.0, -200.0), (-400.0, -150.0), (-300.0, -120.0), (-262.0, -120.0)], rng)
world.railway(RL, [(-445.0, -200.0), (-452.0, 0.0), (-470.0, 300.0), (-500.0, 600.0), (-520.0, 880.0)], rng)
log("lines")

# lawns on plateau
LAW = MB('Lawns')
for (a, b, c, d) in ((-255, 120, -70, 160), (-190, 70, -110, 130), (-255, -140, -130, -50), (-100, 100, -85, 160)):
    pass
for (a, b, c, d) in ((-255.0, 125.0, -170.0, 160.0), (-185.0, 20.0, -115.0, 22.0), (-250.0, -195.0, -245.0, -140.0)):
    pass
box2(LAW, -255.0, 112.0, -100.0, 125.0, Z + 0.03, Z + 0.04, 'grass', top='grass')
box2(LAW, -255.0, 155.0, -100.0, 218.0, Z + 0.03, Z + 0.04, 'grass', top='grass') if False else None
box2(LAW, -180.0, -108.0, -120.0, -52.0, Z + 0.03, Z + 0.04, 'grass', top='grass')
box2(LAW, -255.0, -138.0, -205.0, -50.0, Z + 0.03, Z + 0.04, 'grass', top='grass')
box2(LAW, -185.0, 110.0, -120.0, 130.0, Z + 0.03, Z + 0.04, 'grass', top='grass') if False else None
for k in range(14):
    place('tree_broad_' + rng.choice('abc'), -250.0 + k * 10.5, 118.0, Z, rng.uniform(0, 360), rng.uniform(0.8, 1.2))
    place('palm_a', -250.0 + k * 10.5, -40.0 - 9.0, Z, rng.uniform(0, 360), rng.uniform(0.9, 1.2)) if k % 2 == 0 else None
    place('palm_b', -250.0 + k * 10.5, -40.0 + 9.0, Z, rng.uniform(0, 360), rng.uniform(0.9, 1.2)) if k % 2 == 1 else None
# street lighting along roads
for x in range(-250, 241, 40):
    place('lamp_post', x, 167.0 if False else -40.0 + 6.0 if x < -110 else -170.0, Z, 90.0)
for x in range(-85, 236, 24):
    place('lamp_post', x, 156.0, Z, 90.0)
    place('lamp_post', x, -156.0, Z, -90.0)
for y in range(-140, 141, 24):
    place('lamp_post', 236.0, y, Z, 180.0)
# hydrants + benches + dumpsters
for k in range(30):
    place('hydrant', -85.0 + k * 11, 162.0 if k % 2 else -162.0, Z, 0.0)
for k in range(6):
    place('bench', -240.0 + k * 10.0, -52.0, Z, 0.0)
place('dumpster', -105.0, -174.0, Z, 0.0)
place('dumpster', 100.0, -176.0, Z, 90.0)
# container lay-down yard + staging near W side of plateau SE
for i in range(8):
    for j in range(3):
        place(rng.choice(['container_blue', 'container_red', 'container_green', 'container_grey']), -250.0 + i * 6.6, -177.0 - j * 0.0 + (j * 3.0), Z + (j // 2) * 2.6, 0.0) if False else None
# cars on plateau roads (parked + driving)
for k in range(26):
    xx = rng.uniform(-250, 235)
    place_car_ok = True
world.place_car(-120.0, -34.0, Z + 0.05, 0.0, rng)
world.place_car(-60.0, 158.0, Z + 0.05, 180.0, rng)
world.place_car(40.0, -158.0, Z + 0.05, 0.0, rng)
# trucks, a bus at the main gate
place('bus', -200.0, -37.0, Z + 0.05, 0.0)
place('van_white', -150.0, -43.0, Z + 0.05, 180.0)

# nature
nature.scatter(rng)
log("nature", sum(len(v) for v in INST.values()))

# ================================================================ EXPORT
def to_objs(mbs):
    out = []
    for m in mbs:
        if len(m.F) == 0:
            continue
        o = m.to_obj()
        out.append(o)
        log("obj", m.name, len(m.F), "faces", len(m.V), "verts")
    return out

core = to_objs([U1, U2, CM, SEC])
support = to_objs([SB, ASP, MRK, LAW])
outer = to_objs([TWN, HRB, PWL, RL])
water = to_objs([WT])
export_fbx([terr], "pwr_terrain")
export_fbx(core, "pwr_core")
export_fbx(support, "pwr_support")
export_fbx(outer, "pwr_outer")
if water:
    export_fbx(water, "pwr_water")
# props
pobjs = []
used = set(INST.keys())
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
manifest['files'] = [
    dict(file='pwr_terrain', meshes=['Terrain'], collision='complex', nanite=True),
    dict(file='pwr_core', meshes=[o.name for o in core], collision='complex', nanite=True),
    dict(file='pwr_support', meshes=[o.name for o in support], collision='complex', nanite=True),
    dict(file='pwr_outer', meshes=[o.name for o in outer], collision='complex', nanite=True),
    dict(file='pwr_water', meshes=[o.name for o in water], collision='none', nanite=False),
    dict(file='pwr_props', meshes=[o.name for o in pobjs], collision='none', nanite=False),
]
manifest['spawn'] = dict(x=-258.0, y=-40.0, z=Z, yaw=0.0)
json.dump(manifest, open(os.path.join(OUT, "manifest.json"), "w"))
log("DONE materials:", sorted(mats))
log("instances:", {k: len(v) for k, v in INST.items()})
log("lights:", len(LIGHTS))


if os.environ.get("PWR_PREVIEW"):
    import preview
    views = {
        "aerial_sea": ((650, -330, 190), (40, 0, 25), 28),
        "aerial_air": ((-420, -330, 120), (-20, 20, 25), 30),
        "cont_front": ((-200, -150, 45), (-20, 70, 30), 30),
        "in_cont_ann": ((-37.0, 80.0, 12.5), (-20.0, 100.0, 18.0), 24),
        "in_cont_deck": ((-8.0, 62.0, 33.0), (-20.0, 80.0, 38.0), 22),
        "in_turb": ((72.0, 66.0, 15.0), (118.0, 82.0, 16.0), 22),
        "in_turb_low": ((70.0, 62.0, 12.0), (120.0, 80.0, 12.0), 22),
        "in_ctrl": ((-24.0, -12.0, 24.0), (-52.0, 0.0, 23.0), 22),
        "in_fuel": ((10.0, 112.0, 26.0), (30.0, 124.0, 25.0), 22),
        "in_aux": ((6.0, 78.0, 12.0), (28.0, 80.0, 12.0), 22),
        "gate": ((-300.0, -80.0, 22.0), (-240.0, -40.0, 12.0), 30),
        "town": ((-380.0, -330.0, 40.0), (-200.0, -520.0, 10.0), 30),
        "harbour": ((420.0, 120.0, 40.0), (330.0, 190.0, 6.0), 30),
    }
    for nm, (eye, tgt, lens) in views.items():
        preview.render(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tmp", "pv_" + nm + ".png"), eye, tgt, lens=lens, res=(960, 540), clip_end=5000)
    log("previews done")
