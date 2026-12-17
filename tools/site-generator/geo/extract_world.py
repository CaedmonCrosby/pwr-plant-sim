"""osm_*.json (+ DEM) -> geo_world.json in the plant frame. Run with system python."""
import json, os, sys, math
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo_common as G
here = os.path.dirname(os.path.abspath(__file__))
X0, X1, Y0, Y1 = -3100.0, 1200.0, -2900.0, 2900.0


def load(n):
    p = os.path.join(here, n)
    return json.load(open(p))['elements'] if os.path.exists(p) else []


def R(p):
    return [round(p[0], 1), round(p[1], 1)]


ways = {}
nodes = {}
for e in load('osm_ways.json'):
    if e['type'] == 'node':
        nodes[e['id']] = G.ll_to_plant(e['lat'], e['lon'])
    elif e['type'] == 'way':
        ways[e['id']] = e


def wpts(w):
    return [nodes[n] for n in w['nodes'] if n in nodes]


def inside(p):
    return X0 < p[0] < X1 and Y0 < p[1] < Y1


def any_inside(ps):
    return any(inside(p) for p in ps)


def closed(w):
    return len(w['nodes']) > 3 and w['nodes'][0] == w['nodes'][-1]


KEEP = ('name', 'highway', 'oneway', 'lanes', 'bridge', 'tunnel', 'surface', 'width', 'railway', 'service', 'building', 'height', 'building:levels',
        'power', 'voltage', 'natural', 'landuse', 'leisure', 'amenity', 'barrier', 'man_made', 'description', 'roof:shape', 'aeroway', 'shop', 'military',
        'layer', 'cables', 'circuits', 'wires', 'material', 'sport', 'tourism', 'waterway', 'building:colour', 'colour', 'roof:colour')


def tg(w):
    return {k: v for k, v in w.get('tags', {}).items() if k in KEEP}


out = dict(roads=[], rails=[], lines=[], towers=[], buildings=[], areas=[], barriers=[], coast=[], trees=[], tanks=[], misc=[], waterways=[])
for w in ways.values():
    t = w.get('tags', {})
    ps = wpts(w)
    if len(ps) < 2 or not any_inside(ps):
        continue
    pts = [R(p) for p in ps]
    if 'highway' in t and not closed(w) or ('highway' in t and t['highway'] in ('motorway', 'primary', 'service', 'residential', 'tertiary', 'unclassified') and not t.get('area')):
        if t['highway'] in ('footway', 'steps', 'pedestrian', 'corridor', 'bridleway', 'elevator'):
            continue
        out['roads'].append(dict(pts=pts, t=tg(w)))
    elif t.get('railway') in ('rail', 'abandoned', 'disused', 'light_rail'):
        out['rails'].append(dict(pts=pts, t=tg(w)))
    elif t.get('power') in ('line', 'minor_line'):
        out['lines'].append(dict(pts=pts, t=tg(w)))
    elif t.get('natural') == 'coastline':
        out['coast'].append(dict(pts=pts))
    elif t.get('man_made') == 'storage_tank':
        cx = sum(p[0] for p in ps) / len(ps)
        cy = sum(p[1] for p in ps) / len(ps)
        r = sum(math.hypot(p[0] - cx, p[1] - cy) for p in ps) / len(ps)
        out['tanks'].append(dict(c=R((cx, cy)), r=round(r, 1), t=tg(w)))
    elif 'building' in t and closed(w):
        out['buildings'].append(dict(pts=pts[:-1], t=tg(w), id=w['id']))
    elif t.get('barrier') in ('fence', 'wall', 'guard_rail', 'retaining_wall', 'hedge'):
        out['barriers'].append(dict(pts=pts, t=tg(w)))
    elif t.get('waterway') in ('stream', 'drain', 'river', 'canal', 'ditch'):
        out['waterways'].append(dict(pts=pts, t=tg(w)))
    elif closed(w) and any(k in t for k in ('natural', 'landuse', 'leisure', 'amenity', 'power', 'man_made', 'aeroway', 'military')):
        out['areas'].append(dict(pts=pts[:-1], t=tg(w)))
    elif t.get('man_made') in ('breakwater', 'pier', 'pipeline'):
        out['misc'].append(dict(pts=pts, t=tg(w)))

# multipolygon relations -> outer rings
def chain(segs):
    segs = [list(s) for s in segs if len(s) > 1]
    rings = []
    while segs:
        cur = segs.pop(0)
        changed = True
        while changed and cur[0] != cur[-1]:
            changed = False
            for i, s in enumerate(segs):
                if s[0] == cur[-1]:
                    cur += s[1:]; segs.pop(i); changed = True; break
                if s[-1] == cur[-1]:
                    cur += s[::-1][1:]; segs.pop(i); changed = True; break
                if s[-1] == cur[0]:
                    cur = s[:-1] + cur; segs.pop(i); changed = True; break
                if s[0] == cur[0]:
                    cur = s[::-1][:-1] + cur; segs.pop(i); changed = True; break
        if cur[0] == cur[-1] and len(cur) > 3:
            rings.append(cur[:-1])
    return rings

nrel = 0
for e in load('osm_rels.json'):
    if e['type'] != 'relation':
        continue
    t = e.get('tags', {})
    if not any(k in t for k in ('natural', 'landuse', 'leisure', 'amenity', 'building', 'water')):
        continue
    segs = []
    for m in e.get('members', []):
        if m.get('role') == 'outer' and m.get('type') == 'way' and 'geometry' in m:
            segs.append([G.ll_to_plant(g['lat'], g['lon']) for g in m['geometry']])
    for ring in chain(segs):
        if not any_inside(ring):
            continue
        rec = dict(pts=[R(p) for p in ring], t={k: v for k, v in t.items() if k in KEEP})
        if 'building' in t:
            out['buildings'].append(rec)
        else:
            out['areas'].append(rec)
        nrel += 1
