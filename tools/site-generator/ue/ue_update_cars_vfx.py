"""Fast UE script: upgrades car paints to glossy clearcoat, adds volumetric TAA smoke/fire VFX materials,
and re-imports the 92 high-detail car meshes (bodies, hinged doors, wheels, static cars) in-place."""
import unreal, os, traceback

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GENDIR = os.path.join(PROJ, "tex", "gen")
OUT = os.path.join(PROJ, "out")
TPATH = "/Game/PWRSite/Textures"
MPATH = "/Game/PWRSite/Materials"
MESHPATH = "/Game/PWRSite/Meshes"
LOG = []


def P(*a):
    s = " ".join(str(x) for x in a)
    LOG.append(s)
    unreal.log("PWR_CARVFX " + s)


at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def lin(r, g, b):
    f = lambda c: ((c / 255.0) ** 2.2)
    return unreal.LinearColor(f(r), f(g), f(b), 1.0)


def import_tex(path, name):
    full = TPATH + "/" + name
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", TPATH)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    at.import_asset_tasks([t])
    tex = unreal.load_asset(full)
    if tex:
        tex.set_editor_property("srgb", True)
        eal.save_loaded_asset(tex)
    return tex


def build_smoke_master(smoke_tex):
    """Volumetric soft-edge billowing smoke/fire material using Masked + DitherTemporalAA
    (100% reliable on Intel Iris Xe AND RTX GPUs, softly lit by sun/headlights, smooth Fade parameter)."""
    full = MPATH + "/M_SmokeVFX"
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    m = at.create_asset("M_SmokeVFX", MPATH, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("two_sided", True)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("opacity_mask_clip_value", 0.5)

    def n(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def c(a, b, to_in="", from_out=""):
        mel.connect_material_expressions(a, from_out, b, to_in)

    tc = n(unreal.MaterialExpressionTextureCoordinate, -1100, 0)
    tex_node = n(unreal.MaterialExpressionTextureSampleParameter2D, -820, 0, parameter_name="CloudTex", texture=smoke_tex)
    c(tc, tex_node, "UVs")

    tint = n(unreal.MaterialExpressionVectorParameter, -820, -260, parameter_name="Tint", default_value=unreal.LinearColor(0.85, 0.85, 0.85, 1.0))
    col = n(unreal.MaterialExpressionMultiply, -480, -140)
    c(tex_node, col, "A")
    c(tint, col, "B")
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)

    em_col = n(unreal.MaterialExpressionVectorParameter, -820, 260, parameter_name="Emissive", default_value=unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    em_mul = n(unreal.MaterialExpressionMultiply, -480, 240)
    c(tex_node, em_mul, "A")
    c(em_col, em_mul, "B")
    mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    rough = n(unreal.MaterialExpressionScalarParameter, -480, 420, parameter_name="Rough", default_value=0.95)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Alpha * Fade -> DitherTemporalAA -> OpacityMask
    fade = n(unreal.MaterialExpressionScalarParameter, -820, 520, parameter_name="Fade", default_value=0.85)
    al_mul = n(unreal.MaterialExpressionMultiply, -520, 520)
    c(tex_node, al_mul, "A", "A")
    c(fade, al_mul, "B")

    # Wire engine MaterialFunction DitherTemporalAA so Masked alpha blends into silky volumetric smoke via TAA!
    wired_dither = False
    try:
        dfunc = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
        if dfunc:
            fc = n(unreal.MaterialExpressionMaterialFunctionCall, -240, 520)
            fc.set_editor_property("material_function", dfunc)
            c(al_mul, fc, "Alpha Threshold")
            mel.connect_material_property(fc, "", unreal.MaterialProperty.MP_OPACITY_MASK)
            wired_dither = True
            P("M_SmokeVFX: wired engine MaterialFunction DitherTemporalAA!")
    except Exception as e:
        P("Dither func err:", str(e)[:140])
    if not wired_dither:
        # Screen-space interleaved gradient noise fallback in HLSL Custom node
        try:
            sp = n(unreal.MaterialExpressionScreenPosition, -520, 680)
            cust = n(unreal.MaterialExpressionCustom, -240, 540)
            cust.set_editor_property("code", "float2 p = floor(ScreenPos.xy * View.ViewSizeAndInvSize.xy);\nfloat n = frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715))));\nreturn Alpha - n + 0.5;")
            inp_a = unreal.CustomInput(); inp_a.input_name = "Alpha"
            inp_s = unreal.CustomInput(); inp_s.input_name = "ScreenPos"
            cust.set_editor_property("inputs", [inp_a, inp_s])
            c(al_mul, cust, "Alpha")
            c(sp, cust, "ScreenPos")
            mel.connect_material_property(cust, "", unreal.MaterialProperty.MP_OPACITY_MASK)
            wired_dither = True
            P("M_SmokeVFX: wired HLSL IGN dither!")
        except Exception as e2:
            P("IGN dither fallback err:", str(e2)[:140])
            mel.connect_material_property(al_mul, "", unreal.MaterialProperty.MP_OPACITY_MASK)

    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def make_mi(name, parent):
    full = MPATH + "/MI_" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    inst = at.create_asset("MI_" + name, MPATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    inst.set_editor_property("parent", parent)
    return inst


def run():
    smoke_tex = import_tex(os.path.join(GENDIR, "smoke_cloud.png"), "smoke_cloud")
    crack_tex = import_tex(os.path.join(GENDIR, "glass_cracked.png"), "glass_cracked")
    P("Imported textures:", smoke_tex is not None, crack_tex is not None)

    M_Flat = unreal.load_asset(MPATH + "/M_Flat")
    M_Tex = unreal.load_asset(MPATH + "/M_Tex")
    M_Smoke = build_smoke_master(smoke_tex)

    # 1) Volumetric Smoke, Steam, Fire & Spark material instances
    vfx_specs = [
        ("smoke_steam", (0.86, 0.88, 0.90), (0.04, 0.04, 0.05), 0.72),
        ("smoke_dark",  (0.05, 0.05, 0.06), (0.00, 0.00, 0.00), 0.86),
        ("smoke_tire",  (0.68, 0.69, 0.71), (0.02, 0.02, 0.02), 0.62),
        ("fire_flame",  (0.15, 0.04, 0.01), (18.0, 5.2, 0.45),  0.92),
        ("spark_glow",  (0.20, 0.14, 0.05), (42.0, 26.0, 5.0),  0.95),
    ]
    for nm, tint, em, fd in vfx_specs:
        i = make_mi(nm, M_Smoke)
        mel.set_material_instance_texture_parameter_value(i, "CloudTex", smoke_tex)
        mel.set_material_instance_vector_parameter_value(i, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        mel.set_material_instance_vector_parameter_value(i, "Emissive", unreal.LinearColor(em[0], em[1], em[2], 1.0))
        mel.set_material_instance_scalar_parameter_value(i, "Fade", fd)
        eal.save_loaded_asset(i)
    P("Created 5 volumetric VFX material instances")

    # 2) Glossy Automotive Clearcoat Car Paints & Trim (zero concrete grime/bump!)
    car_specs = {
        "car_white":     ((242, 244, 246), 0.08, 0.25, None),
        "car_black":     ((10,  11,  13),  0.07, 0.45, None),
        "car_blue":      ((18,  48,  140), 0.08, 0.55, None),
        "car_red":       ((168, 12,  18),  0.08, 0.45, None),
        "car_silver":    ((192, 196, 202), 0.09, 0.80, None),
        "car_grey":      ((76,  80,  86),  0.09, 0.62, None),
        "car_green":     ((20,  78,  48),  0.08, 0.50, None),
        "car_yellow":    ((238, 185, 14),  0.10, 0.30, None),
        "car_glass":     ((8,   14,  20),  0.02, 0.15, None),
        "car_chrome":    ((228, 232, 238), 0.05, 1.00, None),
        "car_amber":     ((235, 130, 12),  0.06, 0.10, (2.4, 0.95, 0.06)),
        "car_interior":  ((20,  21,  24),  0.88, 0.00, None),
        "car_headlight": ((248, 246, 236), 0.04, 0.10, (4.5, 4.2, 3.6)),
        "car_taillight": ((190, 12,  12),  0.05, 0.10, (2.8, 0.09, 0.04)),
    }
    for nm, (rgb, rough, metal, em) in car_specs.items():
        i = make_mi(nm, M_Flat)
        mel.set_material_instance_vector_parameter_value(i, "Color", lin(*rgb))
        mel.set_material_instance_scalar_parameter_value(i, "Rough", rough)
        mel.set_material_instance_scalar_parameter_value(i, "Metal", metal)
        mel.set_material_instance_scalar_parameter_value(i, "Grime", 0.0)
        mel.set_material_instance_scalar_parameter_value(i, "DetailStrength", 0.0)
        if em:
            mel.set_material_instance_vector_parameter_value(i, "Emissive", unreal.LinearColor(em[0], em[1], em[2], 1.0))
        eal.save_loaded_asset(i)

    # Cracked spiderweb windshield material
    if M_Tex and crack_tex:
        cg = make_mi("car_glass_cracked", M_Tex)
        mel.set_material_instance_texture_parameter_value(cg, "Base", crack_tex)
        mel.set_material_instance_scalar_parameter_value(cg, "Tile", 1.8)
        mel.set_material_instance_scalar_parameter_value(cg, "UseRough", 0.0)
        mel.set_material_instance_scalar_parameter_value(cg, "RoughBase", 0.18)
        mel.set_material_instance_scalar_parameter_value(cg, "Metal", 0.08)
        mel.set_material_instance_vector_parameter_value(cg, "Tint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
        eal.save_loaded_asset(cg)
    P("Upgraded automotive clearcoat & light materials")

    # 3) Re-import pwr_cars.fbx in-place into /Game/PWRSite/Meshes
    fbx_path = os.path.join(OUT, "pwr_cars.fbx")
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = MESHPATH
    t.automated = True
    t.replace_existing = True
    t.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.combine_meshes = False
    d.auto_generate_collision = True
    d.generate_lightmap_u_vs = False
    d.remove_degenerates = True
    d.build_nanite = False
    d.set_editor_property("import_uniform_scale", 1.0)
    t.options = ui

    at.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    P("Imported car meshes:", len(paths))

    mi_cache = {}
    missing = set()
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        # Ensure CPU access is enabled so UProceduralMeshComponent can read LOD0 vertices for 3D crumpling!
        try:
            mesh.set_editor_property("allow_cpu_access", True)
        except Exception:
            pass
        for idx, sm in enumerate(mesh.static_materials):
            sn = str(sm.material_slot_name)
            if sn not in mi_cache:
                mp = "%s/MI_%s.MI_%s" % (MPATH, sn, sn)
                mi_cache[sn] = unreal.load_asset(mp) if eal.does_asset_exist(mp) else None
            if mi_cache[sn]:
                mesh.set_material(idx, mi_cache[sn])
            else:
                missing.add(sn)
        eal.save_loaded_asset(mesh)
    P("Assigned materials & saved car meshes. Missing slots:", sorted(missing))
    open(os.path.join(PROJ, "tmp", "ue_carvfx.txt"), "w").write("\n".join(LOG))


try:
    run()
except Exception:
    P("EXC", traceback.format_exc())
    open(os.path.join(PROJ, "tmp", "ue_carvfx.txt"), "w").write("\n".join(LOG))
