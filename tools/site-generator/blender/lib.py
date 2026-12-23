"""Mesh-building library for the PWR site generator (runs inside Blender).
World frame: +X east, +Y north, +Z up, 1 unit = 1 metre.  UVs are in metres.
"""
import bpy, math, os, json, random
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "out")
os.makedirs(OUT, exist_ok=True)
os.makedirs(OUT, exist_ok=True)

_mat_cache = {}


def bmat(name):
    if name in _mat_cache:
        return _mat_cache[name]
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    _mat_cache[name] = m
    return m


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def rotz(x, y, a):
    c, s = math.cos(a), math.sin(a)
    return x * c - y * s, x * s + y * c


class MB:
    """Mesh builder with shared (welded) vertices, per-loop UVs, per-face material + smooth flag."""

    def __init__(self, name):
        self.name = name
        self.V = []
        self.vmap = {}
        self.F = []
        self.UV = []
        self.UV1 = []
        self.M = []
        self.S = []
        self.mats = []
        self.matmap = {}

    def mi(self, m):
        if m not in self.matmap:
            self.matmap[m] = len(self.mats)
            self.mats.append(m)
        return self.matmap[m]

    def vid(self, p):
        k = (round(p[0] * 500), round(p[1] * 500), round(p[2] * 500))
        i = self.vmap.get(k)
        if i is None:
            i = len(self.V)
            self.vmap[k] = i
            self.V.append((p[0], p[1], p[2]))
        return i

    def face(self, pts, mat, smooth=False, uvs=None, uvscale=1.0):
        # drop degenerate consecutive duplicates
        idx = []
        up = []
        for k, p in enumerate(pts):
            i = self.vid(p)
            if idx and idx[-1] == i:
                continue
            idx.append(i)
            up.append(k)
        if len(idx) > 1 and idx[0] == idx[-1]:
            idx.pop()
            up.pop()
        if len(idx) < 3 or len(set(idx)) < 3:
            return
        if uvs is None:
            uvs = self.auto_uv(pts, uvscale)
        self.F.append(tuple(idx))
        self.UV.append([uvs[k] for k in up])
        self.M.append(self.mi(mat))
        self.S.append(smooth)

    def auto_uv(self, pts, sc=1.0):
        # Newell normal
        nx = ny = nz = 0.0
        n = len(pts)
        for i in range(n):
            a = pts[i]
            b = pts[(i + 1) % n]
            nx += (a[1] - b[1]) * (a[2] + b[2])
            ny += (a[2] - b[2]) * (a[0] + b[0])
            nz += (a[0] - b[0]) * (a[1] + b[1])
        nn = norm((nx, ny, nz))
        if abs(nn[2]) > 0.7:
            u = (1.0, 0.0, 0.0)
            v = (0.0, 1.0, 0.0)
        else:
            up = (0.0, 0.0, 1.0)
            u = norm(cross(up, nn))
            v = up
        return [(dot(p, u) * sc, dot(p, v) * sc) for p in pts]

    def quad(self, a, b, c, d, mat, **kw):
        self.face([a, b, c, d], mat, **kw)

    def tri(self, a, b, c, mat, **kw):
        self.face([a, b, c], mat, **kw)

    def merge(self, other, dx=0, dy=0, dz=0, rot=0.0, scale=1.0):
        """Append other's faces transformed (rot about Z, then translate)."""
        c, s = math.cos(rot), math.sin(rot)
        tv = []
        for (x, y, z) in other.V:
            x *= scale
            y *= scale
            z *= scale
            tv.append((x * c - y * s + dx, x * s + y * c + dy, z + dz))
        for f, uv, m, sm in zip(other.F, other.UV, other.M, other.S):
            idx = [self.vid(tv[i]) for i in f]
            if len(set(idx)) < 3:
                continue
            self.F.append(tuple(idx))
            self.UV.append(list(uv))
            self.M.append(self.mi(other.mats[m]))
            self.S.append(sm)

    def to_obj(self, link=True):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata(self.V, [], [list(f) for f in self.F])
        for m in self.mats:
            me.materials.append(bmat(m))
        nl = sum(len(f) for f in self.F)
        uvl = me.uv_layers.new(name="UVMap")
        flat = np.empty((nl, 2), dtype=np.float32)
        k = 0
        for uv in self.UV:
            for p in uv:
                flat[k] = p
                k += 1
        uvl.data.foreach_set("uv", flat.ravel())
        me.polygons.foreach_set("material_index", np.array(self.M, dtype=np.int32))
        me.polygons.foreach_set("use_smooth", np.array(self.S, dtype=bool))
        me.update()
        me.validate()
        ob = bpy.data.objects.new(self.name, me)
        if link:
            bpy.context.scene.collection.objects.link(ob)
        return ob


