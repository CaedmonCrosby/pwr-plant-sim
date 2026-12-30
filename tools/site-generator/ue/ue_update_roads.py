"""Fast targeted UE 5.8 in-place re-importer for the terrain-seated road network
(pwr_geo_groad.fbx, pwr_geo_gmark.fbx, pwr_geo_gbridge.fbx).

Run with:
  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<this_script> -NullRHI -unattended -nop4 -nosplash
"""
import unreal, os, traceback
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pwr_collision

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJ, "out")
DEST = "/Game/PWRSite/Meshes"
MATS = "/Game/PWRSite/Materials"

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
smes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mi_cache = {}
missing_mats = set()


def log(*a):
    unreal.log_warning("PWR_ROADS " + " ".join(str(x) for x in a))


def get_mi(slot_name):
    n = str(slot_name)
    if n in mi_cache:
        return mi_cache[n]
    p = "%s/MI_%s.MI_%s" % (MATS, n, n)
    m = unreal.load_asset(p) if eal.does_asset_exist(p) else None
    mi_cache[n] = m
    return m


def configure_mesh(mesh, collision="complex"):
    sms = list(mesh.get_editor_property("static_materials"))
    for sm in sms:
        sn = str(sm.material_slot_name)
        mi = get_mi(sn)
        if mi is None:
            missing_mats.add(sn)
        else:
            sm.material_interface = mi
    mesh.set_editor_property("static_materials", sms)

    bs = mesh.get_editor_property("body_setup")
    if bs:
        if collision == "complex":
            pwr_collision.use_visible_triangles(mesh)
        else:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
            if collision == "none" and smes:
                try:
                    smes.remove_collisions(mesh)
                except Exception:
                    pass

    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.enabled = False
        mesh.set_editor_property("nanite_settings", ns)
    except Exception as e:
        log("  nanite err", mesh.get_name(), str(e)[:80])


def import_fbx(fbx_name, collision="complex"):
    fbx_path = os.path.join(OUT, fbx_name + ".fbx")
    if not os.path.exists(fbx_path):
        log("MISSING FBX:", fbx_path)
        return []
    log("Importing", fbx_name, "col=%s" % collision)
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
    log("  imported count:", len(paths))
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        configure_mesh(mesh, collision=collision)
        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
    return paths


def run():
    # Roads: complex collision so vehicles drive on the seated embankments.
    import_fbx("pwr_geo_groad", collision="complex")
    # Lane markings: visual only, no collision.
    import_fbx("pwr_geo_gmark", collision="none")
    # Bridges: complex collision.
    import_fbx("pwr_geo_gbridge", collision="complex")

    # Rebuild 4-level LODs on the re-imported road/bridge meshes (same reduction ladder used for cars).
    if smes:
        opts = unreal.StaticMeshReductionOptions()
        opts.auto_compute_lod_screen_size = True
        opts.reduction_settings = [
            unreal.StaticMeshReductionSettings(percent_triangles=1.00, screen_size=1.00),
            unreal.StaticMeshReductionSettings(percent_triangles=0.50, screen_size=0.35),
            unreal.StaticMeshReductionSettings(percent_triangles=0.22, screen_size=0.14),
            unreal.StaticMeshReductionSettings(percent_triangles=0.08, screen_size=0.05),
        ]
        lod_built = 0
        col_stripped = 0
        for ap in eal.list_assets(DEST, recursive=False, include_folder=False):
            nm = ap.split("/")[-1].split(".")[0]
            if nm.startswith("GMark_"):
                sm = eal.load_asset(ap)
                if isinstance(sm, unreal.StaticMesh):
                    smes.remove_collisions(sm)
                    bs = sm.get_editor_property("body_setup")
                    if bs:
                        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
                    eal.save_loaded_asset(sm, only_if_is_dirty=False)
                    col_stripped += 1
            elif nm.startswith(("GRoad_", "GBridge_")):
                sm = eal.load_asset(ap)
                if isinstance(sm, unreal.StaticMesh):
                    if smes.get_lod_count(sm) < 3 and smes.get_number_verts(sm, 0) >= 40:
                        if smes.set_lods(sm, opts) >= 3:
                            eal.save_loaded_asset(sm, only_if_is_dirty=False)
                            lod_built += 1
        log("Mesh post-process -> gmark_col_stripped=%d road_lod_built=%d" % (col_stripped, lod_built))
    else:
        log("WARNING: StaticMeshEditorSubsystem unavailable")

    log("Missing materials:", sorted(missing_mats))
    log("DONE re-importing road meshes!")


try:
    run()
except Exception:
    log("ERROR:\n" + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
