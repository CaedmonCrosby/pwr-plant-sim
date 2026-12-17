"""Car preview: python run_blender.ps1 -Script blender\t_cars.py  -> tmp/pv_cars_*.png (backface culling ON so flipped faces show as holes)"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from lib import *
import cars, preview, texgen

reset_scene()
TMP = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tmp")
cols = ['car_white', 'car_red', 'car_blue', 'car_black', 'car_silver']
objs = []
for i, k in enumerate(['sedan', 'hatch', 'suv', 'pickup', 'van']):
    mb = cars.car_full(cols[i], k)
    mb2 = MB('x%d' % i)
    mb2.merge(mb, 0.0, i * 7.0, 0.0)
    objs.append(mb2.to_obj())
    print(k, len(mb.F), "faces")
w = cars.wheel('sedan')
mw = MB('w')
mw.merge(w, 30.0, 0.0, 0.34)
mw.to_obj()
# tune colours
for m in bpy.data.materials:
    pass
preview.render(os.path.join(TMP, "pv_cars_front.png"), (14.0, -5.0, 3.2), (0.0, 14.0, 0.8), lens=32, res=(1280, 640), cull=True)
preview.render(os.path.join(TMP, "pv_cars_side.png"), (3.0, -14.0, 2.2), (0.0, 14.0, 0.9), lens=40, res=(1280, 640), cull=True)
preview.render(os.path.join(TMP, "pv_cars_back.png"), (-14.0, 34.0, 3.5), (0.0, 14.0, 0.9), lens=32, res=(1280, 640), cull=True)
preview.render(os.path.join(TMP, "pv_cars_wheel.png"), (30.0, 3.0, 0.9), (30.0, 0.0, 0.34), lens=60, res=(800, 800), cull=True)
preview.render(os.path.join(TMP, "pv_cars_top.png"), (0.0, 14.0, 30.0), (0.0, 14.0, 0.0), lens=40, res=(1280, 640), cull=True)
print("done")
