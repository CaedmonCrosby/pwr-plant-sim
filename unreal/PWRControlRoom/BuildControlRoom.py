"""Build an empty main control room. Architecture only: no switches, meters, or screens."""
import math
import traceback

import unreal

LOG_PATH = r"C:\Users\caedc\Projects\PWRControlRoom\build_log.txt"
CUBE = None
MATERIALS = {}


def log(msg):
    unreal.log("PWRRoom: " + msg)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(msg + "\n")


def make_material(name, color, roughness, metallic=0.0, emissive=None):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    folder = "/Game/ControlRoom/Materials"
    if not unreal.EditorAssetLibrary.does_directory_exist(folder):
        unreal.EditorAssetLibrary.make_directory(folder)
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    material = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    base = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionConstant3Vector, -380, -80
    )
    base.set_editor_property("constant", unreal.LinearColor(color[0], color[1], color[2], 1.0))
    unreal.MaterialEditingLibrary.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionConstant, -380, 80
    )
    rough.set_editor_property("r", float(roughness))
    unreal.MaterialEditingLibrary.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionConstant, -380, 180
    )
    metal.set_editor_property("r", float(metallic))
    unreal.MaterialEditingLibrary.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    if emissive is not None:
        emit = unreal.MaterialEditingLibrary.create_material_expression(
            material, unreal.MaterialExpressionConstant3Vector, -380, 280
        )
        emit.set_editor_property("constant", unreal.LinearColor(emissive[0], emissive[1], emissive[2], 1.0))
        unreal.MaterialEditingLibrary.connect_material_property(emit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(material)
    MATERIALS[name] = material
    return material


def spawn_box(label, center, size, yaw, material):
    """size is local (X depth, Y width, Z height) in centimeters. Cube mesh is 100 cm."""
    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(center[0], center[1], center[2])
    )
    actor.set_actor_label(label)
    actor.set_actor_rotation(unreal.Rotator(0.0, yaw, 0.0), False)
    actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    mesh = actor.static_mesh_component
    mesh.set_static_mesh(CUBE)
    mesh.set_material(0, material)
    mesh.set_mobility(unreal.ComponentMobility.STATIC)
    return actor


def yaw_toward(dx, dy):
    return math.degrees(math.atan2(dy, dx))


def world_from_local(origin, yaw, local):
    a = math.radians(yaw)
    c = math.cos(a)
    s = math.sin(a)
    return (
        origin[0] + local[0] * c - local[1] * s,
        origin[1] + local[0] * s + local[1] * c,
        origin[2] + local[2],
    )


