import json, collections, os
here = os.path.dirname(os.path.abspath(__file__))
d = json.load(open(os.path.join(here, 'osm_ways.json')))
ways = [e for e in d['elements'] if e['type'] == 'way']
print(len(ways), 'ways')
c = collections.Counter()
for w in ways:
    t = w.get('tags', {})
    for k in ('building', 'highway', 'railway', 'power', 'natural', 'landuse', 'waterway', 'man_made', 'amenity', 'barrier', 'leisure', 'aeroway', 'military'):
        if k in t:
            c[(k, t[k])] += 1
for k, v in sorted(c.items(), key=lambda x: -x[1])[:80]:
    print(k, v)
for f in ('osm_nodes.json', 'osm_rels.json'):
    p = os.path.join(here, f)
    if os.path.exists(p):
        e = json.load(open(p))['elements']
        cc = collections.Counter()
        for x in e:
            t = x.get('tags', {})
            cc[tuple(sorted((k, v) for k, v in t.items() if k in ('power', 'natural', 'type', 'landuse', 'highway', 'emergency')))] += 1
        print(f, len(e), cc.most_common(12))
# named things
for w in ways:
    t = w.get('tags', {})
    if 'name' in t and any(k in t for k in ('building', 'power', 'man_made', 'landuse', 'amenity', 'military')):
        print('NAMED', t.get('name'), {k: v for k, v in t.items() if k != 'name'})
