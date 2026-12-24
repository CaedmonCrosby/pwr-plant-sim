import unreal, os, json, traceback

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(PROJ + "/tmp", exist_ok=True); os.makedirs(PROJ + "/out", exist_ok=True); os.makedirs(PROJ + "/shots", exist_ok=True)
OUT = PROJ + r"\out"
LOG = open(PROJ + r"\tmp\ue_mesh.txt", "w")
def log(*a):
    s = " ".join(str(x) for x in a)
    LOG.write(s + "\n"); LOG.flush()
    unreal.log("PWR " + s)

DEST = "/Game/PWRSite/Meshes"
MATS = "/Game/PWRSite/Materials"
man = json.load(open(OUT + r"\manifest.json"))
eal = unreal.EditorAssetLibrary

def make_task(path):
    t = unreal.AssetImportTask()
    t.filename = path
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
    return t

mi_cache = {}
def get_mi(slot):
    n = str(slot)
    if n in mi_cache:
        return mi_cache[n]
    p = "%s/MI_%s.MI_%s" % (MATS, n, n)
    m = unreal.load_asset(p) if eal.does_asset_exist(p) else None
    mi_cache[n] = m
    return m

missing = set()
try:
    for f in man["files"]:
        fn = f["file"]
        if os.environ.get("PWR_ONLY") and fn not in os.environ["PWR_ONLY"].split(","):
            continue
        log("importing", fn)
        t = make_task(OUT + "\\" + fn + ".fbx")
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        paths = list(t.imported_object_paths)
        log("  imported", len(paths))
        for p in paths:
            mesh = unreal.load_asset(p)
            if not isinstance(mesh, unreal.StaticMesh):
                log("  skip", p, type(mesh)); continue
            sm = list(mesh.get_editor_property("static_materials"))
            slots = [str(s.material_slot_name) for s in sm]
            for i, s in enumerate(slots):
                mi = get_mi(s)
                if mi is None:
                    missing.add(s)
                else:
                    sm[i].material_interface = mi
            # Assign ALL material slots in ONE shot (1 distance-field build instead of 40x synchronous rebuilds!)
            mesh.set_editor_property("static_materials", sm)
            # collision: complex-as-simple on world geometry AND solid site props (power poles, transformers, switchyard gear, trees, rocks, bollards!)
            bs = mesh.get_editor_property("body_setup")
            mname = mesh.get_name().lower()
            is_solid_prop = (fn == "pwr_props" and not mname.startswith(("tuft", "shrub", "grass", "car_", "carb_", "cardoor_", "wheel_", "steerwheel_", "gauge_needle", "hardhat_", "hair_", "boots_", "cap_", "vest_", "gear_", "prop_")))
            if (f["collision"] == "complex" or is_solid_prop) and bs:
                bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            elif bs:
                bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
            # nanite
            if f["nanite"] and os.environ.get("PWR_NANITE") == "1":
                try:
                    ns = mesh.get_editor_property("nanite_settings")
                    ns.enabled = True
                    # GPUs without Nanite support (integrated / older) render the fallback mesh: keep it full-detail
                    for k, v in (("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES),
                                 ("fallback_percent_triangles", 1.0), ("fallback_relative_error", 0.0)):
                        try:
                            ns.set_editor_property(k, v)
                        except Exception as e2:
                            log("  nanite prop", k, str(e2)[:60])
                    mesh.set_editor_property("nanite_settings", ns)
                except Exception as e:
                    log("  nanite fail", e)
            else:
                try:
                    ns = mesh.get_editor_property("nanite_settings")
                    ns.enabled = False
                    mesh.set_editor_property("nanite_settings", ns)
                except Exception as e:
                    log("  nanite off fail", e)
            try:
                mesh.set_editor_property("max_lumen_mesh_cards", 32)
            except Exception as e:
                pass
            mesh.set_editor_property("allow_cpu_access", False)
            eal.save_loaded_asset(mesh, only_if_is_dirty=False)
            log("  ", p, "slots", len(slots))
    log("missing MI for slots:", sorted(missing))
    log("DONE")
except Exception:
    log("EXC", traceback.format_exc())
LOG.close()