def build_shell():
    wall = MATERIALS["wall"]
    trim = MATERIALS["trim"]
    floor = MATERIALS["floor"]
    floor_edge = MATERIALS["floor_edge"]
    ceiling = MATERIALS["ceiling"]
    seam = MATERIALS["seam"]
    door_mat = MATERIALS["door"]

    half_x = 800.0
    half_y = 700.0
    height = 360.0
    thick = 20.0

    spawn_box("Floor", (0, 0, -8), (half_x * 2 + thick * 2, half_y * 2 + thick * 2, 16), 0, floor)
    spawn_box("FloorBorder", (0, 0, 0.4), (half_x * 2 - 40, 18, 1.2), 0, floor_edge)
    spawn_box("FloorBorder_N", (0, half_y - 30, 0.4), (half_x * 2 - 40, 18, 1.2), 0, floor_edge)
    spawn_box("FloorBorder_S", (0, -half_y + 30, 0.4), (half_x * 2 - 40, 18, 1.2), 0, floor_edge)
    spawn_box("FloorBorder_W", (-half_x + 30, 0, 0.4), (18, half_y * 2 - 80, 1.2), 0, floor_edge)
    spawn_box("FloorBorder_E", (half_x - 30, 0, 0.4), (18, half_y * 2 - 80, 1.2), 0, floor_edge)

    # Ceiling slab and a 120 cm acoustic grid.
    spawn_box("Ceiling", (0, 0, height + 6), (half_x * 2 + thick * 2, half_y * 2 + thick * 2, 12), 0, ceiling)
    x = -half_x + 120
    while x < half_x:
        spawn_box("CeilSeamX", (x, 0, height - 1.2), (1.6, half_y * 2 - 20, 2.4), 0, seam)
        x += 120
    y = -half_y + 120
    while y < half_y:
        spawn_box("CeilSeamY", (0, y, height - 1.2), (half_x * 2 - 20, 1.6, 2.4), 0, seam)
        y += 120

    spawn_box("WallWest", (-half_x - thick * 0.5, 0, height * 0.5), (thick, half_y * 2 + thick * 2, height), 0, wall)
    spawn_box("WallEast", (half_x + thick * 0.5, 0, height * 0.5), (thick, half_y * 2 + thick * 2, height), 0, wall)
    spawn_box("WallSouth", (0, -half_y - thick * 0.5, height * 0.5), (half_x * 2 + thick * 2, thick, height), 0, wall)

    door_w = 180.0
    door_h = 210.0
    front_y = half_y + thick * 0.5
    left_span = (half_x - door_w * 0.5)
    spawn_box("WallNorthL", (-half_x * 0.5 - door_w * 0.25, front_y, height * 0.5), (left_span, thick, height), 0, wall)
    spawn_box("WallNorthR", (half_x * 0.5 + door_w * 0.25, front_y, height * 0.5), (left_span, thick, height), 0, wall)
    lintel_h = height - door_h
    spawn_box("Lintel", (0, front_y, door_h + lintel_h * 0.5), (door_w + 16, thick, lintel_h), 0, wall)
    spawn_box("JambL", (-door_w * 0.5, front_y, door_h * 0.5), (8, thick + 4, door_h), 0, trim)
    spawn_box("JambR", (door_w * 0.5, front_y, door_h * 0.5), (8, thick + 4, door_h), 0, trim)
    spawn_box("DoorHead", (0, front_y, door_h), (door_w, thick + 4, 8), 0, trim)
    # Closed pair of steel doors, set just inside the frame.
    leaf_w = door_w * 0.5 - 6
    spawn_box("DoorL", (-leaf_w * 0.5 - 1, half_y - 2, door_h * 0.5), (leaf_w, 4.5, door_h - 8), 0, door_mat)
    spawn_box("DoorR", (leaf_w * 0.5 + 1, half_y - 2, door_h * 0.5), (leaf_w, 4.5, door_h - 8), 0, door_mat)
    spawn_box("Threshold", (0, half_y - 8, 1.0), (door_w - 10, 16, 2), 0, trim)

    # Base and a vertical panel rhythm on the long walls.
    for name, center, size in (
        ("BaseW", (-half_x + 2, 0, 7), (4, half_y * 2 - 10, 14)),
        ("BaseE", (half_x - 2, 0, 7), (4, half_y * 2 - 10, 14)),
        ("BaseS", (0, -half_y + 2, 7), (half_x * 2 - 10, 4, 14)),
        ("BaseN1", (-half_x * 0.5 - door_w * 0.4, half_y - 2, 7), (left_span - 20, 4, 14)),
        ("BaseN2", (half_x * 0.5 + door_w * 0.4, half_y - 2, 7), (left_span - 20, 4, 14)),
    ):
        spawn_box(name, center, size, 0, trim)
    x = -half_x + 240
    while x < half_x:
        spawn_box("WallJointS", (x, -half_y + 1.2, height * 0.55), (1.5, 2.5, height * 0.7), 0, seam)
        if abs(x) > door_w:
            spawn_box("WallJointN", (x, half_y - 1.2, height * 0.55), (1.5, 2.5, height * 0.7), 0, seam)
        x += 240


def build_horseshoe():
    shell = MATERIALS["console"]
    face = MATERIALS["panel"]
    bench = MATERIALS["bench"]
    metal = MATERIALS["metal"]
    origin_y = 0.0
    radius = 520.0
    t0 = -1.95
    t1 = 1.95
    segments = 32
    span = t1 - t0
    chord = 2.0 * radius * math.sin((span / segments) * 0.5) * 1.06

    for i in range(segments):
        t = t0 + span * ((i + 0.5) / segments)
        px = radius * math.sin(t)
        py = origin_y - radius * math.cos(t)
        inward_x = -math.sin(t)
        inward_y = math.cos(t)
        yaw = yaw_toward(inward_x, inward_y)
        origin = (px, py, 0.0)

        def put(label, local, size, material, _origin=origin, _yaw=yaw):
            spawn_box(label, world_from_local(_origin, _yaw, local), size, _yaw, material)

        # local +X faces the operator. Body sits behind the face.
        put("Body_%02d" % i, (-28, 0, 150), (52, chord, 188), shell)
        put("Face_%02d" % i, (0.5, 0, 158), (3.0, chord * 0.96, 112), face)
        put("Seam_%02d" % i, (2.2, 0, 158), (1.2, chord * 0.96, 1.4), metal)
        put("Bench_%02d" % i, (36, 0, 96), (78, chord * 1.02, 6), bench)
        put("Knee_%02d" % i, (8, 0, 48), (36, chord * 0.98, 90), shell)
        put("Kick_%02d" % i, (-6, 0, 6), (28, chord * 0.94, 12), metal)
        put("Cap_%02d" % i, (-8, 0, 226), (28, chord * 1.01, 10), metal)
        put("Back_%02d" % i, (-58, 0, 130), (16, chord * 0.98, 200), shell)

    for end_t in (t0, t1):
        px = radius * math.sin(end_t)
        py = origin_y - radius * math.cos(end_t)
        yaw = yaw_toward(-math.sin(end_t), math.cos(end_t))
        spawn_box(
            "EndCap",
            world_from_local((px, py, 0.0), yaw, (-20, 0, 120)),
            (70, 18, 230),
            yaw,
            shell,
        )


