"""Real high-detail 3D vehicle & interior builder (runs inside Blender 5.3).
Replaces procedural boxy car lofts with real sculpted open-licensed 3D vehicles:
  - CARLA 0.9.16 official UE vehicles (CC-BY-4.0):
      sedan   -> Lincoln MKZ 2020
      suv     -> Nissan Patrol 2021
      van     -> Mercedes Sprinter
      coupe   -> Mercedes C-Class Coupe 2020
      muscle  -> Dodge Charger 2020
      police  -> Dodge Charger Police 2020 (black & white cruiser, push bumper, red/blue lightbar, police MDC!)
      compact -> Mini Cooper S 2021
  - Cozu.xyz realistic rigged vehicles (CC-BY-4.0) with CARLA textured cockpits:
      pickup  -> Cozu Crew-Cab Pickup Truck + Nissan Patrol textured wood/leather dash & gauges
      hatch   -> Cozu 5-Door Hatchback + Lincoln MKZ textured cockpit & touchscreen
  - cart      -> Plant electric utility cart with Cozu 3D alloy wheels

Outputs:
  - tex/real_cars/* + tex/real_cars/manifest.json  (all diffuse + normal maps for UE)
  - out/cars_<kind>.fbx                            (all carb_, cardoor_, car_, wheel_, steerwheel_ meshes)
  - out/car_tuning.json                            (exact measured cm coordinates for PWRVehicle.cpp)
"""
import os
import sys
import json
import math
import shutil
import bpy
import bmesh
import mathutils

BDIR = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(BDIR)
if BDIR not in sys.path:
    sys.path.insert(0, BDIR)

import lib
import cars as legacy_cars

ASSETS = os.path.join(PROJ, "assets_3d")
CARLA_DIR = os.path.join(ASSETS, "carla")
COZU_DIR = os.path.join(ASSETS, "cozu")
CART_DIR = os.path.join(ASSETS, "cart")
TEX_OUT = os.path.join(PROJ, "tex", "real_cars")
OUT_DIR = os.path.join(PROJ, "out")
os.makedirs(TEX_OUT, exist_ok=True)
os.makedirs(OUT_DIR, exist_ok=True)

CAR_COLORS_STD = ['car_white', 'car_black', 'car_silver', 'car_red', 'car_blue', 'car_grey', 'car_green']
COLORS_BY_KIND = {
    'sedan':   CAR_COLORS_STD,
    'hatch':   CAR_COLORS_STD,
    'suv':     CAR_COLORS_STD,
    'pickup':  CAR_COLORS_STD,
    'van':     ['car_white'],
    'coupe':   ['car_red', 'car_blue', 'car_orange', 'car_black', 'car_white', 'car_yellow'],
    'muscle':  ['car_black', 'car_red', 'car_blue', 'car_orange', 'car_green', 'car_silver'],
    'police':  ['car_black'],
    'compact': ['car_teal', 'car_white', 'car_red', 'car_blue', 'car_yellow', 'car_silver'],
    'cart':    ['car_white', 'car_yellow'],
}

# Material registry written to tex/real_cars/manifest.json for ue_update_cars_vfx.py
MAT_MANIFEST = {}


def register_atlas_mat(slot_name, diff_file, norm_file=None, rough=0.48, metal=0.08, tint=(1.0, 1.0, 1.0)):
    MAT_MANIFEST[slot_name] = {
        "diff": diff_file,
        "norm": norm_file,
        "rough": rough,
        "metal": metal,
        "tint": list(tint),
    }


def copy_carla_tex(carla_folder, src_rel, dst_name):
    src = os.path.join(CARLA_DIR, carla_folder, "textures", src_rel)
    dst = os.path.join(TEX_OUT, dst_name)
    if os.path.exists(src):
        shutil.copy2(src, dst)
        return dst_name
    print("WARN missing texture:", src)
    return None


def extract_all_textures():
    """Copy CARLA textures & unpack Cozu GLB textures into tex/real_cars/."""
    # CARLA textures
    copy_carla_tex("lincoln_mkz_2020", "T_LicensePlate_d.jpg", "carla_plate_d.jpg")
    register_atlas_mat("carla_plate", "carla_plate_d.jpg", None, rough=0.35, metal=0.15)

    carla_tex_specs = [
        ("carla_lincoln",       "lincoln_mkz_2020",         "M_Interior_Lincoln_d.jpg",              "M_Interior_Lincoln_n.png",              0.45, 0.10),
        ("carla_patrol",        "nissan_patrol_2021",       "T_Interior_NissanPatrol2021_d.jpg",     "T_Interior_NissanPatrol2021_n.png",     0.46, 0.12),
        ("carla_charger",       "dodge_charger_2020",       "T_Interior__DodgeCharger_d.jpg",        "T_Interior__DodgeCharger_n.png",        0.48, 0.08),
        ("carla_charger_props", "dodge_charger_police_2020","M_Props_ChargerCop_d.jpg",              "M_Props_ChargerCop_n.png",              0.38, 0.25),
        ("carla_merc",          "mercedes_coupe_2020",      "M_Interior_d.jpg",                      "M_Interior_n.png",                      0.42, 0.14),
        ("carla_sprinter1",     "mercedes_sprinter",        "T_Details_Sprinter_d.jpg",              "T_Details_Sprinter_n.png",              0.50, 0.10),
        ("carla_sprinter2",     "mercedes_sprinter",        "T_Details2_Sprinter_d.jpg",             "T_Details2_Sprinter_n.png",             0.48, 0.12),
        ("carla_mini",          "mini_cooper_s_2021",       "M_Interior_Mini2021_d.jpg",             "M_Interior_Mini2021_n.png",             0.46, 0.10),
    ]
    for slot, folder, d_fn, n_fn, rgh, met in carla_tex_specs:
        d_out = copy_carla_tex(folder, d_fn, f"{slot}_d.jpg")
        n_out = copy_carla_tex(folder, n_fn, f"{slot}_n.png") if n_fn else None
        register_atlas_mat(slot, d_out, n_out, rough=rgh, metal=met)

    # Cozu embedded GLB textures
    for glb_name, want in [
        ("pickup_truck_lod1.glb", {
            "pickup_truck_palette_basecolor":           "cozu_pickup_palette_d.png",
            "pickup_truck_pickup_truck_liner_basecolor":"cozu_pickup_liner_d.png",
            "pickup_truck_pickup_truck_sidewall_basecolor":"cozu_pickup_rubber_d.png",
            "pickup_truck_pickup_truck_skid_basecolor": "cozu_pickup_skid_d.png",
            "pickup_truck_pickup_truck_skid_normal":    "cozu_pickup_skid_n.png",
            "pickup_truck_pickup_truck_step_basecolor": "cozu_pickup_step_d.png",
        }),
        ("hatchback_lod1.glb", {
            "hatchback_palette_basecolor":              "cozu_hatch_palette_d.png",
        }),
    ]:
        lib.reset_scene()
        bpy.ops.import_scene.gltf(filepath=os.path.join(COZU_DIR, glb_name))
        for im in bpy.data.images:
            for k, dst_fn in want.items():
                if im.name == k or im.name.startswith(k):
                    im.filepath_raw = os.path.join(TEX_OUT, dst_fn)
                    im.file_format = 'PNG'
                    im.save()
                    break

    register_atlas_mat("cozu_pickup_palette", "cozu_pickup_palette_d.png", None, rough=0.45, metal=0.20)
    register_atlas_mat("cozu_pickup_liner",   "cozu_pickup_liner_d.png",   None, rough=0.82, metal=0.02)
    register_atlas_mat("cozu_pickup_rubber",  "cozu_pickup_rubber_d.png",  None, rough=0.86, metal=0.00)
    register_atlas_mat("cozu_pickup_skid",    "cozu_pickup_skid_d.png",    "cozu_pickup_skid_n.png", rough=0.42, metal=0.75)
    register_atlas_mat("cozu_pickup_step",    "cozu_pickup_step_d.png",    None, rough=0.68, metal=0.18)
    register_atlas_mat("cozu_hatch_palette",  "cozu_hatch_palette_d.png",  None, rough=0.42, metal=0.28)
    # Darkened sporty alloy variant for muscle / police / sedan wheels
    register_atlas_mat("cozu_wheel_dark",     "cozu_hatch_palette_d.png",  None, rough=0.34, metal=0.45, tint=(0.45, 0.46, 0.48))

    # Tevy CC0 electric utility/golf cart 2K textures (white + plant fleet yellow + DirectX normal map)
    tevy_src_d = os.path.join(CART_DIR, "tevy_tex", "golf_cart_color.png")
    tevy_src_n = os.path.join(CART_DIR, "tevy_tex", "golf_cart_normal.png")
    if os.path.exists(tevy_src_d):
        import numpy as np
        shutil.copy2(tevy_src_d, os.path.join(TEX_OUT, "tevy_cart_white_d.png"))
        # Build clean plant fleet safety-yellow body variant (recolor ONLY neutral white body UV islands in V < 0.54)
        im_d = bpy.data.images.load(tevy_src_d, check_existing=False)
        w_d, h_d = im_d.size[0], im_d.size[1]
        arr = np.array(im_d.pixels[:], dtype=np.float32).reshape((h_d, w_d, 4))
        # Blender image row 0 is bottom (V=0); body & roof paint islands live at V < 0.54 (rows 0 .. 0.54*h)
        body_rows = int(h_d * 0.545)
        sub = arr[:body_rows, :, :3]
        mx = sub.max(axis=2); mn = sub.min(axis=2)
        mask = (mn > 0.62) & ((mx - mn) < 0.11)
        lum = (0.299 * sub[:, :, 0] + 0.587 * sub[:, :, 1] + 0.114 * sub[:, :, 2])
        # Rich plant safety yellow (sRGB ~ 0.94, 0.74, 0.10) scaled by original AO luminance
        sub[mask, 0] = np.clip(lum[mask] * 1.00, 0.0, 1.0)
        sub[mask, 1] = np.clip(lum[mask] * 0.78, 0.0, 1.0)
        sub[mask, 2] = np.clip(lum[mask] * 0.11, 0.0, 1.0)
        arr[:body_rows, :, :3] = sub
        im_y = bpy.data.images.new("tevy_cart_yellow_tmp", width=w_d, height=h_d, alpha=False)
        im_y.pixels.foreach_set(arr.ravel())
        im_y.filepath_raw = os.path.join(TEX_OUT, "tevy_cart_yellow_d.png")
        im_y.file_format = 'PNG'
        im_y.save()
        bpy.data.images.remove(im_d)
        bpy.data.images.remove(im_y)

        # Flip green channel of glTF OpenGL normal map -> UE DirectX normal map
        n_dst = None
        if os.path.exists(tevy_src_n):
            im_n = bpy.data.images.load(tevy_src_n, check_existing=False)
            im_n.colorspace_settings.name = 'Non-Color'
            wn, hn = im_n.size[0], im_n.size[1]
            narr = np.array(im_n.pixels[:], dtype=np.float32).reshape((hn, wn, 4))
            narr[:, :, 1] = 1.0 - narr[:, :, 1]
            im_no = bpy.data.images.new("tevy_cart_n_tmp", width=wn, height=hn, alpha=False)
            im_no.colorspace_settings.name = 'Non-Color'
            im_no.pixels.foreach_set(narr.ravel())
            im_no.filepath_raw = os.path.join(TEX_OUT, "tevy_cart_n.png")
            im_no.file_format = 'PNG'
            im_no.save()
            bpy.data.images.remove(im_n)
            bpy.data.images.remove(im_no)
            n_dst = "tevy_cart_n.png"

        register_atlas_mat("tevy_cart_white",  "tevy_cart_white_d.png",  n_dst, rough=0.38, metal=0.06)
        register_atlas_mat("tevy_cart_yellow", "tevy_cart_yellow_d.png", n_dst, rough=0.38, metal=0.06)

    with open(os.path.join(TEX_OUT, "manifest.json"), "w") as f:
        json.dump(MAT_MANIFEST, f, indent=2)
    print("Extracted real car textures:", len(MAT_MANIFEST), "atlas materials")


