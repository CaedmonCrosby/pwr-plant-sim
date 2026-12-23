"""Fast standalone Blender script: generates procedural smoke/cracked-glass textures + exports pwr_cars.fbx."""
import sys, os, math
import bpy
import numpy as np

BDIR = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(BDIR)
sys.path.insert(0, BDIR)

import lib
import cars

TEX = os.path.join(PROJ, "tex", "gen")
OUT = os.path.join(PROJ, "out")
os.makedirs(TEX, exist_ok=True)
os.makedirs(OUT, exist_ok=True)


def save_png(name, rgba, srgb=True):
    h, w, _ = rgba.shape
    img = bpy.data.images.new(name, w, h, alpha=True)
    img.colorspace_settings.name = 'sRGB' if srgb else 'Non-Color'
    img.pixels.foreach_set(np.flipud(rgba).astype(np.float32).ravel())
    img.filepath_raw = os.path.join(TEX, name + ".png")
    img.file_format = 'PNG'
    img.save()


def fbm2d(n, seed=42):
    """Smooth tileable-ish multi-octave value noise in [0, 1]."""
    rng = np.random.RandomState(seed)
    acc = np.zeros((n, n), np.float32)
    amp = 0.55
    for freq in (3, 6, 12, 24, 48):
        grid = rng.rand(freq + 1, freq + 1).astype(np.float32)
        grid[-1, :] = grid[0, :]
        grid[:, -1] = grid[:, 0]
        u = np.linspace(0, freq, n, endpoint=False)
        ix = np.floor(u).astype(np.int32)
        fx = u - ix
        sx = fx * fx * (3.0 - 2.0 * fx)
        # bilinear interp
        x0, x1 = ix, ix + 1
        y0, y1 = ix[:, None], (ix + 1)[:, None]
        sy = sx[:, None]
        c00 = grid[y0, x0[None, :]]
        c10 = grid[y0, x1[None, :]]
        c01 = grid[y1, x0[None, :]]
        c11 = grid[y1, x1[None, :]]
        layer = (c00 * (1 - sx[None, :]) + c10 * sx[None, :]) * (1 - sy) + \
                (c01 * (1 - sx[None, :]) + c11 * sx[None, :]) * sy
        acc += layer * amp
        amp *= 0.5
    acc = (acc - acc.min()) / max(1e-5, acc.max() - acc.min())
    return acc


def gen_smoke_cloud():
    """Soft volumetric billowing smoke/fire puff texture with wispy FBM edges & shaded core."""
    n = 256
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    u = (x / (n - 1)) * 2.0 - 1.0
    v = (y / (n - 1)) * 2.0 - 1.0
    r = np.sqrt(u * u + v * v)

    noise1 = fbm2d(n, seed=101)
    noise2 = fbm2d(n, seed=207)
    # Distort radial distance with multi-octave cloud wisps
    r_warp = r + (noise1 - 0.5) * 0.42 + (noise2 - 0.5) * 0.22
    radial = np.clip(1.0 - r_warp / 0.88, 0.0, 1.0)
    alpha = (radial ** 1.45) * (0.45 + 0.55 * noise1)
    # Smooth outer circular safety fade so quad borders are 100% invisible
    border = np.clip((0.96 - r) / 0.22, 0.0, 1.0)
    alpha = np.clip(alpha * border * 1.45, 0.0, 1.0)

    # Billowy top-lit volume shading inside the cloud puff
    shade = np.clip(0.58 + 0.42 * (-v * 0.45 + (noise1 - 0.35) * 0.9), 0.35, 1.0)
    rgba = np.zeros((n, n, 4), np.float32)
    rgba[..., 0] = shade
    rgba[..., 1] = shade
    rgba[..., 2] = shade
    rgba[..., 3] = alpha
    save_png("smoke_cloud", rgba, srgb=True)
    print("Generated smoke_cloud.png")


def gen_cracked_glass():
    """Spiderweb shattered windshield texture (crisp white fracture lines on dark tinted glass)."""
    n = 256
    rgba = np.zeros((n, n, 4), np.float32)
    rgba[..., 0] = 0.06
    rgba[..., 1] = 0.09
    rgba[..., 2] = 0.12
    rgba[..., 3] = 1.0
    rng = np.random.RandomState(77)
    # Two impact spiderweb centers
    for (cx, cy, rad) in ((0.38 * n, 0.48 * n, 0.46 * n), (0.68 * n, 0.56 * n, 0.32 * n)):
        # Radial fracture rays
        for k in range(26):
            ang = 2.0 * math.pi * k / 26.0 + rng.uniform(-0.08, 0.08)
            length = rad * rng.uniform(0.45, 1.15)
            steps = int(length * 1.5)
            px, py = cx, cy
            for s in range(steps):
                ang += rng.uniform(-0.03, 0.03)
                px += math.cos(ang) * 0.7
                py += math.sin(ang) * 0.7
                ix, iy = int(px), int(py)
                if 1 <= ix < n - 1 and 1 <= iy < n - 1:
                    val = max(0.35, 1.0 - s / max(1, steps))
                    rgba[iy, ix, :3] = np.maximum(rgba[iy, ix, :3], val * np.array([0.82, 0.88, 0.94]))
        # Concentric ring cracks
        for r_ring in (rad * 0.14, rad * 0.28, rad * 0.46, rad * 0.68):
            for k in range(120):
                ang = 2.0 * math.pi * k / 120.0
                rr = r_ring * (1.0 + 0.06 * math.sin(ang * 7.0))
                ix = int(cx + math.cos(ang) * rr)
                iy = int(cy + math.sin(ang) * rr)
                if 1 <= ix < n - 1 and 1 <= iy < n - 1:
                    rgba[iy, ix, :3] = np.maximum(rgba[iy, ix, :3], np.array([0.74, 0.80, 0.86]))
    save_png("glass_cracked", rgba, srgb=True)
    print("Generated glass_cracked.png")


