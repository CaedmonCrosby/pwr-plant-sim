"""Renders a PNG map (plant frame) of DEM + OSM for sanity checks: python preview_map.py [x0 x1 y0 y1 scale]"""
import os, sys, json, math
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo_common as G
here = os.path.dirname(os.path.abspath(__file__))
meta = json.load(open(os.path.join(here, 'dem_plant.json')))
H = np.load(os.path.join(here, 'dem_plant.npy')).astype(np.float64)
H[H < -500] = -40.0
args = [float(a) for a in sys.argv[1:6]]
vx0, vx1, vy0, vy1 = (args[0], args[1], args[2], args[3]) if len(args) >= 4 else (-1500, 800, -1500, 1500)
sc = args[4] if len(args) >= 5 else 0.5  # px per metre
out = sys.argv[6] if len(sys.argv) > 6 else 'map.png'
W = int((vx1 - vx0) * sc)
Hh = int((vy1 - vy0) * sc)
# image: plant +x to the right? use x right, y up
xs = vx0 + (np.arange(W) + 0.5) / sc
ys = vy1 - (np.arange(Hh) + 0.5) / sc
ix = np.clip(((xs - meta['x0']) / meta['step']).astype(int), 0, meta['nx'] - 1)
iy = np.clip(((ys - meta['y0']) / meta['step']).astype(int), 0, meta['ny'] - 1)
Z = H[np.ix_(iy, ix)]
gy, gx = np.gradient(Z, 1 / sc, 1 / sc)
shade = np.clip(0.6 + (-gx * 0.5 + gy * 0.3) * 0.8, 0.2, 1.2)
img = np.zeros((Hh, W, 3))
land = Z > 0.5
col = np.stack([np.clip(0.55 + Z / 200.0, 0, 1) * 0.7, np.clip(0.6 + Z / 300.0, 0, 1) * 0.65, 0.35 * np.ones_like(Z)], axis=-1)
img[land] = col[land]
img[~land] = np.array([0.15, 0.35, 0.55])
img = img * shade[..., None]
im = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))
dr = ImageDraw.Draw(im)
def P(x, y):
    return ((x - vx0) * sc, (vy1 - y) * sc)
d = json.load(open(os.path.join(here, 'osm_ways.json')))
nodes = {e['id']: G.ll_to_plant(e['lat'], e['lon']) for e in d['elements'] if e['type'] == 'node'}
for w in d['elements']:
    if w['type'] != 'way':
        continue
    t = w.get('tags', {})
    pts = [P(*nodes[n]) for n in w['nodes'] if n in nodes]
    if len(pts) < 2:
        continue
    if 'building' in t:
        dr.polygon(pts, fill=(200, 60, 60))
    elif t.get('highway') in ('motorway', 'motorway_link', 'trunk', 'primary'):
        dr.line(pts, fill=(255, 220, 0), width=3)
    elif 'highway' in t and t['highway'] not in ('footway', 'path', 'cycleway', 'track', 'steps'):
        dr.line(pts, fill=(255, 255, 255), width=1)
    elif 'railway' in t:
        dr.line(pts, fill=(0, 0, 0), width=2)
    elif t.get('power') == 'line':
        dr.line(pts, fill=(255, 0, 255), width=1)
    elif t.get('natural') == 'coastline':
        dr.line(pts, fill=(0, 0, 255), width=2)
    elif t.get('power') in ('plant', 'substation'):
        dr.polygon(pts, outline=(0, 255, 255))
for (nm, e) in (('U2', G.U2_ENU), ('U3', G.U3_ENU)):
    x, y = G.enu_to_plant(*e)
    dr.ellipse([P(x - 25, y + 25), P(x + 25, y - 25)], outline=(255, 255, 0))
im.save(os.path.join(here, out))
print('saved', out, im.size)
