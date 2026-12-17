"""Sets used_with_skeletal_mesh on all PWRSite master materials (NPC uniforms are MIs of these)."""
import unreal
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
n = 0
for p in eal.list_assets("/Game/PWRSite/Materials", recursive=False, include_folder=False):
    a = eal.load_asset(p)
    if isinstance(a, unreal.Material):
        try:
            a.set_editor_property("used_with_skeletal_mesh", True)
            mel.recompile_material(a)
            eal.save_loaded_asset(a)
            n += 1
        except Exception as e:
            unreal.log("PWRI flag fail %s %s" % (p, e))
unreal.log("PWRI skeletal flag set on %d masters" % n)
