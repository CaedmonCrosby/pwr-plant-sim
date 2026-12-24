"""Unified v0.0.7 UE 5.8 in-place updater (preserves World Partition + HLODs + gameplay actors).

Updates:
1. Mirror fallback materials (MI_car_mirror_rear/left/right) + crisp M_Foliage clip threshold (0.35).
2. Re-imports updated FBXs in-place:
   - pwr_props (solid props with Complex-as-Simple collision; lush 3D trees/palms; soft tufts/shrubs no collision)
   - pwr_cars (sculpted exteriors + optical UV-mapped live mirror slots + auto collision + CPU access)
   - pwr_core (Control Building real elevator hoistway shaft, Lobby/Corridor walls/ceilings, clean entrances, fire cabinets, no stairway blocks)
   - pwr_mcr (zero Z-fighting Control Room consoles/mimics/whiteboard/ceilings)
   - pwr_support (South Plant Exit Road + directional signage + upgraded 230 kV Switchyard pads/blast walls/signs)
   - pwr_markings (SiteMarkings, zero collision)
   - pwr_terrain_* (24 tiles with depressed road corridors + South Exit Road graded cut)
   - pwr_geo_groad, pwr_geo_gbridge, pwr_geo_gmark, pwr_geo_gpower (GPower now Complex-as-Simple solid collision!)
3. Updates /Game/PWRSite/PWRSite in-place:
   - Solid BlockAll collisions on GPower_* & all solid INST_* prop HISMs (poles, transformers, switchyard gear, trees, rocks, bollards, casks)
   - Anti-flicker VSM shadow settings on INST_tree_* & INST_palm_* HISMs
   - Updated PWRTraffic splines from manifest.json
"""
import unreal, os, json, traceback

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJ, "out")
DEST = "/Game/PWRSite/Meshes"
MATS = "/Game/PWRSite/Materials"
LEVEL_PATH = "/Game/PWRSite/PWRSite"

os.makedirs(os.path.join(PROJ, "tmp"), exist_ok=True)
LOGF = open(os.path.join(PROJ, "tmp", "ue_update_v007.txt"), "w")


def log(*a):
    s = " ".join(str(x) for x in a)
    LOGF.write(s + "\n")
    LOGF.flush()
    unreal.log_warning("PWR_V007 " + s)


eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
smes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mi_cache = {}
missing_mats = set()


def lin(r, g, b):
    f = lambda c: ((c / 255.0) ** 2.2)
    return unreal.LinearColor(f(r), f(g), f(b), 1.0)


def get_mi(slot_name):
    n = str(slot_name)
    if n in mi_cache:
        return mi_cache[n]
    p = "%s/MI_%s.MI_%s" % (MATS, n, n)
    m = unreal.load_asset(p) if eal.does_asset_exist(p) else None
    mi_cache[n] = m
    return m


