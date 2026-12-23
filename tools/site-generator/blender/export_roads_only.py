"""Fast targeted Blender export for the terrain-seated road network (pwr_geo_groad, pwr_geo_gmark, pwr_geo_gbridge).

Mirrors the road-relevant part of build_all.py so the occupancy state matches the full pipeline.
"""
import os, sys, random, time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

from lib import reset_scene, export_fbx
import hf, geo_world

ROAD_KEYS = ('GRoad', 'GMark', 'GBridge')

t0 = time.time()
reset_scene()
geo_world.plan_corridors()
hf.bake_stamps()

# same occupancy preamble as geo_world.build_all (roads avoid the plant footprint)
geo_world.OCC.rect(geo_world.PLANT[0], geo_world.PLANT[1], geo_world.PLANT[2], geo_world.PLANT[3])
geo_world.OCC.rect(geo_world.BENCH[0], geo_world.BENCH[1], geo_world.BENCH[2], geo_world.BENCH[3])
geo_world.OCC.rect(geo_world.ISFSI[0], geo_world.ISFSI[1], geo_world.ISFSI[2], geo_world.ISFSI[3])
geo_world.OCC.line([(-162.0, -250.0), (-120.0, -238.0), (-100.0, -215.0), (-88.0, -190.0), (-84.0, -166.0)], 14.0)

geo_world.build_roads(random.Random(2026))

objs = [m.to_obj() for m in geo_world.MBS if len(m.F) > 0]
groups = {}
for o in objs:
    key = o.name.split('_')[0]
    if key in ROAD_KEYS:
        groups.setdefault(key, []).append(o)
print(f"[{time.time() - t0:.1f}s] Built road meshes: " + ", ".join(f"{k}={len(v)}" for k, v in groups.items()), flush=True)

for key in ROAD_KEYS:
    lst = groups.get(key, [])
    if not lst:
        print(f"WARNING: no {key} meshes produced", flush=True)
        continue
    fn = "pwr_geo_" + key.lower()
    export_fbx(lst, fn)
    print(f"[{time.time() - t0:.1f}s] Exported {fn}.fbx ({len(lst)} meshes)", flush=True)
print(f"[{time.time() - t0:.1f}s] Road export finished", flush=True)
