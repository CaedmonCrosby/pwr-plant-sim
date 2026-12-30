"""Fast UE importer for site cleanup meshes (`PlantCommon`, `pwr_mcr`, `Security`, `SiteBuildings`, `pwr_cars`)."""
import unreal, os, traceback
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pwr_collision

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJ, "out")
MPATH = "/Game/PWRSite/Materials"
MESHPATH = "/Game/PWRSite/Meshes"
LOG = []


def P(*a):
    s = " ".join(str(x) for x in a)
    LOG.append(s)
    unreal.log("PWR_CLEAN " + s)


at = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def import_fbx(fbx_name, dest_name=None, complex_collision=True, cpu_access=False):
    fbx_path = os.path.join(OUT, fbx_name)
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = MESHPATH
    if dest_name:
        t.destination_name = dest_name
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
    d.auto_generate_collision = (not complex_collision)
    d.generate_lightmap_u_vs = False
    d.remove_degenerates = True
    d.build_nanite = False
    d.set_editor_property("import_uniform_scale", 1.0)
    t.options = ui

    at.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    P("Imported", fbx_name, "count:", len(paths))

    mi_cache = {}
    missing = set()
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        for idx, sm in enumerate(mesh.static_materials):
            sn = str(sm.material_slot_name)
            if sn not in mi_cache:
                mp = "%s/MI_%s.MI_%s" % (MPATH, sn, sn)
                mi_cache[sn] = unreal.load_asset(mp) if eal.does_asset_exist(mp) else None
            if mi_cache[sn]:
                mesh.set_material(idx, mi_cache[sn])
            else:
                missing.add(sn)
        bs = mesh.get_editor_property("body_setup")
        if bs and complex_collision:
            pwr_collision.use_visible_triangles(mesh)
        try:
            mesh.set_editor_property("allow_cpu_access", cpu_access)
        except Exception:
            pass
        try:
            ns = mesh.get_editor_property("nanite_settings")
            ns.enabled = False
            mesh.set_editor_property("nanite_settings", ns)
        except Exception:
            pass
        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
    P("  saved", fbx_name, "missing slots:", sorted(missing))


def run():
    import_fbx("PlantCommon.fbx", "PlantCommon", complex_collision=True, cpu_access=False)
    import_fbx("pwr_mcr.fbx", "pwr_mcr", complex_collision=True, cpu_access=False)
    import_fbx("Security.fbx", "Security", complex_collision=True, cpu_access=False)
    import_fbx("SiteBuildings.fbx", "SiteBuildings", complex_collision=True, cpu_access=False)
    import_fbx("pwr_cars.fbx", None, complex_collision=False, cpu_access=True)
    P("DONE")
    open(os.path.join(PROJ, "tmp", "ue_clean.txt"), "w").write("\n".join(LOG))


try:
    run()
except Exception:
    P("EXC", traceback.format_exc())
    open(os.path.join(PROJ, "tmp", "ue_clean.txt"), "w").write("\n".join(LOG))
