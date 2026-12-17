import unreal
m = unreal.load_asset("/Game/PWRSite/Materials/M_StarPoint")
mel = unreal.MaterialEditingLibrary
print("DBG shading", m.get_editor_property("shading_model"), "blend", m.get_editor_property("blend_mode"))
for p in (unreal.MaterialProperty.MP_EMISSIVE_COLOR, unreal.MaterialProperty.MP_BASE_COLOR):
    n = mel.get_material_property_input_node(m, p)
    print("DBG node", p, n, mel.get_material_property_input_node_output_name(m, p) if n else None)
print("DBG params", mel.get_scalar_parameter_names(m), mel.get_vector_parameter_names(m))
print("DBG stats", mel.get_statistics(m))
print("DBG def", mel.get_material_default_scalar_parameter_value(m, "Gain"))
a = [x for x in unreal.EditorLevelLibrary.get_all_level_actors() if x.actor_has_tag("Stars")]
print("DBG actors", a)
if a:
    c = a[0].get_component_by_class(unreal.InstancedStaticMeshComponent)
    print("DBG comp", c, c.get_instance_count(), c.get_material(0), c.get_world_location() if hasattr(c, "get_world_location") else None)
