"""Read-only audit: which visible meshes in PWRSite.umap can the player pass through?

1. Lists the collision setup of every static mesh used in the level.
2. Sweeps a player-sized capsule through each mesh component / instance and records the ones that never block.

Writes tmp/ue_collision_audit.json and tmp/ue_collision_audit.txt. Saves nothing in the project.
"""
import unreal, os, json, traceback

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(ROOT + "/tmp", exist_ok=True)
LOG = open(ROOT + "/tmp/ue_collision_audit.txt", "w")


def log(*a):
    s = " ".join(str(x) for x in a)
    LOG.write(s + "\n")
    LOG.flush()


def get(o, k, d=None):
    try:
        return o.get_editor_property(k)
    except Exception:
        return d


SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def mesh_info(m):
    bs = get(m, "body_setup")
    info = dict(path=m.get_path_name(), body=bool(bs))
    if bs:
        info["trace"] = str(get(bs, "collision_trace_flag"))
        info["double_sided"] = get(bs, "double_sided_geometry")
    info["simple"] = SMES.get_simple_collision_count(m)
    info["convex"] = SMES.get_convex_collision_count(m)
    info["lods"] = m.get_num_lods()
    info["lod_for_collision"] = get(m, "lod_for_collision")
    info["tris"] = m.get_num_triangles(0)
    off = []
    for i in range(m.get_num_sections(0)):
        try:
            if not SMES.is_section_collision_enabled(m, 0, i):
                off.append(i)
        except Exception as e:
            info["section_err"] = str(e)[:80]
            break
    info["sections_off"] = off
    b = m.get_bounding_box()
    info["min"] = [round(b.min.x), round(b.min.y), round(b.min.z)]
    info["max"] = [round(b.max.x), round(b.max.y), round(b.max.z)]
    return info


def blocks(world, tf, info, comp):
    """True when a capsule swept through the middle of the mesh hits this component from any side."""
    mn, mx = info["min"], info["max"]
    c = [(mn[i] + mx[i]) * 0.5 for i in range(3)]
    if isinstance(comp, unreal.InstancedStaticMeshComponent):
        c[0] = c[1] = 0.0  # props stand on their origin; a tree's bounding-box centre can miss the trunk
    ext = [(mx[i] - mn[i]) * 0.5 + 120.0 for i in range(3)]
    for hz in (60.0, 110.0, None):
        z = c[2] if hz is None else min(max(mn[2] + hz, mn[2]), mx[2])
        for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            a = unreal.Vector(c[0] - d[0] * ext[0], c[1] - d[1] * ext[1], z)
            b = unreal.Vector(c[0] + d[0] * ext[0], c[1] + d[1] * ext[1], z)
            hits = unreal.SystemLibrary.capsule_trace_multi_by_profile(
                world, tf.transform_location(a), tf.transform_location(b), 34.0, 40.0,
                unreal.Name("Pawn"), False, [], unreal.DrawDebugTrace.NONE, True)
            for h in hits or []:
                if h.to_tuple()[10] == comp:
                    return True
    return False


def surface_check(world, comp, mesh):
    """Push a small ball through sampled wall triangles from both sides; count the ones that let it through."""
    tf = comp.get_world_transform()
    slots = [str(s.material_slot_name) for s in mesh.get_editor_property("static_materials")]
    out = {}
    for sec in range(mesh.get_num_sections(0)):
        verts, tris, *_ = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, sec)
        big = []
        for t in range(0, len(tris) - 2, 3):
            a, b, c = verts[tris[t]], verts[tris[t + 1]], verts[tris[t + 2]]
            n = (b - a).cross(c - a)
            ln = n.length()
            if ln < 6000.0 or abs(n.z) / ln > 0.3:  # walls bigger than 0.3 m2
                continue
            big.append(((a + b + c) / 3.0, n / ln))
        step = max(1, len(big) // 400)
        r = dict(tested=0, open_a=0, open_b=0, ex=[])
        for c, n in big[::step]:
            p, q = tf.transform_location(c + n * 45.0), tf.transform_location(c - n * 45.0)
            open_ = []
            for s, e in ((p, q), (q, p)):
                h = unreal.SystemLibrary.sphere_trace_single_by_profile(
                    world, s, e, 10.0, unreal.Name("Pawn"), False, [], unreal.DrawDebugTrace.NONE, True)
                open_.append(h is None)
            r["tested"] += 1
            r["open_a"] += open_[0]
            r["open_b"] += open_[1]
            if any(open_) and len(r["ex"]) < 4:
                m = tf.transform_location(c)
                r["ex"].append([round(m.x), round(m.y), round(m.z), open_])
        if r["tested"]:
            slot = slots[SMES.get_lod_material_slot(mesh, 0, sec)]
            out["%s#%d" % (slot, sec)] = r
    return out


def main():
    LES.load_level("/Game/PWRSite/PWRSite")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    try:
        wp = unreal.WorldPartitionBlueprintLibrary
        guids = [d.guid for d in wp.get_actor_descs()]
        if guids:
            wp.load_actors(guids)
        log("world partition actors", len(guids))
    except Exception as e:
        log("no world partition", str(e)[:80])

    actors = EAS.get_all_level_actors()
    log("actors", len(actors))
    infos, rows, classes = {}, [], {}
    for a in actors:
        cn = a.get_class().get_name()
        classes[cn] = classes.get(cn, 0) + 1
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if not m:
                continue
            k = m.get_name()
            if k not in infos:
                infos[k] = mesh_info(m)
            row = dict(actor=a.get_actor_label(), cls=cn, comp=c.get_class().get_name(), mesh=k,
                       enabled=str(c.get_collision_enabled()), profile=str(c.get_collision_profile_name()),
                       pawn=str(c.get_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN)),
                       visible=bool(get(c, "visible", True)), hidden=bool(get(a, "hidden", False)), n=1)
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                row["n"] = c.get_instance_count()
                step = max(1, row["n"] // 25)
                tfs = [c.get_instance_transform(i, True) for i in range(0, row["n"], step)]
            else:
                tfs = [c.get_world_transform()]
            try:
                res = [blocks(world, t, infos[k], c) for t in tfs]
                row["blocks"] = any(res)
                row["tested"], row["blocked"] = len(res), sum(res)
            except Exception as e:
                row["blocks"] = None
                row["err"] = str(e)[:160]
            rows.append(row)
    surf = {}
    for a in actors:
        if a.get_class().get_name() != "StaticMeshActor" or not a.static_mesh_component.static_mesh:
            continue
        m = a.static_mesh_component.static_mesh
        k = m.get_name()
        if "COMPLEX_AS_SIM" in infos[k].get("trace", "") and not k.startswith(("pwr_terrain", "GRoad", "GRail")):
            try:
                surf[k] = surface_check(world, a.static_mesh_component, m)
            except Exception:
                log("SURFACE", k, traceback.format_exc()[-300:])
    json.dump(dict(meshes=infos, rows=rows, classes=classes, surfaces=surf), open(ROOT + "/tmp/ue_collision_audit.json", "w"))
    log("classes", classes)
    log("components", len(rows), "passable", sum(1 for r in rows if r["blocks"] is False), "errors", sum(1 for r in rows if r["blocks"] is None))
    log("DONE")


try:
    main()
except Exception:
    log("EXC", traceback.format_exc())
LOG.close()
