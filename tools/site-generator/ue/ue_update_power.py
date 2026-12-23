"""Fast targeted UE 5.8 in-place re-importer for upgraded high-voltage power poles & towers (pwr_geo_gpower.fbx).
Run with:
  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<this_script> -NullRHI -unattended -nop4 -nosplash
"""
import unreal, os, traceback

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJ, "out")
DEST = "/Game/PWRSite/Meshes"
MATS = "/Game/PWRSite/Materials"

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
smes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mi_cache = {}


def log(*a):
    unreal.log_warning("PWR_POWER " + " ".join(str(x) for x in a))


def get_mi(slot_name):
    n = str(slot_name)
    if n in mi_cache:
        return mi_cache[n]
    p = "%s/MI_%s.MI_%s" % (MATS, n, n)
    m = unreal.load_asset(p) if eal.does_asset_exist(p) else None
    mi_cache[n] = m
    return m


def run():
    fbx_path = os.path.join(OUT, "pwr_geo_gpower.fbx")
    if not os.path.exists(fbx_path):
        log("MISSING FBX:", fbx_path)
        return

    log("Re-importing", fbx_path)
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = DEST
    t.automated = True
    t.replace_existing = True
    t.save = False

    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH

    d = ui.static_mesh_import_data
    d.combine_meshes = False
    d.auto_generate_collision = False
    d.generate_lightmap_u_vs = False
    d.remove_degenerates = True
    d.build_nanite = False
    d.set_editor_property("import_uniform_scale", 1.0)
    t.options = ui

    at.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    log("Imported GPower meshes:", len(paths))

    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        sms = list(mesh.get_editor_property("static_materials"))
        for sm in sms:
            mi = get_mi(sm.material_slot_name)
            if mi is not None:
                sm.material_interface = mi
        mesh.set_editor_property("static_materials", sms)

        bs = mesh.get_editor_property("body_setup")
        if bs:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
            if smes:
                try:
                    smes.remove_collisions(mesh)
                except Exception:
                    pass

        try:
            ns = mesh.get_editor_property("nanite_settings")
            ns.enabled = False
            mesh.set_editor_property("nanite_settings", ns)
        except Exception:
            pass

        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
        log("  saved", mesh.get_name(), "tris/slots:", len(sms))

    log("DONE re-importing GPower meshes!")


try:
    run()
except Exception:
    log("ERROR:\n" + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