print('relations rings', nrel)

for e in load('osm_power.json'):
    t = e.get('tags', {})
    if t.get('power') in ('tower', 'pole', 'portal'):
        p = G.ll_to_plant(e['lat'], e['lon'])
        if inside(p):
            out['towers'].append(dict(p=R(p), k=t.get('power'), t={k: v for k, v in t.items() if k in ('structure', 'design', 'height', 'operator', 'voltage')}))
for e in load('osm_trees.json'):
    p = G.ll_to_plant(e['lat'], e['lon'])
    if inside(p):
        out['trees'].append(R(p))

json.dump(out, open(os.path.join(here, 'geo_world.json'), 'w'), separators=(',', ':'))
print({k: len(v) for k, v in out.items()}, os.path.getsize(os.path.join(here, 'geo_world.json')))

# ---- cleaned DEM (nodata -> sea level fill, light smoothing), saved as float32
meta = json.load(open(os.path.join(here, 'dem_plant.json')))
H = np.load(os.path.join(here, 'dem_plant.npy')).astype(np.float64)
bad = (H < -300) | (H > 800)
H[bad] = np.nan
# fill nan with the mean of valid neighbours iteratively
for _ in range(60):
    if not np.isnan(H).any():
        break
    P = np.pad(H, 1, constant_values=np.nan)
    st = np.stack([P[:-2, 1:-1], P[2:, 1:-1], P[1:-1, :-2], P[1:-1, 2:]])
    with np.errstate(all='ignore'):
        mean = np.nanmean(st, axis=0)
    m = np.isnan(H) & ~np.isnan(mean)
    H[m] = mean[m]
H[np.isnan(H)] = -10.0
H = np.maximum(H, -30.0)
# 3x3 box smoothing x2 for the noisy lidar/ocean mix
for _ in range(2):
    P = np.pad(H, 1, mode='edge')
    H = sum(P[1 + dy:P.shape[0] - 1 + dy, 1 + dx:P.shape[1] - 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)) / 9.0
np.save(os.path.join(here, 'dem_clean.npy'), H.astype(np.float32))
print('dem clean', H.shape, H.min(), H.max())


# ---- coast signed distance (positive = sea) and landcover masks on the DEM grid
from PIL import Image, ImageDraw
chain = []
cw = sorted(out['coast'], key=lambda c: c['pts'][0][1])
for c in cw:
    chain += [tuple(p) for p in c['pts']]
P = np.array(chain, dtype=np.float64)
A = P[:-1]
B = P[1:]
nx_, ny_ = meta['nx'], meta['ny']
xs = meta['x0'] + np.arange(nx_) * meta['step']
ys = meta['y0'] + np.arange(ny_) * meta['step']
sdf = np.zeros((ny_, nx_), dtype=np.float32)
for r0 in range(0, ny_, 100):
    r1 = min(ny_, r0 + 100)
    GX, GY = np.meshgrid(xs, ys[r0:r1])
    best = np.full(GX.shape, 1e9)
    sign = np.ones(GX.shape)
    for a, b in zip(A, B):
        d = b - a
        L2 = d[0] * d[0] + d[1] * d[1]
        if L2 < 1e-9:
            continue
        t = np.clip(((GX - a[0]) * d[0] + (GY - a[1]) * d[1]) / L2, 0, 1)
        px = a[0] + t * d[0]
        py = a[1] + t * d[1]
        dist = np.hypot(GX - px, GY - py)
        cr = d[0] * (GY - a[1]) - d[1] * (GX - a[0])   # >0: point is on the left (land)
        m = dist < best
        best = np.where(m, dist, best)
        sign = np.where(m, np.where(cr > 0, -1.0, 1.0), sign)
    sdf[r0:r1] = (best * sign).astype(np.float32)
np.save(os.path.join(here, 'coast_sdf.npy'), sdf)
print('sdf', sdf.min(), sdf.max(), 'sea fraction', float((sdf > 0).mean()))

def mask(pred):
    im = Image.new('L', (nx_, ny_), 0)
    dr = ImageDraw.Draw(im)
    for a in out['areas']:
        if pred(a['t']):
            pts = [((p[0] - meta['x0']) / meta['step'], (p[1] - meta['y0']) / meta['step']) for p in a['pts']]
            if len(pts) >= 3:
                dr.polygon(pts, fill=255)
    return np.asarray(im).astype(np.float32) / 255.0

def tagof(t, *ks):
    return any(t.get(k) in v for k, v in ks)
masks = dict(
    sand=mask(lambda t: t.get('natural') in ('beach', 'sand', 'dune') or t.get('surface') == 'sand'),
    wetland=mask(lambda t: t.get('natural') in ('wetland', 'water') or t.get('landuse') == 'basin'),
    scrub=mask(lambda t: t.get('natural') in ('scrub', 'heath')),
    wood=mask(lambda t: t.get('natural') == 'wood' or t.get('landuse') == 'forest'),
    grass=mask(lambda t: t.get('natural') == 'grassland' or t.get('landuse') in ('grass', 'meadow', 'recreation_ground') or t.get('leisure') in ('park', 'pitch', 'playground', 'golf_course')),
    built=mask(lambda t: t.get('landuse') in ('industrial', 'retail', 'residential', 'commercial', 'landfill') or t.get('amenity') in ('parking', 'school') or t.get('power') in ('substation',) or t.get('man_made') in ('works', 'water_works', 'wastewater_plant')),
)
np.savez_compressed(os.path.join(here, 'landcover.npz'), **masks)
print({k: float(v.mean()) for k, v in masks.items()})
