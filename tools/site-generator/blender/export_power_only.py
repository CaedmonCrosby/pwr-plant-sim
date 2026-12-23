"""Fast targeted Blender export for upgraded high-voltage transmission towers & utility poles (pwr_geo_gpower.fbx)."""
import os, sys, random, time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

from lib import reset_scene, export_fbx
import hf, geo_world

t0 = time.time()
reset_scene()
geo_world.plan_corridors()
hf.bake_stamps()
geo_world.build_power(random.Random(5))

objs = [m.to_obj() for m in geo_world.MBS if len(m.F) > 0]
print(f"[{time.time() - t0:.1f}s] Built {len(objs)} GPower tile meshes", flush=True)
export_fbx(objs, "pwr_geo_gpower")
print(f"[{time.time() - t0:.1f}s] Exported pwr_geo_gpower.fbx successfully", flush=True)
