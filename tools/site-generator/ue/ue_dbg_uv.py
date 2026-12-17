import unreal, os
PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = []
ss = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for nm in ("pwr_terrain_2_3", "pwr_terrain_1_2"):
    for base in ("/Game/PWRSite/Meshes/", "/Game/PWRSite/"):
        m = unreal.load_asset(base + nm)
        if m:
            out.append("%s%s uv channels %s mats %s" % (base, nm, ss.get_num_uv_channels(m, 0), [str(x.material_interface.get_path_name()) if x.material_interface else None for x in m.static_materials]))
            break
    else:
        out.append("missing " + nm)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
names = [str(a.asset_name) for a in reg.get_assets_by_path("/Game/PWRSite/Meshes", recursive=False)][:5]
out.append(str(names))
open(PROJ + "/tmp/ue_dbg_uv.txt", "w").write("\n".join(out))
