import unreal, os, json, math, traceback

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(PROJ + "/tmp", exist_ok=True); os.makedirs(PROJ + "/out", exist_ok=True); os.makedirs(PROJ + "/shots", exist_ok=True)
TEXDIR = PROJ + r"\tex"
GENDIR = PROJ + r"\tex\gen"
TPATH = "/Game/PWRSite/Textures"
MPATH = "/Game/PWRSite/Materials"
LOG = []


def P(*a):
    LOG.append(" ".join(str(x) for x in a))
    unreal.log("PWR " + LOG[-1])


at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_tex(path, name, srgb=True, normal=False, mask=False):
    full = TPATH + "/" + name
    if eal.does_asset_exist(full):
        return unreal.load_asset(full)
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", TPATH)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", False)
    at.import_asset_tasks([t])
    tex = unreal.load_asset(full)
    if tex is None:
        P("TEX FAIL", name)
        return None
    if normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif mask:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    eal.save_loaded_asset(tex)
    return tex


SETS = ["concrete_wall_008", "asphalt_02", "aerial_grass_rock", "rock_boulder_cracked", "gravel_embedded_concrete", "corrugated_iron",
        "metal_plate", "concrete_floor_worn_001", "aerial_beach_01", "brick_wall_005", "forrest_ground_01"]
GEN = ["leaf_oak", "leaf_olive", "leaf_pine", "leaf_palm", "grass_blade", "chainlink", "solar_cells", "tile_roof", "warning_stripes"]


def lin(r, g, b):
    f = lambda c: ((c / 255.0) ** 2.2)
    return unreal.LinearColor(f(r), f(g), f(b), 1.0)


