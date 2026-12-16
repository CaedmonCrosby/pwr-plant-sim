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
    d = hf.coast_x(Y) - X
    m = hf.pad_mask(X, Y)
    rock = hf.sstep(0.38, 0.85, slope) * (1 - m)
    sand = (hf.sstep(7.0, 1.0, H) * hf.sstep(-40.0, 5.0, H) * hf.sstep(-60.0, 40.0, d) + hf.sstep(0.5, -3.0, H)) * (1 - m)
    sand = np.clip(sand, 0, 1)
    forest = hf.sstep(0.50, 0.70, hf.fbm(X / 90.0, Y / 90.0, 3, 41)) * hf.sstep(14.0, 40.0, H) * (1 - m) * (1 - rock)
    forest += hf.sstep(-480.0, -620.0, X) * 0.7 * (1 - m) * (1 - rock)
    forest = np.clip(forest, 0, 1)
    gravel = m * 0.9 + hf.sstep(0.0, 1.0, np.clip(1 - np.abs(hf.fbm(X / 14.0, Y / 14.0, 2, 51) - 0.5) * 6, 0, 1)) * 0.0
    tot = rock + sand + forest + gravel
    sc = np.where(tot > 1.0, 1.0 / np.maximum(tot, 1e-6), 1.0)
    rock, sand, forest, gravel = rock * sc, sand * sc, forest * sc, gravel * sc

    verts = np.stack([X.ravel(), Y.ravel(), H.ravel()], axis=1).astype(np.float32)
    idx = np.arange(nx * ny).reshape(ny, nx)
    a = idx[:-1, :-1].ravel()
    b = idx[:-1, 1:].ravel()
    c = idx[1:, 1:].ravel()
    dd = idx[1:, :-1].ravel()
    faces = np.stack([a, b, c, dd], axis=1).astype(np.int32)
    me = bpy.data.meshes.new("Terrain")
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

    def layer(name, u, v):
        l = me.uv_layers.new(name=name)
        arr = np.stack([u.ravel()[li], v.ravel()[li]], axis=1).astype(np.float32)
        l.data.foreach_set("uv", arr.ravel())

    layer("UVMap", X, Y)
    layer("UV1", rock, sand)
    layer("UV2", forest, gravel)
    me.materials.append(bmat("terrain"))
    ob = bpy.data.objects.new("Terrain", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob
