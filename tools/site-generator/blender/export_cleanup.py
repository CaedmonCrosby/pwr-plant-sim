"""Fast Blender exporter for Site Cleanup + Clean Empty Main Control Room + Sleek Cars.

Rebuilds ONLY the modified site chunks (no terrain/OSM rebuild):
  - PlantCommon.fbx   (Control Building with clear exterior/stairwell wayfinding)
  - pwr_mcr.fbx       (Clean empty architectural Level 2 Main Control Room)
  - Security.fbx      (Grounded guard tower switchback stairs + modern SAF screening hall)
  - SiteBuildings.fbx (Upgraded Fire Station with clean ceiling + 3 detailed 3D fire engines)
  - pwr_cars.fbx      (Sleeker sculpted passenger cars, doors, wheels)
And updates out/manifest.json lights for MCR, SAF, Fire Station, and Guard Towers.
"""
import sys, os, time, json, math, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import lib
from lib import *
import hf, kit
from kit import *
import kit2, plant, mcr, siteb, world, geo_world

T0 = time.time()
np_ = __import__('numpy')


def log(*a):
    print("[CLEAN %.1fs]" % (time.time() - T0), *a, flush=True)


reset_scene()
Z = 10.0
DY = 65.88
HX = 73.0
rng = random.Random(2026)

# ---------------------------------------------------------------- 1) PlantCommon (Control Building + Fuel + Radwaste)
CM = MB('PlantCommon')
WT = MB('PlantWater')
plant.build_fuel(CM, WT, 27.0, DY + 44.0, rng)
plant.build_fuel(CM, WT, 27.0, -(DY + 44.0), rng)
l0 = len(LIGHTS)
plant.build_control(CM, -35.0, 0.0, rng)
ctrl_l2_lights = [L for L in LIGHTS[l0:] if L['z'] >= 21.0]

for sg in (1, -1):
    plant.build_intake(CM, 252.0, sg * DY, dx=-122.0)
    for xx in (108.0, 118.0, 128.0, 138.0):
        for yy in (sg * DY - 17.0, sg * DY + 17.0):
            zg = hf.h1(xx, yy)
            cyl(CM, xx, yy, zg - 1.0, 0.9, Z + 0.2 - zg + 1.0, 12, 'concrete')
for sg in (1, -1):
    cy = sg * DY
    yend = cy - sg * 38.5
    for k in range(4):
        ys = cy - sg * 18.0 + (k - 1.5) * 1.4
        tube(CM, catmull([(49.0, ys, Z + 16.0), (55.0, ys, Z + 16.2), (62.0, (ys + yend) / 2.0, Z + 17.0), (HX + (k - 1.5) * 0.5, yend, Z + 17.6)], 3), 0.42, 12, 'steel_insulation')
        box(CM, 54.0, ys, Z + 14.0, 1.4, 1.2, 2.6, 'steel_dark')
    for k in range(2):
        ys = cy - sg * 8.0 + (k - 0.5) * 3.0
        tube(CM, [(49.0, ys, Z + 12.0), (62.0, ys, Z + 12.0), (66.0, ys, Z + 5.0)], 0.3, 10, 'steel')
for (x, y, r, h, m) in ((22.0, 28.0, 7.0, 13.0, 'steel'), (22.0, -28.0, 7.0, 13.0, 'steel')):
    tank_v(CM, x, y, Z, r, h, m, dome_top=True, seg=28)
rw = (24.0, 0.0)
shell(CM, rw[0], rw[1], 44.0, 30.0, Z, 18.0, 0.7, 'concrete', 0.0, ops=[O('W', 0, 4.0, 4.5), O('S', 8, 3.0, 3.2), O('N', -8, 3.0, 3.2)], parapet=1.0)
for k, kind in enumerate(['tanks', 'pumps', 'hx', 'valves']):
    xa = rw[0] - 21.0 + k * 10.5
    kit2.fill_room(CM, kind, xa, rw[1] - 13.5, xa + 10.0, rw[1] + 13.5, Z, 18.0, rng)

# ---------------------------------------------------------------- 2) PlantMCR (Clean empty architectural room ONLY)
MCR = MB('PlantMCR')
l_mcr = len(LIGHTS)
mcr_layout = mcr.build_mcr(MCR, -35.0, 0.0, Z, rng)
new_mcr_lights = ctrl_l2_lights + list(LIGHTS[l_mcr:])