# ---------------------------------------------------------------- primitives
def box(mb, cx, cy, z0, sx, sy, sz, mat, rot=0.0, top=None, side=None, bottom=False, uvs=1.0, sides=(True, True, True, True)):
    """Rotated box. 'sides' order: -y(south), +x(east), +y(north), -x(west) in local frame."""
    hx, hy = sx / 2, sy / 2
    loc = [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]
    c, s = math.cos(rot), math.sin(rot)
    P = [(cx + x * c - y * s, cy + x * s + y * c) for x, y in loc]
    z1 = z0 + sz
    side = side or mat
    top = top or mat
    for i in range(4):
        if not sides[i]:
            continue
        a = P[i]
        b = P[(i + 1) % 4]
        mb.face([(a[0], a[1], z0), (b[0], b[1], z0), (b[0], b[1], z1), (a[0], a[1], z1)], side, uvscale=uvs)
    mb.face([(p[0], p[1], z1) for p in P], top, uvscale=uvs)
    if bottom:
        mb.face([(p[0], p[1], z0) for p in reversed(P)], side, uvscale=uvs)


def box2(mb, x0, y0, x1, y1, z0, z1, mat, **kw):
    box(mb, (x0 + x1) / 2, (y0 + y1) / 2, z0, abs(x1 - x0), abs(y1 - y0), z1 - z0, mat, **kw)


def cyl(mb, cx, cy, z0, r, h, seg, mat, r_top=None, cap_top=True, cap_bot=False, top_mat=None, smooth=True, uvs=1.0, a0=0.0):
    r_top = r if r_top is None else r_top
    z1 = z0 + h
    top_mat = top_mat or mat
    ring0 = []
    ring1 = []
    for i in range(seg + 1):
        a = a0 + 2 * math.pi * i / seg
        ring0.append((cx + r * math.cos(a), cy + r * math.sin(a)))
        ring1.append((cx + r_top * math.cos(a), cy + r_top * math.sin(a)))
    sl = math.hypot(h, r - r_top)
    for i in range(seg):
        u0 = r * 2 * math.pi * i / seg * uvs
        u1 = r * 2 * math.pi * (i + 1) / seg * uvs
        a, b = ring0[i], ring0[i + 1]
        c, d = ring1[i + 1], ring1[i]
        mb.face([(a[0], a[1], z0), (b[0], b[1], z0), (c[0], c[1], z1), (d[0], d[1], z1)], mat, smooth=smooth,
                uvs=[(u0, 0), (u1, 0), (u1, sl * uvs), (u0, sl * uvs)])
    if cap_top and r_top > 0.001:
        mb.face([(p[0], p[1], z1) for p in ring1[:-1]], top_mat, uvscale=uvs)
    if cap_bot:
        mb.face([(p[0], p[1], z0) for p in reversed(ring0[:-1])], mat, uvscale=uvs)


def dome(mb, cx, cy, z0, r, seg, rings, mat, squash=1.0, uvs=1.0, inward=False):
    pts = []
    for j in range(rings + 1):
        phi = (math.pi / 2) * j / rings
        pts.append((r * math.cos(phi), z0 + r * squash * math.sin(phi)))
    for j in range(rings):
        r0, h0 = pts[j]
        r1, h1 = pts[j + 1]
        for i in range(seg):
            a0 = 2 * math.pi * i / seg
            a1 = 2 * math.pi * (i + 1) / seg
            p = lambda rr, hh, a: (cx + rr * math.cos(a), cy + rr * math.sin(a), hh)
            u0 = r * a0 * uvs
            u1 = r * a1 * uvs
            v0 = (r * (math.pi / 2) * j / rings) * uvs
            v1 = (r * (math.pi / 2) * (j + 1) / rings) * uvs
            if r1 < 1e-3:
                pp = [p(r0, h0, a0), p(r0, h0, a1), p(0, h1, a0)]
                uu = [(u0, v0), (u1, v0), ((u0 + u1) / 2, v1)]
            else:
                pp = [p(r0, h0, a0), p(r0, h0, a1), p(r1, h1, a1), p(r1, h1, a0)]
                uu = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            if inward:
                pp = pp[::-1]
                uu = uu[::-1]
            mb.face(pp, mat, smooth=True, uvs=uu)


