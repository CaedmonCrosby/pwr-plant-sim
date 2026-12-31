"""Fast UE script: creates crisp PBR + emissive Main Control Room materials (`MI_mcr_*`),
re-imports `PlantCommon.fbx` in-place (cleaned L2 shell) and imports `pwr_mcr.fbx`
with Complex-as-Simple collision into `/Game/PWRSite/Meshes/`."""
import unreal, os, traceback
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pwr_collision

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(PROJ, "out")
MPATH = "/Game/PWRSite/Materials"
MESHPATH = "/Game/PWRSite/Meshes"
LOG = []


def P(*a):
    s = " ".join(str(x) for x in a)
    LOG.append(s)
    unreal.log("PWR_MCR " + s)


at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def lin(r, g, b):
    f = lambda c: ((c / 255.0) ** 2.2)
    return unreal.LinearColor(f(r), f(g), f(b), 1.0)


def make_mi(name, parent):
    full = MPATH + "/MI_" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    inst = at.create_asset("MI_" + name, MPATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    inst.set_editor_property("parent", parent)
    return inst


def import_fbx_single(fbx_name, dest_name, complex_collision=True):
    fbx_path = os.path.join(OUT, fbx_name)
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = MESHPATH
    t.destination_name = dest_name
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
    d.auto_generate_collision = False
    d.generate_lightmap_u_vs = False
    d.remove_degenerates = True
    d.build_nanite = False
    d.set_editor_property("import_uniform_scale", 1.0)
    t.options = ui

    at.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    P("Imported", fbx_name, "->", paths)
    return paths


def run():
    M_Flat = unreal.load_asset(MPATH + "/M_Flat")
    if M_Flat is None:
        raise RuntimeError("Missing master material /Game/PWRSite/Materials/M_Flat")

    # 1) Clean interior nuclear control room PBR materials (zero outdoor concrete grime/bump!)
    # (sRGB, roughness, metallic, emissive_linear_or_None)
    mcr_specs = {
        # Architectural & panel finishes (authentic Combustion Engineering / SONGS sage-grey enamel)
        "mcr_panel_sage":     ((134, 146, 136), 0.36, 0.22, None),
        "mcr_bench_charcoal": ((42,  46,  50),  0.42, 0.18, None),
        "mcr_bench_dark":     ((26,  28,  32),  0.44, 0.35, None),
        "mcr_trim_alum":      ((198, 204, 210), 0.24, 0.88, None),
        "mcr_carpet_slate":   ((54,  62,  74),  0.94, 0.00, None),
        "mcr_wall_acoustic":  ((212, 208, 198), 0.84, 0.00, None),
        "mcr_ceil_tile":      ((224, 224, 220), 0.88, 0.00, (0.16, 0.16, 0.15)),
        "mcr_desk_walnut":    ((108, 74,  44),  0.46, 0.00, None),
        "mcr_chair_fabric":   ((38,  46,  62),  0.92, 0.00, None),
        "mcr_hazard_yellow":  ((228, 186, 28),  0.34, 0.05, None),
        "mcr_dial_face":      ((238, 236, 228), 0.28, 0.00, (0.14, 0.14, 0.12)),
        "mcr_paper_chart":    ((232, 226, 208), 0.72, 0.00, (0.08, 0.08, 0.06)),
        # Annunciator lightbox alarm tiles (calibrated for clean readability without blinding bloom)
        "mcr_tile_off":       ((44,  48,  52),  0.30, 0.00, (0.015, 0.018, 0.020)),
        "mcr_tile_amber":     ((248, 178, 38),  0.22, 0.00, (0.85, 0.48, 0.06)),
        "mcr_tile_red":       ((235, 36,  30),  0.22, 0.00, (0.95, 0.08, 0.05)),
        "mcr_tile_white":     ((242, 244, 240), 0.22, 0.00, (0.70, 0.70, 0.64)),
        "mcr_tile_green":     ((48,  218, 92),  0.22, 0.00, (0.08, 0.72, 0.16)),
        # CRTs / SPDS telemetry monitors & status indicator lamps
        "mcr_crt_green":      ((12,  42,  22),  0.14, 0.05, (0.08, 0.70, 0.22)),
        "mcr_crt_cyan":       ((10,  36,  48),  0.14, 0.05, (0.06, 0.48, 0.78)),
        "mcr_led_red":        ((220, 28,  24),  0.16, 0.00, (1.15, 0.08, 0.05)),
        "mcr_led_green":      ((32,  215, 72),  0.16, 0.00, (0.08, 1.05, 0.16)),
        "mcr_led_amber":      ((245, 170, 28),  0.16, 0.00, (1.05, 0.52, 0.06)),
        "mcr_led_blue":       ((42,  135, 245), 0.16, 0.00, (0.10, 0.38, 1.15)),
        "mcr_lamp":           ((210, 206, 196), 0.55, 0.00, (1.6, 1.55, 1.42)),
    }

    for nm, (rgb, rough, metal, em) in mcr_specs.items():
        i = make_mi(nm, M_Flat)
        mel.set_material_instance_vector_parameter_value(i, "Color", lin(*rgb))
        mel.set_material_instance_scalar_parameter_value(i, "Rough", rough)
        mel.set_material_instance_scalar_parameter_value(i, "Metal", metal)
        mel.set_material_instance_scalar_parameter_value(i, "Grime", 0.0)
        mel.set_material_instance_scalar_parameter_value(i, "DetailStrength", 0.0)
        if em:
            mel.set_material_instance_vector_parameter_value(i, "Emissive", unreal.LinearColor(em[0], em[1], em[2], 1.0))
        eal.save_loaded_asset(i)
    P("Created %d MCR material instances" % len(mcr_specs))

    # 2) Import cleaned PlantCommon (replaces /Game/PWRSite/Meshes/PlantCommon in-place)
    #    and detailed pwr_mcr (creates /Game/PWRSite/Meshes/pwr_mcr)
    all_paths = []
    all_paths.extend(import_fbx_single("PlantCommon.fbx", "PlantCommon", complex_collision=True))
    all_paths.extend(import_fbx_single("pwr_mcr.fbx", "pwr_mcr", complex_collision=True))

    # 3) Assign all material slots + Complex-as-Simple collision + Lumen cards & save
    mi_cache = {}
    missing = set()
    for p in all_paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        for idx, sm in enumerate(mesh.static_materials):
            sn = str(sm.material_slot_name)
            if sn not in mi_cache:
                mp = "%s/MI_%s.MI_%s" % (MPATH, sn, sn)
                mi_cache[sn] = unreal.load_asset(mp) if eal.does_asset_exist(mp) else None
            if mi_cache[sn]:
                mesh.set_material(idx, mi_cache[sn])
            else:
                missing.add(sn)
        bs = mesh.get_editor_property("body_setup")
        if bs:
            pwr_collision.use_visible_triangles(mesh)
        try:
            ns = mesh.get_editor_property("nanite_settings")
            ns.enabled = False
            mesh.set_editor_property("nanite_settings", ns)
        except Exception:
            pass
        try:
            mesh.set_editor_property("max_lumen_mesh_cards", 32)
        except Exception:
            pass
        eal.save_loaded_asset(mesh, only_if_is_dirty=False)
        P("Saved mesh:", p, "slots:", len(mesh.static_materials))

    P("DONE. Missing material slots:", sorted(missing))
    open(os.path.join(PROJ, "tmp", "ue_mcr.txt"), "w").write("\n".join(LOG))


try:
    run()
except Exception:
    P("EXC", traceback.format_exc())
    open(os.path.join(PROJ, "tmp", "ue_mcr.txt"), "w").write("\n".join(LOG))
