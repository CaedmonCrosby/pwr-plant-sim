"""Optimize PWRSite level & all 370 static meshes for major GPU savings without sacrificing realism:
1. World Partition + HLOD readiness (HLOD Layer asset + WorldSettings HLOD + streaming config)
2. Nanite on eligible opaque static architecture/terrain/prop meshes + automatic multi-level Mesh LODs (3-4 LODs) on non-Nanite meshes (vehicles, translucent glass, foliage)
3. Distance Culling & Occlusion (per-actor/HISM draw distances by bounding radius + CullDistanceVolume + HZB occlusion)
4. Dynamic Light & Shadow Budgeting (MaxDrawDistance, MaxDistanceFadeRange, shadow casting budget on non-hero lights)
"""
import unreal

EAL = unreal.EditorAssetLibrary
ELL = unreal.EditorLevelLibrary
ESML = unreal.EditorStaticMeshLibrary

LEVEL_PATH = "/Game/PWRSite/PWRSite"
MESH_DIR = "/Game/PWRSite/Meshes"

# Meshes that MUST stay non-Nanite (translucent glass, deformable car bodies/doors/wheels, animated needles, skeletal/dynamic)
NON_NANITE_PREFIXES = (
    "car_", "carb_", "cardoor_", "wheel_", "steerwheel_", "gauge_needle",
    "van_", "glass", "water", "ocean", "smoke", "prop_", "hat_", "cap_", "gear_", "hair_",
)

def is_nanite_candidate(name, sm):
    low = name.lower()
    for p in NON_NANITE_PREFIXES:
        if low.startswith(p) or p in low:
            return False
    try:
        mats = sm.get_editor_property("static_materials")
        for slot in mats:
            mi = slot.material_interface
            if mi:
                mname = mi.get_name().lower()
                if any(tok in mname for tok in ("glass", "water", "ocean", "smoke", "leaf", "leaves", "foliage", "frond", "grass", "tree", "palm", "shrub", "bush")):
                    return False
                try:
                    if mi.get_blend_mode() == unreal.BlendMode.BLEND_TRANSLUCENT:
                        return False
                except Exception:
                    pass
    except Exception:
        pass
    try:
        if ESML.get_number_triangles(sm, 0) < 120:
            return False
    except Exception:
        pass
    return True

def optimize_meshes():
    assets = EAL.list_assets(MESH_DIR, recursive=True, include_folder=False)
    nanite_enabled = 0
    lod_generated = 0
    skipped = 0
    for ap in assets:
        obj = EAL.load_asset(ap)
        if not isinstance(obj, unreal.StaticMesh):
            continue
        name = obj.get_name()
        changed = False
        if is_nanite_candidate(name, obj):
            try:
                ns = obj.get_editor_property("nanite_settings")
                if not ns.enabled:
                    ns.enabled = True
                    ns.fallback_relative_error = 1.0
                    obj.set_editor_property("nanite_settings", ns)
                    changed = True
                nanite_enabled += 1
            except Exception as e:
                unreal.log_warning(f"PWR_OPT Nanite err on {name}: {e}")
        else:
            try:
                cur_lods = ESML.get_lod_count(obj)
                if cur_lods < 3:
                    opts = unreal.EditorScriptingMeshReductionOptions()
                    opts.auto_compute_lod_screen_size = True
                    l0 = unreal.EditorScriptingMeshReductionSettings(1.0, 1.0)
                    l1 = unreal.EditorScriptingMeshReductionSettings(0.50, 0.35)
                    l2 = unreal.EditorScriptingMeshReductionSettings(0.22, 0.14)
                    l3 = unreal.EditorScriptingMeshReductionSettings(0.08, 0.05)
                    opts.reduction_settings = [l0, l1, l2, l3]
                    ESML.set_lods(obj, opts)
                    changed = True
                lod_generated += 1
            except Exception as e:
                # Fallback: try StaticMeshReductionOptions if EditorScripting variant absent
                try:
                    cur_lods = ESML.get_lod_count(obj)
                    if cur_lods < 3:
                        opts = unreal.StaticMeshReductionOptions()
                        opts.auto_compute_lod_screen_size = True
                        l0 = unreal.StaticMeshReductionSettings(1.0, 1.0)
                        l1 = unreal.StaticMeshReductionSettings(0.50, 0.35)
                        l2 = unreal.StaticMeshReductionSettings(0.22, 0.14)
                        l3 = unreal.StaticMeshReductionSettings(0.08, 0.05)
                        opts.reduction_settings = [l0, l1, l2, l3]
                        ESML.set_lods(obj, opts)
                        changed = True
                    lod_generated += 1
                except Exception as e2:
                    skipped += 1
        if changed:
            try:
                EAL.save_loaded_asset(obj, only_if_is_dirty=False)
            except Exception as e:
                unreal.log_warning(f"PWR_OPT save err on {name}: {e}")
    unreal.log(f"PWR_OPT MESHES DONE: nanite_enabled={nanite_enabled}, lod_meshes={lod_generated}, skipped={skipped}")