def gable(mb, cx, cy, z0, sx, sy, rise, mat, rot=0.0, over=0.4, gmat=None, uvs=1.0):
    """Gable roof, ridge along local X. z0 = eave height."""
    gmat = gmat or mat
    hx, hy = sx / 2 + over, sy / 2 + over
    c, s = math.cos(rot), math.sin(rot)
    T = lambda x, y, z: (cx + x * c - y * s, cy + x * s + y * c, z)
    zr = z0 + rise
    mb.face([T(-hx, -hy, z0), T(hx, -hy, z0), T(hx, 0, zr), T(-hx, 0, zr)], mat, uvscale=uvs)
    mb.face([T(hx, hy, z0), T(-hx, hy, z0), T(-hx, 0, zr), T(hx, 0, zr)], mat, uvscale=uvs)
    gx = sx / 2
    gy = sy / 2
    mb.face([T(gx, -gy, z0), T(gx, gy, z0), T(gx, 0, zr)], gmat)
    mb.face([T(-gx, gy, z0), T(-gx, -gy, z0), T(-gx, 0, zr)], gmat)
    # underside
    mb.face([T(-hx, hy, z0), T(hx, hy, z0), T(hx, -hy, z0), T(-hx, -hy, z0)], gmat)


def hip(mb, cx, cy, z0, sx, sy, rise, mat, rot=0.0, over=0.4, uvs=1.0, ridge=0.35):
    hx, hy = sx / 2 + over, sy / 2 + over
    c, s = math.cos(rot), math.sin(rot)
    T = lambda x, y, z: (cx + x * c - y * s, cy + x * s + y * c, z)
    zr = z0 + rise
    rx = max(0.1, hx - hy * 1.0) if hx > hy else 0.1
    rx = rx * 1.0
    r0 = (-rx, 0, zr)
    r1 = (rx, 0, zr)
    mb.face([T(-hx, -hy, z0), T(hx, -hy, z0), T(*r1), T(*r0)], mat, uvscale=uvs)
    mb.face([T(hx, hy, z0), T(-hx, hy, z0), T(*r0), T(*r1)], mat, uvscale=uvs)
    mb.face([T(hx, -hy, z0), T(hx, hy, z0), T(*r1)], mat, uvscale=uvs)
    mb.face([T(-hx, hy, z0), T(-hx, -hy, z0), T(*r0)], mat, uvscale=uvs)


def barrel(mb, cx, cy, z0, sx, sy, rise, mat, rot=0.0, seg=10, uvs=1.0, end_mat=None):
    """Barrel vault, axis along local X, springs at z0."""
    c, s = math.cos(rot), math.sin(rot)
    T = lambda x, y, z: (cx + x * c - y * s, cy + x * s + y * c, z)
    hx, hy = sx / 2, sy / 2
    prof = []
    for i in range(seg + 1):
        t = -1 + 2 * i / seg
        prof.append((hy * t, z0 + rise * (1 - t * t) ** 0.5 if False else z0 + rise * math.sin(math.pi * (i / seg))))
    em = end_mat or mat
    run = 0.0
    for i in range(seg):
        (y0, za), (y1, zb) = prof[i], prof[i + 1]
        seglen = math.hypot(y1 - y0, zb - za)
        mb.face([T(-hx, y0, za), T(hx, y0, za), T(hx, y1, zb), T(-hx, y1, zb)], mat, smooth=False,
                uvs=[(-hx * uvs, run), (hx * uvs, run), (hx * uvs, run + seglen * uvs), (-hx * uvs, run + seglen * uvs)])
        run += seglen * uvs
    # ends
    mb.face([T(hx, p[0], p[1]) for p in prof] + [T(hx, prof[-1][0], z0), T(hx, prof[0][0], z0)], em)
    mb.face([T(-hx, p[0], p[1]) for p in reversed(prof)] + [T(-hx, prof[0][0], z0), T(-hx, prof[-1][0], z0)], em)