def build_lights():
    fixture = MATERIALS["fixture"]
    glow = MATERIALS["glow"]
    half_x = 640.0
    half_y = 520.0
    z = 352.0
    xs = (-480, -160, 160, 480)
    ys = (-420, -140, 140, 420)
    for x in xs:
        for y in ys:
            if abs(x) > half_x or abs(y) > half_y:
                continue
            spawn_box("Fixture", (x, y, z), (130, 28, 6), 0, fixture)
            spawn_box("Diffuser", (x, y, z - 4), (112, 16, 1.5), 0, glow)
            light = unreal.EditorLevelLibrary.spawn_actor_from_class(
                unreal.RectLight, unreal.Vector(x, y, z - 12)
            )
            light.set_actor_label("CeilingLight")
            light.set_actor_rotation(unreal.Rotator(-90, 0, 0), False)
            comp = light.get_component_by_class(unreal.RectLightComponent)
            comp.set_editor_property("intensity", 5000.0)
            comp.set_editor_property("intensity_units", unreal.LightUnits.LUMENS)
            comp.set_editor_property("source_width", 110.0)
            comp.set_editor_property("source_height", 16.0)
            comp.set_editor_property("attenuation_radius", 700.0)
            comp.set_editor_property("use_temperature", True)
            comp.set_editor_property("temperature", 4000.0)
            comp.set_editor_property("cast_shadows", False)

    sky = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 300))
    sky.set_actor_label("RoomSky")
    sky_comp = sky.get_component_by_class(unreal.SkyLightComponent)
    sky_comp.set_editor_property("intensity", 0.45)
    sky_comp.set_editor_property("real_time_capture", True)

    volume = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.PostProcessVolume, unreal.Vector(0, 0, 160)
    )
    volume.set_actor_label("RoomExposure")
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    settings.set_editor_property("override_auto_exposure_method", True)
    settings.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL)
    settings.set_editor_property("override_auto_exposure_bias", True)
    settings.set_editor_property("auto_exposure_bias", 0.6)
    volume.set_editor_property("settings", settings)

    start = unreal.EditorLevelLibrary.spawn_actor_from_class(
        unreal.PlayerStart, unreal.Vector(0, 480, 20)
    )
    start.set_actor_label("OperatorStart")
    start.set_actor_rotation(unreal.Rotator(0, -90, 0), False)


def main():
    global CUBE
    open(LOG_PATH, "w", encoding="utf-8").write("start\n")
    unreal.EditorAssetLibrary.make_directory("/Game/ControlRoom")
    unreal.EditorLevelLibrary.new_level("/Game/ControlRoom/ControlRoom")
    CUBE = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    if CUBE is None:
        raise RuntimeError("Basic cube mesh was not found")
    make_material("wall", (0.55, 0.54, 0.51), 0.86)
    make_material("trim", (0.22, 0.22, 0.21), 0.55, 0.15)
    make_material("floor", (0.16, 0.16, 0.155), 0.94)
    make_material("floor_edge", (0.09, 0.09, 0.09), 0.9)
    make_material("ceiling", (0.78, 0.78, 0.75), 0.88)
    make_material("seam", (0.28, 0.28, 0.27), 0.7)
    make_material("door", (0.34, 0.36, 0.34), 0.48, 0.2)
    make_material("console", (0.14, 0.145, 0.15), 0.42, 0.08)
    make_material("panel", (0.62, 0.61, 0.57), 0.58, 0.02)
    make_material("bench", (0.20, 0.20, 0.205), 0.38, 0.12)
    make_material("metal", (0.10, 0.10, 0.105), 0.32, 0.45)
    make_material("fixture", (0.18, 0.18, 0.18), 0.4, 0.3)
    make_material("glow", (0.95, 0.93, 0.86), 0.25, 0.0, (2.2, 2.05, 1.7))
    build_shell()
    build_horseshoe()
    build_lights()
    unreal.EditorLevelLibrary.set_level_viewport_camera_info(
        unreal.Vector(0, 520, 165), unreal.Rotator(-6, -90, 0)
    )
    unreal.EditorLevelLibrary.save_current_level()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("CONTROL ROOM BUILT")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        log(traceback.format_exc())
        raise