# ---------------------------------------------------------------- 3) Security (Fixed Guard Towers + Modern SAF)
SEC = MB('Security')
PAX0, PAY = -66.0, 148.0
east = lambda y: min(112.0, float(hf.coast_x(y)) - 4.0)
fz = lambda x, y: Z
ys_ = [float(v) for v in np_.arange(-PAY, PAY + 0.1, 12.0)]
E_in = [(east(y), y) for y in ys_]
E_out = [(east(y) + 3.0, y * 1.0 + (3.0 if y > 0 else -3.0)) for y in ys_]
siteb.fence_poly(SEC, [(-3.0, -PAY)] + E_in + [(PAX0, PAY), (PAX0, -PAY), (-48.0, -PAY)], fz, 3.4, razor=True, closed=False)
siteb.fence_poly(SEC, [(-32.0, -PAY), (-17.0, -PAY)], fz, 3.4, razor=True, closed=False)
siteb.fence_poly(SEC, [(-3.0, -PAY - 3.0)] + E_out + [(-60.0, PAY + 3.0)], fz, 3.0, razor=False, closed=False)
siteb.fence_poly(SEC, [(-48.0, -PAY - 3.0), (-60.0, -PAY - 3.0)], fz, 3.0, razor=False, closed=False)
for (tx, ty) in ((PAX0 + 4, -PAY - 6), (PAX0 + 4, PAY + 6), (east(-PAY) - 2, -PAY - 6), (east(PAY) - 2, PAY + 6), (30.0, -PAY - 6), (30.0, PAY + 6)):
    siteb.guard_tower(SEC, tx, ty)
l_saf = len(LIGHTS)
geo_world.local_build(siteb.saf, ['Security'], [SEC], -10.0, -166.0, 0.0, 90.0, 0.0, 0.0, rng)
new_saf_lights = list(LIGHTS[l_saf:])
shell(SEC, -26.0, -156.0, 7.0, 4.0, Z, 3.2, 0.2, 'concrete', 0.0, ops=[O('W', 0, 2.2, 1.3, sill=0.9, glass='glass_blue'), O('S', 0, 1.0, 2.1), O('N', 0, 2.0, 1.2, sill=0.9, glass='glass_blue')], parapet=0.3, floor_mat='tile_floor')
box(SEC, -26.0, -156.0, Z + 3.2, 11.0, 7.0, 0.35, 'paint_white')
for dx in (-4.0, 4.0):
    box(SEC, -26.0, -156.0 + dx * 1.2, Z, 0.5, 0.5, 4.2, 'paint_yellow')
for yy in (-153.0, -160.0):
    box(SEC, -33.0, yy, Z, 0.5, 0.5, 1.1, 'steel_dark')
    strut(SEC, (-33.0, yy, Z + 1.0), (-41.0, yy, Z + 1.0), 0.14, 'paint_red')
siteb.vehicle_barriers(SEC, -60.0, -PAY - 12.0, 100.0, -PAY - 12.0)

# ---------------------------------------------------------------- 4) SiteBuildings (Upgraded Fire Station + Support)
SB = MB('SiteBuildings')
geo_world.local_build(siteb.switchyard, ['SiteBuildings'], [SB], -131.5, 5.0, hf.PAD2['z'] - Z, 90.0, 0.0, 0.0, 286.0, 58.0, rng)
geo_world.local_build(siteb.isfsi, ['SiteBuildings'], [SB], -3.0, -314.0, hf.PAD3['z'] - Z, 0.0, 0.0, 0.0, rng)
l_fire = len(LIGHTS)
geo_world.local_build(siteb.fire_station, ['SiteBuildings'], [SB], 43.0, -182.0, 0.0, 180.0, 0.0, 0.0, rng)
new_fire_lights = list(LIGHTS[l_fire:])
geo_world.local_build(siteb.warehouse, ['SiteBuildings'], [SB], 82.0, -186.0, 0.0, 180.0, 0.0, 0.0, 44.0, 26.0, rng, 0.0, 10.0)
siteb.office_building(SB, -20.0, 184.0, 48.0, 18.0, floors=3, fh=4.2, wall='plaster_grey', rot=0.0, kind='training', rng=rng)
siteb.tank_farm(SB, 40.0, 170.0, rng)
for (sx_, sy_) in ((-72.0, -172.0), (100.0, -168.0), (-72.0, 170.0), (70.0, 190.0)):
    cyl(SB, sx_, sy_, Z, 0.25, 12.0, 8, 'steel_dark')
    box(SB, sx_, sy_, Z + 12.0, 1.4, 1.4, 0.9, 'paint_white')
