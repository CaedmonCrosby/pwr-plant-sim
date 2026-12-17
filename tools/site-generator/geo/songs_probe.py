import json, os, math, collections
here = os.path.dirname(os.path.abspath(__file__))
d = json.load(open(os.path.join(here, 'osm_ways.json')))
nodes = {e['id']: (e['lat'], e['lon']) for e in d['elements'] if e['type'] == 'node'}
ways = [e for e in d['elements'] if e['type'] == 'way']
LAT0, LON0 = 33.3689, -117.5553
def xy(la, lo):
    return ((lo - LON0) * 111320 * math.cos(math.radians(LAT0)), (la - LAT0) * 110574)
def pts(w):
    return [xy(*nodes[n]) for n in w['nodes'] if n in nodes]
def cen(p):
    return (sum(a for a, b in p) / len(p), sum(b for a, b in p) / len(p))
def area(p):
    s = 0
    for i in range(len(p)):
        x1, y1 = p[i]; x2, y2 = p[(i + 1) % len(p)]
        s += x1 * y2 - x2 * y1
    return abs(s) / 2
for w in ways:
    t = w.get('tags', {})
    if t.get('power') in ('plant', 'substation') or t.get('man_made') in ('storage_tank', 'works', 'breakwater', 'pipeline', 'water_works') or t.get('natural') == 'coastline' or t.get('aeroway') or t.get('military') or t.get('building') in ('guardhouse', 'industrial', 'government', 'service', 'retail'):
        p = pts(w)
        if not p: continue
        c = cen(p)
        print(t.get('power') or t.get('man_made') or t.get('natural') or t.get('aeroway') or t.get('military') or t.get('building'), 'id', w['id'], 'c=(%.0f,%.0f)' % c, 'area=%.0f' % area(p), 'n=%d' % len(p), {k: v for k, v in t.items() if k not in ('power', 'man_made', 'building', 'natural')})
gens = [w for w in ways if w.get('tags', {}).get('power') == 'generator']
print('generators', len(gens))
print(collections.Counter((w['tags'].get('generator:source'), w['tags'].get('generator:method'), w['tags'].get('generator:type')) for w in gens).most_common(6))
# extents of generators
cs = [cen(pts(w)) for w in gens if pts(w)]
print('gen extent x', min(c[0] for c in cs), max(c[0] for c in cs), 'y', min(c[1] for c in cs), max(c[1] for c in cs))
# buildings near the plant
near = [w for w in ways if 'building' in w.get('tags', {}) and pts(w) and abs(cen(pts(w))[0]) < 900 and abs(cen(pts(w))[1]) < 900]
print('buildings within 900m', len(near))
big = sorted(near, key=lambda w: -area(pts(w)))[:25]
for w in big:
    p = pts(w); print(' bld', w['id'], 'c=(%.0f,%.0f) area=%.0f' % (cen(p)[0], cen(p)[1], area(p)), {k: v for k, v in w['tags'].items()})