def ring_wall(mb, cx, cy, z0, r_in, r_out, h, seg, mat):
    for i in range(seg):
        a0 = 2 * math.pi * i / seg
        a1 = 2 * math.pi * (i + 1) / seg
        P = lambda r, a, z: (cx + r * math.cos(a), cy + r * math.sin(a), z)
        mb.face([P(r_out, a0, z0), P(r_out, a1, z0), P(r_out, a1, z0 + h), P(r_out, a0, z0 + h)], mat, smooth=True)
        mb.face([P(r_in, a1, z0), P(r_in, a0, z0), P(r_in, a0, z0 + h), P(r_in, a1, z0 + h)], mat, smooth=True)
        mb.face([P(r_in, a0, z0 + h), P(r_in, a1, z0 + h), P(r_out, a1, z0 + h), P(r_out, a0, z0 + h)], mat)


def _frame(d, hint=(0, 0, 1)):
    d = norm(d)
    if abs(dot(d, hint)) > 0.95:
        hint = (1, 0, 0)
    u = norm(cross(hint, d))
    v = cross(d, u)
    return d, u, v


def tube(mb, pts, r, seg, mat, caps=True, smooth=True, uvs=1.0):
    """Round pipe along polyline."""
    n = len(pts)
    rings = []
    prev_u = None
    for i in range(n):
        if i == 0:
            d = sub(pts[1], pts[0])
        elif i == n - 1:
            d = sub(pts[-1], pts[-2])
        else:
            d = add(norm(sub(pts[i], pts[i - 1])), norm(sub(pts[i + 1], pts[i])))
        d, u, v = _frame(d)
        if prev_u is not None and dot(u, prev_u) < 0:
            u = mul(u, -1)
            v = cross(d, u)
        prev_u = u
        ring = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            ring.append(add(pts[i], add(mul(u, r * math.cos(a)), mul(v, r * math.sin(a)))))
        rings.append(ring)
    run = 0.0
    for i in range(n - 1):
        L = math.sqrt(dot(sub(pts[i + 1], pts[i]), sub(pts[i + 1], pts[i])))
        for k in range(seg):
            k2 = (k + 1) % seg
            u0 = r * 2 * math.pi * k / seg * uvs
            u1 = r * 2 * math.pi * (k + 1) / seg * uvs
            mb.face([rings[i][k], rings[i][k2], rings[i + 1][k2], rings[i + 1][k]], mat, smooth=smooth,
                    uvs=[(u0, run), (u1, run), (u1, run + L * uvs), (u0, run + L * uvs)])
        run += L * uvs
    if caps:
        mb.face(list(reversed(rings[0])), mat)
        mb.face(list(rings[-1]), mat)


def strut(mb, p0, p1, w, mat, h=None):
    """Square-section member between two points."""
    h = h or w
    d, u, v = _frame(sub(p1, p0))
    hw, hh = w / 2, h / 2
    cs = [(-hw, -hh), (hw, -hh), (hw, hh), (-hw, hh)]
    a = [add(p0, add(mul(u, x), mul(v, y))) for x, y in cs]
    b = [add(p1, add(mul(u, x), mul(v, y))) for x, y in cs]
    L = math.sqrt(dot(sub(p1, p0), sub(p1, p0)))
    for k in range(4):
        k2 = (k + 1) % 4
        mb.face([a[k], a[k2], b[k2], b[k]], mat, uvs=[(0, 0), (w, 0), (w, L), (0, L)])
    mb.face(list(reversed(a)), mat)
    mb.face(b, mat)