for i in range(len(ys_) * 2 + 24):
    y = -196.0 + i * 6.0
    if y > 196.0:
        break
    x = float(min(hf.PAD['x1'], hf.coast_x(y) - hf.PAD['coast_gap'])) - 0.8
    box(SB, x, y, Z - 0.1, 0.7, 6.1, 1.2, 'concrete')
PLX0, PLX1, PLY0, PLY1 = -66.0, -40.0, -180.0, -171.5
mx_ = 0.5 * (PLX0 + PLX1)
box2(SB, mx_ - 5.5, PLY1 - 1.6, mx_ + 5.5, PLY1 - 0.6, Z + 0.10, Z + 0.35, 'concrete')
box2(SB, mx_ - 5.0, PLY1 - 1.3, mx_ + 5.0, PLY1 - 0.9, Z + 0.35, Z + 2.2, 'concrete_new', top='concrete')
sign(SB, "SAN ONOFRE", mx_, PLY1 - 1.3, Z + 1.30, 8.4, 0.62, -90.0, bg='steel_dark', fg='paint_white')
sign(SB, "NUCLEAR GENERATING STATION", mx_, PLY1 - 1.3, Z + 0.62, 8.4, 0.46, -90.0, bg='steel_dark', fg='paint_white')
for k, fx in enumerate((-63.5, -62.0, -60.5)):
    cyl(SB, fx, PLY0 + 1.2, Z + 0.1, 0.07, 9.0, 8, 'steel')
    box(SB, fx + 0.55, PLY0 + 1.2, Z + 7.3, 1.1, 0.02, 0.7, ('paint_red', 'paint_white', 'paint_blue')[k])
for k in range(3):
    box2(SB, PLX1 + 0.2, PLY0 + 1.0 + k * 3.2, PLX1 + 1.6, PLY0 + 2.6 + k * 3.2, Z, Z + 0.5, 'concrete')

# ---------------------------------------------------------------- 5) Sleeker sculpted cars
world.make_cars()
car_objs = []
for name, mbp in PROPS.items():
    if name.startswith(('car_', 'carb_', 'cardoor_', 'wheel_')):
        mbp.name = name
        car_objs.append(mbp.to_obj())

# Export all updated FBXs
export_fbx([CM.to_obj()], "PlantCommon")
export_fbx([MCR.to_obj()], "pwr_mcr")
export_fbx([SEC.to_obj()], "Security")
export_fbx([SB.to_obj()], "SiteBuildings")
export_fbx(car_objs, "pwr_cars")
log("Exported PlantCommon, pwr_mcr (%d faces), Security, SiteBuildings, and %d car meshes!" % (len(MCR.F), len(car_objs)))

# Update manifest.json lights cleanly (replace MCR, SAF, Fire Station lights)
man_path = os.path.join(OUT, "manifest.json")
if os.path.exists(man_path):
    man = json.load(open(man_path))
    kept = []
    seen = set()
    for L in man.get('lights', []):
        x, y, z = L['x'], L['y'], L['z']
        # Replace old MCR L2 lights
        if -64.0 <= x <= -6.0 and -18.5 <= y <= 18.5 and 21.0 <= z <= 27.0:
            continue
        # Replace old SAF lights (-18..-2, -183..-149, z 11..16)
        if -18.0 <= x <= -2.0 and -183.0 <= y <= -149.0 and 11.0 <= z <= 16.0:
            continue
        # Replace old Fire Station lights (27..59, -191..-173, z 11..17)
        if 27.0 <= x <= 59.0 and -191.0 <= y <= -173.0 and 11.0 <= z <= 17.0:
            continue
        key = (round(x, 2), round(y, 2), round(z, 2))
        if key in seen:
            continue
        seen.add(key)
        kept.append(L)
    man['lights'] = kept + new_mcr_lights + new_saf_lights + new_fire_lights
    man['mcr_layout'] = mcr_layout
    json.dump(man, open(man_path, "w"))
    log("Updated manifest.json lights (total=%d)" % len(man['lights']))
log("DONE")
