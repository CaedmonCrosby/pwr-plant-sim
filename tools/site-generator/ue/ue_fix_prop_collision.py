"""Make every solid prop, wall and fence mesh block from all sides, in place. Changes mesh assets only; the map is not touched.

Run: powershell -File run_ue.ps1 ue_fix_prop_collision.py   (log: tmp/ue_prop_collision.txt)
"""
import unreal, os, sys, traceback

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pwr_collision

LOG = open(os.path.join(os.path.dirname(HERE), "tmp", "ue_prop_collision.txt"), "w")


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


eal = unreal.EditorAssetLibrary
try:
    n = 0
    for p in sorted(eal.list_assets("/Game/PWRSite/Meshes", recursive=False)):
        name = p.split("/")[-1].split(".")[0]
        if name.startswith(pwr_collision.GROUND_PREFIXES):
            continue
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        bs = mesh.get_editor_property("body_setup")
        soft = 0
        if pwr_collision.is_solid_prop(name):
            soft = pwr_collision.make_solid(mesh)
        elif bs and bs.get_editor_property("collision_trace_flag") == unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
            pwr_collision.use_visible_triangles(mesh)
        else:
            continue
        ok = eal.save_loaded_asset(mesh, only_if_is_dirty=False)
        log(name, "sections", mesh.get_num_sections(0), "leaf sections left passable", soft, "saved", ok)
        n += 1
    log("DONE", n)
except Exception:
    log("EXC", traceback.format_exc())
LOG.close()
