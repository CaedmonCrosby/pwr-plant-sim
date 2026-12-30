"""Shared collision setup for PWRSite props, used by every mesh import script.

BlockAll on a component does nothing when its mesh has no collision shape, so every solid prop must go through here.
"""
import unreal

SOLID_PREFIXES = (
    "lamp_post", "jersey", "container_", "cask", "transformer", "breaker", "disconnect", "gantry", "hydrant",
    "camera_pole", "bench", "dumpster", "tree_", "palm_", "rock_", "billboard", "sign_pole", "bollard",
    "GPower_", "pwr_geo_gpower",
)
GROUND_PREFIXES = ("pwr_terrain", "GRoad_", "GRail_")
SOFT_SLOTS = ("leaf_", "grass")


def is_solid_prop(name):
    return name.startswith(SOLID_PREFIXES)


def use_visible_triangles(mesh):
    """Collide against the visible triangles from both sides.

    One-sided triangles let anything through from behind, which made single-sheet walls and chain-link fences passable.
    Ground meshes stay one-sided: nothing should get stuck under them.
    """
    bs = mesh.get_editor_property("body_setup")
    if not bs:
        raise RuntimeError("no body setup on " + mesh.get_name())
    bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    bs.set_editor_property("double_sided_geometry", not mesh.get_name().startswith(GROUND_PREFIXES))


def make_solid(mesh):
    """Solid prop: every section blocks except leaves. Returns the number of sections left passable."""
    use_visible_triangles(mesh)
    smes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    slots = [str(s.material_slot_name) for s in mesh.get_editor_property("static_materials")]
    lod = max(0, int(mesh.get_editor_property("lod_for_collision")))
    soft = 0
    for i in range(mesh.get_num_sections(lod)):
        slot = slots[smes.get_lod_material_slot(mesh, lod, i)]
        solid = not slot.startswith(SOFT_SLOTS)
        smes.enable_section_collision(mesh, solid, lod, i)
        soft += 0 if solid else 1
    return soft
