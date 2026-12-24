"""Fast UE script:
1) Builds volumetric TAA smoke/fire VFX materials + glossy clearcoat automotive paints.
2) Imports all 8 bespoke 2K seamless automotive interior PBR texture sets + 5 ultra-crisp 2K backlit display textures.
3) Builds dedicated M_CarDisplay backlit automotive screen shader + all photorealistic interior PBR Material Instances.
4) Re-imports all 104 car meshes (bodies, hinged doors, steering wheels, live 3D gauge_needle, wheels, carts) in-place."""
import unreal, os, traceback

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GENDIR = os.path.join(PROJ, "tex", "gen")
CARPBR = os.path.join(PROJ, "tex", "car_pbr")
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


def import_tex(path, name, srgb=True, normal=False, mask=False, no_mip_stream=False):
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
    if not tex:
        P("TEX IMPORT FAILED:", name, path)
        return None
    if normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif mask:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", srgb)
    if no_mip_stream:
        # Keep 2K instrument cluster / GPS text razor-sharp at all times (never stream to blurry mip!)
        try:
            tex.set_editor_property("never_stream", True)
            tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN2)
        except Exception:
            pass
    eal.save_loaded_asset(tex)
    return tex


def build_smoke_master(smoke_tex):
    """Volumetric soft-edge billowing smoke/fire material using Masked + DitherTemporalAA."""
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

    fade = n(unreal.MaterialExpressionScalarParameter, -820, 520, parameter_name="Fade", default_value=0.85)
    al_mul = n(unreal.MaterialExpressionMultiply, -520, 520)
    c(tex_node, al_mul, "A", "A")
    c(fade, al_mul, "B")

    wired_dither = False
    try:
        dfunc = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
        if dfunc:
            fc = n(unreal.MaterialExpressionMaterialFunctionCall, -240, 520)
            fc.set_editor_property("material_function", dfunc)
            c(al_mul, fc, "Alpha Threshold")
            mel.connect_material_property(fc, "", unreal.MaterialProperty.MP_OPACITY_MASK)
            wired_dither = True
    except Exception as e:
        P("Dither func err:", str(e)[:140])
    if not wired_dither:
        mel.connect_material_property(al_mul, "", unreal.MaterialProperty.MP_OPACITY_MASK)

    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_car_display_master(default_tex):
    """Photorealistic backlit automotive OLED/LCD display master material:
    - Crisp 0..1 planar UV texture (zero tiling, zero grime!)
    - Dark anti-glare optical glass BaseColor + dynamic BacklightBoost Emissive (driven live in C++ for day vs night!)
    - Low roughness (0.08) so cockpit glass catches subtle realistic skylight specular sheen!"""
    full = MPATH + "/M_CarDisplay"
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    m = at.create_asset("M_CarDisplay", MPATH, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)

    def n(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def c(a, b, to_in="", from_out=""):
        mel.connect_material_expressions(a, from_out, b, to_in)

    tc = n(unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    tex_node = n(unreal.MaterialExpressionTextureSampleParameter2D, -720, 0, parameter_name="ScreenTex", texture=default_tex)
    c(tc, tex_node, "UVs")

    # Anti-glare dark glass BaseColor = ScreenTex * 0.22
    base_mul = n(unreal.MaterialExpressionMultiply, -400, -140)
    base_mul.set_editor_property("const_b", 0.22)
    c(tex_node, base_mul, "A")
    mel.connect_material_property(base_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # Dynamic Backlit Emissive = ScreenTex * BacklightBoost
    boost = n(unreal.MaterialExpressionScalarParameter, -720, 240, parameter_name="BacklightBoost", default_value=1.85)
    em_mul = n(unreal.MaterialExpressionMultiply, -400, 180)
    c(tex_node, em_mul, "A")
    c(boost, em_mul, "B")
    mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    # Subtle optical anti-glare glass specular sheen
    rough = n(unreal.MaterialExpressionScalarParameter, -400, 360, parameter_name="Rough", default_value=0.09)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = n(unreal.MaterialExpressionScalarParameter, -400, 460, parameter_name="Metal", default_value=0.02)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    spec = n(unreal.MaterialExpressionScalarParameter, -400, 560, parameter_name="Specular", default_value=0.65)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    P("Built M_CarDisplay master material!")
    return m


def build_car_glass_master():
    """Photorealistic Fresnel automotive windshield & window glass:
    - Crystal-clear see-through straight-on (Opacity ~0.20) so the photorealistic cabin interior is clearly visible
      through the windows in 3rd-person!
    - Glossy specular sky/sun reflection at grazing angles (Fresnel -> Opacity ~0.64, Roughness 0.02)."""
    full = MPATH + "/M_CarGlass"
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    m = at.create_asset("M_CarGlass", MPATH, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided", False)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    try:
        m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    except Exception:
        pass

    def n(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def c(a, b, to_in="", from_out=""):
        mel.connect_material_expressions(a, from_out, b, to_in)

    tint = n(unreal.MaterialExpressionVectorParameter, -520, -180, parameter_name="Tint",
             default_value=unreal.LinearColor(0.025, 0.050, 0.058, 1.0))
    mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)

    rough = n(unreal.MaterialExpressionScalarParameter, -520, 40, parameter_name="Rough", default_value=0.02)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    metal = n(unreal.MaterialExpressionScalarParameter, -520, 140, parameter_name="Metal", default_value=0.06)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    spec = n(unreal.MaterialExpressionScalarParameter, -520, 240, parameter_name="Specular", default_value=0.95)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    fres = n(unreal.MaterialExpressionFresnel, -720, 380)
    fres.set_editor_property("exponent", 3.6)
    fres.set_editor_property("base_reflect_fraction", 0.05)
    op_min = n(unreal.MaterialExpressionScalarParameter, -720, 500, parameter_name="OpacityMin", default_value=0.20)
    op_max = n(unreal.MaterialExpressionScalarParameter, -720, 580, parameter_name="OpacityMax", default_value=0.66)
    op = n(unreal.MaterialExpressionLinearInterpolate, -400, 420)
    c(op_min, op, "A")
    c(op_max, op, "B")
    c(fres, op, "Alpha")
    mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)

    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    P("Built M_CarGlass Fresnel transparent automotive glass master!")
    return m


def make_mi(name, parent):
    full = MPATH + "/MI_" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    inst = at.create_asset("MI_" + name, MPATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    inst.set_editor_property("parent", parent)
    return inst


def make_pbr_mi(name, parent, tset, tile, rough_mul=1.0, metal=0.0, detail_str=0.18, ao_str=1.0, tint=(1.0, 1.0, 1.0)):
    i = make_mi(name, parent)
    mel.set_material_instance_texture_parameter_value(i, "Base", tset["diff"])
    mel.set_material_instance_texture_parameter_value(i, "Normal", tset["nor"])
    mel.set_material_instance_texture_parameter_value(i, "DetailNormal", tset["nor"])
    mel.set_material_instance_texture_parameter_value(i, "Rough", tset["rough"])
    mel.set_material_instance_texture_parameter_value(i, "AO", tset["ao"])
    mel.set_material_instance_scalar_parameter_value(i, "Tile", tile)
    mel.set_material_instance_scalar_parameter_value(i, "DetailScale", 2.8)
    mel.set_material_instance_scalar_parameter_value(i, "DetailStrength", detail_str)
    mel.set_material_instance_scalar_parameter_value(i, "AOStrength", ao_str)
    mel.set_material_instance_scalar_parameter_value(i, "GrimeStrength", 0.0)  # Clean luxury automotive cabin!
    mel.set_material_instance_scalar_parameter_value(i, "UseRough", 1.0)
    mel.set_material_instance_scalar_parameter_value(i, "RoughMul", rough_mul)
    mel.set_material_instance_scalar_parameter_value(i, "Metal", metal)
    mel.set_material_instance_vector_parameter_value(i, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    eal.save_loaded_asset(i)
    return i


def get_or_import_tex(path, name, srgb=True, normal=False, mask=False, no_mip_stream=False, skip_import=False):
    full = TPATH + "/" + name
    if skip_import and eal.does_asset_exist(full):
        return unreal.load_asset(full)
    return import_tex(path, name, srgb=srgb, normal=normal, mask=mask, no_mip_stream=no_mip_stream)


def run():
    skip_tex = os.environ.get("PWR_SKIP_TEX", "0") == "1"
    rebuild_masters = os.environ.get("PWR_REBUILD_MASTERS", "0") == "1"

    smoke_tex = get_or_import_tex(os.path.join(GENDIR, "smoke_cloud.png"), "smoke_cloud", skip_import=skip_tex)
    crack_tex = get_or_import_tex(os.path.join(GENDIR, "glass_cracked.png"), "glass_cracked", skip_import=skip_tex)

    # Import (or reuse) all 8 bespoke 2K seamless automotive interior PBR texture sets!
    pbr_names = [
        "auto_dash_vinyl_2k",
        "auto_leather_smooth_2k",
        "auto_leather_perf_2k",
        "auto_alcantara_2k",
        "auto_carpet_2k",
        "auto_brushed_alu_2k",
        "auto_carbon_piano_2k",
        "auto_speaker_grille_2k",
    ]
    pbr_sets = {}
    for pn in pbr_names:
        pbr_sets[pn] = {
            "diff":  get_or_import_tex(os.path.join(CARPBR, pn + "_diff.png"),  pn + "_diff",  srgb=True,  no_mip_stream=False, skip_import=skip_tex),
            "nor":   get_or_import_tex(os.path.join(CARPBR, pn + "_nor.png"),   pn + "_nor",   srgb=False, normal=True, no_mip_stream=False, skip_import=skip_tex),
            "rough": get_or_import_tex(os.path.join(CARPBR, pn + "_rough.png"), pn + "_rough", srgb=False, mask=True, no_mip_stream=False, skip_import=skip_tex),
            "ao":    get_or_import_tex(os.path.join(CARPBR, pn + "_ao.png"),    pn + "_ao",    srgb=False, mask=True, no_mip_stream=False, skip_import=skip_tex),
        }
    P("Loaded/imported 8 automotive 2K PBR texture sets (skip_tex=%s)!" % skip_tex)

    # Import (or reuse) all 5 crisp 2K backlit automotive display textures (never stream so text is razor-sharp!)
    disp_names = [
        "auto_gauge_cluster_2k",
        "auto_infotainment_2k",
        "auto_hvac_panel_2k",
        "auto_prndl_gate_2k",
        "auto_cart_dash_2k",
    ]
    disp_tex = {}
    for dn in disp_names:
        disp_tex[dn] = get_or_import_tex(os.path.join(CARPBR, dn + ".png"), dn, srgb=True, no_mip_stream=True, skip_import=skip_tex)
    P("Loaded/imported 5 crisp 2K backlit automotive display textures!")

    M_Flat = unreal.load_asset(MPATH + "/M_Flat")
    M_Tex = unreal.load_asset(MPATH + "/M_Tex")
    M_Smoke = unreal.load_asset(MPATH + "/M_SmokeVFX") if (not rebuild_masters and eal.does_asset_exist(MPATH + "/M_SmokeVFX")) else build_smoke_master(smoke_tex)
    M_Disp = unreal.load_asset(MPATH + "/M_CarDisplay") if (not rebuild_masters and eal.does_asset_exist(MPATH + "/M_CarDisplay")) else build_car_display_master(disp_tex["auto_gauge_cluster_2k"])
    M_Glass = unreal.load_asset(MPATH + "/M_CarGlass") if (not rebuild_masters and eal.does_asset_exist(MPATH + "/M_CarGlass")) else build_car_glass_master()

    # 1) Volumetric Smoke, Steam, Fire & Spark material instances
    if not skip_tex:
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

    # 2) Glossy Automotive Clearcoat Car Paints, Lights, Mirror Glass & Micro-LED Emissives
    car_specs = {
        "car_white":        ((242, 244, 246), 0.08, 0.25, None),
        "car_black":        ((10,  11,  13),  0.07, 0.45, None),
        "car_blue":         ((18,  48,  140), 0.08, 0.55, None),
        "car_red":          ((168, 12,  18),  0.08, 0.45, None),
        "car_silver":       ((192, 196, 202), 0.09, 0.80, None),
        "car_grey":         ((76,  80,  86),  0.09, 0.62, None),
        "car_green":        ((20,  78,  48),  0.08, 0.50, None),
        "car_yellow":       ((238, 185, 14),  0.10, 0.30, None),
        "car_orange":       ((232, 86,  14),  0.07, 0.42, None),
        "car_teal":         ((14,  128, 136), 0.08, 0.52, None),
        "car_chrome":       ((215, 220, 228), 0.06, 0.98, None),
        "car_piano_black":  ((12,  13,  16),  0.05, 0.08, None),
        "car_wood_walnut":  ((62,  32,  14),  0.14, 0.04, None),
        "car_mirror_glass": ((48, 56, 66), 0.06, 0.82, None),
        "car_mirror_rear":  ((48, 56, 66), 0.05, 0.88, None),
        "car_mirror_left":  ((48, 56, 66), 0.05, 0.88, None),
        "car_mirror_right": ((48, 56, 66), 0.05, 0.88, None),
        "car_stitch":       ((126, 130, 138), 0.65, 0.00, None),
        "car_amber":        ((235, 130, 12),  0.06, 0.10, (2.4, 0.95, 0.06)),
        "car_headlight":    ((248, 246, 236), 0.04, 0.10, (4.5, 4.2, 3.6)),
        "car_taillight":    ((190, 12,  12),  0.05, 0.10, (2.8, 0.09, 0.04)),
        "car_lightbar_red": ((240, 18,  18),  0.05, 0.10, (8.5, 0.15, 0.08)),
        "car_lightbar_blue":((24,  90,  255), 0.05, 0.10, (0.18, 1.4, 9.5)),
        "car_police_mdc":   ((30,  110, 185), 0.12, 0.05, (0.35, 1.25, 2.4)),
        "car_needle_glow":  ((255, 58,  26),  0.12, 0.05, (3.6, 0.35, 0.08)),
        "car_switch_glow":  ((175, 215, 255), 0.18, 0.00, (0.65, 0.88, 1.25)),
        "car_red_glow":     ((245, 36,  28),  0.18, 0.00, (1.85, 0.12, 0.08)),
        "car_dome_lens":    ((255, 238, 204), 0.22, 0.00, (0.85, 0.70, 0.45)),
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

    # Fresnel transparent automotive windshield & window glass (interiors clearly visible in 3rd-person!)
    ig = make_mi("car_glass", M_Glass)
    mel.set_material_instance_vector_parameter_value(ig, "Tint", unreal.LinearColor(0.022, 0.048, 0.056, 1.0))
    mel.set_material_instance_scalar_parameter_value(ig, "Rough", 0.02)
    mel.set_material_instance_scalar_parameter_value(ig, "Metal", 0.06)
    mel.set_material_instance_scalar_parameter_value(ig, "Specular", 0.95)
    mel.set_material_instance_scalar_parameter_value(ig, "OpacityMin", 0.42)
    mel.set_material_instance_scalar_parameter_value(ig, "OpacityMax", 0.84)
    eal.save_loaded_asset(ig)

    # 3) Photorealistic 2K Textured Automotive Interior PBR Material Instances (rich luxury obsidian/anthracite tones!)
    make_pbr_mi("car_dash_vinyl",   M_Tex, pbr_sets["auto_dash_vinyl_2k"],     tile=6.8, rough_mul=0.78, metal=0.00, detail_str=0.22, ao_str=1.0,  tint=(0.56, 0.58, 0.62))
    make_pbr_mi("car_interior",     M_Tex, pbr_sets["auto_dash_vinyl_2k"],     tile=6.8, rough_mul=0.82, metal=0.00, detail_str=0.22, ao_str=1.0,  tint=(0.54, 0.56, 0.60))
    make_pbr_mi("car_leather",      M_Tex, pbr_sets["auto_leather_smooth_2k"], tile=5.5, rough_mul=0.72, metal=0.00, detail_str=0.18, ao_str=1.0,  tint=(0.52, 0.50, 0.49))
    make_pbr_mi("car_leather_tan",  M_Tex, pbr_sets["auto_leather_smooth_2k"], tile=5.5, rough_mul=0.70, metal=0.00, detail_str=0.18, ao_str=1.0,  tint=(0.95, 0.62, 0.36))
    make_pbr_mi("car_leather_red",  M_Tex, pbr_sets["auto_leather_smooth_2k"], tile=5.5, rough_mul=0.68, metal=0.00, detail_str=0.18, ao_str=1.0,  tint=(0.88, 0.16, 0.16))
    make_pbr_mi("car_cloth_grey",   M_Tex, pbr_sets["auto_alcantara_2k"],      tile=6.5, rough_mul=1.05, metal=0.00, detail_str=0.22, ao_str=0.90, tint=(0.68, 0.70, 0.74))
    make_pbr_mi("car_dash_grey",    M_Tex, pbr_sets["auto_dash_vinyl_2k"],     tile=7.5, rough_mul=0.95, metal=0.00, detail_str=0.24, ao_str=1.0,  tint=(0.68, 0.70, 0.74))
    make_pbr_mi("car_leather_perf", M_Tex, pbr_sets["auto_leather_perf_2k"],   tile=4.8, rough_mul=0.78, metal=0.00, detail_str=0.14, ao_str=1.0,  tint=(0.48, 0.48, 0.50))
    make_pbr_mi("car_headliner",    M_Tex, pbr_sets["auto_alcantara_2k"],      tile=5.0, rough_mul=1.00, metal=0.00, detail_str=0.18, ao_str=0.85, tint=(0.46, 0.47, 0.50))
    make_pbr_mi("car_carpet",       M_Tex, pbr_sets["auto_carpet_2k"],         tile=6.0, rough_mul=1.00, metal=0.00, detail_str=0.22, ao_str=1.0,  tint=(0.52, 0.53, 0.56))
    make_pbr_mi("car_alu",          M_Tex, pbr_sets["auto_brushed_alu_2k"],    tile=4.8, rough_mul=0.92, metal=0.94, detail_str=0.14, ao_str=0.65, tint=(0.64, 0.67, 0.72))
    make_pbr_mi("car_carbon",       M_Tex, pbr_sets["auto_carbon_piano_2k"],   tile=3.0, rough_mul=0.78, metal=0.14, detail_str=0.08, ao_str=0.70, tint=(0.62, 0.64, 0.70))
    make_pbr_mi("car_speaker",      M_Tex, pbr_sets["auto_speaker_grille_2k"], tile=6.5, rough_mul=0.92, metal=0.58, detail_str=0.12, ao_str=1.0,  tint=(0.58, 0.60, 0.64))
    make_pbr_mi("car_rubber",       M_Tex, pbr_sets["auto_dash_vinyl_2k"],     tile=9.5, rough_mul=1.25, metal=0.00, detail_str=0.18, ao_str=0.90, tint=(0.34, 0.35, 0.38))
    P("Created 10 photorealistic 2K PBR automotive interior Material Instances!")

    # 4) Backlit 2K Automotive Display Material Instances (M_CarDisplay)
    disp_mi_specs = [
        ("car_gauge_cluster", "auto_gauge_cluster_2k", 1.95, 0.08),
        ("car_infotainment",  "auto_infotainment_2k",  1.65, 0.07),
        ("car_hvac_panel",    "auto_hvac_panel_2k",    1.75, 0.12),
        ("car_prndl_gate",    "auto_prndl_gate_2k",    1.55, 0.10),
        ("car_cart_dash",     "auto_cart_dash_2k",     1.80, 0.10),
    ]
    for mi_name, tex_key, boost, rgh in disp_mi_specs:
        i = make_mi(mi_name, M_Disp)
        mel.set_material_instance_texture_parameter_value(i, "ScreenTex", disp_tex[tex_key])
        mel.set_material_instance_scalar_parameter_value(i, "BacklightBoost", boost)
        mel.set_material_instance_scalar_parameter_value(i, "Rough", rgh)
        eal.save_loaded_asset(i)
    P("Created 5 crisp 2K backlit automotive display Material Instances!")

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

    # 5) Re-import pwr_cars.fbx in-place into /Game/PWRSite/Meshes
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
        try:
            mesh.set_editor_property("allow_cpu_access", True)
        except Exception:
            pass
        sms = list(mesh.get_editor_property("static_materials"))
        changed = False
        for sm in sms:
            sn = str(sm.material_slot_name)
            if sn not in mi_cache:
                mp = "%s/MI_%s.MI_%s" % (MPATH, sn, sn)
                mi_cache[sn] = unreal.load_asset(mp) if eal.does_asset_exist(mp) else None
            if mi_cache[sn]:
                sm.material_interface = mi_cache[sn]
                changed = True
            else:
                missing.add(sn)
        if changed:
            mesh.set_editor_property("static_materials", sms)
        eal.save_loaded_asset(mesh)
    P("Assigned materials & saved car meshes. Missing slots:", sorted(missing))
    open(os.path.join(PROJ, "tmp", "ue_carvfx.txt"), "w").write("\n".join(LOG))


try:
    run()
except Exception:
    P("EXC", traceback.format_exc())
    open(os.path.join(PROJ, "tmp", "ue_carvfx.txt"), "w").write("\n".join(LOG))