def ensure_materials():
    # 1) Create mirror fallback MIs if missing (overridden live in 1st-person by APWRVehicle SceneCapture2D MIDs!)
    M_Flat = unreal.load_asset(MATS + "/M_Flat")
    if M_Flat:
        for nm in ("car_mirror_rear", "car_mirror_left", "car_mirror_right"):
            full = MATS + "/MI_" + nm
            if eal.does_asset_exist(full):
                inst = unreal.load_asset(full)
            else:
                inst = at.create_asset("MI_" + nm, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
                inst.set_editor_property("parent", M_Flat)
            mel.set_material_instance_vector_parameter_value(inst, "Color", lin(48, 56, 66))
            mel.set_material_instance_scalar_parameter_value(inst, "Rough", 0.05)
            mel.set_material_instance_scalar_parameter_value(inst, "Metal", 0.88)
            mel.set_material_instance_scalar_parameter_value(inst, "Grime", 0.0)
            mel.set_material_instance_scalar_parameter_value(inst, "DetailStrength", 0.0)
            eal.save_loaded_asset(inst, only_if_is_dirty=False)
            mi_cache[nm] = inst
        log("Ensured MI_car_mirror_rear / left / right")

    # 2) Tune M_Foliage opacity clip for crisp stable shadows
    M_Fol = unreal.load_asset(MATS + "/M_Foliage")
    if M_Fol:
        try:
            M_Fol.set_editor_property("opacity_mask_clip_value", 0.35)
            mel.recompile_material(M_Fol)
            eal.save_loaded_asset(M_Fol, only_if_is_dirty=False)
            log("Updated M_Foliage clip=0.35")
        except Exception as e:
            log("M_Foliage err:", str(e)[:100])


def is_solid_prop_name(mname_low):
    return not mname_low.startswith((
        "tuft", "shrub", "grass",
        "car_", "carb_", "cardoor_", "wheel_", "steerwheel_", "gauge_needle", "van_",
        "hardhat_", "hair_", "boots_", "cap_", "vest_", "gear_", "prop_",
    ))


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
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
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


def import_fbx(fbx_name, collision="complex", nanite=False, cpu_access=False, auto_gen_col=False, dest_name=None, per_prop_col=False):
    fbx_path = os.path.join(OUT, fbx_name + ".fbx")
    if not os.path.exists(fbx_path):
        log("MISSING FBX:", fbx_path)
        return []
    log("Importing", fbx_name, "dest=%s col=%s nanite=%s" % (dest_name, collision, nanite))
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
    log("  imported:", len(paths))
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        col = collision
        nan = nanite
        if per_prop_col:
            mlow = mesh.get_name().lower()
            col = "complex" if is_solid_prop_name(mlow) else "default"
            nan = False
        configure_mesh(mesh, collision=col, nanite=nan, cpu_access=cpu_access)
        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
    return paths


def V(x, y, z):
    return unreal.Vector(100.0 * x, -100.0 * y, 100.0 * z)


def run():
    man = json.load(open(os.path.join(OUT, "manifest.json")))
    if os.environ.get("PWR_FAST_ROADS") == "1":
        log("FAST ROADS + TERRAIN MODE")
        import_fbx("pwr_support", collision="complex", nanite=True, cpu_access=False, auto_gen_col=False)
        import_fbx("pwr_markings", collision="none", nanite=False, cpu_access=False, auto_gen_col=False, dest_name="SiteMarkings")
        for f in man["files"]:
            fn = f["file"]
            if fn.startswith("pwr_terrain_"):
                import_fbx(fn, collision="complex", nanite=True, cpu_access=False, auto_gen_col=False, dest_name=fn)
        import_fbx("pwr_geo_groad", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False)
        import_fbx("pwr_geo_gmark", collision="none", nanite=False, cpu_access=False, auto_gen_col=False)
        log("Missing materials:", sorted(missing_mats))
        log("FAST ROADS DONE")
        return

    ensure_materials()

    # 1) Props FIRST (so pwr_cars cleanly overwrites all drivable car meshes with auto_gen_col + cpu_access!)
    import_fbx("pwr_props", collision="default", nanite=False, cpu_access=False, auto_gen_col=False, per_prop_col=True)
    import_fbx("pwr_cars", collision="default", nanite=False, cpu_access=True, auto_gen_col=True)

    # 2) Plant architecture, MCR, site support, and road markings
    import_fbx("pwr_core", collision="complex", nanite=True, cpu_access=False, auto_gen_col=False)
    import_fbx("pwr_mcr", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False, dest_name="pwr_mcr")
    import_fbx("pwr_support", collision="complex", nanite=True, cpu_access=False, auto_gen_col=False)
    import_fbx("pwr_markings", collision="none", nanite=False, cpu_access=False, auto_gen_col=False, dest_name="SiteMarkings")

    # 3) All 24 terrain tiles (depressed road corridors + South Exit cut!)
    for f in man["files"]:
        fn = f["file"]
        if fn.startswith("pwr_terrain_"):
            import_fbx(fn, collision="complex", nanite=True, cpu_access=False, auto_gen_col=False, dest_name=fn)

    # 4) Roads, bridges, road markings, and power poles/towers (GPower now COMPLEX collision!)
    import_fbx("pwr_geo_groad", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False)
    import_fbx("pwr_geo_gbridge", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False)
    import_fbx("pwr_geo_gmark", collision="none", nanite=False, cpu_access=False, auto_gen_col=False)
    import_fbx("pwr_geo_gpower", collision="complex", nanite=False, cpu_access=False, auto_gen_col=False)

    # 5) Rebuild 4-level LODs on non-Nanite cars & roads + ensure markings have zero collision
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
            elif nm.startswith(("car_", "carb_", "cardoor_", "wheel_", "steerwheel_", "van_", "GRoad_", "GBridge_")):
                sm = eal.load_asset(ap)
                if isinstance(sm, unreal.StaticMesh):
                    if smes.get_lod_count(sm) < 3 and smes.get_number_verts(sm, 0) >= 40:
                        if smes.set_lods(sm, opts) >= 3:
                            eal.save_loaded_asset(sm, only_if_is_dirty=False)
                            lod_built += 1
        log("Mesh post-process -> col_stripped=%d lod_built=%d" % (col_stripped, lod_built))

    log("Missing materials:", sorted(missing_mats))

    # 6) Update /Game/PWRSite/PWRSite level in-place (preserving World Partition & HLODs!)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    log("Loading level:", LEVEL_PATH)
    loaded = les.load_level(LEVEL_PATH)
    log("load_level:", loaded)

    # Load ALL World Partition actor descriptors so every tile/HISM/GPower actor is updated!
    try:
        wpbl = unreal.WorldPartitionBlueprintLibrary
        descs = wpbl.get_actor_descs()
        log("WP actor descs:", len(descs))
        guids = [d.guid for d in descs]
        if guids:
            wpbl.load_actors(guids)
    except Exception as e:
        log("WP load_actors note:", str(e)[:120])

    actors = eas.get_all_level_actors()
    log("Loaded level actors:", len(actors))

    n_mark_nocol = 0
    n_power_col = 0
    n_hism_col = 0
    n_tree_vsm = 0
    n_traffic = 0

    for a in actors:
        if not a:
            continue
        cls_name = a.get_class().get_name()
        lbl = a.get_actor_label()
        low_lbl = lbl.lower()

        if isinstance(a, unreal.StaticMeshActor):
            smc = a.static_mesh_component
            if smc and smc.static_mesh:
                mname = smc.static_mesh.get_name()
                if mname == "SiteMarkings" or mname.startswith("GMark_"):
                    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                    smc.set_collision_profile_name("NoCollision")
                    n_mark_nocol += 1
                elif mname.startswith("GPower_"):
                    smc.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
                    smc.set_collision_profile_name("BlockAll")
                    n_power_col += 1

        # Solid prop HISM collisions + Anti-Flicker VSM shadow settings on Trees & Palms!
        for comp in a.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
            sm = comp.get_editor_property("static_mesh")
            mlow = sm.get_name().lower() if sm else low_lbl
            is_soft = mlow.startswith(("tuft", "shrub", "grass"))
            if is_soft:
                comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            else:
                comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
                comp.set_collision_profile_name("BlockAll")
                n_hism_col += 1
            if mlow.startswith(("tree", "palm")):
                for pk, pv in (
                    ("affect_distance_field_lighting", False),
                    ("cast_contact_shadow", False),
                    ("shadow_cache_invalidation_behavior", unreal.ShadowCacheInvalidationBehavior.RIGID),
                ):
                    try:
                        comp.set_editor_property(pk, pv)
                    except Exception:
                        pass
                n_tree_vsm += 1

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

    log("Actor updates -> mark_nocol=%d power_col=%d hism_col=%d tree_vsm=%d traffic=%d" % (
        n_mark_nocol, n_power_col, n_hism_col, n_tree_vsm, n_traffic))

    ok_save = les.save_current_level()
    ok_dirty = unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
    log("save_current_level=%s save_dirty=%s" % (ok_save, ok_dirty))
    log("ALL DONE v0.0.7")


try:
    run()
except Exception:
    log("EXC:\n" + traceback.format_exc())
finally:
    LOGF.close()
    unreal.SystemLibrary.quit_editor()