def ribbon(mb, pts, width, mat, z_off=0.0, uvs=1.0, widths=None, smooth=False, vrep=None,
           prev_pt=None, next_pt=None, uv_start=0.0, skirt=0.0, skirt_w=0.55, skirt_mat=None, ground_fn=None):
    """Flat ribbon along a 3D polyline (width across) with tangent-continuous chunk seams and
    optional sloped shoulder embankment skirts so roads sit solidly embedded into terrain."""
    n = len(pts)
    if n < 2:
        return uv_start
    L = []
    R = []
    SL = []
    SR = []
    for i in range(n):
        p_prev = pts[i - 1] if i > 0 else prev_pt
        p_next = pts[i + 1] if i < n - 1 else next_pt
        if p_prev is not None and p_next is not None:
            d0 = norm((pts[i][0] - p_prev[0], pts[i][1] - p_prev[1], 0.0))
            d1 = norm((p_next[0] - pts[i][0], p_next[1] - pts[i][1], 0.0))
            d = add(d0, d1)
            if dot(d, d) < 1e-8:
                d = d1
            d = norm(d)
            cosh = max(0.45, math.sqrt(max(0.0, (1.0 + dot(d0, d1)) * 0.5)))
        elif p_next is not None:
            d = norm((p_next[0] - pts[i][0], p_next[1] - pts[i][1], 0.0))
            cosh = 1.0
        elif p_prev is not None:
            d = norm((pts[i][0] - p_prev[0], pts[i][1] - p_prev[1], 0.0))
            cosh = 1.0
        else:
            d = (1.0, 0.0, 0.0)
            cosh = 1.0
        nx, ny = -d[1], d[0]
        hw = (widths[i] if widths else width) * 0.5 / cosh
        p = pts[i]
        pz = p[2] + z_off
        L.append((p[0] + nx * hw, p[1] + ny * hw, pz))
        R.append((p[0] - nx * hw, p[1] - ny * hw, pz))
        if skirt > 0.0:
            sw = (widths[i] if widths else width) * 0.5 + skirt_w
            sw = sw / cosh
            SL.append((p[0] + nx * sw, p[1] + ny * sw, pz - skirt))
            SR.append((p[0] - nx * sw, p[1] - ny * sw, pz - skirt))
    if skirt > 0.0 and ground_fn is not None and SL:
        # Seat each embankment's outer edge INTO the real ground (no floating brown wedges on hillsides).
        # The outer edge drops to the terrain height where the ground falls away, but never more than 2.5 m below the road.
        gl = ground_fn([(p[0], p[1]) for p in SL])
        gr = ground_fn([(p[0], p[1]) for p in SR])
        SL = [(p[0], p[1], max(min(p[2], g - 0.18), p[2] + skirt - 2.5)) for p, g in zip(SL, gl)]
        SR = [(p[0], p[1], max(min(p[2], g - 0.18), p[2] + skirt - 2.5)) for p, g in zip(SR, gr)]
    run = uv_start
    wv = (widths[0] if widths else width)
    smat = skirt_mat or mat
    for i in range(n - 1):
        seglen = math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1])
        mb.face([R[i], R[i + 1], L[i + 1], L[i]], mat, smooth=smooth,
                uvs=[(run * uvs, 0), ((run + seglen) * uvs, 0), ((run + seglen) * uvs, wv * uvs), (run * uvs, wv * uvs)])
        if skirt > 0.0:
            # Left sloped shoulder embankment (outward & downward into terrain)
            mb.face([L[i], L[i + 1], SL[i + 1], SL[i]], smat, smooth=smooth,
                    uvs=[(run * uvs, 0), ((run + seglen) * uvs, 0), ((run + seglen) * uvs, skirt_w * uvs), (run * uvs, skirt_w * uvs)])
            # Right sloped shoulder embankment
            mb.face([SR[i], SR[i + 1], R[i + 1], R[i]], smat, smooth=smooth,
                    uvs=[(run * uvs, 0), ((run + seglen) * uvs, 0), ((run + seglen) * uvs, skirt_w * uvs), (run * uvs, skirt_w * uvs)])
        run += seglen
    return run


_glyph_cache = {}


def _glyphs(s):
    """Flat outline-filled mesh of a text string in Blender's bundled font: (verts[(x,y)], faces[[idx]]), 1 unit tall caps ~0.7."""
    g = _glyph_cache.get(s)
    if g is not None:
        return g
    cu = bpy.data.curves.new('txt', 'FONT')
    cu.body = s
    cu.size = 1.0
    cu.align_x = 'LEFT'
    ob = bpy.data.objects.new('txt', cu)
    bpy.context.scene.collection.objects.link(ob)
    dg = bpy.context.evaluated_depsgraph_get()
    oe = ob.evaluated_get(dg)
    me = oe.to_mesh()
    V = [(v.co.x, v.co.y) for v in me.vertices]
    F = [[me.loops[i].vertex_index for i in range(p.loop_start, p.loop_start + p.loop_total)] for p in me.polygons]
    oe.to_mesh_clear()
    bpy.data.objects.remove(ob)
    bpy.data.curves.remove(cu)
    g = (V, F)
    _glyph_cache[s] = g
    return g


