import bpy, numpy as np, math
import hf
from lib import *


def build_terrain():
    xs, ys = hf.grid()
    nx, ny = len(xs), len(ys)
    X, Y = np.meshgrid(xs, ys)           # shape (ny, nx)
    H = hf.height(X, Y)
    gy, gx = np.gradient(H, hf.STEP)
    slope = np.hypot(gx, gy)
    sdf = hf.sea_sdf(X, Y)
    m = hf.pad_mask(X, Y)
    n1 = hf.fbm(X / 40.0, Y / 40.0, 3, 41)
    n2 = hf.fbm(X / 13.0, Y / 13.0, 2, 53)
    rock = hf.sstep(0.45, 0.95, slope + (n2 - 0.5) * 0.25) * (1 - m)
    sand = np.clip(hf.sstep(5.5, 1.6, H - hf.OFFSET) * hf.sstep(-80.0, -5.0, sdf) + hf.landcover('sand', X, Y) * 0.95 + hf.sstep(0.6, -2.0, H - hf.OFFSET), 0, 1) * (1 - m)
    scrub = np.clip(hf.landcover('scrub', X, Y) * (0.55 + 0.6 * n1) + hf.landcover('wood', X, Y) * 0.9 + hf.landcover('wetland', X, Y) * 0.5, 0, 1)
    scrub = scrub * hf.sstep(8.0, 25.0, H - hf.OFFSET) + scrub * 0.35
    scrub = np.clip(scrub, 0, 1) * (1 - m) * (1 - rock)
    built = np.clip(hf.landcover('built', X, Y) * 0.9 + m * 0.9, 0, 1)
    forest, gravel = scrub, built
    tot = rock + sand + forest + gravel
    sc = np.where(tot > 1.0, 1.0 / np.maximum(tot, 1e-6), 1.0)
    rock, sand, forest, gravel = rock * sc, sand * sc, forest * sc, gravel * sc
    tiles = []
    NI, NJ = 4, 6
    ei = np.linspace(0, nx - 1, NI + 1).astype(int)
    ej = np.linspace(0, ny - 1, NJ + 1).astype(int)
    for tj in range(NJ):
        for ti in range(NI):
            i0, i1, j0, j1 = ei[ti], ei[ti + 1], ej[tj], ej[tj + 1]
            tiles.append(make_tile(X, Y, H, rock, sand, forest, gravel, i0, i1, j0, j1, "Terrain_%d_%d" % (ti, tj)))
    return tiles


def make_tile(X, Y, H, rock, sand, forest, gravel, i0, i1, j0, j1, name):
    sl = (slice(j0, j1 + 1), slice(i0, i1 + 1))
    X, Y, H, rock, sand, forest, gravel = X[sl], Y[sl], H[sl], rock[sl], sand[sl], forest[sl], gravel[sl]
    ny, nx = H.shape
    verts = np.stack([X.ravel(), Y.ravel(), H.ravel()], axis=1).astype(np.float32)
    idx = np.arange(nx * ny).reshape(ny, nx)
    a = idx[:-1, :-1].ravel()
    b = idx[:-1, 1:].ravel()
    c = idx[1:, 1:].ravel()
    dd = idx[1:, :-1].ravel()
    faces = np.stack([a, b, c, dd], axis=1).astype(np.int32)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(verts))
    me.vertices.foreach_set("co", verts.ravel())
    nf = len(faces)
    me.loops.add(nf * 4)
    me.polygons.add(nf)
    me.loops.foreach_set("vertex_index", faces.ravel())
    me.polygons.foreach_set("loop_start", np.arange(0, nf * 4, 4, dtype=np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(nf, dtype=bool))
    me.update(calc_edges=True)
    li = faces.ravel()

    def layer(nm, u, v):
        l = me.uv_layers.new(name=nm)
        arr = np.stack([u.ravel()[li], v.ravel()[li]], axis=1).astype(np.float32)
        l.data.foreach_set("uv", arr.ravel())

    layer("UVMap", X, Y)
    layer("UV1", rock, sand)
    layer("UV2", forest, gravel)
    me.materials.append(bmat("terrain"))
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob