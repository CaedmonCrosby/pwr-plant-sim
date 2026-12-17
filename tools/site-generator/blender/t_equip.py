import sys, os, math, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from lib import *
import equip, preview
reset_scene()
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(ROOT + "/tmp", exist_ok=True)
mb = MB("test")
box(mb, 0, 0, -0.1, 60, 40, 0.1, 'concrete_worn')
equip.place(mb, equip.steam_generator(), 0, 0, 0)
equip.place(mb, equip.rcp(), 9, 4, 0)
equip.place(mb, equip.rcp(), 9, -4, 0, math.pi)
equip.place(mb, equip.pressurizer(), -9, 7, 0)
equip.place(mb, equip.accumulator(), -9, -6, 0)
equip.place(mb, equip.rpv_head_assembly(), 18, 0, 6)
equip.place(mb, equip.gate_valve(), 3, 12, 1.0)
mb.to_obj()
t = time.time()
preview.render_cycles(ROOT + "/tmp/eq_a.png", (-14, -22, 9), (4, 0, 8), lens=32, res=(1280, 720), samples=32)
preview.render_cycles(ROOT + "/tmp/eq_b.png", (14, -8, 4), (9, 0, 4), lens=40, res=(1280, 720), samples=32)
print("TIME", time.time() - t, "faces", len(mb.F))
