"""Creates /Game/PWRSite/Materials/M_Rain: unlit, translucent streak material for the weather actor."""
import unreal
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
MPATH = "/Game/PWRSite/Materials"
if eal.does_asset_exist(MPATH + "/M_Rain"):
    eal.delete_asset(MPATH + "/M_Rain")
m = at.create_asset("M_Rain", MPATH, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property("used_with_instanced_static_meshes", True)
c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, 0)
c.set_editor_property("constant", unreal.LinearColor(2.2, 2.3, 2.5, 1))
mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
eal.save_loaded_asset(m)
unreal.log("PWRI rain material ok")