def text(mb, s, x, y, z, size, rot_deg, mat, align='center', lift=0.012, bold=0.0):
    """Lettering on a vertical surface at (x,y,z) whose outward normal points along yaw rot_deg (0 = +X).  z is the text baseline."""
    V, F = _glyphs(s)
    if not V:
        return 0.0
    xs = [v[0] for v in V]
    x0, x1 = min(xs), max(xs)
    w = (x1 - x0) * size
    sh = {'center': -(x0 + x1) / 2, 'left': -x0, 'right': -x1}[align]
    a = math.radians(rot_deg)
    nx, ny = math.cos(a), math.sin(a)
    rx, ry = -ny, nx
    P = [(x + rx * (v[0] + sh) * size + nx * lift, y + ry * (v[0] + sh) * size + ny * lift, z + v[1] * size) for v in V]
    for f in F:
        mb.face([P[i] for i in f], mat, uvs=[(0.0, 0.0)] * len(f))
    return w


def sign(mb, s, x, y, z, w, h, rot_deg, bg='paint_black', fg='paint_white', border=None, size=None, depth=0.06):
    """Wall sign: panel (w x h, bottom at z) centred on (x,y) facing yaw rot_deg, with centred text."""
    a = math.radians(rot_deg)
    nx, ny = math.cos(a), math.sin(a)
    box(mb, x + nx * depth / 2, y + ny * depth / 2, z, depth, w, h, bg, rot=a)
    if border:
        for sg in (-1, 1):
            box(mb, x + nx * (depth + 0.002), y + ny * (depth + 0.002), z + (h - 0.04 if sg > 0 else 0.0), 0.004, w - 0.04, 0.04, border, rot=a)
    V, F = _glyphs(s)
    xs = [v[0] for v in V] or [0, 1]
    tw = max(0.05, max(xs) - min(xs))
    sz = size or min(h * 0.62, (w * 0.9) / tw)
    text(mb, s, x + nx * (depth + 0.004), y + ny * (depth + 0.004), z + h * 0.5 - sz * 0.35, sz, rot_deg, fg)


def polyline_len(pts):
    return sum(math.hypot(pts[i + 1][0] - pts[i][0], pts[i + 1][1] - pts[i][1]) for i in range(len(pts) - 1))


def resample(pts, step):
    """Resample XY(+Z) polyline at ~step spacing; returns list of (x,y,z)."""
    pts = [(p[0], p[1], p[2] if len(p) > 2 else 0.0) for p in pts]
    out = [pts[0]]
    carry = 0.0
    for i in range(len(pts) - 1):
        a, b = pts[i], pts[i + 1]
        seg = math.sqrt((b[0] - a[0]) ** 2 + (b[1] - a[1]) ** 2 + (b[2] - a[2]) ** 2)
        if seg < 1e-6:
            continue
        t = step - carry
        while t < seg:
            f = t / seg
            out.append((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f))
            t += step
        carry = seg - (t - step)
    if math.hypot(out[-1][0] - pts[-1][0], out[-1][1] - pts[-1][1]) > 0.01:
        out.append(pts[-1])
    return out


def catmull(pts, per=8):
    """Smooth XY(+Z) polyline through control points."""
    pts = [(p[0], p[1], p[2] if len(p) > 2 else 0.0) for p in pts]
    P = [pts[0]] + pts + [pts[-1]]
    out = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]
        for k in range(per):
            t = k / per
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3) for j in range(3)))
    out.append(pts[-1])
    return out


# ------------------------------------------------------------------ export
def export_fbx(objs, name):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    path = os.path.join(OUT, name + ".fbx")
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, global_scale=1.0, apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_NONE', bake_space_transform=False, object_types={'MESH'},
        use_mesh_modifiers=False, mesh_smooth_type='FACE', add_leaf_bones=False,
        axis_forward='-Z', axis_up='Y', path_mode='STRIP', use_tspace=False)
    return path


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _mat_cache.clear()
