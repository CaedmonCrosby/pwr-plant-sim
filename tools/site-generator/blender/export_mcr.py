"""Fast Blender exporter for Level 2 Main Control Room (`PlantMCR` + cleaned `PlantCommon`).

Runs in ~5 seconds without regenerating terrain/OSM/town:
1. Rebuilds `PlantCommon` (with cleaned Level 2 shell) -> exports `out/PlantCommon.fbx`
2. Builds detailed SONGS Units 2 & 3 Main Control Room `PlantMCR` -> exports `out/pwr_mcr.fbx`
3. Saves `out/mcr_layout.json` and updates `out/manifest.json` with `pwr_mcr` and calibrated MCR lights.
"""
import sys, os, time, json, math, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import lib
from lib import *
import hf, kit
from kit import *
import kit2, plant, mcr

T0 = time.time()


def log(*a):
    print("[MCR %.1fs]" % (time.time() - T0), *a, flush=True)


reset_scene()
Z = 10.0
DY = 65.88
HX = 73.0
rng = random.Random(2026)

# ---------------------------------------------------------------- 1) Rebuild PlantCommon (cleaned L2 shell)
CM = MB('PlantCommon')
WT = MB('PlantWater')  # dummy sink for fuel pool water (not re-exported)

plant.build_fuel(CM, WT, 27.0, DY + 44.0, rng)
plant.build_fuel(CM, WT, 27.0, -(DY + 44.0), rng)

# Track lights added specifically by Level 2 stairwell + MCR (z >= 21.0)
lights_before_ctrl = len(LIGHTS)
plant.build_control(CM, -35.0, 0.0, rng)
ctrl_vestibule_lights = [L for L in LIGHTS[lights_before_ctrl:] if L['z'] >= 21.0]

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
        tube(CM, catmull([
            (49.0, ys, Z + 16.0),
            (55.0, ys, Z + 16.2),
            (62.0, (ys + yend) / 2.0, Z + 17.0),
            (HX + (k - 1.5) * 0.5, yend, Z + 17.6),
        ], 3), 0.42, 12, 'steel_insulation')
        box(CM, 54.0, ys, Z + 14.0, 1.4, 1.2, 2.6, 'steel_dark')
    for k in range(2):
        ys = cy - sg * 8.0 + (k - 0.5) * 3.0
        tube(CM, [(49.0, ys, Z + 12.0), (62.0, ys, Z + 12.0), (66.0, ys, Z + 5.0)], 0.3, 10, 'steel')

for (x, y, r, h, m) in ((22.0, 28.0, 7.0, 13.0, 'steel'), (22.0, -28.0, 7.0, 13.0, 'steel')):
    tank_v(CM, x, y, Z, r, h, m, dome_top=True, seg=28)

rw = (24.0, 0.0)
shell(CM, rw[0], rw[1], 44.0, 30.0, Z, 18.0, 0.7, 'concrete', 0.0,
      ops=[O('W', 0, 4.0, 4.5), O('S', 8, 3.0, 3.2), O('N', -8, 3.0, 3.2)], parapet=1.0)
for k, kind in enumerate(['tanks', 'pumps', 'hx', 'valves']):
    xa = rw[0] - 21.0 + k * 10.5
    kit2.fill_room(CM, kind, xa, rw[1] - 13.5, xa + 10.0, rw[1] + 13.5, Z, 18.0, rng)

log("PlantCommon faces:", len(CM.F))

# ---------------------------------------------------------------- 2) Build detailed Main Control Room (PlantMCR)
MCR = MB('PlantMCR')
lights_before_mcr = len(LIGHTS)
mcr_layout = mcr.build_mcr(MCR, -35.0, 0.0, Z, rng)
mcr_lights = ctrl_vestibule_lights + list(LIGHTS[lights_before_mcr:])
log("PlantMCR faces:", len(MCR.F), "bays:", len(mcr_layout['bays']), "MCR lights:", len(mcr_lights))

# ---------------------------------------------------------------- 3) Export FBXs
cm_obj = CM.to_obj()
mcr_obj = MCR.to_obj()
export_fbx([cm_obj], "PlantCommon")
export_fbx([mcr_obj], "pwr_mcr")
log("Exported PlantCommon.fbx and pwr_mcr.fbx")

# ---------------------------------------------------------------- 4) Save mcr_layout.json & update manifest.json
json.dump(mcr_layout, open(os.path.join(OUT, "mcr_layout.json"), "w"), indent=2)

man_path = os.path.join(OUT, "manifest.json")
if os.path.exists(man_path):
    man = json.load(open(man_path))
    # Ensure pwr_mcr entry exists in manifest['files'] right after pwr_core
    files = [f for f in man.get('files', []) if f.get('file') != 'pwr_mcr']
    mcr_entry = dict(file='pwr_mcr', meshes=['PlantMCR'], collision='complex', nanite=False)
    ins_idx = next((i + 1 for i, f in enumerate(files) if f.get('file') == 'pwr_core'), len(files))
    files.insert(ins_idx, mcr_entry)
    man['files'] = files

    # Replace old Level 2 Control Building lights (x in [-64..-6], y in [-18..18], z in [21..27]) with new calibrated MCR lights
    kept_lights = []
    seen = set()
    for L in man.get('lights', []):
        if -64.0 <= L['x'] <= -6.0 and -18.5 <= L['y'] <= 18.5 and 21.0 <= L['z'] <= 27.0:
            continue
        key = (round(L['x'], 2), round(L['y'], 2), round(L['z'], 2))
        if key in seen:
            continue
        seen.add(key)
        kept_lights.append(L)
    removed_cnt = len(man.get('lights', [])) - len(kept_lights)
    man['lights'] = kept_lights + mcr_lights

    # Merge new materials list
    mats = set(man.get('materials', []))
    for o in (cm_obj, mcr_obj):
        for s in o.material_slots:
            mats.add(s.material.name)
    man['materials'] = sorted(mats)
    man['mcr_layout'] = mcr_layout

    json.dump(man, open(man_path, "w"))
    log("Updated manifest.json (replaced %d old MCR lights with %d new MCR lights, total lights=%d)" % (
        removed_cnt, len(mcr_lights), len(man['lights'])
    ))
log("DONE")
