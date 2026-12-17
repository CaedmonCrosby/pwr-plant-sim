"""Render Cycles previews of the containment interior (fast iteration on the NSSS layout)."""
import sys, os, math, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import lib
from lib import *
import kit, kit2, containment, preview

reset_scene()
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(ROOT + "/tmp", exist_ok=True)
Z = 10.0
cx, cy = 0.0, 0.0
INN = MB("inn")
EXT = MB("ext")
containment.build_containment(EXT, INN, cx, cy, 'U1', 1)
INN.to_obj()
if len(sys.argv) and '--ext' in sys.argv:
    EXT.to_obj()


def point(x, y, z, w):
    d = bpy.data.lights.new("p", 'POINT')
    d.energy = w
    d.shadow_soft_size = 0.6
    o = bpy.data.objects.new("p", d)
    bpy.context.scene.collection.objects.link(o)
    o.location = (x, y, z)


for (x, y, z, w) in [(0, 0, Z + 36, 40000), (0, 0, Z + 18, 4000), (-9, -8, Z + 8, 2500), (-9, 8, Z + 8, 2500), (9, -8, Z + 8, 2500),
                     (9, 8, Z + 8, 2500), (0, 11, Z + 10, 2500), (0, -11, Z + 10, 2500), (-8, 0, Z + 9, 1500), (8, 0, Z + 9, 1500),
                     (0, 12, Z + 18, 3000), (0, -12, Z + 18, 3000), (-6, 0, Z + 27, 6000), (6, 0, Z + 27, 6000)]:
    point(cx + x, cy + y, z, w)

VIEWS = {
    'a_deck': ((cx - 14, cy - 6, Z + 25.0), (cx, cy + 6, Z + 20.0), 22),
    'b_sg_pumps': ((cx - 9, cy - 3, Z + 2.5), (cx + 0, cy + 11, Z + 6.0), 24),
    'c_door': ((cx - 18.5, cy + 0.2, Z + 1.8), (cx - 6, cy + 10, Z + 5.0), 26),
    'd_hot': ((cx + 8, cy + 3, Z + 7.5), (cx + 0, cy + 11, Z + 6.0), 30),
    'e_section': ((cx + 35, cy - 40, Z + 22), (cx, cy, Z + 14), 32),
    'f_wide': ((cx + 12, cy - 4, Z + 3.0), (cx - 6, cy + 11, Z + 8.0), 20),
}
which = [a for a in sys.argv if a in VIEWS] or list(VIEWS)
for k in which:
    eye, tgt, lens = VIEWS[k]
    t = time.time()
    preview.render_cycles(ROOT + "/tmp/ct_" + k + ".png", eye, tgt, lens=lens, res=(1280, 720), samples=24, env=0.05, clip_end=300)
    print("RENDER", k, time.time() - t, flush=True)
print("faces", len(INN.F))