def get_mat(name):
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name)
    return m


def bind_preview_textures():
    """Attach diffuse textures to Blender materials so EEVEE previews look real."""
    for slot, spec in MAT_MANIFEST.items():
        m = bpy.data.materials.get(slot)
        if not m:
            continue
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.inputs["Roughness"].default_value = spec["rough"]
        bsdf.inputs["Metallic"].default_value = spec["metal"]
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        if spec.get("diff"):
            p = os.path.join(TEX_OUT, spec["diff"])
            if os.path.exists(p):
                tex = nt.nodes.new("ShaderNodeTexImage")
                tex.image = bpy.data.images.load(p, check_existing=True)
                nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    # Color preview paints & glass
    paints = {
        "car_white": (0.90, 0.91, 0.93), "car_black": (0.03, 0.035, 0.04),
        "car_silver": (0.62, 0.65, 0.69), "car_red": (0.58, 0.04, 0.05),
        "car_blue": (0.04, 0.14, 0.45), "car_grey": (0.22, 0.24, 0.26),
        "car_green": (0.04, 0.22, 0.10), "car_yellow": (0.85, 0.62, 0.04),
        "car_orange": (0.82, 0.22, 0.03), "car_teal": (0.04, 0.38, 0.42),
        "car_headlight": (0.98, 0.96, 0.90), "car_taillight": (0.75, 0.03, 0.02),
        "car_amber": (0.92, 0.45, 0.02), "car_lightbar_red": (0.95, 0.04, 0.03),
        "car_lightbar_blue": (0.05, 0.25, 0.98),
    }
    for nm, col in paints.items():
        m = bpy.data.materials.get(nm)
        if not m:
            continue
        m.use_nodes = True
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1.0)
            bsdf.inputs["Roughness"].default_value = 0.14
            bsdf.inputs["Metallic"].default_value = 0.25
    mg = bpy.data.materials.get("car_glass")
    if mg:
        mg.use_nodes = True
        bsdf = mg.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = (0.04, 0.07, 0.09, 1.0)
            bsdf.inputs["Roughness"].default_value = 0.03
            bsdf.inputs["Alpha"].default_value = 0.35


def apply_matrix_to_mesh(obj, mat4):
    """Bake a 4x4 transform into mesh vertices and reset object transform to identity."""
    obj.data.transform(mat4)
    obj.matrix_world = mathutils.Matrix.Identity(4)
    obj.data.update()


def join_objects(objs, name):
    """Join a list of Blender MESH objects into a single object with world transforms baked."""
    valid = [o for o in objs if o and o.type == 'MESH' and len(o.data.polygons) > 0]
    if not valid:
        me = bpy.data.meshes.new(name)
        ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob)
        return ob
    # Bake world transforms cleanly
    for o in valid:
        o.data = o.data.copy()
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mathutils.Matrix.Identity(4)
        o.data.transform(mw)
        o.data.update()
    if len(valid) == 1:
        valid[0].name = name
        valid[0].data.name = name
        return valid[0]
    bpy.ops.object.select_all(action='DESELECT')
    for o in valid:
        o.select_set(True)
    bpy.context.view_layer.objects.active = valid[0]
    bpy.ops.object.join()
    res = bpy.context.view_layer.objects.active
    res.name = name
    res.data.name = name
    return res


def clone_obj(src, name, paint_mat_name=None, door_paint_override=None):
    """Duplicate a mesh object and optionally replace 'CAR_PAINT' slot with target paint material."""
    me = src.data.copy()
    me.name = name
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    if paint_mat_name:
        for i, m in enumerate(me.materials):
            if m and m.name == "CAR_PAINT":
                me.materials[i] = get_mat(door_paint_override or paint_mat_name)
    return ob


def cleanup_unused_mats(obj):
    old_idxs = [p.material_index for p in obj.data.polygons]
    used = sorted(set(old_idxs))
    if len(used) == len(obj.data.materials):
        return
    old_mats = list(obj.data.materials)
    remap = {old_i: new_i for new_i, old_i in enumerate(used)}
    new_mats = [old_mats[old_i] for old_i in used]
    obj.data.materials.clear()
    for m in new_mats:
        obj.data.materials.append(m)
    for p, oi in zip(obj.data.polygons, old_idxs):
        p.material_index = remap[oi]


def remap_materials(obj, mapper_fn):
    """Remap every material slot on obj via mapper_fn(old_name) -> new_name, merging duplicates."""
    if not obj or not obj.data.materials:
        return
    old_names = [m.name if m else "" for m in obj.data.materials]
    old_idxs = [p.material_index for p in obj.data.polygons]
    new_names = [mapper_fn(nm) for nm in old_names]
    uniq = []
    idx_map = {}
    for i, nn in enumerate(new_names):
        if nn not in uniq:
            uniq.append(nn)
        idx_map[i] = uniq.index(nn)
    obj.data.materials.clear()
    for nn in uniq:
        obj.data.materials.append(get_mat(nn))
    for p, oi in zip(obj.data.polygons, old_idxs):
        p.material_index = idx_map.get(oi, 0)


def build_cozu_wheel_mesh(source_glb, target_radius, target_width, mat_override=None, name="wheel_tmp"):
    """Load Cozu's sculpted 3D alloy wheel (wheel_front_left), orient outer face to +Y, scale to exact (radius, width)."""
    # Import into temporary objects by tracking existing names
    before = set(bpy.data.objects.keys())
    bpy.ops.import_scene.gltf(filepath=os.path.join(COZU_DIR, source_glb))
    added = [bpy.data.objects[k] for k in bpy.data.objects.keys() if k not in before]
    wfl = None
    for o in added:
        if o.type == 'MESH' and o.name.lower().startswith('wheel_front_left'):
            wfl = o
            break
    if not wfl:
        raise RuntimeError(f"wheel_front_left not found in {source_glb}")
    # Clone wheel mesh with world transform baked + rotated +90Z into PWR frame (+X fwd, +Y left)
    me = wfl.data.copy()
    mw = mathutils.Matrix.Rotation(math.radians(90), 4, 'Z') @ wfl.matrix_world
    me.transform(mw)
    # Remove all temporary imported objects
    for o in added:
        bpy.data.objects.remove(o, do_unlink=True)
    # Center at (0,0,0) and measure radius & width
    xs = [v.co.x for v in me.vertices]
    ys = [v.co.y for v in me.vertices]
    zs = [v.co.z for v in me.vertices]
    cx, cy, cz = (min(xs)+max(xs))/2, (min(ys)+max(ys))/2, (min(zs)+max(zs))/2
    cur_r = max(max(xs)-min(xs), max(zs)-min(zs)) * 0.5
    cur_w = max(ys) - min(ys)
    sx = target_radius / max(1e-4, cur_r)
    sy = target_width / max(1e-4, cur_w)
    M = mathutils.Matrix.Diagonal((sx, sy, sx, 1.0)) @ mathutils.Matrix.Translation((-cx, -cy, -cz))
    me.transform(M)
    me.update()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)

    def _map(mn):
        ml = mn.lower()
        if "rubber" in ml:
            return "cozu_pickup_rubber"
        if mat_override:
            return mat_override
        if "pickup" in source_glb:
            return "cozu_pickup_palette"
        return "cozu_hatch_palette"
    remap_materials(ob, _map)
    return ob