def export_cars():
    lib.reset_scene()
    CAR_COLORS = ['car_white', 'car_black', 'car_silver', 'car_red', 'car_blue', 'car_grey', 'car_green']
    CAR_KINDS = ('sedan', 'hatch', 'suv', 'pickup')

    objs = []
    # Separate 3D illuminated gauge needle mesh (used live by C++ SpeedNeedle & RpmNeedle!)
    gn = cars.gauge_needle()
    gn.name = 'gauge_needle'
    objs.append(gn.to_obj())

    # Wheels + sculpted steering wheels for ALL vehicle kinds (sedan, hatch, suv, pickup, van, cart)
    for k in cars.KINDS:
        mb = cars.wheel(k)
        mb.name = 'wheel_' + k
        objs.append(mb.to_obj())

        sw = cars.steerwheel(k)
        sw.name = 'steerwheel_' + k
        objs.append(sw.to_obj())

    # Bodies, hinged doors, and merged static cars
    for c in CAR_COLORS:
        for k in CAR_KINDS:
            b = cars.car_body(c, k, detail=True, open_driver_door=True)
            b.name = 'carb_%s_%s' % (c, k)
            objs.append(b.to_obj())

            d = cars.car_door_left(c, k)
            d.name = 'cardoor_%s_%s' % (c, k)
            objs.append(d.to_obj())

            f = cars.car_full(c, k)
            f.name = 'car_%s_%s' % (c, k)
            objs.append(f.to_obj())

    # Fleet white van + Electric Plant Utility Carts + NEW Car Variety (Sports Coupe, Muscle V8, Police Interceptor, Compact!)
    extra_cars = [
        ('carb_car_white_van', cars.car_body('car_white', 'van', detail=True, open_driver_door=True)),
        ('cardoor_car_white_van', cars.car_door_left('car_white', 'van')),
        ('van_white', cars.car_full('car_white', 'van')),
        ('carb_car_white_cart', cars.car_body('car_white', 'cart', detail=True, open_driver_door=True)),
        ('carb_car_yellow_cart', cars.car_body('car_yellow', 'cart', detail=True, open_driver_door=True)),
        ('cardoor_car_white_cart', cars.car_door_left('car_white', 'cart')),
        ('car_car_white_cart', cars.car_full('car_white', 'cart')),
        # Police / Plant Security Interceptor (black & white cruiser!)
        ('carb_car_black_police', cars.car_body('car_black', 'police', detail=True, open_driver_door=True)),
        ('cardoor_car_black_police', cars.car_door_left('car_white', 'police')),
        ('car_car_black_police', cars.car_full('car_black', 'police')),
    ]
    for c in ('car_red', 'car_blue', 'car_orange', 'car_black', 'car_white', 'car_yellow'):
        extra_cars.append((f'carb_{c}_coupe', cars.car_body(c, 'coupe', detail=True, open_driver_door=True)))
        extra_cars.append((f'cardoor_{c}_coupe', cars.car_door_left(c, 'coupe')))
        extra_cars.append((f'car_{c}_coupe', cars.car_full(c, 'coupe')))
    for c in ('car_black', 'car_red', 'car_blue', 'car_orange', 'car_green', 'car_silver'):
        extra_cars.append((f'carb_{c}_muscle', cars.car_body(c, 'muscle', detail=True, open_driver_door=True)))
        extra_cars.append((f'cardoor_{c}_muscle', cars.car_door_left(c, 'muscle')))
        extra_cars.append((f'car_{c}_muscle', cars.car_full(c, 'muscle')))
    for c in ('car_teal', 'car_white', 'car_red', 'car_blue', 'car_yellow', 'car_silver'):
        extra_cars.append((f'carb_{c}_compact', cars.car_body(c, 'compact', detail=True, open_driver_door=True)))
        extra_cars.append((f'cardoor_{c}_compact', cars.car_door_left(c, 'compact')))
        extra_cars.append((f'car_{c}_compact', cars.car_full(c, 'compact')))

    for name, mb in extra_cars:
        mb.name = name
        objs.append(mb.to_obj())

    path = lib.export_fbx(objs, "pwr_cars")
    print("Exported", len(objs), "car meshes to", path)


gen_smoke_cloud()
gen_cracked_glass()
export_cars()
