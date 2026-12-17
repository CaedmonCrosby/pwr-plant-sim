"""Quick geo check: builds terrain (+ optional geo layers) and renders workbench previews. PWR_VIEWS=a,b,c to select views."""
import sys, os, time, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import lib
from lib import *
import hf, terrain, preview
reset_scene()
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(ROOT + "/tmp", exist_ok=True)
T0 = time.time()
terrain.build_terrain()
print("terrain", time.time() - T0, flush=True)
if os.environ.get("PWR_GEO"):
    import geo_world
    rng = random.Random(1)
    geo_world.build_all(rng)
    print("geo", time.time() - T0, flush=True)
    for mb in geo_world.MBS:
        if len(mb.F):
            mb.to_obj()
views = {
    "sea_oblique": ((520, -140, 120), (-40, 20, 12), 28),
    "overview": ((-600, -1500, 900), (-100, 0, 0), 35),
    "top": ((-350, 0, 2400), (-350, 0, 0), 28),
    "plant_top": ((-40, 0, 700), (-40, 0, 0), 30),
    "inland": ((-900, 300, 160), (0, 0, 10), 30),
    "north": ((60, -1400, 180), (-60, 100, 10), 30),
}
sel = os.environ.get("PWR_VIEWS", "sea_oblique,overview").split(",")
for nm in sel:
    eye, tgt, lens = views[nm]
    preview.render(os.path.join(ROOT, "tmp", "geo_" + nm + ".png"), eye, tgt, lens=lens, res=(1280, 720), clip_end=9000)
print("done", time.time() - T0)
