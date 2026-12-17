import bpy, math, mathutils

MAT_COL = {}


def color_for(name):
    import zlib
    h = zlib.crc32(name.encode()) & 0xFFFFFF
    base = {
        'concrete': (0.55, 0.55, 0.53), 'concrete_worn': (0.45, 0.45, 0.43), 'steel': (0.6, 0.62, 0.65), 'steel_dark': (0.2, 0.2, 0.22),
        'grass': (0.2, 0.4, 0.15), 'asphalt': (0.12, 0.12, 0.13), 'water': (0.1, 0.3, 0.5), 'terrain': (0.35, 0.4, 0.25),
        'glass': (0.2, 0.3, 0.4), 'lamp': (1, 1, 0.8), 'paint_yellow': (0.9, 0.7, 0.05), 'paint_red': (0.8, 0.1, 0.1),
        'car_white': (0.9, 0.9, 0.9), 'car_black': (0.05, 0.05, 0.06), 'car_silver': (0.62, 0.64, 0.66), 'car_red': (0.7, 0.05, 0.05),
        'car_blue': (0.08, 0.2, 0.6), 'car_grey': (0.35, 0.36, 0.38), 'car_green': (0.1, 0.35, 0.15), 'car_glass': (0.1, 0.16, 0.2),
        'rubber': (0.03, 0.03, 0.03), 'paint_black': (0.02, 0.02, 0.02), 'paint_white': (0.95, 0.95, 0.95), 'led_red': (1.0, 0.05, 0.02),
    }
    if name in base:
        return base[name] + (1,)
    return (((h >> 16) & 255) / 255 * 0.7 + 0.15, ((h >> 8) & 255) / 255 * 0.7 + 0.15, (h & 255) / 255 * 0.7 + 0.15, 1)


def render(path, eye, target, lens=35, res=(1280, 720), clip_end=3000, section_z=None, cull=False):
    sc = bpy.context.scene
    for m in bpy.data.materials:
        m.diffuse_color = color_for(m.name)
    cam = bpy.data.cameras.new("cam")
    cam.lens = lens
    cam.clip_end = clip_end
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    co.location = eye
    d = mathutils.Vector(target) - mathutils.Vector(eye)
    co.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    sc.camera = co
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.display.shading.light = 'STUDIO'
    sc.display.shading.color_type = 'MATERIAL'
    sc.display.shading.show_backface_culling = cull
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.filepath = path
    sc.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)


_PBR = {  # name -> (rgb, rough, metal)
    'steel': ((0.55, 0.57, 0.6), 0.35, 1.0), 'steel_dark': ((0.12, 0.12, 0.13), 0.45, 0.9),
    'steel_insulation': ((0.75, 0.77, 0.8), 0.22, 1.0), 'steel_paint_blue': ((0.20, 0.24, 0.30), 0.55, 0.15),
    'steel_paint_green': ((0.24, 0.28, 0.22), 0.55, 0.12), 'paint_red': ((0.47, 0.15, 0.12), 0.55, 0.0),
    'paint_yellow': ((0.66, 0.55, 0.19), 0.55, 0.0), 'cable': ((0.02, 0.02, 0.02), 0.6, 0.0),
    'concrete': ((0.45, 0.45, 0.43), 0.9, 0.0), 'concrete_worn': ((0.38, 0.38, 0.36), 0.95, 0.0),
    'steel_galv': ((0.6, 0.62, 0.64), 0.4, 1.0), 'lamp': ((1, 1, 0.9), 0.5, 0.0),
}


def render_cycles(path, eye, target, lens=35, res=(1280, 720), samples=24, sun=(40, 20), env=0.9, clip_end=500):
    sc = bpy.context.scene
    for m in bpy.data.materials:
        m.use_nodes = True
        bsdf = m.node_tree.nodes.get('Principled BSDF')
        rgb, ro, me = _PBR.get(m.name, (color_for(m.name)[:3], 0.6, 0.0))
        if bsdf:
            bsdf.inputs['Base Color'].default_value = tuple(rgb) + (1,)
            bsdf.inputs['Roughness'].default_value = ro
            bsdf.inputs['Metallic'].default_value = me
            if m.name == 'lamp':
                bsdf.inputs['Emission Color'].default_value = (1, 1, 0.9, 1)
                bsdf.inputs['Emission Strength'].default_value = 8.0
    w = bpy.data.worlds.new("w") if sc.world is None else sc.world
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes['Background']
    bg.inputs['Color'].default_value = (0.55, 0.65, 0.8, 1)
    bg.inputs['Strength'].default_value = env
    sd = bpy.data.lights.new("sun", 'SUN')
    sd.energy = 4.0
    so = bpy.data.objects.new("sun", sd)
    sc.collection.objects.link(so)
    so.rotation_euler = (math.radians(sun[0]), 0, math.radians(sun[1]))
    cam = bpy.data.cameras.new("cam")
    cam.lens = lens
    cam.clip_end = clip_end
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    co.location = eye
    co.rotation_euler = (mathutils.Vector(target) - mathutils.Vector(eye)).to_track_quat('-Z', 'Y').to_euler()
    sc.camera = co
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.filepath = path
    sc.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)
