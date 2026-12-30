"""Read-only: do solid objects block the worker routes, cart/patrol loops, traffic lanes or start positions?

Run: powershell -File run_ue.ps1 ue_check_routes.py   (result: tmp/ue_routes.txt)
"""
import unreal, os, traceback

LOG = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tmp", "ue_routes.txt"), "w")


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/PWRSite/PWRSite")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
# Meshes load in the background and have no collision until they are ready; asking for mesh data waits for them
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for _a in actors:
    for _c in _a.get_components_by_class(unreal.StaticMeshComponent):
        if _c.static_mesh:
            SMES.get_simple_collision_count(_c.static_mesh)
movers = [a for a in actors if isinstance(a, (unreal.PWRVehicle, unreal.PWRNPC))]
NONE = unreal.DrawDebugTrace.NONE


def sweep(a, b, r, up):
    u = unreal.Vector(0, 0, up)
    h = unreal.SystemLibrary.sphere_trace_single_by_profile(world, a + u, b + u, r, unreal.Name("Pawn"), False, movers, NONE, True)
    if not h:
        return None
    t = h.to_tuple()
    p = t[5]
    return "%s at %d,%d,%d" % (t[9].get_actor_label() if t[9] else "?", p.x, p.y, p.z)


checked = dict(npc=0, vehicle=0, legs=0, lane=0)
try:
    for a in movers:
        name = a.get_actor_label()
        if isinstance(a, unreal.PWRNPC):
            pts = [s.get_editor_property("location") for s in a.get_editor_property("stops")]
            loop = not a.get_editor_property("ping_pong")
            r, up = 30.0, 100.0
        else:
            pts = list(a.get_editor_property("ai_path"))
            loop, r, up = True, 90.0, 150.0
        at = a.get_actor_location()
        if isinstance(a, unreal.PWRVehicle):
            h = sweep(at + a.get_actor_forward_vector() * -140.0, at + a.get_actor_forward_vector() * 140.0, 70.0, 130.0)
            if h:
                log("START", name, h)
        else:
            h = sweep(at, at + unreal.Vector(0, 0, 1), 34.0, 0.0)
            if h:
                log("START", name, h)
        n = len(pts)
        checked["npc" if isinstance(a, unreal.PWRNPC) else "vehicle"] += n > 1
        for i in range(n if loop and n > 2 else n - 1):
            checked["legs"] += 1
            h = sweep(pts[i], pts[(i + 1) % n], r, up)
            if h:
                log("ROUTE", name, i, h)
    for t in actors:
        if isinstance(t, unreal.PWRTraffic):
            for pi, p in enumerate(t.get_editor_property("paths")):
                pts = list(p.get_editor_property("points"))
                for i in range(len(pts) - 1):
                    checked["lane"] += 1
                    h = sweep(pts[i], pts[i + 1], 95.0, 160.0)
                    if h:
                        log("LANE", pi, i, h)
    # control: a line straight through a known tree and a parked container has to be reported
    for a in actors:
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            if c.static_mesh and c.static_mesh.get_name() in ("tree_broad_a", "container_grey", "lamp_post"):
                p = c.get_instance_transform(0, True).translation
                log("CONTROL", c.static_mesh.get_name(), sweep(p - unreal.Vector(900, 0, 0), p + unreal.Vector(900, 0, 0), 30.0, 100.0))
    log("checked", checked)
    log("DONE")
except Exception:
    log("EXC", traceback.format_exc())
LOG.close()
