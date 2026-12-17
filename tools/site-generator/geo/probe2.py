import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo_common as G
here = os.path.dirname(os.path.abspath(__file__))
d = json.load(open(os.path.join(here, 'osm_ways.json')))
nodes = {e['id']: G.ll_to_plant(e['lat'], e['lon']) for e in d['elements'] if e['type'] == 'node'}
W = {e['id']: e for e in d['elements'] if e['type'] == 'way'}
def show(i, label):
    w = W[i]
    print(label, i, {k: v for k, v in w['tags'].items()})
    print('  ', [(round(nodes[n][0]), round(nodes[n][1])) for n in w['nodes']])
show(706254771, 'MAIN COMPLEX')
show(24400771, 'SUBSTATION 230kV')
show(706254758, 'ISFSI1')
show(706254759, 'ISFSI2')
show(1158654704, 'IND')
for i in (527878024, 527878027, 706254767, 706254768, 706254769, 706254770, 706254776, 706254777, 706254778, 1420244012):
    show(i, 'TANK/BW')
show(219733321, 'U3'); show(219733324, 'U2')
# all ways with a polygon centre in plant frame within x in [-350,200] and y in [-400,400] that are not highways
for w in W.values():
    t = w.get('tags', {})
    ps = [nodes[n] for n in w['nodes'] if n in nodes]
    if not ps: continue
    cx = sum(p[0] for p in ps) / len(ps); cy = sum(p[1] for p in ps) / len(ps)
    if -450 < cx < 250 and -450 < cy < 450 and 'highway' not in t and 'railway' not in t and 'power' not in t and 'building' not in t:
        print('misc', w['id'], (round(cx), round(cy)), t)
