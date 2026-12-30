"""Fast targeted UE 5.8 updater for upgraded car & road geometry.
Run with:
  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<this_script> -NullRHI -unattended -nop4 -nosplash
Set PWR_REIMPORT_ALL=1 to also re-import pwr_cars/pwr_support/pwr_geo_groad/gmark/gbridge.
"""
import unreal, os, json, traceback
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pwr_collision

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJ, "out")
DEST = "/Game/PWRSite/Meshes"
MATS = "/Game/PWRSite/Materials"
LEVEL_PATH = "/Game/PWRSite/PWRSite"

os.makedirs(os.path.join(PROJ, "tmp"), exist_ok=True)
LOGF = open(os.path.join(PROJ, "tmp", "ue_update_roads_cars.txt"), "w")


def log(*a):
    s = " ".join(str(x) for x in a)
    LOGF.write(s + "\n")
    LOGF.flush()
    unreal.log_warning("PWR_RC " + s)


eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
smes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mi_cache = {}
missing_mats = set()


def get_mi(slot_name):
    n = str(slot_name)
    if n in mi_cache:
        return mi_cache[n]
    p = "%s/MI_%s.MI_%s" % (MATS, n, n)
    m = unreal.load_asset(p) if eal.does_asset_exist(p) else None
    mi_cache[n] = m
    return m


def configure_mesh(mesh, collision="complex", nanite=False, cpu_access=False):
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
        elif collision == "none":
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
            if smes:
                try:
                    smes.remove_collisions(mesh)
                except Exception:
                    pass
        else:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)

    try:
        ns = mesh.get_editor_property("nanite_settings")
        ns.enabled = bool(nanite)
        if nanite:
            for k, v in (
                ("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES),
                ("fallback_percent_triangles", 1.0),
                ("fallback_relative_error", 0.0),
            ):
                try:
                    ns.set_editor_property(k, v)
                except Exception:
                    pass
        mesh.set_editor_property("nanite_settings", ns)
    except Exception as e:
        log("  nanite err", mesh.get_name(), str(e)[:80])

    try:
        mesh.set_editor_property("allow_cpu_access", bool(cpu_access))
    except Exception:
        pass


def import_fbx(fbx_name, collision="complex", nanite=False, cpu_access=False, auto_gen_col=False, dest_name=None):
    fbx_path = os.path.join(OUT, fbx_name + ".fbx")
    if not os.path.exists(fbx_path):
        log("MISSING FBX:", fbx_path)
        return []
    log("Importing", fbx_name, "dest_name=%s col=%s nanite=%s" % (dest_name, collision, nanite))
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = DEST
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
    d.auto_generate_collision = auto_gen_col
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
        configure_mesh(mesh, collision=collision, nanite=nanite, cpu_access=cpu_access)
        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
    return paths


def V(x, y, z):
    return unreal.Vector(100.0 * x, -100.0 * y, 100.0 * z)


def run():
    reimport_all = os.environ.get("PWR_REIMPORT_ALL", "0") == "1"

    # Clean up stray pwr_markings asset if present and overwrite SiteMarkings in-place with NO collision!
    if eal.does_asset_exist(DEST + "/pwr_markings"):
        eal.delete_asset(DEST + "/pwr_markings")
        log("Deleted stray pwr_markings asset")

    if reimport_all:
        import_fbx("pwr_cars", collision="default", nanite=False, cpu_access=True, auto_gen_col=True)
        import_fbx("pwr_support", collision="complex", nanite=True, cpu_access=False, auto_gen_col=False)
        import_fbx("pwr_geo_groad", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False)
        import_fbx("pwr_geo_gmark", collision="none", nanite=False, cpu_access=False, auto_gen_col=False)
        import_fbx("pwr_geo_gbridge", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False)

    # Always import SiteMarkings in-place with NO collision
    import_fbx("pwr_markings", collision="none", nanite=False, cpu_access=False, auto_gen_col=False, dest_name="SiteMarkings")

    # Strip collisions from all GMark_* meshes and rebuild 4-level LODs on all car/road non-Nanite meshes that need them!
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
            if nm == "SiteMarkings" or nm.startswith("GMark_"):
                sm = eal.load_asset(ap)
                if isinstance(sm, unreal.StaticMesh):
                    smes.remove_collisions(sm)
                    bs = sm.get_editor_property("body_setup")
                    if bs:
                        bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
                    eal.save_loaded_asset(sm, only_if_is_dirty=False)
                    col_stripped += 1
            elif nm.startswith(("car_", "carb_", "cardoor_", "wheel_", "steerwheel_", "van_")):
                sm = eal.load_asset(ap)
                if isinstance(sm, unreal.StaticMesh):
                    if smes.get_lod_count(sm) < 3 and smes.get_number_verts(sm, 0) >= 40:
                        if smes.set_lods(sm, opts) >= 3:
                            eal.save_loaded_asset(sm, only_if_is_dirty=False)
                            lod_built += 1
        log("Mesh post-process -> col_stripped=%d lod_built=%d" % (col_stripped, lod_built))
    else:
        log("WARNING: StaticMeshEditorSubsystem unavailable")

    log("Missing materials:", sorted(missing_mats))

    # Update /Game/PWRSite/PWRSite in-place (preserving World Partition, HLODs, lights & actors)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    log("Loading level:", LEVEL_PATH)
    loaded = les.load_level(LEVEL_PATH)
    log("load_level:", loaded)

    man = json.load(open(os.path.join(OUT, "manifest.json")))
    actors = eas.get_all_level_actors()
    log("Level actors loaded:", len(actors))

    n_mark_nocol = 0
    n_traffic = 0
    n_carts = 0
    wheel_cart = unreal.load_asset(DEST + "/wheel_cart")

    for a in actors:
        if not a:
            continue
        cls_name = a.get_class().get_name()
        lbl = a.get_actor_label()

        if isinstance(a, unreal.StaticMeshActor):
            smc = a.static_mesh_component
            if smc and smc.static_mesh:
                mname = smc.static_mesh.get_name()
                if mname == "SiteMarkings" or mname.startswith("GMark_"):
                    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                    smc.set_collision_profile_name("NoCollision")
                    n_mark_nocol += 1

        if cls_name == "PWRTraffic":
            paths = []
            for p in man.get("traffic", []):
                pa = unreal.PWRTrafficPath()
                pa.set_editor_property("points", [V(q[0], q[1], q[2]) for q in p["pts"]])
                pa.set_editor_property("speed", float(p["v"]))
                pa.set_editor_property("gap", float(p["gap"]))
                paths.append(pa)
            a.set_editor_property("paths", paths)
            n_traffic += 1
            log("Updated PWRTraffic paths:", len(paths))

        if cls_name == "PWRVehicle":
            try:
                k = str(a.get_editor_property("kind"))
                if k == "cart" or a.get_editor_property("is_electric_cart"):
                    a.configure_wheels(83.0, -81.0, 57.0, 24.0, wheel_cart)
                    n_carts += 1
            except Exception as e:
                log("Cart update err:", lbl, str(e)[:80])

    log("Updated actors -> mark_nocol=%d traffic=%d carts=%d" % (n_mark_nocol, n_traffic, n_carts))
    ok = les.save_current_level()
    log("save_current_level:", ok)
    log("ALL DONE")


try:
    run()
except Exception:
    log("EXC:", traceback.format_exc())
finally:
    LOGF.close()
    unreal.SystemLibrary.quit_editor()
