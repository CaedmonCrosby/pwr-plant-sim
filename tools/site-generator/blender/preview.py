import bpy, math, mathutils

MAT_COL = {}


def color_for(name):
    import zlib
    h = zlib.crc32(name.encode()) & 0xFFFFFF
    base = {
        'concrete': (0.55, 0.55, 0.53), 'concrete_worn': (0.45, 0.45, 0.43), 'steel': (0.6, 0.62, 0.65), 'steel_dark': (0.2, 0.2, 0.22),
        'grass': (0.2, 0.4, 0.15), 'asphalt': (0.12, 0.12, 0.13), 'water': (0.1, 0.3, 0.5), 'terrain': (0.35, 0.4, 0.25),
        'glass': (0.2, 0.3, 0.4), 'lamp': (1, 1, 0.8), 'paint_yellow': (0.9, 0.7, 0.05), 'paint_red': (0.8, 0.1, 0.1),
    }
    if name in base:
        return base[name] + (1,)
    return (((h >> 16) & 255) / 255 * 0.7 + 0.15, ((h >> 8) & 255) / 255 * 0.7 + 0.15, (h & 255) / 255 * 0.7 + 0.15, 1)


def render(path, eye, target, lens=35, res=(1280, 720), clip_end=3000, section_z=None):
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
    sc.display.shading.show_backface_culling = False
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.filepath = path
    sc.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)
