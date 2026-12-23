"""Set PWRSite_HLODLayer_Instanced to pure INSTANCING (no Merged GPU-baker parent layer) with crisp Nanite-friendly ranges."""
import unreal

EAL = unreal.EditorAssetLibrary
hlod = EAL.load_asset("/Game/PWRSite/PWRSite_HLODLayer_Instanced")
if hlod:
    hlod.set_editor_property("layer_type", unreal.HLODLayerType.INSTANCING)
    hlod.set_editor_property("parent_layer", None)
    hlod.set_editor_property("is_spatially_loaded", True)
    try:
        hlod.set_editor_property("cell_size", 25600)
        hlod.set_editor_property("loading_range", 128000.0)
    except Exception as e:
        unreal.log_warning(f"HLOD_TUNE range note: {e}")
    EAL.save_loaded_asset(hlod, only_if_is_dirty=False)
    unreal.log_warning("HLOD_TUNE saved PWRSite_HLODLayer_Instanced (INSTANCING, parent_layer=None)")
unreal.SystemLibrary.quit_editor()
