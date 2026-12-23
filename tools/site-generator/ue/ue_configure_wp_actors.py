"""Load all World Partition ActorDescs in PWRSite, keep global/dynamic gameplay & sky/ocean actors always-loaded
(is_spatially_loaded=False), keep static site/terrain/prop/HISM/light actors spatially loaded with HLODs, and save.
"""
import unreal

EAL = unreal.EditorAssetLibrary
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

les.load_level("/Game/PWRSite/PWRSite")
world = ues.get_editor_world()
ws = world.get_world_settings()

# Assign default HLOD layer via WorldSettings / WorldPartition
hlod_inst = EAL.load_asset("/Game/PWRSite/PWRSite_HLODLayer_Instanced") or EAL.load_asset("/Game/PWRSite/HLOD_PWRSite")
try:
    wp = ws.get_editor_property("world_partition")
    unreal.log_warning(f"WP_CFG ws.world_partition={wp}")
    if wp and hlod_inst:
        wp.set_editor_property("default_hlod_layer", hlod_inst)
        unreal.log_warning("WP_CFG assigned default_hlod_layer on WorldPartition!")
except Exception as e:
    unreal.log_warning(f"WP_CFG wp prop err: {e}")

# Load all World Partition actor descs via WorldPartitionBlueprintLibrary
wpbl = unreal.WorldPartitionBlueprintLibrary
descs = wpbl.get_actor_descs()
unreal.log_warning(f"WP_CFG total_actor_descs={len(descs)}")
guids = [d.guid for d in descs]
if guids:
    wpbl.load_actors(guids)

ALWAYS_LOADED_CLASSES = (
    "PWRWeather", "PWRTraffic", "PWRNPC", "PWRVehicle", "PWRSecurityPortal",
    "PlayerStart", "DirectionalLight", "SkyLight", "SkyAtmosphere",
    "ExponentialHeightFog", "VolumetricCloud", "PostProcessVolume",
    "CullDistanceVolume", "LightmassImportanceVolume",
)

actors = eas.get_all_level_actors()
always_cnt = 0
spatial_cnt = 0
hlod_set_cnt = 0
for a in actors:
    cname = a.get_class().get_name()
    lbl = a.get_actor_label()
    low_lbl = lbl.lower()
    is_global = (
        any(k in cname for k in ALWAYS_LOADED_CLASSES)
        or any(k in low_lbl for k in ("stardome", "stars", "pwr_water", "ocean", "sky", "sun", "moon"))
    )
    try:
        if is_global:
            a.set_editor_property("is_spatially_loaded", False)
            always_cnt += 1
        else:
            a.set_editor_property("is_spatially_loaded", True)
            if hlod_inst:
                try:
                    a.set_editor_property("hlod_layer", hlod_inst)
                    hlod_set_cnt += 1
                except Exception:
                    pass
            spatial_cnt += 1
    except Exception as e:
        if always_cnt == 0 and spatial_cnt == 0:
            unreal.log_warning(f"WP_CFG actor err on {cname}: {e}")

les.save_current_level()
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
unreal.log_warning(
    f"WP_CFG DONE loaded={len(actors)} always_loaded={always_cnt} spatially_loaded={spatial_cnt} hlod_assigned={hlod_set_cnt}"
)
unreal.SystemLibrary.quit_editor()