class G:
    def __init__(self, mat):
        self.m = mat

    def n(self, cls, x, y, **props):
        e = mel.create_material_expression(self.m, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def c(self, a, b, to_in='', from_out=''):
        mel.connect_material_expressions(a, from_out, b, to_in)

    def prop(self, e, p, out=''):
        mel.connect_material_property(e, out, p)

    def scalar(self, name, val, x, y):
        return self.n(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=val)

    def vec(self, name, col, x, y):
        return self.n(unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=col)

    def tex(self, name, tex, x, y, uv=None, normal=False):
        e = self.n(unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=tex)
        e.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        if normal:
            e.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        if uv is not None:
            self.c(uv, e, 'UVs')
        return e

    def mul(self, a, b, x, y):
        e = self.n(unreal.MaterialExpressionMultiply, x, y)
        if isinstance(a, (int, float)):
            e.set_editor_property('const_a', a)
        else:
            self.c(a, e, 'A')
        if isinstance(b, (int, float)):
            e.set_editor_property('const_b', b)
        else:
            self.c(b, e, 'B')
        return e

    def add(self, a, b, x, y):
        e = self.n(unreal.MaterialExpressionAdd, x, y)
        self.c(a, e, 'A')
        self.c(b, e, 'B')
        return e

    def lerp(self, a, b, t, x, y):
        e = self.n(unreal.MaterialExpressionLinearInterpolate, x, y)
        if isinstance(a, (int, float)):
            e.set_editor_property('const_a', a)
        else:
            self.c(a, e, 'A')
        if isinstance(b, (int, float)):
            e.set_editor_property('const_b', b)
        else:
            self.c(b, e, 'B')
        if isinstance(t, (int, float)):
            e.set_editor_property('const_alpha', t)
        else:
            self.c(t, e, 'Alpha')
        return e

    def mask(self, a, x, y, r=False, g=False, b=False, al=False):
        e = self.n(unreal.MaterialExpressionComponentMask, x, y, r=r, g=g, b=b, a=al)
        self.c(a, e)
        return e

    def world_macro_uv(self, scale, x, y):
        wp = self.n(unreal.MaterialExpressionWorldPosition, x, y)
        d1 = self.n(unreal.MaterialExpressionDotProduct, x + 150, y - 60)
        k1 = self.n(unreal.MaterialExpressionConstant3Vector, x, y - 140, constant=unreal.LinearColor(1.0, 0.0, 0.7, 0.0))
        self.c(wp, d1, 'A')
        self.c(k1, d1, 'B')
        d2 = self.n(unreal.MaterialExpressionDotProduct, x + 150, y + 60)
        k2 = self.n(unreal.MaterialExpressionConstant3Vector, x, y + 140, constant=unreal.LinearColor(0.0, 1.0, 0.7, 0.0))
        self.c(wp, d2, 'A')
        self.c(k2, d2, 'B')
        ap = self.n(unreal.MaterialExpressionAppendVector, x + 300, y)
        self.c(d1, ap, 'A')
        self.c(d2, ap, 'B')
        sc = self.mul(ap, scale, x + 450, y)
        return sc


def new_mat(name):
    full = MPATH + "/" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    mm = at.create_asset(name, MPATH, unreal.Material, unreal.MaterialFactoryNew())
    mm.set_editor_property("used_with_instanced_static_meshes", True)
    mm.set_editor_property("used_with_skeletal_mesh", True)  # NPC uniforms are skeletal
    return mm


def build_master_tex(macro_tex, def_norm, def_diff):
    """Dual-scale world-space PBR textured master material: kills tiling repetition AND adds subtle
    roughness micro-variation so concrete, asphalt, brick & metal look photographic at every distance."""
    m = new_mat("M_Tex")
    g = G(m)
    tc = g.n(unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    tile = g.scalar("Tile", 0.25, -1400, 120)
    uv = g.mul(tc, tile, -1200, 0)
    base = g.tex("Base", def_diff, -900, -200, uv)
    nor = g.tex("Normal", def_norm, -900, 100, uv, normal=True)
    rough = g.tex("Rough", def_diff, -900, 400, uv)
    tint = g.vec("Tint", unreal.LinearColor(1, 1, 1, 1), -900, -420)
    # Dual-scale world-space grunge break-up (large 9 m weathering + medium 2.2 m surface variation)
    mw1 = g.world_macro_uv(0.0011, -1500, 700)
    macro1 = g.tex("Macro", macro_tex, -900, 700, mw1)
    mw2 = g.world_macro_uv(0.0046, -1500, 920)
    macro2 = g.tex("MacroFine", macro_tex, -900, 920, mw2)
    m_blend = g.mul(g.mask(macro1, -700, 700, r=True), g.mask(macro2, -700, 920, r=True), -580, 780)
    mac = g.lerp(0.76, 1.18, m_blend, -440, 760)
    c1 = g.mul(base, tint, -600, -200)
    c2 = g.mul(c1, mac, -320, -200)
    g.prop(c2, unreal.MaterialProperty.MP_BASE_COLOR)
    g.prop(nor, unreal.MaterialProperty.MP_NORMAL)
    # Modulate roughness slightly with world macro so surfaces catch natural specular variation (zero flat plastic!)
    r_var = g.lerp(0.84, 1.16, g.mask(macro2, -600, 980, r=True), -420, 620)
    rm = g.mul(g.mul(g.mask(rough, -700, 400, r=True), g.scalar("RoughMul", 1.0, -900, 560), -520, 400), r_var, -340, 440)
    use = g.scalar("UseRough", 1.0, -700, 520)
    rb = g.scalar("RoughBase", 0.6, -700, 580)
    rr = g.lerp(rb, rm, use, -180, 450)
    g.prop(rr, unreal.MaterialProperty.MP_ROUGHNESS)
    g.prop(g.scalar("Metal", 0.0, -400, 300), unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_flat(macro_tex, detail_nor):
    """Dual-scale world-space PBR flat/painted/metallic material with roughness break-up & micro-normal."""
    m = new_mat("M_Flat")
    g = G(m)
    col = g.vec("Color", unreal.LinearColor(0.5, 0.5, 0.5, 1), -900, -200)
    mw = g.world_macro_uv(0.0014, -1500, 500)
    macro = g.tex("Macro", macro_tex, -900, 500, mw)
    gr = g.scalar("Grime", 0.22, -900, 700)
    mv = g.mask(macro, -700, 500, r=True)
    omg = g.n(unreal.MaterialExpressionOneMinus, -700, 760)
    g.c(gr, omg)
    fac = g.n(unreal.MaterialExpressionLinearInterpolate, -400, 600, const_b=1.08)
    g.c(omg, fac, 'A')
    g.c(mv, fac, 'Alpha')
    cc = g.mul(col, fac, -200, -100)
    g.prop(cc, unreal.MaterialProperty.MP_BASE_COLOR)
    tc = g.n(unreal.MaterialExpressionTextureCoordinate, -1400, 100)
    dt = g.scalar("DetailTile", 0.65, -1400, 220)
    uv = g.mul(tc, dt, -1200, 100)
    dn = g.tex("DetailNormal", detail_nor, -900, 100, uv, normal=True)
    ns = g.scalar("DetailStrength", 0.35, -900, 260)
    flat = g.n(unreal.MaterialExpressionConstant3Vector, -900, 330, constant=unreal.LinearColor(0, 0, 1, 0))
    nn = g.lerp(flat, dn, ns, -600, 150)
    g.prop(nn, unreal.MaterialProperty.MP_NORMAL)
    # Subtle macro roughness modulation driven by grime so metals/paints feel lived-in, never uniform plastic!
    r_base = g.scalar("Rough", 0.6, -550, 250)
    r_mod = g.lerp(0.88, 1.14, mv, -450, 310)
    r_out = g.mul(r_base, r_mod, -250, 260)
    g.prop(r_out, unreal.MaterialProperty.MP_ROUGHNESS)
    g.prop(g.scalar("Metal", 0.0, -400, 380), unreal.MaterialProperty.MP_METALLIC)
    em = g.vec("Emissive", unreal.LinearColor(0, 0, 0, 1), -400, 450)
    g.prop(em, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_foliage(macro_tex, def_diff):
    m = new_mat("M_Foliage")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    m.set_editor_property("opacity_mask_clip_value", 0.4)
    g = G(m)
    tc = g.n(unreal.MaterialExpressionTextureCoordinate, -1200, 0)
    base = g.tex("Base", def_diff, -900, 0, tc)
    tint = g.vec("Tint", unreal.LinearColor(1, 1, 1, 1), -900, -200)
    mw = g.world_macro_uv(0.0009, -1500, 500)
    macro = g.tex("Macro", macro_tex, -900, 400, mw)
    mac = g.lerp(0.55, 1.35, g.mask(macro, -700, 400, r=True), -500, 400)
    cc = g.mul(g.mul(base, tint, -600, 0), mac, -400, 0)
    g.prop(cc, unreal.MaterialProperty.MP_BASE_COLOR)
    g.prop(g.mul(cc, 0.55, -200, 100), unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    g.prop(g.scalar("Rough", 0.75, -400, 200), unreal.MaterialProperty.MP_ROUGHNESS)
    g.prop(base, unreal.MaterialProperty.MP_OPACITY_MASK, 'A')
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_terrain(tex):
    m = new_mat("M_Terrain")
    g = G(m)
    tc0 = g.n(unreal.MaterialExpressionTextureCoordinate, -2000, 0)
    tc1 = g.n(unreal.MaterialExpressionTextureCoordinate, -2000, 900, coordinate_index=1)
    tc2 = g.n(unreal.MaterialExpressionTextureCoordinate, -2000, 1100, coordinate_index=2)
    wRock = g.mask(tc1, -1800, 900, r=True)
    # FBX import flips V (v' = 1 - v): the Blender weights in the V channel come back inverted, so undo it here
    def one_minus(e, x, y):
        o = g.n(unreal.MaterialExpressionOneMinus, x, y)
        g.c(e, o)
        return o
    wSand = one_minus(g.mask(tc1, -1800, 960, g=True), -1700, 960)
    wFor = g.mask(tc2, -1800, 1100, r=True)
    wGrv = one_minus(g.mask(tc2, -1800, 1160, g=True), -1700, 1160)
    # very large scale colour patches: green spring scrub vs golden dry grass (real SONGS hills are patchy, not uniform)
    mwp = g.world_macro_uv(0.000012, -1500, 2000)
    macp = g.tex("MacroPatch", tex["patch_noise"], -1200, 2000, mwp)
    patch = g.mask(macp, -1000, 2000, r=True)
    pb = g.n(unreal.MaterialExpressionConstantBiasScale, -900, 2000, bias=-0.35, scale=3.2)
    g.c(patch, pb)
    patch_c = g.n(unreal.MaterialExpressionSaturate, -750, 2000)
    g.c(pb, patch_c)
    layers = [("Grass", "aerial_grass_rock", 0.22), ("Rock", "rock_boulder_cracked", 0.12), ("Sand", "aerial_beach_01", 0.18), ("Forest", "forrest_ground_01", 0.2), ("Gravel", "gravel_embedded_concrete", 0.45)]
    samples = []
    y = -600
    for (nm, key, til) in layers:
        t = g.scalar("Tile" + nm, til, -1800, y)
        uv = g.mul(tc0, t, -1600, y)
        # second large-scale sample to break tiling
        b = g.tex("B" + nm, tex[key + "_diff"], -1300, y, uv)
        # coastal sage scrub / dry grass: pull the generic photo textures toward olive-tan and darken (they read near-white from the air)
        tints = {"Grass": (0.50, 0.46, 0.27), "Forest": (0.80, 0.76, 0.48), "Sand": (0.72, 0.66, 0.53)}
        if nm == "Grass":
            gt = g.lerp(g.vec("TintGreen", unreal.LinearColor(0.60, 0.72, 0.34, 1), -1450, y + 330), g.vec("TintGold", unreal.LinearColor(1.05, 0.88, 0.52, 1), -1450, y + 400), patch_c, -1300, y + 330)
            b = g.mul(b, gt, -1150, y)
        elif nm in tints:
            tr, tg, tb = tints[nm]
            b = g.mul(b, g.vec("Tint" + nm, unreal.LinearColor(tr, tg, tb, 1), -1450, y + 330), -1150, y)
        n = g.tex("N" + nm, tex[key + "_nor_gl"], -1300, y + 120, uv, normal=True)
        r = g.tex("R" + nm, tex[key + "_rough"], -1300, y + 240, uv)
        samples.append((b, n, r))
        y += 420
    cols = samples[0][0]
    nrm = samples[0][1]
    rgh = g.mask(samples[0][2], -1000, 0, r=True)
    weights = [wRock, wSand, wFor, wGrv]
    for i in range(1, 5):
        w = weights[i - 1]
        cols = g.lerp(cols, samples[i][0], w, -900 + i * 100, -200 + i * 40)
        nrm = g.lerp(nrm, samples[i][1], w, -900 + i * 100, 100 + i * 40)
        rgh = g.lerp(rgh, g.mask(samples[i][2], -1000, i * 40, r=True), w, -900 + i * 100, 400 + i * 40)
    mw = g.world_macro_uv(0.0004, -1500, 1500)
    macro = g.tex("Macro", tex["concrete_wall_008_rough"], -1200, 1500, mw)
    mac = g.lerp(0.65, 1.25, g.mask(macro, -1000, 1500, r=True), -800, 1500)
    c2 = g.mul(cols, mac, -300, -200)
    if os.environ.get("PWR_TERDEBUG"):
        # debug: show weights as colour (R rock, G sand, B forest)
        ap = g.n(unreal.MaterialExpressionAppendVector, -500, 1300)
        g.c(wRock, ap, 'A'); g.c(wSand, ap, 'B')
        ap2 = g.n(unreal.MaterialExpressionAppendVector, -300, 1300)
        g.c(ap, ap2, 'A'); g.c(wFor, ap2, 'B')
        c2 = ap2
    g.prop(c2, unreal.MaterialProperty.MP_BASE_COLOR)
    g.prop(nrm, unreal.MaterialProperty.MP_NORMAL)
    g.prop(rgh, unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_water(wn):
    m = new_mat("M_Water")
    g = G(m)
    wp = g.n(unreal.MaterialExpressionWorldPosition, -1600, 0)
    xy = g.mask(wp, -1400, 0, r=True, g=True)
    t = g.n(unreal.MaterialExpressionTime, -1600, 300)
    pa = g.n(unreal.MaterialExpressionPanner, -1100, -100, speed_x=0.012, speed_y=0.004)
    uv1 = g.mul(xy, 0.0012, -1250, -100)
    g.c(uv1, pa, 'Coordinate')
    g.c(t, pa, 'Time')
    pb = g.n(unreal.MaterialExpressionPanner, -1100, 200, speed_x=-0.007, speed_y=0.011)
    uv2 = g.mul(xy, 0.0031, -1250, 200)
    g.c(uv2, pb, 'Coordinate')
    g.c(t, pb, 'Time')
    n1 = g.tex("N1", wn, -800, -100, pa, normal=True)
    n2 = g.tex("N2", wn, -800, 200, pb, normal=True)
    ns = g.add(n1, n2, -500, 50)
    nn = g.mul(ns, 0.5, -300, 50)
    # (normal output disabled: the summed normal maps made the sea read grey-brown from the air)
    # opaque on purpose: translucent surfaces did not render on the Iris Xe target. Colour is a mid ocean blue-green.
    # Unlit on purpose (lit water rendered as dark grey-brown from the air on this GPU). Wave-ish brightness from the two panning normal maps.
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    w1 = g.mask(n1, -300, 700, r=True)
    w2 = g.mask(n2, -300, 800, g=True)
    wv = g.lerp(0.85, 1.15, g.mul(g.add(w1, w2, -200, 750), 0.5, -100, 750), 0, 750)
    g.prop(g.mul(g.vec("Water", unreal.LinearColor(0.045, 0.20, 0.27, 1), -200, 500), wv, 200, 600), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_sea(wn):
    """Opaque lit sea (translucent/unlit water does not render on the Iris Xe target) with two panning, renormalised normal maps."""
    m = new_mat("M_Sea")
    g = G(m)
    wp = g.n(unreal.MaterialExpressionWorldPosition, -1700, 0)
    xy = g.mask(wp, -1500, 0, r=True, g=True)
    t = g.n(unreal.MaterialExpressionTime, -1700, 300)
    pa = g.n(unreal.MaterialExpressionPanner, -1100, -100, speed_x=0.010, speed_y=0.003)
    g.c(g.mul(xy, 0.0016, -1300, -100), pa, 'Coordinate'); g.c(t, pa, 'Time')
    pb = g.n(unreal.MaterialExpressionPanner, -1100, 200, speed_x=-0.006, speed_y=0.009)
    g.c(g.mul(xy, 0.0049, -1300, 200), pb, 'Coordinate'); g.c(t, pb, 'Time')
    pc = g.n(unreal.MaterialExpressionPanner, -1100, 500, speed_x=0.004, speed_y=-0.005)
    g.c(g.mul(xy, 0.0003, -1300, 500), pc, 'Coordinate'); g.c(t, pc, 'Time')
    n1 = g.tex("N1", wn, -800, -100, pa, normal=True)
    n2 = g.tex("N2", wn, -800, 200, pb, normal=True)
    n3 = g.tex("N3", wn, -800, 500, pc, normal=True)
    avg = g.mul(g.add(g.add(n1, n2, -600, 50), g.mul(n3, 1.0, -600, 300), -450, 100), 0.34, -300, 100)
    flat = g.n(unreal.MaterialExpressionConstant3Vector, -500, 400, constant=unreal.LinearColor(0, 0, 1, 0))
    nl0 = g.lerp(flat, avg, g.scalar("WaveStrength", 2.2, -500, 480), -150, 200)
    pd = g.n(unreal.MaterialExpressionPixelDepth, -900, -500)
    add_ = g.n(unreal.MaterialExpressionAdd, -500, -500, const_b=-0.07)
    g.c(g.mul(pd, 1.0 / 60000.0, -700, -500), add_, 'A')
    sat = g.n(unreal.MaterialExpressionSaturate, -350, -500)
    g.c(add_, sat)
    # waves fade out with distance (kills the tiling moire on the far sea)
    flat2 = g.n(unreal.MaterialExpressionConstant3Vector, -500, 700, constant=unreal.LinearColor(0, 0, 1, 0))
    nl = g.lerp(nl0, flat2, g.mul(sat, 1.6, -250, 300), -100, 250)
    nz = g.n(unreal.MaterialExpressionNormalize, 0, 200)
    g.c(nl, nz)
    g.prop(nz, unreal.MaterialProperty.MP_NORMAL)
    # distant water: Lumen cannot reflect the sky out there, so it went dark navy; blend towards a lit, rougher, paler
    # haze colour with distance (stays correct at any time of day because it is lit by the sun/sky)
    g.prop(g.lerp(g.vec("Color", unreal.LinearColor(0.01, 0.1, 0.17, 1), -300, -300),
                  g.vec("HazeColor", unreal.LinearColor(0.12, 0.24, 0.32, 1), -300, -400), sat, -100, -300), unreal.MaterialProperty.MP_BASE_COLOR)
    g.prop(g.lerp(g.scalar("Rough", 0.09, -300, -150), 0.4, sat, -100, -150), unreal.MaterialProperty.MP_ROUGHNESS)
    g.prop(g.vec("Emissive", unreal.LinearColor(0, 0, 0, 1), -300, 600), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_pool():
    m = new_mat("M_Pool")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    g = G(m)
    g.prop(g.vec("Color", unreal.LinearColor(0.1, 0.45, 0.8, 1), -600, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    g.prop(g.vec("Emissive", unreal.LinearColor(0.01, 0.06, 0.12, 1), -600, 200), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    g.prop(g.scalar("Opacity", 0.45, -600, 400), unreal.MaterialProperty.MP_OPACITY)
    g.prop(g.scalar("Rough", 0.04, -600, 500), unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_stars(st):
    """Unlit, two-sided night-sky dome. Gain is driven by APWRWeather (0 by day)."""
    m = new_mat("M_Stars")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    g = G(m)
    tc = g.n(unreal.MaterialExpressionTextureCoordinate, -900, 0)
    t = g.tex("Stars", st, -600, 0, tc)
    t.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    gain = g.scalar("Gain", 0.0, -600, 250)
    g.prop(g.mul(t, gain, -300, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def build_master_starpoint():
    """Unlit emissive point for the instanced star field. Gain is driven by APWRWeather (0 by day)."""
    m = new_mat("M_StarPoint")
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    g = G(m)    # lit (Unlit does not render on this setup); black base, pure emissive
    g.prop(g.vec("Base", unreal.LinearColor(0, 0, 0, 1), -300, -200), unreal.MaterialProperty.MP_BASE_COLOR)
    col = g.vec("Color", unreal.LinearColor(0.85, 0.90, 1.0, 1), -600, 0)
    gain = g.scalar("Gain", 900.0, -600, 200)
    g.prop(g.mul(col, gain, -300, 0), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


# ---------------------------------------------------------------- material instances
def mi(name, parent):
    full = MPATH + "/MI_" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    inst = at.create_asset("MI_" + name, MPATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    inst.set_editor_property("parent", parent)
    return inst


def setv(inst, k, v):
    mel.set_material_instance_vector_parameter_value(inst, k, v)


def sets(inst, k, v):
    mel.set_material_instance_scalar_parameter_value(inst, k, v)


def sett(inst, k, v):
    mel.set_material_instance_texture_parameter_value(inst, k, v)


def run():
    unreal.EditorAssetLibrary.make_directory(TPATH)
    unreal.EditorAssetLibrary.make_directory(MPATH)
    tex = {}
    for s in SETS:
        tex[s + "_diff"] = import_tex(TEXDIR + "\\" + s + "_diff.jpg", s + "_diff", srgb=True)
        tex[s + "_nor_gl"] = import_tex(TEXDIR + "\\" + s + "_nor_gl.jpg", s + "_nor_gl", normal=True)
        tex[s + "_rough"] = import_tex(TEXDIR + "\\" + s + "_rough.jpg", s + "_rough", mask=True)
    for s in GEN:
        tex[s] = import_tex(GENDIR + "\\" + s + ".png", s, srgb=True)
    tex["water_normal"] = import_tex(GENDIR + "\\water_normal.png", "water_normal", normal=True)
    tex["patch_noise"] = import_tex(GENDIR + "\\patch_noise.png", "patch_noise", mask=True)
    P("textures", len(tex), [k for k, v in tex.items() if v is None])
    def_norm = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    def_diff = unreal.load_asset("/Engine/EngineMaterials/DefaultDiffuse")
    macro_tex = tex["concrete_wall_008_rough"]
    detail_nor = tex["concrete_wall_008_nor_gl"]
    M_Tex = build_master_tex(macro_tex, def_norm, def_diff)
    M_Flat = build_master_flat(macro_tex, detail_nor)
    M_Fol = build_master_foliage(macro_tex, def_diff)
    M_Ter = build_master_terrain(tex)
    M_Wat = build_master_water(tex["water_normal"])
    M_Pool = build_master_pool()
    M_Sea = build_master_sea(tex["water_normal"])
    build_master_starpoint()
    try:
        st = import_tex(GENDIR + "\\stars.png", "stars", srgb=True)
        st.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        eal.save_loaded_asset(st)
        build_master_stars(st)
    except Exception:
        P("STARS ERR", traceback.format_exc())
    P("masters ok")

    def textured(name, key, tile, tint=(1, 1, 1), rough_mul=1.0, metal=0.0, use_rough=1.0, rough_base=0.6):
        i = mi(name, M_Tex)
        sett(i, "Base", tex[key + "_diff"])
        sett(i, "Normal", tex[key + "_nor_gl"])
        sett(i, "Rough", tex[key + "_rough"])
        sets(i, "Tile", tile)
        setv(i, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        sets(i, "RoughMul", rough_mul)
        sets(i, "Metal", metal)
        sets(i, "UseRough", use_rough)
        sets(i, "RoughBase", rough_base)
        return i

    def textured_gen(name, key, tile, rough=0.6, metal=0.0, tint=(1, 1, 1)):
        i = mi(name, M_Tex)
        sett(i, "Base", tex[key])
        sets(i, "Tile", tile)
        sets(i, "UseRough", 0.0)
        sets(i, "RoughBase", rough)
        sets(i, "Metal", metal)
        setv(i, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        return i

    def flat(name, rgb, rough=0.6, metal=0.0, emissive=None, grime=0.22, detail=0.35):
        i = mi(name, M_Flat)
        setv(i, "Color", lin(*rgb))
        sets(i, "Rough", rough)
        sets(i, "Metal", metal)
        sets(i, "Grime", grime)
        sets(i, "DetailStrength", detail)
        if emissive:
            setv(i, "Emissive", unreal.LinearColor(emissive[0], emissive[1], emissive[2], 1))
        return i

    def foliage(name, key, tint=(1, 1, 1)):
        i = mi(name, M_Fol)
        sett(i, "Base", tex[key])
        setv(i, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        return i

    out = {}
    out['terrain'] = mi("terrain", M_Ter)
    # textured
    out['concrete'] = textured("concrete", "concrete_wall_008", 0.16, (0.95, 0.95, 0.93), 1.0, 0.0)
    out['concrete_worn'] = textured("concrete_worn", "concrete_floor_worn_001", 0.22, (0.85, 0.85, 0.85))
    out['concrete_new'] = textured("concrete_new", "concrete_floor_worn_001", 0.25, (1.2, 1.2, 1.18))
    out['concrete_rough'] = textured("concrete_rough", "concrete_wall_008", 0.3, (0.7, 0.7, 0.7))
    out['asphalt'] = textured("asphalt", "asphalt_02", 0.28, (0.8, 0.8, 0.8))
    out['gravel_white'] = textured("gravel_white", "gravel_embedded_concrete", 0.5, (1.25, 1.25, 1.2))
    out['gravel'] = textured("gravel", "gravel_embedded_concrete", 0.55, (0.72, 0.70, 0.68))
    out['corrugated'] = textured("corrugated", "corrugated_iron", 0.3, (0.85, 0.88, 0.92), 1.0, 0.7)
    out['metal_plate'] = textured("metal_plate", "metal_plate", 0.5, (0.9, 0.9, 0.9), 1.0, 0.9)
    out['brick'] = textured("brick", "brick_wall_005", 0.5)
    out['grass'] = textured("grass", "aerial_grass_rock", 0.25, (0.8, 0.95, 0.7))
    out['rock'] = textured("rock", "rock_boulder_cracked", 0.2, (0.50, 0.58, 0.72))
    out['rock_dark'] = textured("rock_dark", "rock_boulder_cracked", 0.18, (0.40, 0.47, 0.60))
    out['tile_roof'] = textured_gen("tile_roof", "tile_roof", 0.12, 0.55)
    out['solar'] = textured_gen("solar", "solar_cells", 0.3, 0.15, 0.2)
    # foliage
    out['leaf_oak'] = foliage("leaf_oak", "leaf_oak")
    out['leaf_olive'] = foliage("leaf_olive", "leaf_olive")
    out['leaf_pine'] = foliage("leaf_pine", "leaf_pine")
    out['leaf_palm'] = foliage("leaf_palm", "leaf_palm")
    out['grass_blade'] = foliage("grass_blade", "grass_blade", (1.1, 1.1, 0.8))
    ch = foliage("chainlink", "chainlink")
    out['chainlink'] = ch
    # flat materials (sRGB colour, rough, metal)
    F = {
        'steel': ((185, 190, 197), 0.42, 0.9), 'steel_dark': ((62, 64, 68), 0.5, 0.8), 'steel_galv': ((175, 180, 185), 0.4, 0.9),
        'steel_rail': ((120, 115, 110), 0.5, 0.9), 'steel_insulation': ((205, 208, 212), 0.32, 0.92),
        # industrial equipment: muted shop greys / olive / navy — not toy rainbow
        'steel_paint_blue': ((52, 62, 78), 0.55, 0.15), 'steel_paint_green': ((62, 72, 58), 0.55, 0.12),
        'paint_white': ((210, 210, 204), 0.55, 0.0), 'paint_red': ((120, 38, 32), 0.55, 0.0), 'paint_yellow': ((168, 140, 48), 0.55, 0.0),
        'paint_black': ((22, 22, 24), 0.65, 0.0), 'paint_blue': ((48, 58, 78), 0.55, 0.0), 'paint_green': ((48, 68, 52), 0.55, 0.0),
        'skin_light': ((210, 168, 138), 0.72, 0.0), 'skin_med': ((168, 118, 86), 0.72, 0.0), 'skin_tan': ((138, 92, 62), 0.72, 0.0),
        'skin_deep': ((78, 48, 32), 0.72, 0.0), 'hair_black': ((18, 14, 12), 0.85, 0.0), 'hair_brown': ((62, 38, 22), 0.85, 0.0),
        'hair_blonde': ((168, 138, 78), 0.8, 0.0), 'hair_grey': ((120, 118, 112), 0.85, 0.0),
        'cloth_navy': ((28, 36, 58), 0.9, 0.0), 'cloth_khaki': ((118, 108, 78), 0.9, 0.0), 'cloth_orange': ((168, 72, 28), 0.85, 0.0),
        'cloth_white': ((220, 220, 214), 0.9, 0.0), 'cloth_denim': ((48, 62, 92), 0.92, 0.0),
        'glass': ((18, 30, 38), 0.04, 0.0), 'glass_blue': ((30, 72, 98), 0.04, 0.0), 'car_glass': ((14, 20, 26), 0.03, 0.0),
        'rubber': ((18, 18, 18), 0.92, 0.0), 'wood': ((122, 86, 52), 0.6, 0.0), 'wood_dark': ((60, 44, 30), 0.7, 0.0),
        'cardboard': ((172, 138, 92), 0.85, 0.0), 'carpet': ((72, 78, 90), 0.96, 0.0), 'fabric_grey': ((92, 94, 98), 0.95, 0.0),
        'fabric_blue': ((42, 62, 104), 0.95, 0.0), 'tile_floor': ((206, 206, 200), 0.22, 0.0), 'tile_blue': ((88, 150, 190), 0.15, 0.0),
        'plaster_white': ((228, 225, 218), 0.85, 0.0), 'plaster_tan': ((208, 182, 142), 0.85, 0.0), 'plaster_pink': ((222, 172, 162), 0.85, 0.0),
        'plaster_blue': ((152, 178, 202), 0.85, 0.0), 'plaster_grey': ((168, 168, 164), 0.85, 0.0), 'plaster_yellow': ((226, 202, 124), 0.85, 0.0),
        'shingle': ((72, 66, 62), 0.92, 0.0), 'cable': ((16, 16, 16), 0.6, 0.0), 'insulator': ((142, 92, 52), 0.12, 0.0),
        'razor': ((155, 155, 155), 0.4, 1.0), 'road_line_white': ((236, 236, 230), 0.55, 0.0), 'road_line_yellow': ((242, 192, 20), 0.55, 0.0),
        'bark': ((72, 54, 40), 0.95, 0.0), 'palm_trunk': ((112, 96, 76), 0.95, 0.0), 'billboard_ad': ((236, 206, 42), 0.4, 0.0),
        'car_white': ((236, 236, 236), 0.16, 0.35), 'car_black': ((14, 14, 16), 0.16, 0.35), 'car_blue': ((22, 46, 122), 0.16, 0.35),
        'car_red': ((142, 12, 16), 0.16, 0.35), 'car_silver': ((172, 174, 178), 0.18, 0.60), 'car_grey': ((90, 92, 96), 0.18, 0.45),
        'car_green': ((32, 82, 52), 0.16, 0.35), 'car_yellow': ((236, 184, 14), 0.22, 0.22),
        'car_chrome': ((218, 222, 228), 0.10, 0.96), 'car_interior': ((34, 36, 40), 0.78, 0.02),
        # Industrial containment steel liner, realistic 3D equipment metals & hi-vis safety materials!
        'cont_liner_blue': ((42, 88, 134), 0.44, 0.38),
        'hivis_yellow': ((214, 242, 28), 0.68, 0.0), 'hivis_reflect': ((228, 234, 240), 0.16, 0.85),
        'brass': ((196, 158, 64), 0.24, 0.92), 'cast_iron_red': ((148, 30, 26), 0.56, 0.32),
        'anodized_black': ((24, 26, 30), 0.34, 0.72), 'badge_card': ((242, 244, 246), 0.26, 0.0),
        'container_blue': ((30, 70, 130), 0.55, 0.2), 'container_red': ((150, 36, 30), 0.55, 0.2), 'container_green': ((40, 110, 70), 0.55, 0.2),
        'container_grey': ((120, 126, 128), 0.55, 0.2),
        'dirt': ((148, 122, 90), 0.95, 0.0),
        'foam': ((226, 234, 236), 0.85, 0.0), 'wet_sand': ((96, 80, 62), 0.35, 0.0), 'riprap': ((78, 80, 82), 0.9, 0.0),
    }
    for k, (rgb, r, mt) in F.items():
        out[k] = flat(k, rgb, r, mt)
    setv(out['foam'], "Emissive", unreal.LinearColor(0.07, 0.075, 0.08, 1))
    # faint self-glow so the sea reads as deep blue at night (it mirrors the starry sky / city glow)
    for k, rgb in (('sea', (22, 92, 118)), ('sea_deep', (14, 66, 98))):
        si = mi(k, M_Sea)
        setv(si, "Color", lin(*rgb))
        setv(si, "Emissive", unreal.LinearColor(0.008, 0.024, 0.040, 1))
        out[k] = si
    E = {
        'lamp': (14.0, 12.5, 10.0), 'screen': (0.05, 0.22, 0.55), 'screen_green': (0.06, 0.30, 0.10), 'led_green': (0.1, 4.0, 0.4),
        'led_red': (4.0, 0.15, 0.1), 'led_blue': (0.3, 1.0, 4.0), 'led_red_big': (40.0, 2.0, 2.0),
        'car_headlight': (16.0, 15.2, 13.0), 'car_taillight': (9.5, 0.35, 0.20),
        'car_amber': (8.5, 3.6, 0.15), 'car_dash_glow': (0.18, 1.65, 1.35),
    }
    for k, e in E.items():
        out[k] = flat(k, (10, 10, 10), 0.4, 0.0, emissive=e, grime=0.0, detail=0.0)
    # Main Control Room (MCR) clean architectural & console materials
    MCR_MATS = {
        'mcr_panel_sage':     ((134, 146, 136), 0.36, 0.22, None),
        'mcr_bench_charcoal': ((42,  46,  50),  0.42, 0.18, None),
        'mcr_bench_dark':     ((26,  28,  32),  0.44, 0.35, None),
        'mcr_trim_alum':      ((198, 204, 210), 0.24, 0.88, None),
        'mcr_carpet_slate':   ((54,  62,  74),  0.94, 0.00, None),
        'mcr_wall_acoustic':  ((212, 208, 198), 0.84, 0.00, None),
        'mcr_ceil_tile':      ((224, 224, 220), 0.88, 0.00, None),
        'mcr_desk_walnut':    ((108, 74,  44),  0.46, 0.00, None),
        'mcr_chair_fabric':   ((38,  46,  62),  0.92, 0.00, None),
        'mcr_hazard_yellow':  ((228, 186, 28),  0.34, 0.05, None),
        'mcr_dial_face':      ((238, 236, 228), 0.28, 0.00, (0.14, 0.14, 0.12)),
        'mcr_paper_chart':    ((232, 226, 208), 0.72, 0.00, (0.08, 0.08, 0.06)),
        'mcr_tile_off':       ((44,  48,  52),  0.30, 0.00, (0.015, 0.018, 0.020)),
        'mcr_tile_amber':     ((248, 178, 38),  0.22, 0.00, (2.40, 1.35, 0.14)),
        'mcr_tile_red':       ((235, 36,  30),  0.22, 0.00, (2.80, 0.18, 0.12)),
        'mcr_tile_white':     ((242, 244, 240), 0.22, 0.00, (1.85, 1.85, 1.72)),
        'mcr_tile_green':     ((48,  218, 92),  0.22, 0.00, (0.20, 1.95, 0.36)),
        'mcr_crt_green':      ((12,  42,  22),  0.14, 0.05, (0.12, 1.15, 0.34)),
        'mcr_crt_cyan':       ((10,  36,  48),  0.14, 0.05, (0.10, 0.85, 1.35)),
        'mcr_led_red':        ((220, 28,  24),  0.16, 0.00, (3.40, 0.16, 0.10)),
        'mcr_led_green':      ((32,  215, 72),  0.16, 0.00, (0.16, 2.80, 0.35)),
        'mcr_led_amber':      ((245, 170, 28),  0.16, 0.00, (2.90, 1.45, 0.12)),
        'mcr_led_blue':       ((42,  135, 245), 0.16, 0.00, (0.24, 0.95, 3.10)),
    }
    for k, (rgb, r, mt, em) in MCR_MATS.items():
        out[k] = flat(k, rgb, r, mt, emissive=em, grime=0.0, detail=0.0)
    # water family
    ow = mi("water", M_Wat)
    out['water'] = ow
    pw = mi("pool_water", M_Pool)
    out['pool_water'] = pw
    for k, v in out.items():
        eal.save_loaded_asset(v)
    P("MI count", len(out))
    open(PROJ + r"\tmp\ue_mat.txt", "w").write("\n".join(LOG))


try:
    run()
except Exception:
    P("ERR", traceback.format_exc())
    open(PROJ + r"\tmp\ue_mat.txt", "w").write("\n".join(LOG))