def extract_carla_wheels_and_strip(main_obj, wheel_empties, keep_native_wheel):
    """Remove all baked wheel geometry from main_obj using exact wheel cylinder test (never touching bodywork).
    If keep_native_wheel is True, returns the extracted FL wheel object centered at (0,0,0)."""
    bm = bmesh.new()
    bm.from_mesh(main_obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # Identify bodywork material indices (NEVER delete fender arches!)
    body_mat_idxs = set()
    for i, m in enumerate(main_obj.data.materials):
        if m and ("bodywork" in m.name.lower() or "car_paint" in m.name.lower()):
            body_mat_idxs.add(i)

    # Measure wheel radius from FL empty Z (and verify with vertices near FL)
    wfl_pos = None
    for k, pos in wheel_empties.items():
        if 'front' in k.lower() and ('left' in k.lower() or 'fl' in k.lower()):
            wfl_pos = pos
            break
    if wfl_pos is None:
        wfl_pos = next(iter(wheel_empties.values()))

    # Determine tight wheel cylinder around each empty
    R_est = wfl_pos.z
    # For each wheel center, collect faces whose center AND all verts are inside wheel cylinder and non-bodywork
    fl_faces = []
    del_faces = set()
    for k, wc in wheel_empties.items():
        is_fl = (wc == wfl_pos)
        R_cut = R_est * 1.07
        W_half = 0.21
        for f in bm.faces:
            if f.material_index in body_mat_idxs:
                continue
            fc = f.calc_center_median()
            dx = fc.x - wc.x
            dz = fc.z - wc.z
            dy = abs(fc.y - wc.y)
            if dy < W_half and (dx * dx + dz * dz) < (R_cut * R_cut):
                # Extra safety: verify no vertex shoots way outside the wheel (e.g. underbody floor tray)
                ok = True
                for v in f.verts:
                    if abs(v.co.y - wc.y) > W_half + 0.05 or ((v.co.x - wc.x)**2 + (v.co.z - wc.z)**2) > (R_cut + 0.05)**2:
                        ok = False
                        break
                if ok:
                    del_faces.add(f)
                    if is_fl and keep_native_wheel:
                        fl_faces.append(f)

    wheel_obj = None
    if keep_native_wheel and fl_faces:
        # Build wheel mesh from fl_faces
        bm_w = bmesh.new()
        uv_src = bm.loops.layers.uv.active
        uv_dst = bm_w.loops.layers.uv.new("UVMap") if uv_src else None
        vmap = {}
        for f in fl_faces:
            new_verts = []
            for v in f.verts:
                nv = vmap.get(v.index)
                if nv is None:
                    nv = bm_w.verts.new(v.co - wfl_pos)
                    vmap[v.index] = nv
                new_verts.append(nv)
            try:
                nf = bm_w.faces.new(new_verts)
                nf.material_index = f.material_index
                nf.smooth = f.smooth
                if uv_src and uv_dst:
                    for ls, ld in zip(f.loops, nf.loops):
                        ld[uv_dst].uv = ls[uv_src].uv
            except ValueError:
                pass
        w_me = bpy.data.meshes.new("wheel_native")
        for m in main_obj.data.materials:
            w_me.materials.append(m)
        bm_w.to_mesh(w_me)
        bm_w.free()
        w_me.update()
        wheel_obj = bpy.data.objects.new("wheel_native", w_me)
        bpy.context.scene.collection.objects.link(wheel_obj)
        cleanup_unused_mats(wheel_obj)

    # Delete wheel faces from main body
    if del_faces:
        bmesh.ops.delete(bm, geom=list(del_faces), context='FACES')
    bm.to_mesh(main_obj.data)
    bm.free()
    main_obj.data.update()
    return wheel_obj, wfl_pos


def extract_carla_steering_wheel(main_obj, steer_hint, radius_search=0.16, un_tilt_deg=18.0):
    """Extract the real CARLA steering wheel islands near steer_hint from main_obj, center at (0,0,0),
    un-tilt to vertical YZ plane so C++ TiltPitch=-18 + Roll spins cleanly! Returns (steer_obj, exact_center)."""
    bm = bmesh.new()
    bm.from_mesh(main_obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    body_mat_idxs = {i for i, m in enumerate(main_obj.data.materials)
                     if m and ("bodywork" in m.name.lower() or "car_paint" in m.name.lower())}

    # Connected components by vertex adjacency
    visited = set()
    steer_verts = set()
    steer_faces = set()
    hint = mathutils.Vector(steer_hint)

    for v in bm.verts:
        if v.index in visited:
            continue
        stack = [v]
        comp = []
        visited.add(v.index)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for e in cur.link_edges:
                ov = e.other_vert(cur)
                if ov.index not in visited:
                    visited.add(ov.index)
                    stack.append(ov)
        xs = [c.co.x for c in comp]; ys = [c.co.y for c in comp]; zs = [c.co.z for c in comp]
        ctr = mathutils.Vector(((min(xs)+max(xs))/2, (min(ys)+max(ys))/2, (min(zs)+max(zs))/2))
        sz = (max(xs)-min(xs), max(ys)-min(ys), max(zs)-min(zs))
        if (ctr - hint).length < radius_search and ctr.x <= hint.x + 0.085 and max(sz) < 0.48 and sz[0] < 0.30:
            # Make sure it's not bodywork
            cfaces = {f for c in comp for f in c.link_faces}
            if any(f.material_index in body_mat_idxs for f in cfaces):
                continue
            steer_verts.update(comp)
            steer_faces.update(cfaces)

    if len(steer_faces) < 20:
        bm.free()
        return None, hint

    # Exact center of extracted steering wheel
    xs = [v.co.x for v in steer_verts]; ys = [v.co.y for v in steer_verts]; zs = [v.co.z for v in steer_verts]
    exact_ctr = mathutils.Vector(((min(xs)+max(xs))/2, (min(ys)+max(ys))/2, (min(zs)+max(zs))/2))

    # Build steering wheel mesh centered at (0,0,0) and un-tilted around Y so it sits vertical in YZ plane.
    # In CARLA (+X forward, +Z up), top of steering wheel tilts forward (+X) by ~18 deg (rotation +18 deg about Y).
    # Un-tilting by -18 deg about Y makes it vertical in YZ; C++ applies TiltPitch=-18 in UE (which tilts top toward +X).
    untilt = mathutils.Matrix.Rotation(math.radians(-un_tilt_deg), 4, 'Y')
    bm_s = bmesh.new()
    uv_src = bm.loops.layers.uv.active
    uv_dst = bm_s.loops.layers.uv.new("UVMap") if uv_src else None
    vmap = {}
    for f in steer_faces:
        nvs = []
        for v in f.verts:
            nv = vmap.get(v.index)
            if nv is None:
                nv = bm_s.verts.new(untilt @ (v.co - exact_ctr))
                vmap[v.index] = nv
            nvs.append(nv)
        try:
            nf = bm_s.faces.new(nvs)
            nf.material_index = f.material_index
            nf.smooth = True
            if uv_src and uv_dst:
                for ls, ld in zip(f.loops, nf.loops):
                    ld[uv_dst].uv = ls[uv_src].uv
        except ValueError:
            pass
    s_me = bpy.data.meshes.new("steer_native")
    for m in main_obj.data.materials:
        s_me.materials.append(m)
    bm_s.to_mesh(s_me)
    bm_s.free()
    s_me.update()
    steer_obj = bpy.data.objects.new("steer_native", s_me)
    bpy.context.scene.collection.objects.link(steer_obj)
    cleanup_unused_mats(steer_obj)

    bmesh.ops.delete(bm, geom=list(steer_faces), context='FACES')
    bm.to_mesh(main_obj.data)
    bm.free()
    main_obj.data.update()
    return steer_obj, exact_ctr


def extract_carla_cockpit_donor(carla_folder, gltf_file, atlas_slot, crop_box, steer_hint):
    """Extract JUST the interior cabin cockpit (dashboard, console, seats, gauges) + steering wheel
    from a CARLA vehicle so it can be grafted cleanly into a Cozu vehicle with blank untextured interior."""
    before = set(bpy.data.objects.keys())
    bpy.ops.import_scene.gltf(filepath=os.path.join(CARLA_DIR, carla_folder, gltf_file))
    added = [bpy.data.objects[k] for k in bpy.data.objects.keys() if k not in before]
    meshes = [o for o in added if o.type == 'MESH']
    main = max(meshes, key=lambda o: len(o.data.polygons))

    # Extract steering wheel first
    steer_obj, steer_ctr = extract_carla_steering_wheel(main, steer_hint, radius_search=0.18, un_tilt_deg=18.0)

    # Crop main mesh to interior-only faces strictly inside crop_box (x0,x1,y0,y1,z0,z1) & non-bodywork
    x0, x1, y0, y1, z0, z1 = crop_box
    body_mat_idxs = {i for i, m in enumerate(main.data.materials)
                     if m and ("bodywork" in m.name.lower() or "plate" in m.name.lower() or "glass" in m.name.lower())}
    bm = bmesh.new()
    bm.from_mesh(main.data)
    bm.faces.ensure_lookup_table()
    keep = set()
    for f in bm.faces:
        if f.material_index in body_mat_idxs:
            continue
        ok = True
        for v in f.verts:
            if not (x0 <= v.co.x <= x1 and y0 <= v.co.y <= y1 and z0 <= v.co.z <= z1):
                ok = False
                break
        if ok:
            keep.add(f)
    del_f = [f for f in bm.faces if f not in keep]
    if del_f:
        bmesh.ops.delete(bm, geom=del_f, context='FACES')
    me = bpy.data.meshes.new("donor_cockpit")
    for m in main.data.materials:
        me.materials.append(m)
    bm.to_mesh(me)
    bm.free()
    me.update()
    cockpit_obj = bpy.data.objects.new("donor_cockpit", me)
    bpy.context.scene.collection.objects.link(cockpit_obj)

    for o in added:
        bpy.data.objects.remove(o, do_unlink=True)

    remap_materials(cockpit_obj, lambda _: atlas_slot)
    if steer_obj:
        remap_materials(steer_obj, lambda _: atlas_slot)
    return cockpit_obj, steer_obj, steer_ctr


def classify_carla_door_empty(name):
    el = name.lower()
    if 'door' not in el:
        return None
    is_f = ('front' in el or 'fl' in el or 'fr' in el or el in ('door_l', 'door_r'))
    is_r = ('rear' in el or 'back' in el or 'rl' in el or 'rr' in el)
    is_l = ('left' in el or 'fl' in el or 'rl' in el or el.endswith('_l'))
    is_ri = ('right' in el or 'fr' in el or 'rr' in el or el.endswith('_r'))
    if is_r:
        return 'RL' if is_l else ('RR' if is_ri else None)
    if is_f:
        return 'FL' if is_l else ('FR' if is_ri else None)
    return None


def classify_carla_door_mesh(name):
    nm = name.lower()
    if 'door' not in nm:
        return None
    is_glass = ('glass' in nm) or any(t in nm for t in ('_ext1', '_ext2', '_int1', '_int2'))
    is_light = 'light' in nm
    # Keep only Ext1 for door glass!
    if is_glass and ('ext2' in nm or 'int1' in nm or 'int2' in nm):
        return ('DROP', None)
    is_r = ('rear' in nm or 'back' in nm or '_rl' in nm or '_rr' in nm or '_lr' in nm or 'doorrl' in nm or 'doorrr' in nm)
    is_l = ('_l' in nm or 'doorl' in nm or 'doorfl' in nm or 'doorrl' in nm or '_lf' in nm or '_lr' in nm or 'fl_' in nm or 'rl_' in nm or 'left' in nm)
    is_ri = ('_r' in nm or 'doorr' in nm or 'doorfr' in nm or 'doorrr' in nm or '_rf' in nm or '_rr' in nm or 'fr_' in nm or 'rr_' in nm or 'right' in nm)
    # Disambiguate _lr (left rear) / _rl (rear left) which contain both _l and _r
    if '_lr' in nm or '_rl' in nm or 'doorrl' in nm or 'back_l' in nm or 'rear' in nm and 'doorl' in nm:
        side = 'RL'
    elif '_rr' in nm or 'doorrr' in nm or 'back_r' in nm or 'rear' in nm and 'doorr' in nm:
        side = 'RR'
    elif '_lf' in nm or '_fl' in nm or 'doorfl' in nm or 'front_l' in nm or ('doorl' in nm and not is_r):
        side = 'FL'
    elif '_rf' in nm or '_fr' in nm or 'doorfr' in nm or 'front_r' in nm or ('doorr' in nm and not is_r):
        side = 'FR'
    else:
        side = ('RL' if is_r else 'FL') if (is_l and not is_ri) else (('RR' if is_r else 'FR') if is_ri else None)
    kind = 'GLASS' if is_glass else ('LIGHT' if is_light else 'PANEL')
    return (kind, side)


def build_carla_kind(kind, cfg):
    """Build (base_body, base_door_l, wheel_obj, steer_obj, tuning_dict) for a CARLA 2020/2021 vehicle."""
    lib.reset_scene()
    gltf_path = os.path.join(CARLA_DIR, cfg["folder"], cfg["gltf"])
    bpy.ops.import_scene.gltf(filepath=gltf_path)

    # Gather empties
    wheel_empties = {}
    door_empties = {}
    for o in bpy.data.objects:
        if o.type == 'EMPTY':
            nl = o.name.lower()
            if 'wheel' in nl:
                wheel_empties[o.name] = o.matrix_world.translation.copy()
            elif 'door' in nl:
                tag = classify_carla_door_empty(o.name)
                if tag:
                    door_empties[tag] = o.matrix_world.translation.copy()

    meshes = [o for o in bpy.data.objects if o.type == 'MESH']
    main_obj = max(meshes, key=lambda o: len(o.data.polygons))

    # 1) Strip baked wheels from main_obj (+ extract native wheel if requested)
    wheel_obj, wfl_pos = extract_carla_wheels_and_strip(main_obj, wheel_empties, cfg["native_wheel"])

    # Measure wheel positions
    wfr = next((v for k, v in wheel_empties.items() if 'front' in k.lower() and ('right' in k.lower() or 'fr' in k.lower())), None)
    wrl = next((v for k, v in wheel_empties.items() if 'rear' in k.lower() and ('left' in k.lower() or 'rl' in k.lower())), None)
    wheel_r = wfl_pos.z
    wheel_w = cfg.get("wheel_width", 0.25)

    # If using Cozu 3D alloy wheel instead of CARLA flat-disc hubcap, build it now!
    if wheel_obj is None:
        wheel_obj = build_cozu_wheel_mesh(
            cfg.get("wheel_glb", "hatchback_lod1.glb"),
            target_radius=wheel_r,
            target_width=wheel_w,
            mat_override=cfg.get("wheel_mat"),
            name="wheel_" + kind,
        )

    # 2) Extract real CARLA steering wheel from main_obj
    steer_obj, steer_ctr = extract_carla_steering_wheel(
        main_obj, cfg["steer_hint"],
        radius_search=cfg.get("steer_radius", 0.18),
        un_tilt_deg=18.0,
    )

    # 3) Sort all other meshes: keep only Ext1/Glass1, attach FL door + FL door glass to door_l_parts, everything else to body_parts
    body_parts = [main_obj]
    door_l_parts = []
    drop_objs = []

    for o in meshes:
        if o == main_obj:
            continue
        nl = o.name.lower()
        dc = classify_carla_door_mesh(o.name)
        if dc is not None:
            dk, side = dc
            if dk == 'DROP':
                drop_objs.append(o)
                continue
            # Snap detached door panel (whose origin is at 0,0,0) to its exact Door_* empty!
            if dk == 'PANEL' and side in door_empties and o.matrix_world.translation.length < 0.05:
                o.location = door_empties[side]
                bpy.context.view_layer.update()
            # Police Charger: make ALL 4 doors (FR, RL, RR + FL) crisp white on the black cruiser body!
            if kind == "police" and dk == 'PANEL' and side in ('FR', 'RL', 'RR'):
                remap_materials(o, lambda mn: "POLICE_WHITE_DOOR" if "bodywork" in mn.lower() else mn)
            if side == 'FL':
                door_l_parts.append(o)
            else:
                body_parts.append(o)
            continue

        # Body glass: keep only single outer shell (Ext1 / Glass1), drop Ext2 / Int1 / Int2 / Glass2 / Glass3 / Glass4
        if 'glass' in nl:
            if any(bad in nl for bad in ('ext2', 'int1', 'int2', 'glass2', 'glass3', 'glass4', 'fakeglass')):
                drop_objs.append(o)
                continue
        body_parts.append(o)

    for o in drop_objs:
        bpy.data.objects.remove(o, do_unlink=True)

    # Police Charger special: split lightbar siren mesh into red (left +Y) & blue (right -Y) before joining!
    if kind == "police":
        for o in body_parts:
            if any(m and "siren" in m.name.lower() for m in o.data.materials):
                red_m = get_mat("car_lightbar_red")
                blue_m = get_mat("car_lightbar_blue")
                ri = len(o.data.materials); o.data.materials.append(red_m)
                bi = len(o.data.materials); o.data.materials.append(blue_m)
                siren_idxs = {i for i, m in enumerate(o.data.materials) if m and "siren" in m.name.lower()}
                for p in o.data.polygons:
                    if p.material_index in siren_idxs:
                        cy = sum(o.data.vertices[vi].co.y for vi in p.vertices) / len(p.vertices)
                        p.material_index = ri if cy >= 0.0 else bi

    # Join body and FL door
    base_body = join_objects(body_parts, "base_body_" + kind)
    base_door_l = join_objects(door_l_parts, "base_door_" + kind)

    # Remap materials cleanly!
    atlas = cfg["atlas"]
    is_police = (kind == "police")

    def map_carla_mat(mn):
        ml = mn.lower()
        if mn == "POLICE_WHITE_DOOR":
            return "car_white"
        if mn in ("car_lightbar_red", "car_lightbar_blue"):
            return mn
        if "plate" in ml:
            return "carla_plate"
        if "headlamp" in ml:
            return "car_headlight"
        if "taillamp" in ml:
            return "car_taillight"
        if "glass" in ml:
            return "car_glass"
        if "props" in ml and is_police:
            return "carla_charger_props"
        if "details2" in ml and kind == "van":
            return "carla_sprinter2"
        if "bodywork" in ml:
            # Police Charger: main body is black, doors are white (classic black & white cruiser!)
            return "CAR_PAINT"
        if "dummy_material" in ml:
            return "car_headlight"
        return atlas

    remap_materials(base_body, map_carla_mat)
    remap_materials(base_door_l, map_carla_mat)
    if cfg["native_wheel"]:
        remap_materials(wheel_obj, map_carla_mat)
    if steer_obj:
        remap_materials(steer_obj, map_carla_mat)

    # Uniform scale + ground Z=0
    sc = cfg["scale"]
    # Compute ground shift so wheel bottoms rest right at Z = 0
    z_shift = -(wfl_pos.z - wheel_r)  # usually ~0.0
    S = mathutils.Matrix.Diagonal((sc, sc, sc, 1.0)) @ mathutils.Matrix.Translation((0.0, 0.0, z_shift))

    apply_matrix_to_mesh(base_body, S)
    apply_matrix_to_mesh(base_door_l, S)
    apply_matrix_to_mesh(wheel_obj, mathutils.Matrix.Diagonal((sc, sc, sc, 1.0)))
    if steer_obj:
        sw_sc = sc * cfg.get("steer_scale", 1.0)
        apply_matrix_to_mesh(steer_obj, mathutils.Matrix.Diagonal((sw_sc, sw_sc, sw_sc, 1.0)))
    else:
        sw_mb = legacy_cars.steerwheel(kind)
        sw_mb.name = "steerwheel_" + kind
        steer_obj = sw_mb.to_obj()

    # Pivot base_door_l at its front hinge (hinge_x, hinge_y, 0.0) so DoorHingeLocal = (hx, -hy, 0) in UE!
    hinge_fl = door_empties.get('FL', mathutils.Vector((0.90, 0.88, 0.85)))
    hinge_scaled = S @ hinge_fl
    hinge_pivot = mathutils.Vector((hinge_scaled.x, hinge_scaled.y, 0.0))
    apply_matrix_to_mesh(base_door_l, mathutils.Matrix.Translation(-hinge_pivot))

    # Measure final scaled tuning coordinates (in UE cm: X fwd, Y=-Blender_Y right, Z up!)
    wfl_s = S @ wfl_pos
    wrl_s = S @ (wrl if wrl else mathutils.Vector((-wfl_pos.x, wfl_pos.y, wfl_pos.z)))
    steer_s = S @ steer_ctr
    bb = [mathutils.Vector(c) for c in base_body.bound_box]
    min_x = min(v.x for v in bb); max_x = max(v.x for v in bb)
    min_y = min(v.y for v in bb); max_y = max(v.y for v in bb)
    max_z = max(v.z for v in bb)

    # Driver eye position: directly behind steering wheel along -X, slightly above rim top!
    eye_dx, eye_dz = cfg.get("eye_offset", (-0.58, 0.24))
    eye_b = mathutils.Vector((steer_s.x + eye_dx, steer_s.y, steer_s.z + eye_dz))
    seat_b = mathutils.Vector((eye_b.x + 0.12, eye_b.y, eye_b.z - 0.44))

    tuning = {
        "kind": kind,
        "WheelFrontX": round(wfl_s.x * 100.0, 2),
        "WheelRearX": round(wrl_s.x * 100.0, 2),
        "WheelTrackY": round(abs(wfl_s.y) * 100.0, 2),
        "WheelRadiusCm": round(wheel_r * sc * 100.0, 2),
        "HullHalfExtents": [round((max_x - min_x) * 50.0, 1), round((max_y - min_y) * 50.0, 1), round(max_z * 40.0, 1)],
        "DoorHingeLocal": [round(hinge_pivot.x * 100.0, 2), round(-hinge_pivot.y * 100.0, 2), 0.0],
        "SteerWheelRelPos": [round(steer_s.x * 100.0, 2), round(-steer_s.y * 100.0, 2), round(steer_s.z * 100.0, 2)],
        "DriverEyeRelPos": [round(eye_b.x * 100.0, 2), round(-eye_b.y * 100.0, 2), round(eye_b.z * 100.0, 2)],
        "DriverSeatLocalPos": [round(seat_b.x * 100.0, 2), round(-seat_b.y * 100.0, 2), round(seat_b.z * 100.0, 2)],
        "BlenderSteer": [round(steer_s.x, 3), round(steer_s.y, 3), round(steer_s.z, 3)],
        "BlenderEye": [round(eye_b.x, 3), round(eye_b.y, 3), round(eye_b.z, 3)],
        "BlenderHinge": [round(hinge_pivot.x, 3), round(hinge_pivot.y, 3), 0.0],
        "BlenderWheels": [
            [round(wfl_s.x, 3), round(wfl_s.y, 3), round(wheel_r * sc, 3)],
            [round(wfl_s.x, 3), round(-wfl_s.y, 3), round(wheel_r * sc, 3)],
            [round(wrl_s.x, 3), round(wfl_s.y, 3), round(wheel_r * sc, 3)],
            [round(wrl_s.x, 3), round(-wfl_s.y, 3), round(wheel_r * sc, 3)],
        ],
    }
    return base_body, base_door_l, wheel_obj, steer_obj, tuning


def strip_box_faces(obj, box_bounds, only_mat_substr=None):
    """Remove interior faces whose vertices all fall inside box_bounds (x0,x1,y0,y1,z0,z1)."""
    x0, x1, y0, y1, z0, z1 = box_bounds
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    allowed = None
    if only_mat_substr:
        allowed = {i for i, m in enumerate(obj.data.materials) if m and only_mat_substr in m.name.lower()}
    del_f = []
    for f in bm.faces:
        if allowed is not None and f.material_index not in allowed:
            continue
        if all(x0 <= v.co.x <= x1 and y0 <= v.co.y <= y1 and z0 <= v.co.z <= z1 for v in f.verts):
            del_f.append(f)
    if del_f:
        bmesh.ops.delete(bm, geom=del_f, context='FACES')
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


def build_cozu_kind(kind, cfg):
    """Build (base_body, base_door_l, wheel_obj, steer_obj, tuning_dict) for Cozu Pickup / Hatchback
    with grafted CARLA textured cockpit & steering wheel!"""
    lib.reset_scene()
    bpy.ops.import_scene.gltf(filepath=os.path.join(COZU_DIR, cfg["glb"]))

    # Rotate entire Cozu scene +90Z so +X is forward, +Y is left, +Z is up!
    rot90 = mathutils.Matrix.Rotation(math.radians(90), 4, 'Z')
    meshes = [o for o in bpy.data.objects if o.type == 'MESH']

    body_parts = []
    door_l_obj = None
    wfl_obj = None
    wrl_pos = None
    wfl_pos = None
    hinge_fl = None
    drop = []

    for o in meshes:
        nl = o.name.lower()
        if nl == 'wheel_front_left':
            wfl_obj = o
            wfl_pos = rot90 @ o.matrix_world.translation
            continue
        if nl == 'wheel_rear_left':
            wrl_pos = rot90 @ o.matrix_world.translation
            drop.append(o)
            continue
        if nl in ('wheel_front_right', 'wheel_rear_right', 'steering_wheel'):
            drop.append(o)
            continue
        # Drop tiny hidden suspension cables/dampers/knuckles/springs for clean fast meshes (keep rear axle & body!)
        if any(k in nl for k in ('cable_', 'damper_', 'spring_', 'arm_front_', 'knuckle_', 'carrier_')):
            drop.append(o)
            continue
        if nl == 'door_front_left':
            door_l_obj = o
            hinge_fl = rot90 @ o.matrix_world.translation
            continue
        body_parts.append(o)

    for o in drop:
        bpy.data.objects.remove(o, do_unlink=True)

    # Bake rot90 into body_parts, door_l_obj, wfl_obj
    for o in body_parts + [door_l_obj, wfl_obj]:
        if o:
            mw = rot90 @ o.matrix_world
            o.parent = None
            o.matrix_world = mathutils.Matrix.Identity(4)
            o.data = o.data.copy()
            o.data.transform(mw)
            o.data.update()

    # Center wheel at (0,0,0) and measure radius
    w_xs = [v.co.x for v in wfl_obj.data.vertices]
    w_ys = [v.co.y for v in wfl_obj.data.vertices]
    w_zs = [v.co.z for v in wfl_obj.data.vertices]
    w_ctr = mathutils.Vector(((min(w_xs)+max(w_xs))/2, (min(w_ys)+max(w_ys))/2, (min(w_zs)+max(w_zs))/2))
    wheel_r = (max(w_zs) - min(w_zs)) * 0.5
    apply_matrix_to_mesh(wfl_obj, mathutils.Matrix.Translation(-w_ctr))
    wfl_obj.name = "wheel_" + kind

    base_body = join_objects(body_parts, "base_body_" + kind)
    base_door_l = door_l_obj
    base_door_l.name = "base_door_" + kind

    # Remap Cozu materials
    def map_cozu_mat(mn):
        ml = mn.lower()
        if "paint" in ml:
            return "CAR_PAINT"
        if "glass" in ml or "lens_clear" in ml:
            return "car_glass"
        if "headlamp" in ml or "drl" in ml or "led_diffuser" in ml or "reverse" in ml:
            return "car_headlight"
        if "tail" in ml or "brake" in ml or "red_optic" in ml:
            return "car_taillight"
        if "turn" in ml:
            return "car_amber"
        if "liner" in ml:
            return "cozu_pickup_liner"
        if "rubber" in ml:
            return "cozu_pickup_rubber"
        if "skid" in ml:
            return "cozu_pickup_skid"
        if "step" in ml:
            return "cozu_pickup_step"
        if "pickup" in kind:
            return "cozu_pickup_palette"
        return "cozu_hatch_palette"

    remap_materials(base_body, map_cozu_mat)
    remap_materials(base_door_l, map_cozu_mat)
    remap_materials(wfl_obj, map_cozu_mat)

    # Strip Cozu's blank untextured grey dash inside the cabin & graft real CARLA textured cockpit!
    strip_box_faces(base_body, cfg["strip_dash_box"], only_mat_substr="palette")

    donor_cfg = cfg["donor"]
    cockpit_obj, steer_obj, donor_steer_ctr = extract_carla_cockpit_donor(
        donor_cfg["folder"], donor_cfg["gltf"], donor_cfg["atlas"],
        donor_cfg["crop_box"], donor_cfg["steer_hint"],
    )
    # Transform donor cockpit & steering wheel into Cozu cabin
    ds = donor_cfg["scale"]
    dt = donor_cfg["translate"]
    M_donor = mathutils.Matrix.Translation(dt) @ mathutils.Matrix.Diagonal((ds[0], ds[1], ds[2], 1.0))
    apply_matrix_to_mesh(cockpit_obj, M_donor)
    steer_pos = M_donor @ donor_steer_ctr
    if steer_obj:
        s_avg = (ds[0] + ds[1] + ds[2]) / 3.0
        apply_matrix_to_mesh(steer_obj, mathutils.Matrix.Diagonal((s_avg, s_avg, s_avg, 1.0)))
    else:
        sw_mb = legacy_cars.steerwheel(kind)
        sw_mb.name = "steerwheel_" + kind
        steer_obj = sw_mb.to_obj()

    base_body = join_objects([base_body, cockpit_obj], "base_body_" + kind)

    # Pivot driver door at (hinge_x, hinge_y, 0)
    hinge_pivot = mathutils.Vector((hinge_fl.x, hinge_fl.y, 0.0))
    apply_matrix_to_mesh(base_door_l, mathutils.Matrix.Translation(-hinge_pivot))

    bb = [mathutils.Vector(c) for c in base_body.bound_box]
    min_x = min(v.x for v in bb); max_x = max(v.x for v in bb)
    min_y = min(v.y for v in bb); max_y = max(v.y for v in bb)
    max_z = max(v.z for v in bb)

    eye_dx, eye_dz = cfg.get("eye_offset", (-0.55, 0.24))
    eye_b = mathutils.Vector((steer_pos.x + eye_dx, steer_pos.y, steer_pos.z + eye_dz))
    seat_b = mathutils.Vector((eye_b.x + 0.12, eye_b.y, eye_b.z - 0.44))

    tuning = {
        "kind": kind,
        "WheelFrontX": round(w_ctr.x * 100.0, 2),
        "WheelRearX": round(wrl_pos.x * 100.0, 2),
        "WheelTrackY": round(abs(w_ctr.y) * 100.0, 2),
        "WheelRadiusCm": round(wheel_r * 100.0, 2),
        "HullHalfExtents": [round((max_x - min_x) * 50.0, 1), round((max_y - min_y) * 50.0, 1), round(max_z * 40.0, 1)],
        "DoorHingeLocal": [round(hinge_pivot.x * 100.0, 2), round(-hinge_pivot.y * 100.0, 2), 0.0],
        "SteerWheelRelPos": [round(steer_pos.x * 100.0, 2), round(-steer_pos.y * 100.0, 2), round(steer_pos.z * 100.0, 2)],
        "DriverEyeRelPos": [round(eye_b.x * 100.0, 2), round(-eye_b.y * 100.0, 2), round(eye_b.z * 100.0, 2)],
        "DriverSeatLocalPos": [round(seat_b.x * 100.0, 2), round(-seat_b.y * 100.0, 2), round(seat_b.z * 100.0, 2)],
        "BlenderSteer": [round(steer_pos.x, 3), round(steer_pos.y, 3), round(steer_pos.z, 3)],
        "BlenderEye": [round(eye_b.x, 3), round(eye_b.y, 3), round(eye_b.z, 3)],
        "BlenderHinge": [round(hinge_pivot.x, 3), round(hinge_pivot.y, 3), 0.0],
        "BlenderWheels": [
            [round(w_ctr.x, 3), round(w_ctr.y, 3), round(wheel_r, 3)],
            [round(w_ctr.x, 3), round(-w_ctr.y, 3), round(wheel_r, 3)],
            [round(wrl_pos.x, 3), round(w_ctr.y, 3), round(wheel_r, 3)],
            [round(wrl_pos.x, 3), round(-w_ctr.y, 3), round(wheel_r, 3)],
        ],
    }
    return base_body, base_door_l, wfl_obj, steer_obj, tuning


def assemble_full_static_car(name, body_obj, door_obj, wheel_obj, steer_obj, tuning):
    """Merge body + closed FL door + 4 wheels + steering wheel into one static/traffic car mesh."""
    parts = [clone_obj(body_obj, name + "_b")]
    # Closed driver door at hinge
    d = clone_obj(door_obj, name + "_d")
    hx, hy, hz = tuning["BlenderHinge"]
    apply_matrix_to_mesh(d, mathutils.Matrix.Translation((hx, hy, hz)))
    parts.append(d)
    # 4 wheels
    for idx, (wx, wy, wz) in enumerate(tuning["BlenderWheels"]):
        w = clone_obj(wheel_obj, f"{name}_w{idx}")
        rot = mathutils.Matrix.Rotation(math.pi if wy < 0 else 0.0, 4, 'Z')
        apply_matrix_to_mesh(w, mathutils.Matrix.Translation((wx, wy, wz)) @ rot)
        parts.append(w)
    # Steering wheel tilted +18 deg about Y (matches UE TiltPitch=-18!) at steer position
    sw = clone_obj(steer_obj, name + "_sw")
    sx, sy, sz = tuning["BlenderSteer"]
    tilt = mathutils.Matrix.Rotation(math.radians(18.0), 4, 'Y')
    apply_matrix_to_mesh(sw, mathutils.Matrix.Translation((sx, sy, sz)) @ tilt)
    parts.append(sw)
    return join_objects(parts, name)


def render_preview_pair(kind, full_car_obj, tuning, preview_dir):
    """Render both a 3/4 exterior shot and a 1st-person driver cockpit shot in Blender EEVEE."""
    bind_preview_textures()
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_EEVEE'
    scene.render.resolution_x = 960
    scene.render.resolution_y = 540
    world = bpy.data.worlds.new('PW')
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get('Background')
    if bg:
        bg.inputs[0].default_value = (0.68, 0.78, 0.92, 1.0)
        bg.inputs[1].default_value = 1.65
    sun_d = bpy.data.lights.new('Sun', 'SUN'); sun_d.energy = 3.5
    sun_o = bpy.data.objects.new('Sun', sun_d); scene.collection.objects.link(sun_o)
    sun_o.rotation_euler = (math.radians(45), math.radians(15), math.radians(-35))
    cam_d = bpy.data.cameras.new('Cam'); cam_d.clip_start = 0.04
    cam_o = bpy.data.objects.new('Cam', cam_d); scene.collection.objects.link(cam_o)
    scene.camera = cam_o

    # Hide everything except full_car_obj
    for o in bpy.data.objects:
        if o.type == 'MESH':
            o.hide_render = (o != full_car_obj)

    bb = [mathutils.Vector(c) for c in full_car_obj.bound_box]
    L = max(v.x for v in bb) - min(v.x for v in bb)
    H = max(v.z for v in bb)
    # 1) Exterior 3/4 view
    cam_d.lens = 36
    cam_o.location = (L * 0.72, L * 0.54, H * 1.10)
    target = mathutils.Vector((0.0, 0.0, H * 0.48))
    cam_o.rotation_euler = (target - cam_o.location).to_track_quat('-Z', 'Y').to_euler()
    scene.render.filepath = os.path.join(preview_dir, f"{kind}_ext.png")
    bpy.ops.render.render(write_still=True)

    # 2) Exact 1st-person driver eye interior view!
    ex, ey, ez = tuning["BlenderEye"]
    sx, sy, sz = tuning["BlenderSteer"]
    cam_d.lens = 20
    cam_o.location = (ex, ey, ez)
    look = mathutils.Vector((sx + 0.85, sy - 0.14, sz - 0.06))
    cam_o.rotation_euler = (look - cam_o.location).to_track_quat('-Z', 'Y').to_euler()
    scene.render.filepath = os.path.join(preview_dir, f"{kind}_int.png")
    bpy.ops.render.render(write_still=True)


VEHICLE_SPECS = {
    "sedan": {
        "type": "carla",
        "folder": "lincoln_mkz_2020",
        "gltf": "vehicle.lincoln.mkz_2020.gltf",
        "atlas": "carla_lincoln",
        "scale": 1.00,
        "native_wheel": False,
        "wheel_glb": "hatchback_lod1.glb",
        "wheel_width": 0.24,
        "steer_hint": (0.558, 0.373, 0.910),
        "eye_offset": (-0.54, 0.24),
        "preview_color": "car_blue",
    },
    "suv": {
        "type": "carla",
        "folder": "nissan_patrol_2021",
        "gltf": "vehicle.nissan.patrol_2021.gltf",
        "atlas": "carla_patrol",
        "scale": 0.90,
        "native_wheel": True,
        "steer_hint": (0.635, 0.455, 1.315),
        "eye_offset": (-0.56, 0.24),
        "preview_color": "car_silver",
    },
    "van": {
        "type": "carla",
        "folder": "mercedes_sprinter",
        "gltf": "vehicle.mercedes.sprinter.gltf",
        "atlas": "carla_sprinter1",
        "scale": 0.90,
        "native_wheel": True,
        "steer_hint": (1.362, 0.531, 1.410),
        "eye_offset": (-0.52, 0.30),
        "preview_color": "car_white",
    },
    "coupe": {
        "type": "carla",
        "folder": "mercedes_coupe_2020",
        "gltf": "vehicle.mercedes.coupe_2020.gltf",
        "atlas": "carla_merc",
        "scale": 0.98,
        "native_wheel": True,
        "steer_hint": (0.436, 0.372, 0.925),
        "eye_offset": (-0.54, 0.25),
        "preview_color": "car_red",
    },
    "muscle": {
        "type": "carla",
        "folder": "dodge_charger_2020",
        "gltf": "vehicle.dodge.charger_2020.gltf",
        "atlas": "carla_charger",
        "scale": 0.96,
        "native_wheel": False,
        "wheel_glb": "hatchback_lod1.glb",
        "wheel_mat": "cozu_wheel_dark",
        "wheel_width": 0.27,
        "steer_hint": (0.435, 0.378, 1.018),
        "steer_radius": 0.11,
        "steer_scale": 1.15,
        "eye_offset": (-0.52, 0.18),
        "preview_color": "car_orange",
    },
    "police": {
        "type": "carla",
        "folder": "dodge_charger_police_2020",
        "gltf": "vehicle.dodge.charger_police_2020.gltf",
        "atlas": "carla_charger",
        "scale": 0.96,
        "native_wheel": False,
        "wheel_glb": "hatchback_lod1.glb",
        "wheel_mat": "cozu_wheel_dark",
        "wheel_width": 0.27,
        "steer_hint": (0.435, 0.378, 1.018),
        "steer_radius": 0.11,
        "steer_scale": 1.15,
        "eye_offset": (-0.52, 0.18),
        "preview_color": "car_black",
    },
    "compact": {
        "type": "carla",
        "folder": "mini_cooper_s_2021",
        "gltf": "vehicle.mini.cooper_s_2021.gltf",
        "atlas": "carla_mini",
        "scale": 0.88,
        "native_wheel": False,
        "wheel_glb": "hatchback_lod1.glb",
        "wheel_width": 0.22,
        "steer_hint": (0.323, 0.404, 1.015),
        "eye_offset": (-0.46, 0.16),
        "preview_color": "car_teal",
    },
    "pickup": {
        "type": "cozu",
        "glb": "pickup_truck_lod1.glb",
        # Strip Cozu's blank grey dashboard inside pickup cabin (strictly inside |Y|<=0.69 so A-pillars stay 100% intact!)
        "strip_dash_box": (0.42, 1.18, -0.69, 0.69, 0.82, 1.42),
        "donor": {
            "folder": "nissan_patrol_2021",
            "gltf": "vehicle.nissan.patrol_2021.gltf",
            "atlas": "carla_patrol",
            # Crop Patrol dashboard + center stack + vents + gauge binnacle (no exterior grille/wheels/doors!)
            "crop_box": (0.35, 1.38, -0.84, 0.84, 0.78, 1.56),
            "steer_hint": (0.635, 0.455, 1.315),
            # Scale Patrol dash (width 1.68m -> 1.44m) and seat forward right behind pickup windshield!
            "scale": (0.86, 0.84, 0.86),
            "translate": (0.04, 0.0, 0.16),
        },
        "eye_offset": (-0.46, 0.22),
        "preview_color": "car_silver",
    },
    "hatch": {
        "type": "cozu",
        "glb": "hatchback_lod1.glb",
        # Strip Cozu's blank grey dash inside hatchback cabin before grafting Lincoln MKZ's touchscreen cockpit!
        "strip_dash_box": (0.15, 1.20, -0.80, 0.80, 0.45, 1.25),
        "donor": {
            "folder": "lincoln_mkz_2020",
            "gltf": "vehicle.lincoln.mkz_2020.gltf",
            "atlas": "carla_lincoln",
            # Crop Lincoln dashboard + center stack + touchscreen + vents + gauge cluster (exclude cream A-pillar stumps!)
            "crop_box": (0.32, 1.22, -0.62, 0.62, 0.54, 1.04),
            "steer_hint": (0.558, 0.373, 0.910),
            # Fit cleanly inside Cozu hatchback cabin (zero A-pillar protrusion!)
            "scale": (0.85, 0.80, 0.88),
            "translate": (-0.08, 0.0, 0.14),
        },
        "eye_offset": (-0.48, 0.22),
        "preview_color": "car_red",
    },
}


def build_tevy_cart():
    """Build real CC0 3D electric plant utility/golf cart from tevy_golf_cart.glb.
    Returns (export_objs, tuning_dict)."""
    lib.reset_scene()
    glb_path = os.path.join(CART_DIR, "tevy_golf_cart.glb")
    bpy.ops.import_scene.gltf(filepath=glb_path)

    # Make unique mesh data copies BEFORE transforming so shared wheel meshes aren't double-transformed!
    scale_f = 1.08
    xf = mathutils.Matrix.Scale(scale_f, 4) @ mathutils.Matrix.Rotation(math.radians(90.0), 4, 'Z')
    mesh_objs = [o for o in bpy.data.objects if o.type == 'MESH']
    for o in mesh_objs:
        o.data = o.data.copy()
        o.data.transform(xf @ o.matrix_world)
        o.matrix_world = mathutils.Matrix.Identity(4)

    body_src = bpy.data.objects.get("golf-cart")
    steer_src = bpy.data.objects.get("steering_wheel_mesh")
    wfl_src = bpy.data.objects.get("wheel_FL_mesh")
    wrl_src = bpy.data.objects.get("wheel_RL_mesh")
    assert body_src and steer_src and wfl_src and wrl_src, "Missing expected meshes in tevy_golf_cart.glb"

    def bounds(o):
        pts = [v.co for v in o.data.vertices]
        mn = [min(p[i] for p in pts) for i in range(3)]
        mx = [max(p[i] for p in pts) for i in range(3)]
        ctr = mathutils.Vector(((mn[0]+mx[0])/2, (mn[1]+mx[1])/2, (mn[2]+mx[2])/2))
        return mn, mx, ctr

    # Measure exact wheels
    wfl_mn, wfl_mx, wfl_ctr = bounds(wfl_src)
    wrl_mn, wrl_mx, wrl_ctr = bounds(wrl_src)
    wheel_r = (wfl_mx[2] - wfl_mn[2]) * 0.5
    wheel_track = (abs(wfl_ctr.y) + abs(wrl_ctr.y)) * 0.5

    # Extract wheel_cart centered at (0, 0, 0)
    wheel_me = wfl_src.data.copy()
    wheel_me.transform(mathutils.Matrix.Translation(-wfl_ctr))
    wheel_me.materials.clear()
    wheel_me.materials.append(get_mat("tevy_cart_white"))
    for p in wheel_me.polygons:
        p.use_smooth = True
    wheel_me.update()
    wheel_obj = bpy.data.objects.new("wheel_cart", wheel_me)
    bpy.context.scene.collection.objects.link(wheel_obj)

    # Extract steerwheel_cart centered at (0, 0, 0) and un-tilted by exact column angle (-53.13 deg around +Y)
    _, _, steer_ctr = bounds(steer_src)
    steer_me = steer_src.data.copy()
    untilt = mathutils.Matrix.Rotation(math.radians(-53.13), 4, 'Y')
    steer_me.transform(untilt @ mathutils.Matrix.Translation(-steer_ctr))
    steer_me.materials.clear()
    steer_me.materials.append(get_mat("tevy_cart_white"))
    for p in steer_me.polygons:
        p.use_smooth = True
    steer_me.update()
    steer_obj = bpy.data.objects.new("steerwheel_cart", steer_me)
    bpy.context.scene.collection.objects.link(steer_obj)

    # Add clean flush 48V EV status display pod on center dash (right of steering column, never blocked!)
    def add_dash_display_pod(me):
        bm = bmesh.new()
        bm.from_mesh(me)
        uv = bm.loops.layers.uv.active or bm.loops.layers.uv.new("UVMap")
        mat_bezel = len(me.materials)
        me.materials.append(get_mat("car_piano_black"))
        mat_disp = len(me.materials)
        me.materials.append(get_mat("car_cart_dash"))

        # Pod center at X=0.585, Y=-0.08, Z=0.985, tilted 34 deg up toward driver (-X)
        # Local basis: right = (0, -1, 0), up_tilted = (sin34, 0, cos34), back_normal = (-cos34, 0, sin34)
        cx, cy, cz = 0.585, -0.08, 0.985
        ang = math.radians(34.0)
        ca, sa = math.cos(ang), math.sin(ang)
        def pt(dx, dy, dz):
            # dx = along back_normal (-X/+Z), dy = right (-Y), dz = up along screen
            return mathutils.Vector((
                cx - dx * ca + dz * sa,
                cy - dy,
                cz + dx * sa + dz * ca,
            ))

        # Sleek thin housing bezel (23cm wide x 9.6cm tall x 2.6cm deep)
        hw, hh, hd = 0.115, 0.048, 0.013
        c0 = [pt(-hd, -hw, -hh), pt(-hd, +hw, -hh), pt(-hd, +hw, +hh), pt(-hd, -hw, +hh)]
        c1 = [pt(+hd, -hw, -hh), pt(+hd, +hw, -hh), pt(+hd, +hw, +hh), pt(+hd, -hw, +hh)]
        v0 = [bm.verts.new(p) for p in c0]
        v1 = [bm.verts.new(p) for p in c1]
        for quad in [
            (v0[0], v0[3], v0[2], v0[1]),  # front (toward hood)
            (v1[0], v1[1], v1[2], v1[3]),  # driver-facing bezel
            (v0[0], v1[0], v1[3], v0[3]),  # left
            (v0[1], v0[2], v1[2], v1[1]),  # right
            (v0[3], v1[3], v1[2], v0[2]),  # top
            (v0[0], v0[1], v1[1], v1[0]),  # bottom
        ]:
            f = bm.faces.new(quad)
            f.material_index = mat_bezel
            f.smooth = False

        # Flush backlit EV display face 1.5mm proud of bezel facing driver (-X/+Z)
        sw_h, sh_h = 0.104, 0.039
        sd = hd + 0.0015
        sv = [
            bm.verts.new(pt(sd, -sw_h, -sh_h)),
            bm.verts.new(pt(sd, +sw_h, -sh_h)),
            bm.verts.new(pt(sd, +sw_h, +sh_h)),
            bm.verts.new(pt(sd, -sw_h, +sh_h)),
        ]
        sf = bm.faces.new(sv)
        sf.material_index = mat_disp
        sf.smooth = False
        uvs = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
        for lp, (u, v) in zip(sf.loops, uvs):
            lp[uv].uv = (u, v)

        bm.to_mesh(me)
        bm.free()
        me.update()

    # Build white & plant-yellow body variants
    b_mn, b_mx, _ = bounds(body_src)
    hull_hx = max(abs(b_mn[0]), abs(b_mx[0]))
    hull_hy = max(abs(b_mn[1]), abs(b_mx[1]))
    hull_hz = (b_mx[2] - 0.0) * 0.5

    # Exact UE-cm tuning (Blender +Y left -> UE -Y left)
    eye_b = mathutils.Vector((steer_ctr.x - 0.52, steer_ctr.y, 1.48))
    seat_b = mathutils.Vector((steer_ctr.x - 0.44, steer_ctr.y, 0.90))
    tuning = {
        "kind": "cart",
        "WheelFrontX": round(wfl_ctr.x * 100.0, 2),
        "WheelRearX": round(wrl_ctr.x * 100.0, 2),
        "WheelTrackY": round(wheel_track * 100.0, 2),
        "WheelRadiusCm": round(wheel_r * 100.0, 2),
        "HullHalfExtents": [round(hull_hx * 100.0, 1), round(hull_hy * 100.0, 1), round(hull_hz * 100.0, 1)],
        "DoorHingeLocal": [52.0, -66.0, 0.0],
        "SteerWheelRelPos": [round(steer_ctr.x * 100.0, 2), round(-steer_ctr.y * 100.0, 2), round(steer_ctr.z * 100.0, 2)],
        "DriverEyeRelPos": [round(eye_b.x * 100.0, 2), round(-eye_b.y * 100.0, 2), round(eye_b.z * 100.0, 2)],
        "DriverSeatLocalPos": [round(seat_b.x * 100.0, 2), round(-seat_b.y * 100.0, 2), round(seat_b.z * 100.0, 2)],
        "BlenderSteer": [round(steer_ctr.x, 3), round(steer_ctr.y, 3), round(steer_ctr.z, 3)],
        "BlenderEye": [round(eye_b.x, 3), round(eye_b.y, 3), round(eye_b.z, 3)],
        "BlenderHinge": [0.52, 0.66, 0.0],
        "BlenderWheels": [
            [round(wfl_ctr.x, 3),  round(wheel_track, 3), round(wheel_r, 3)],
            [round(wfl_ctr.x, 3), -round(wheel_track, 3), round(wheel_r, 3)],
            [round(wrl_ctr.x, 3),  round(wheel_track, 3), round(wheel_r, 3)],
            [round(wrl_ctr.x, 3), -round(wheel_track, 3), round(wheel_r, 3)],
        ],
    }

    export_objs = [wheel_obj, steer_obj]
    gn = legacy_cars.gauge_needle(); gn.name = "gauge_needle"; export_objs.append(gn.to_obj())

    for col_name, atlas_mat in [("car_white", "tevy_cart_white"), ("car_yellow", "tevy_cart_yellow")]:
        b_me = body_src.data.copy()
        b_me.name = f"carb_{col_name}_cart"
        for i, m in enumerate(b_me.materials):
            if m and "glass" in m.name.lower():
                b_me.materials[i] = get_mat("car_glass")
            else:
                b_me.materials[i] = get_mat(atlas_mat)
        add_dash_display_pod(b_me)
        b_obj = bpy.data.objects.new(f"carb_{col_name}_cart", b_me)
        bpy.context.scene.collection.objects.link(b_obj)
        export_objs.append(b_obj)

        # Also assemble static full parked cart (body + 4 wheels + steering wheel)
        # Re-tilt steering wheel by +53.13 around Y for static assembled mesh
        sw_static_me = steer_obj.data.copy()
        sw_static_me.transform(
            mathutils.Matrix.Translation(steer_ctr)
            @ mathutils.Matrix.Rotation(math.radians(53.13), 4, 'Y')
        )
        sw_static = bpy.data.objects.new(f"tmp_sw_{col_name}", sw_static_me)
        bpy.context.scene.collection.objects.link(sw_static)

        pieces = [b_obj.copy(), sw_static]
        pieces[0].data = b_obj.data.copy()
        bpy.context.scene.collection.objects.link(pieces[0])
        for wx, wy, wz in tuning["BlenderWheels"]:
            wo = wheel_obj.copy()
            wo.data = wheel_obj.data.copy()
            rot_w = mathutils.Matrix.Rotation(math.pi, 4, 'Z') if wy < 0 else mathutils.Matrix.Identity(4)
            wo.data.transform(mathutils.Matrix.Translation((wx, wy, wz)) @ rot_w)
            bpy.context.scene.collection.objects.link(wo)
            pieces.append(wo)
        bpy.ops.object.select_all(action='DESELECT')
        for po in pieces:
            po.select_set(True)
        bpy.context.view_layer.objects.active = pieces[0]
        bpy.ops.object.join()
        full_obj = bpy.context.active_object
        full_obj.name = f"car_{col_name}_cart"
        full_obj.data.name = f"car_{col_name}_cart"
        export_objs.append(full_obj)

    # Remove imported raw glTF source objects
    for o in list(bpy.data.objects):
        if o not in export_objs:
            bpy.data.objects.remove(o, do_unlink=True)

    return export_objs, tuning


def build_and_export_all(preview_only=False, kinds_filter=None):
    extract_all_textures()
    all_tuning = {}
    preview_dir = r"C:\Users\caedc\shots\car_verify"
    if preview_only:
        os.makedirs(preview_dir, exist_ok=True)

    target_kinds = kinds_filter or list(VEHICLE_SPECS.keys()) + ["cart"]

    for kind in target_kinds:
        if kind == "cart":
            if preview_only:
                continue
            print("=== Building real 3D vehicle: cart (tevy CC0) ===")
            objs, tuning = build_tevy_cart()
            all_tuning["cart"] = tuning
            print("  tuning:", json.dumps(tuning))
            p = lib.export_fbx(objs, "cars_cart")
            print(f"Exported cart ({len(objs)} meshes) -> {p} ({os.path.getsize(p)//1024} KB)")
            continue

        cfg = VEHICLE_SPECS[kind]
        print(f"=== Building real 3D vehicle: {kind} ({cfg['type']}) ===")
        if cfg["type"] == "carla":
            base_body, base_door_l, wheel_obj, steer_obj, tuning = build_carla_kind(kind, cfg)
        else:
            base_body, base_door_l, wheel_obj, steer_obj, tuning = build_cozu_kind(kind, cfg)
        all_tuning[kind] = tuning
        print("  tuning:", json.dumps(tuning))

        if preview_only:
            pc = cfg.get("preview_color", "car_red")
            door_ov = "car_white" if kind == "police" else None
            b_prev = clone_obj(base_body, f"prev_b_{kind}", pc)
            d_prev = clone_obj(base_door_l, f"prev_d_{kind}", pc, door_paint_override=door_ov)
            full_prev = assemble_full_static_car(f"prev_full_{kind}", b_prev, d_prev, wheel_obj, steer_obj, tuning)
            render_preview_pair(kind, full_prev, tuning, preview_dir)
            continue

        # Full FBX export for all color variants of this kind
        wheel_obj.name = "wheel_" + kind
        wheel_obj.data.name = "wheel_" + kind
        steer_obj.name = "steerwheel_" + kind
        steer_obj.data.name = "steerwheel_" + kind
        export_objs = [wheel_obj, steer_obj]

        for col in COLORS_BY_KIND[kind]:
            door_ov = "car_white" if kind == "police" else None
            b_col = clone_obj(base_body, f"carb_{col}_{kind}", col)
            d_col = clone_obj(base_door_l, f"cardoor_{col}_{kind}", col, door_paint_override=door_ov)
            full_name = "van_white" if (kind == "van" and col == "car_white") else f"car_{col}_{kind}"
            f_col = assemble_full_static_car(full_name, b_col, d_col, wheel_obj, steer_obj, tuning)
            export_objs.extend([b_col, d_col, f_col])

        # Remove uncolored base templates before exporting
        bpy.data.objects.remove(base_body, do_unlink=True)
        bpy.data.objects.remove(base_door_l, do_unlink=True)

        fbx_p = lib.export_fbx(export_objs, f"cars_{kind}")
        print(f"Exported {kind}: {len(export_objs)} meshes -> {fbx_p} ({os.path.getsize(fbx_p)//1024} KB)")

    if not preview_only:
        t_path = os.path.join(OUT_DIR, "car_tuning.json")
        with open(t_path, "w") as f:
            json.dump(all_tuning, f, indent=2)
        print("Wrote tuning table ->", t_path)


if __name__ == "__main__":
    prev = os.environ.get("PWR_CAR_PREVIEW", "0") == "1"
    kf = os.environ.get("PWR_CAR_KINDS", "").strip()
    kinds = [k.strip() for k in kf.split(",") if k.strip()] if kf else None
    build_and_export_all(preview_only=prev, kinds_filter=kinds)
