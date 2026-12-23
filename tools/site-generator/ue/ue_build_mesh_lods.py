"""Generate 4-level Mesh LODs on all non-Nanite meshes & verify Nanite across /Game/PWRSite/Meshes.
Run with: UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<this_script> -NullRHI -unattended -nop4 -nosplash
"""
import unreal

EAL = unreal.EditorAssetLibrary
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

MESH_DIR = "/Game/PWRSite/Meshes"

def build_all_lods():
    assets = EAL.list_assets(MESH_DIR, recursive=True, include_folder=False)
    nanite_cnt = 0
    lod_built = 0
    lod_already = 0
    lod_skip = 0

    opts = unreal.StaticMeshReductionOptions()
    opts.auto_compute_lod_screen_size = True
    opts.reduction_settings = [
        unreal.StaticMeshReductionSettings(percent_triangles=1.00, screen_size=1.00),
        unreal.StaticMeshReductionSettings(percent_triangles=0.50, screen_size=0.35),
        unreal.StaticMeshReductionSettings(percent_triangles=0.22, screen_size=0.14),
        unreal.StaticMeshReductionSettings(percent_triangles=0.08, screen_size=0.05),
    ]

    for ap in assets:
        sm = EAL.load_asset(ap)
        if not isinstance(sm, unreal.StaticMesh):
            continue
        ns = sm.get_editor_property("nanite_settings")
        if ns.enabled:
            nanite_cnt += 1
            continue
        cur_lods = sub.get_lod_count(sm)
        if cur_lods >= 3:
            lod_already += 1
            continue
        try:
            # Skip tiny meshes (< 40 verts) where LOD reduction isn't meaningful
            v0 = sub.get_number_verts(sm, 0)
            if v0 < 40:
                lod_skip += 1
                continue
            res = sub.set_lods(sm, opts)
            if res >= 3:
                EAL.save_loaded_asset(sm, only_if_is_dirty=False)
                lod_built += 1
            else:
                lod_skip += 1
        except Exception as e:
            unreal.log_warning(f"LOD_ERR {sm.get_name()}: {e}")
            lod_skip += 1

    unreal.log_warning(
        f"PWR_LOD_DONE nanite={nanite_cnt} lod_built={lod_built} lod_already={lod_already} lod_skip={lod_skip}"
    )

build_all_lods()
unreal.SystemLibrary.quit_editor()