def optimize_level():
    ELL.load_level(LEVEL_PATH)
    world = ELL.get_editor_world()
    actors = ELL.get_all_level_actors()

    # 1) Create / assign HLOD Layer asset for World Partition HLODs
    hlod_path = "/Game/PWRSite/HLOD_PWRSite"
    hlod_layer = EAL.load_asset(hlod_path) if EAL.does_asset_exist(hlod_path) else None
    if not hlod_layer:
        try:
            at = unreal.AssetToolsHelpers.get_asset_tools()
            hlod_layer = at.create_asset("HLOD_PWRSite", "/Game/PWRSite", unreal.HLODLayer, unreal.HLODLayerFactory())
            if hlod_layer:
                hlod_layer.set_editor_property("layer_type", unreal.HLODLayerType.INSTANCING)
                hlod_layer.set_editor_property("is_spatially_loaded", True)
                hlod_layer.set_editor_property("cell_size", 25600)
                hlod_layer.set_editor_property("loading_range", 51200.0)
                EAL.save_loaded_asset(hlod_layer, only_if_is_dirty=False)
                unreal.log("PWR_OPT Created HLODLayer asset /Game/PWRSite/HLOD_PWRSite")
        except Exception as e:
            unreal.log_warning(f"PWR_OPT HLODLayer create err: {e}")

    try:
        ws = world.get_world_settings()
        if ws and hlod_layer:
            ws.set_editor_property("default_hlod_layer", hlod_layer)
        if ws:
            ws.set_editor_property("enable_hierarchical_lod_system", True)
            unreal.log("PWR_OPT Enabled Hierarchical LOD System & Default HLOD Layer on WorldSettings")
    except Exception as e:
        unreal.log_warning(f"PWR_OPT WorldSettings HLOD err: {e}")

    # 2) Distance Culling + Occlusion + Light/Shadow Budgeting across all placed level actors
    cull_updated = 0
    hism_updated = 0
    lights_budgeted = 0
    has_cull_vol = False

    for a in actors:
        if isinstance(a, unreal.CullDistanceVolume):
            has_cull_vol = True
            continue
        try:
            origin, extent = a.get_actor_bounds(False)
            rad = extent.length()
        except Exception:
            rad = 500.0

        for comp in a.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
            try:
                sm = comp.get_editor_property("static_mesh")
                mname = sm.get_name().lower() if sm else ""
                if any(k in mname for k in ("grass", "weed", "shrub", "bush", "rock", "bollard", "cone", "barrel", "crate")):
                    comp.set_cull_distances(4500, 14000)
                elif any(k in mname for k in ("car_", "van_", "truck", "lamp", "light", "pole", "sign", "bench", "fence")):
                    comp.set_cull_distances(14000, 34000)
                elif any(k in mname for k in ("tree", "palm", "pine", "oak", "cypress")):
                    comp.set_cull_distances(24000, 68000)
                else:
                    comp.set_cull_distances(18000, 48000)
                hism_updated += 1
            except Exception:
                pass

        if isinstance(a, unreal.StaticMeshActor):
            smc = a.static_mesh_component
            if smc:
                try:
                    if rad < 150.0:
                        smc.set_editor_property("ld_max_draw_distance", 9000.0)
                        cull_updated += 1
                    elif rad < 450.0:
                        smc.set_editor_property("ld_max_draw_distance", 22000.0)
                        cull_updated += 1
                    elif rad < 1400.0:
                        smc.set_editor_property("ld_max_draw_distance", 48000.0)
                        cull_updated += 1
                    smc.set_editor_property("b_allow_cull_distance_volume", True)
                except Exception:
                    pass

        for lcomp in a.get_components_by_class(unreal.LocalLightComponent):
            try:
                att = float(lcomp.get_editor_property("attenuation_radius"))
                max_draw = max(5500.0, min(16000.0, att * 6.5))
                lcomp.set_editor_property("max_draw_distance", max_draw)
                lcomp.set_editor_property("max_distance_fade_range", 2000.0)
                if isinstance(lcomp, unreal.PointLightComponent) and att < 650.0:
                    lcomp.set_cast_shadows(False)
                lights_budgeted += 1
            except Exception:
                pass

    if not has_cull_vol:
        try:
            cv = ELL.spawn_actor_from_class(unreal.CullDistanceVolume, unreal.Vector(0.0, 0.0, 2000.0))
            if cv:
                cv.set_actor_label("PWR_SiteCullDistanceVolume")
                cv.set_actor_scale3d(unreal.Vector(1800.0, 1800.0, 400.0))
                pairs = [
                    unreal.CullDistanceSizePair(size=60.0,   cull_distance=6500.0),
                    unreal.CullDistanceSizePair(size=180.0,  cull_distance=14000.0),
                    unreal.CullDistanceSizePair(size=500.0,  cull_distance=28000.0),
                    unreal.CullDistanceSizePair(size=1400.0, cull_distance=55000.0),
                    unreal.CullDistanceSizePair(size=4000.0, cull_distance=0.0),
                ]
                cv.set_editor_property("cull_distances", pairs)
                unreal.log("PWR_OPT Spawned site-wide PWR_SiteCullDistanceVolume")
        except Exception as e:
            unreal.log_warning(f"PWR_OPT CullDistanceVolume err: {e}")

    ELL.save_current_level()
    unreal.log(f"PWR_OPT LEVEL DONE: cull_updated={cull_updated}, hism_updated={hism_updated}, lights_budgeted={lights_budgeted}")

optimize_meshes()
optimize_level()
