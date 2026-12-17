"""Plant buildings with walkable interiors: auxiliary, fuel handling, control, turbine hall, diesel, intake."""
import math, random
from lib import *
from kit import *
from kit2 import *

Z = 10.0


def straight_stairs(mb, x0, y0, z0, z1, w, ang_, mat='concrete'):
    n = int(round((z1 - z0) / 0.18))
    run = 0.28
    stairs(mb, x0, y0, z0, z1, w, ang_, mat, rise=(z1 - z0) / n, run=run, solid=True, rail=True)
    return n * run


def build_aux(mb, cx, cy, rng, mirror=1, name='AUX'):
    """Auxiliary building: 3 storeys, corridor + equipment rooms, stairs, outside doors. Returns bounds."""
    x0, x1 = cx + 24.9, cx + 23.4 + 46.0
    y0, y1 = cy - 26.0, cy + 26.0
    H = 27.0
    sx, sy = x1 - x0, y1 - y0
    mx, my = (x0 + x1) / 2, (y0 + y1) / 2
    xs = x0 + 1.0
    holes = []
    for zr in (9.0, 18.0):
        holes.append((zr, (xs + 3.6 - mx, -1.25 - 0 + 0.0, xs + 14.0 - mx, 1.25)))
    ops = [O('E', 0, 4.0, 4.2), O('S', -14, 3.0, 3.2), O('N', -14, 3.0, 3.2), O('S', 12, 4.0, 4.2), O('N', 12, 4.0, 4.2)]
    for k in range(5):
        ops.append(O('S', -8 + k * 5, 1.4, 0.6, sill=7.0 + 9 * (k % 3)))
        ops.append(O('N', -8 + k * 5, 1.4, 0.6, sill=7.0 + 9 * (k % 3)))
    shell(mb, mx, my, sx, sy, Z, H, 0.6, 'concrete', 0.0, ops=ops, floors=holes, parapet=1.2, floor_mat='concrete_worn')
    uname = 'UNIT 3' if mirror > 0 else 'UNIT 2'
    sign(mb, "AUXILIARY BUILDING", mx, y0 - 0.05, Z + 5.5, 16.0, 1.0, -90.0, bg='steel_dark', fg='paint_white')
    sign(mb, uname, mx, y0 - 0.05, Z + 4.3, 6.0, 0.7, -90.0, bg='steel_dark', fg='paint_yellow')
    # parapet cap & roof equipment
    for i in range(5):
        box(mb, x0 + 8 + i * 8, cy + (6 if i % 2 else -6), Z + H, 3.0, 2.0, 1.8, 'steel_paint_blue')
        cyl(mb, x0 + 8 + i * 8, cy + (-6 if i % 2 else 6), Z + H, 0.9, 1.4, 12, 'steel_dark')
    # stairs
    for zr in (0.0, 9.0):
        straight_stairs(mb, xs, cy, Z + zr, Z + zr + 9.0, 2.0, 0.0)
    # rooms per storey
    kinds = [
        ['pumps', 'pumps', 'hx', 'tanks', 'pumps', 'valves'],
        ['elec', 'hvac', 'battery', 'elec', 'valves', 'storage'],
        ['hvac', 'tanks', 'hx', 'hvac', 'elec', 'storage'],
    ]
    LABELS = {
        'pumps': 'PUMP ROOM', 'hx': 'HEAT EXCHANGERS', 'tanks': 'TANKS', 'valves': 'VALVE GALLERY',
        'elec': 'ELECTRICAL', 'hvac': 'HVAC', 'battery': 'BATTERY', 'storage': 'STORAGE',
    }
    bx0 = xs + 15.0
    bw = (x1 - 0.8 - bx0) / 3.0
    for st in range(3):
        zf = Z + 9.0 * st
        # corridor walls with doors
        for side in (-1, 1):
            yw = cy + side * 1.75
            doors = [((i + 0.5) * bw, 1.4, 2.2) for i in range(3)]
            partition(mb, bx0, yw, x1 - 0.6, yw, zf, 9.0 - 0.35, 0.25, 'plaster_white', [(off, w, h) for off, w, h in doors])
        # cross walls
        for i in range(1, 3):
            for side in (-1, 1):
                ya, yb = (cy + side * 1.75, cy + side * (sy / 2 - 0.6))
                partition(mb, bx0 + i * bw, ya, bx0 + i * bw, yb, zf, 9.0 - 0.35, 0.25, 'plaster_white')
        # fill rooms
        for i in range(3):
            for k, side in enumerate((-1, 1)):
                kind = kinds[st][i * 2 + k]
                xa, xb = bx0 + i * bw + 0.2, bx0 + (i + 1) * bw - 0.2
                if side < 0:
                    ya, yb = cy - sy / 2 + 0.7, cy - 1.95
                else:
                    ya, yb = cy + 1.95, cy + sy / 2 - 0.7
                fill_room(mb, kind, xa, ya, xb, yb, zf, 9.0, rng)
                # plaque on the corridor side of each room
                room_label(mb, LABELS.get(kind, kind.upper()), (xa + xb) / 2, cy + side * 1.85, zf + 2.1, 90.0 if side < 0 else -90.0, "L%d" % st, w=min(2.8, xb - xa - 0.4))
        # west equipment room (between stair and containment): penetration room
        fill_room(mb, 'valves', x0 + 0.9, cy + 2.5, xs + 14.0, y1 - 0.8, zf, 9.0, rng)
        fill_room(mb, 'elec', x0 + 0.9, y0 + 0.8, xs + 14.0, cy - 2.5, zf, 9.0, rng)
        room_label(mb, "PENETRATION / VALVES", (x0 + 0.9 + xs + 14.0) / 2, cy + 2.4, zf + 2.1, -90.0, "L%d" % st, w=4.0)
        room_label(mb, "MCC / ELECTRICAL", (x0 + 0.9 + xs + 14.0) / 2, cy - 2.4, zf + 2.1, 90.0, "L%d" % st, w=4.0)
        # corridor furniture
        pipe_rack_run(mb, bx0, cy, x1 - 1.0, cy, zf + 7.4, 3)
        ceiling_lights(mb, bx0, cy - 0.5, x1 - 1.0, cy + 0.5, zf + 8.6, 6, 1, i=1800.0, r=900.0, every=2)
        ceiling_lights(mb, xs, cy - 0.5, xs + 13.0, cy + 0.5, zf + 8.6, 3, 1, lm=True, i=1600.0, r=800.0, every=1)
    return (x0, y0, x1, y1)


def build_fuel(mb, wmb, cx, cy, rng):
    """Fuel handling building with spent fuel pool (translucent water in wmb)."""
    sx, sy, H = 46.0, 32.0, 30.0
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    ops = [O('S', -14, 6.0, 6.0), O('W', 0, 3.0, 3.2), O('E', 0, 3.0, 3.2), O('N', 10, 3.0, 3.2)]
    for k in range(6):
        ops.append(O('S', -18 + k * 7, 1.6, 0.7, sill=22.0))
        ops.append(O('N', -18 + k * 7, 1.6, 0.7, sill=22.0))
    holes = [(14.0, [(-sx / 2 + 7.4, -sy / 2 + 1.1, -sx / 2 + 25.8, -sy / 2 + 3.1), (-6.0, -4.5, 8.0, 4.5)])]
    shell(mb, cx, cy, sx, sy, Z, H, 0.9, 'concrete', 0.0, ops=ops, floors=holes, parapet=1.5)
    sign(mb, "FUEL HANDLING BUILDING", cx, y0 - 0.05, Z + 6.0, 14.0, 1.0, -90.0, bg='steel_dark', fg='paint_white')
    sign(mb, "SPENT FUEL POOL", cx, y0 - 0.05, Z + 4.8, 8.0, 0.7, -90.0, bg='steel_dark', fg='paint_yellow')
    # ground floor equipment: pool cooling pumps + HX in the south half
    fill_room(mb, 'pumps', x0 + 1.0, y0 + 1.0, cx - 2, cy - 3, Z, 14.0, rng)
    fill_room(mb, 'hx', cx + 1.0, y0 + 1.0, x1 - 1, cy - 3, Z, 14.0, rng)
    fill_room(mb, 'valves', x0 + 1.0, cy + 3.0, cx - 2, y1 - 1.0, Z, 14.0, rng)
    room_label(mb, "POOL COOLING PUMPS", (x0 + 1.0 + cx - 2) / 2, cy - 3.1, Z + 2.2, -90.0)
    room_label(mb, "POOL HEAT EXCHANGERS", (cx + 1.0 + x1 - 1) / 2, cy - 3.1, Z + 2.2, -90.0)
    room_label(mb, "FUEL TRANSFER VALVES", (x0 + 1.0 + cx - 2) / 2, cy + 2.9, Z + 2.2, 90.0)
    # stairs (ground -> operating floor 14 m)
    straight_stairs(mb, x0 + 4.0, y0 + 2.1, Z, Z + 14.0, 2.0, 0.0)
    # operating floor Z+14: pool structure
    ox = cx + 1.0
    # pool walls (2 m concrete box) from Z to Z+14.5 with 12 m deep cavity
    px0, px1, py0, py1 = cx - 6.0, cx + 8.0, cy - 4.5, cy + 4.5
    # pool: 2 m concrete walls all round, floor slab below; inner depth ~3.3 m below the operating floor (stylised)
    box2(mb, px0 - 2.0, py0 - 2.0, px1 + 2.0, py1 + 2.0, Z + 0.0, Z + 11.0, 'concrete')
    box2(mb, px0, py0, px1, py1, Z + 11.0, Z + 11.2, 'tile_blue')
    box2(mb, px0 - 2.0, py0 - 2.0, px1 + 2.0, py0, Z + 11.0, Z + 14.7, 'concrete')
    box2(mb, px0 - 2.0, py1, px1 + 2.0, py1 + 2.0, Z + 11.0, Z + 14.7, 'concrete')
    box2(mb, px0 - 2.0, py0, px0, py1, Z + 11.0, Z + 14.7, 'concrete')
    box2(mb, px1, py0, px1 + 2.0, py1, Z + 11.0, Z + 14.7, 'concrete')
    box2(wmb, px0, py0, px1, py1, Z + 14.28, Z + 14.3, 'pool_water')
    # liner lines
    for k in range(7):
        box(mb, px0 + 1.0 + k * 2.0, (py0 + py1) / 2, Z + 11.2, 0.05, py1 - py0, 0.02, 'steel')
    # fuel racks: grid of storage racks on pool floor, some with assemblies (glow tops)
    for i in range(6):
        for j in range(2):
            rx, ry = px0 + 1.2 + i * 2.2, py0 + 1.2 + j * 4.0
            box(mb, rx + 0.9, ry + 1.6, Z + 11.2, 1.8, 3.2, 3.0, 'steel_dark')
            for a in range(7):
                for b in range(12):
                    if rng.random() < 0.8:
                        box(mb, rx + 0.15 + a * 0.26, ry + 0.15 + b * 0.26, Z + 14.15, 0.2, 0.2, 0.05, 'led_blue')
    # fuel handling machine bridge over the pool
    bx = cx + 0.5
    box2(mb, bx - 0.5, py0 - 1.5, bx + 0.5, py1 + 1.5, Z + 18.0, Z + 18.8, 'paint_yellow')
    box2(mb, px0 - 3.0, py0 - 1.5, px1 + 3.0, py0 - 0.9, Z + 17.0, Z + 18.0, 'steel_dark')
    box2(mb, px0 - 3.0, py1 + 0.9, px1 + 3.0, py1 + 1.5, Z + 17.0, Z + 18.0, 'steel_dark')
    box(mb, bx, cy, Z + 18.8, 2.0, 1.6, 1.2, 'steel_paint_blue')
    strut(mb, (bx, cy, Z + 18.8), (bx, cy, Z + 12.5), 0.12, 'steel')
    # fuel transfer canal (to containment) + cask pit + new fuel vault
    box2(mb, px0 - 2.0 - 8.0, cy - 1.0, px0 - 2.0, cy + 1.0, Z + 12.0, Z + 14.5, 'concrete')
    cyl(mb, px1 + 5.5, cy, Z + 13.9, 2.2, 0.8, 24, 'concrete')
    cyl(mb, px1 + 5.5, cy, Z + 14.7, 2.0, 0.15, 24, 'steel_dark')
    # overhead crane 125 t
    crane_bridge(mb, x0 + 1.5, x1 - 1.5, y0 + 3.0, y1 - 3.0, Z + 24.0, hook=True)
    # operating floor lighting & railings
    rail_line(mb, [(px0 - 3.0, py0 - 3.2), (px1 + 3.0, py0 - 3.2), (px1 + 3.0, py1 + 3.2), (px0 - 3.0, py1 + 3.2)], Z + 14.0, closed=True)
    ceiling_lights(mb, x0 + 1.5, y0 + 1.5, x1 - 1.5, y1 - 1.5, Z + 28.0, 6, 4, i=6000.0, r=2000.0, every=3)
    light(cx, cy, Z + 16.0, 6000.0, 1800.0, (0.85, 0.95, 1.0))
    light(cx, cy, Z + 6.0, 2500.0, 900.0)
    # new-fuel storage racks on the operating floor
    for k in range(5):
        box(mb, x1 - 5.5, y0 + 3.0 + k * 1.4, Z + 14.0, 3.5, 0.6, 1.5, 'steel_paint_green')
    return (x0, y0, x1, y1)


def room_label(mb, title, x, y, z, facing_yaw, sub=None, w=3.6):
    """Door / wall plaque so a room is obvious from the corridor."""
    sign(mb, title, x, y, z + 0.55, w, 0.42, facing_yaw, bg='paint_black', fg='paint_white', border='paint_yellow')
    if sub:
        sign(mb, sub, x, y, z + 0.18, w, 0.28, facing_yaw, bg='paint_black', fg='paint_yellow')


def build_control(mb, cx, cy, rng):
    """Control building with a full main control room on level 2 (SONGS-style shared Unit 2/3)."""
    sx, sy = 56.0, 36.0
    z0 = Z
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    H = 17.0
    ops = [O('W', 0, 3.2, 3.2, glass='glass_blue', mull=3), O('S', -8, 2.4, 2.4), O('N', -8, 2.4, 2.4), O('E', 0, 3.0, 3.0)]
    for k in range(7):
        ops.append(O('S', -22 + k * 7.5, 1.5, 1.2, sill=11.5, glass=True, mull=1))
        ops.append(O('N', -22 + k * 7.5, 1.5, 1.2, sill=11.5, glass=True, mull=1))
    holes = [(5.5, (-sx / 2 + 1.5 + 3.4, -1.2, -sx / 2 + 1.5 + 8.6, 1.2)), (11.0, (-sx / 2 + 1.5 + 3.4, -1.2, -sx / 2 + 1.5 + 8.6, 1.2))]
    shell(mb, cx, cy, sx, sy, z0, H, 0.7, 'concrete', 0.0, ops=ops, floors=holes, parapet=1.0)
    # exterior building ID
    sign(mb, "CONTROL BUILDING", cx - sx / 2 - 0.05, cy, z0 + 4.2, 14.0, 1.1, 180.0, bg='steel_dark', fg='paint_white')
    sign(mb, "UNITS 2 & 3", cx - sx / 2 - 0.05, cy, z0 + 3.0, 8.0, 0.7, 180.0, bg='steel_dark', fg='paint_yellow')
    xs = x0 + 1.5
    for zr in (0.0, 5.5):
        straight_stairs(mb, xs, cy, z0 + zr, z0 + zr + 5.5, 2.0, 0.0)
    # lobby plaque + corridor stripe
    box2(mb, x0 + 1.0, cy - 2.0, x0 + 14.0, cy + 2.0, z0, z0 + 0.04, 'tile_floor')
    sign(mb, "LOBBY / ACCESS", x0 + 8.0, cy - 2.0, z0 + 2.4, 5.0, 0.45, -90.0, bg='paint_black', fg='paint_white')
    # level 0: lobby / switchgear / battery
    fill_room(mb, 'elec', x0 + 1.0, y0 + 1.0, cx - 2.0, cy - 3.5, z0, 5.5, rng)
    room_label(mb, "480V SWITCHGEAR", cx - 2.2, (y0 + 1.0 + cy - 3.5) / 2, z0 + 2.0, 0.0, "LEVEL 0")
    fill_room(mb, 'battery', cx + 1.0, y0 + 1.0, x1 - 1.0, cy - 3.5, z0, 5.5, rng)
    room_label(mb, "BATTERY ROOM", (cx + 1.0 + x1 - 1.0) / 2, cy - 3.6, z0 + 2.0, -90.0, "125 VDC")
    fill_room(mb, 'elec', x0 + 17.0, cy + 3.0, x1 - 1.0, y1 - 1.0, z0, 5.5, rng)
    room_label(mb, "4.16 kV SWITCHGEAR", (x0 + 17.0 + x1 - 1.0) / 2, cy + 2.9, z0 + 2.0, 90.0, "LEVEL 0")
    # level 1: cable spreading + relay/computer rooms
    fill_room(mb, 'elec', x0 + 17.0, y0 + 1.0, x1 - 1.0, cy - 3.0, z0 + 5.5, 5.5, rng)
    room_label(mb, "RELAY / COMPUTER", (x0 + 17.0 + x1 - 1.0) / 2, cy - 3.1, z0 + 7.5, -90.0, "LEVEL 1")
    fill_room(mb, 'elec', x0 + 17.0, cy + 3.0, x1 - 1.0, y1 - 1.0, z0 + 5.5, 5.5, rng)
    room_label(mb, "CABLE SPREADING", (x0 + 17.0 + x1 - 1.0) / 2, cy + 2.9, z0 + 7.5, 90.0, "LEVEL 1")
    for k in range(10):
        cable_tray(mb, x0 + 18.0 + k * 3.6, y0 + 1.0, x0 + 18.0 + k * 3.6, y1 - 1.0, z0 + 10.3, 0.6)
    # level 2 : MAIN CONTROL ROOM  (z0+11 .. z0+17)
    zc = z0 + 11.0
    crx0, crx1, cry0, cry1 = x0 + 16.0, x1 - 1.0, y0 + 1.0, y1 - 1.0
    box2(mb, crx0, cry0, crx1, cry1, zc, zc + 0.05, 'carpet')
    # false ceiling with light panels
    box2(mb, crx0, cry0, crx1, cry1, zc + 4.2, zc + 4.35, 'plaster_white', bottom=True)
    for ix in range(7):
        for iy in range(4):
            box(mb, crx0 + 2.5 + ix * 5.0, cry0 + 3.0 + iy * 5.6, zc + 4.15, 2.4, 0.6, 0.06, 'lamp')
    for ix in range(0, 7, 2):
        for iy in range(0, 4, 2):
            light(crx0 + 2.5 + ix * 5.0, cry0 + 3.0 + iy * 5.6, zc + 3.6, 3000.0, 1300.0, (1.0, 0.97, 0.92))
    cxm = (crx0 + crx1) / 2
    cym = (cry0 + cry1) / 2
    # entry banner + floor zone paint so the room reads instantly
    sign(mb, "MAIN CONTROL ROOM", crx0 + 0.08, cym, zc + 3.2, 10.0, 0.7, 0.0, bg='paint_black', fg='paint_white', border='paint_yellow')
    sign(mb, "UNITS 2 & 3  —  AUTHORIZED PERSONNEL ONLY", crx0 + 0.08, cym, zc + 2.4, 10.0, 0.4, 0.0, bg='paint_black', fg='paint_yellow')
    box2(mb, crx0, cry0, crx0 + 0.35, cry1, zc + 0.05, zc + 0.07, 'paint_yellow')
    box2(mb, crx1 - 0.35, cry0, crx1, cry1, zc + 0.05, zc + 0.07, 'paint_yellow')
    # horseshoe main control board (curved) — Unit 2 south / Unit 3 north
    R = 9.0
    for a in range(-80, 81, 8):
        px = crx0 + 4.5 + R * (1 - math.cos(math.radians(a))) * 0.9
        py = cym + R * math.sin(math.radians(a))
        rot = math.radians(-a) * 0.5
        box(mb, px, py, zc, 1.1, 1.3, 1.0, 'steel_paint_green', rot=rot)
        box(mb, px - 0.3, py, zc + 1.0, 0.9, 1.4, 1.2, 'steel_paint_green', rot=rot)
        box(mb, px - 0.55, py, zc + 1.2, 0.08, 1.1, 0.4, 'screen' if a % 16 else 'screen_green', rot=rot)
        box(mb, px - 1.0, py, zc, 0.8, 1.2, 2.4, 'steel_paint_green', rot=rot)
        for q in range(4):
            box(mb, px - 1.42, py - 0.45 + q * 0.3, zc + 1.2 + (q % 2) * 0.5, 0.04, 0.12, 0.12, ['led_green', 'led_red', 'led_green', 'paint_yellow'][q])
        box(mb, px - 1.43, py, zc + 2.0, 0.04, 1.0, 0.35, 'screen')
    sign(mb, "UNIT 2", crx0 + 6.0, cry0 + 2.5, zc + 2.6, 2.4, 0.35, -90.0, bg='steel_paint_green', fg='paint_white')
    sign(mb, "UNIT 3", crx0 + 6.0, cry1 - 2.5, zc + 2.6, 2.4, 0.35, 90.0, bg='steel_paint_green', fg='paint_white')
    # back panels: reactor protection & safeguards cabinets
    cabinet_row(mb, crx0 + 0.6, cry0 + 0.8, zc, 14, 0.0, 0.9, 0.8, 2.3, 'steel_paint_blue', screens=True)
    cabinet_row(mb, crx0 + 0.6, cry1 - 1.0, zc, 14, 0.0, 0.9, 0.8, 2.3, 'steel_paint_blue', screens=True)
    sign(mb, "RPS / ESFAS", crx0 + 0.7, cry0 + 0.8, zc + 2.5, 4.0, 0.3, -90.0, bg='steel_paint_blue', fg='paint_white')
    # large overview display wall at the east side
    box(mb, crx1 - 0.3, cym, zc + 1.5, 0.15, 12.0, 2.2, 'screen')
    box(mb, crx1 - 0.2, cym, zc + 1.4, 0.05, 12.2, 2.4, 'steel_dark')
    for k in range(6):
        box(mb, crx1 - 0.35, cym - 5.0 + k * 2.0, zc + 3.4, 0.05, 1.7, 0.5, 'screen_green' if k % 2 else 'screen')
    sign(mb, "PLANT OVERVIEW", crx1 - 0.4, cym, zc + 3.9, 6.0, 0.35, 180.0, bg='steel_dark', fg='paint_white')
    # operator desks (4) & shift supervisor office with glass
    for k in range(4):
        dx = crx0 + 11.0
        dy = cym - 4.5 + k * 3.0
        box(mb, dx, dy, zc, 1.6, 2.4, 0.75, 'wood')
        box(mb, dx - 0.3, dy, zc + 0.75, 0.5, 0.9, 0.45, 'screen')
        box(mb, dx - 0.9, dy, zc, 0.5, 0.5, 0.5, 'steel_dark')
        cyl(mb, dx + 1.2, dy, zc, 0.28, 0.9, 10, 'paint_black')
        sign(mb, "RO %d" % (k + 1), dx, dy + 1.15, zc + 0.78, 1.2, 0.18, -90.0, bg='paint_black', fg='paint_white')
    # shift supervisor glass office
    box2(mb, crx1 - 6.0, cry0 + 0.3, crx1 - 0.5, cry0 + 6.0, zc, zc + 0.05, 'carpet')
    partition(mb, crx1 - 6.0, cry0 + 6.0, crx1 - 0.5, cry0 + 6.0, zc, 3.0, 0.1, 'glass', [(2.0, 1.2, 2.1)])
    partition(mb, crx1 - 6.0, cry0 + 0.3, crx1 - 6.0, cry0 + 6.0, zc, 3.0, 0.1, 'glass')
    box(mb, crx1 - 3.0, cry0 + 3.0, zc, 2.0, 0.9, 0.75, 'wood')
    sign(mb, "SHIFT SUPERVISOR", crx1 - 6.0, cry0 + 3.0, zc + 2.6, 3.2, 0.35, 180.0, bg='paint_black', fg='paint_white')
    # lounge / kitchenette
    box(mb, crx1 - 3.0, cry1 - 2.0, zc, 4.0, 0.7, 0.9, 'steel')
    box(mb, crx1 - 6.0, cry1 - 3.5, zc, 1.6, 1.6, 0.75, 'wood')
    sign(mb, "KITCHENETTE", crx1 - 3.0, cry1 - 1.5, zc + 1.1, 2.4, 0.25, 90.0, bg='steel', fg='paint_black')
    wall_stripe(mb, crx0, cry0, crx1, cry0, zc + 2.7, 0.4, 'paint_yellow')
    return (x0, y0, x1, y1)


def turbine_set(mb, x, cy, zc, rng, mirror=1):
    """Turbine-generator at deck level. zc = machine centreline."""
    xs0 = x
    # HP turbine
    tube(mb, [(xs0, cy, zc), (xs0 + 8.0, cy, zc)], 1.45, 20, 'steel_insulation')
    for i in range(5):
        cyl(mb, xs0 + 0.5 + i * 1.8, cy, zc - 1.5, 1.65, 0.0, 6, 'steel') if False else None
    xx = xs0 + 8.0 + 2.0
    # 3 LP turbines: big cylindrical casings with lower exhaust hoods
    lp = []
    for i in range(3):
        tube(mb, [(xx, cy, zc), (xx + 8.2, cy, zc)], 2.9, 28, 'steel_insulation')
        box2(mb, xx - 0.2, cy - 3.6, xx + 8.4, cy + 3.6, zc - 3.6, zc - 1.0, 'steel_insulation')      # exhaust hood
        lp.append(xx + 4.1)
        # bearing pedestals & couplings
        tube(mb, [(xx + 8.2, cy, zc), (xx + 10.5, cy, zc)], 0.55, 12, 'steel')
        xx += 10.5
    # generator
    tube(mb, [(xx, cy, zc), (xx + 13.0, cy, zc)], 2.35, 28, 'steel_paint_blue')
    for k in range(5):
        tube(mb, [(xx + 1.2 + k * 2.6, cy, zc), (xx + 1.4 + k * 2.6, cy, zc)], 2.5, 24, 'steel_dark')
    box(mb, xx + 6.5, cy, zc + 2.3, 11.0, 2.4, 0.8, 'steel_dark')   # terminal box
    # exciter
    tube(mb, [(xx + 13.0, cy, zc), (xx + 17.0, cy, zc)], 1.3, 18, 'steel_paint_green')
    return lp, xx + 17.0


def build_turbine(mb, cx, cy, rng, mirror=1, steam=True):
    """Turbine hall 120 x 44, deck at +13, machine on table, condensers below."""
    sx, sy = 122.0, 44.0
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    H = 30.0
    ops = [O('E', 0, 9.0, 8.5), O('W', 0, 4.0, 4.0), O('S', -50, 3.0, 3.2), O('N', -50, 3.0, 3.2), O('S', 30, 3.0, 3.2), O('N', 30, 3.0, 3.2)]
    for k in range(11):
        ops.append(O('S', -50 + k * 10, 4.0, 1.6, sill=22.0, glass=True, mull=3))
        ops.append(O('N', -50 + k * 10, 4.0, 1.6, sill=22.0, glass=True, mull=3))
    shell(mb, cx, cy, sx, sy, Z, H, 0.5, 'concrete', 0.0, ops=ops, roof=False, floor_mat='concrete_worn', split=(12.0, 'corrugated'))
    # roof: barrel vault + skylights
    barrel(mb, cx, cy, Z + H, sx, sy, 7.0, 'corrugated', seg=12, end_mat='corrugated')
    # trusses
    for k in range(13):
        xx = x0 + 3.0 + k * 9.5
        pts = []
        for i in range(13):
            t = i / 12
            pts.append((xx, y0 + sy * t, Z + H + 7.0 * math.sin(math.pi * t) - 0.25))
        tube(mb, pts, 0.18, 6, 'steel_dark', caps=False)
        for i in range(0, 12, 2):
            strut(mb, (xx, y0 + sy * i / 12, Z + H - 0.3), (xx, y0 + sy * (i + 1) / 12, Z + H + 7.0 * math.sin(math.pi * (i + 1) / 12) - 0.25), 0.1, 'steel_dark')
    # columns & wall pilasters (exterior)
    for k in range(13):
        xx = x0 + 3.0 + k * 9.5
        box(mb, xx, y0 - 0.3, Z, 1.2, 0.8, 22.0, 'concrete')
        box(mb, xx, y1 + 0.3, Z, 1.2, 0.8, 22.0, 'concrete')
    # deck level 13 with hole for machine table
    dz = 13.0
    zc = Z + dz + 2.0
    hole = (-sx / 2 + 12.0, -6.0, sx / 2 - 8.0, 6.0)
    # ground slab is in shell; deck slab built here with hole
    slab(mb, x0 + 0.5, y0 + 0.5, x1 - 0.5, y1 - 0.5, Z + dz, 0.6, 'concrete_worn',
         hole=[(cx + hole[0], cy + hole[1], cx + hole[2], cy + hole[3]),
               (x0 + 3.0 + 3.4, y0 + 2.0, x0 + 3.0 + 20.2, y0 + 4.0),
               (x1 - 25.0 - 20.2, y1 - 4.0, x1 - 25.0 - 3.4, y1 - 2.0)])
    # machine table: columns + top slab
    mx0, mx1 = cx + hole[0] + 1.0, cx + hole[2] - 1.0
    box2(mb, mx0, cy - 5.0, mx1, cy + 5.0, Z + dz - 1.0, Z + dz + 1.2, 'concrete')
    ncol = int((mx1 - mx0) / 7.5) + 1
    for i in range(ncol + 1):
        xx = mx0 + 0.8 + i * (mx1 - mx0 - 1.6) / ncol
        for yy in (cy - 4.0, cy + 4.0):
            box(mb, xx, yy, Z, 1.5, 1.5, dz - 1.0, 'concrete')
    # machine
    tx = mx0 + 3.0
    lp, xend = turbine_set(mb, tx, cy, zc + 0.5, rng, mirror)
    # condensers under LP turbines
    for lx in lp:
        box2(mb, lx - 6.0, cy - 5.2, lx + 6.0, cy + 5.2, Z + 1.0, Z + 8.0, 'steel_paint_blue')
        for k in range(8):
            tube(mb, [(lx - 6.0, cy - 4.2 + k * 1.2, Z + 3.0), (lx - 8.0, cy - 4.2 + k * 1.2, Z + 3.0)], 0.9, 12, 'steel_dark') if False else None
        # CW pipes (big)
        tube(mb, [(lx - 5.0, cy - 5.2, Z + 2.5), (lx - 5.0, cy - 12.0, Z + 2.5), (lx - 5.0, cy - 17.0, Z + 1.8)], 1.1, 16, 'steel_paint_green')
        tube(mb, [(lx + 5.0, cy + 5.2, Z + 2.5), (lx + 5.0, cy + 12.0, Z + 2.5), (lx + 5.0, cy + 17.0, Z + 1.8)], 1.1, 16, 'steel_paint_green')
        # water boxes
        box2(mb, lx - 6.5, cy - 5.2, lx - 6.0, cy + 5.2, Z + 1.0, Z + 8.0, 'steel_dark')
        box2(mb, lx + 6.0, cy - 5.2, lx + 6.5, cy + 5.2, Z + 1.0, Z + 8.0, 'steel_dark')
    # moisture separator reheaters (2 horizontal on deck, both sides)
    for sy_ in (-9.5, 9.5):
        tube(mb, [(mx0 + 14.0, cy + sy_, zc + 0.5), (mx0 + 44.0, cy + sy_, zc + 0.5)], 2.1, 22, 'steel_insulation')
        for k in range(4):
            box(mb, mx0 + 17.0 + k * 8.5, cy + sy_, Z + dz, 1.4, 3.4, 2.5, 'steel_dark')
        for lx in lp:
            tube(mb, [(lx, cy + sy_ * 0.95, zc + 2.4), (lx, cy + 2.0 * (1 if sy_ > 0 else -1), zc + 3.2), (lx, cy + 1.5 * (1 if sy_ > 0 else -1), zc + 1.5)], 0.7, 12, 'steel_insulation')
    # feedwater heaters, deaerator + storage tank on the south deck
    for k in range(4):
        tank_h(mb, x1 - 18.0 - k * 9.0, y0 + 7.0, Z + dz, 1.1, 8.0, 0.0, 'steel_paint_blue')
        tank_h(mb, x1 - 18.0 - k * 9.0, y1 - 7.0, Z + dz, 1.1, 8.0, 0.0, 'steel_paint_blue')
    tank_h(mb, mx0 + 8.0, y0 + 5.0, Z + dz + 0.2, 1.8, 18.0, 0.0, 'steel')
    # feed pumps (turbine driven x2) + condensate pumps on ground
    for k in range(2):
        yy = cy + (-1 if k == 0 else 1) * 14.0
        tube(mb, [(x0 + 22.0, yy, Z + 1.3), (x0 + 28.0, yy, Z + 1.3)], 1.1, 16, 'steel_insulation')
        pump_h(mb, x0 + 31.0, yy, Z + 0.2, 0.0, 1.5, 'steel_paint_blue', 'steel_paint_green')
    for k in range(3):
        cyl(mb, x1 - 12.0, cy + (k - 1) * 6.0, Z, 0.9, 5.0, 12, 'steel_paint_blue')
        cyl(mb, x1 - 12.0, cy + (k - 1) * 6.0, Z + 5.0, 0.5, 1.0, 10, 'steel_dark')
    # main steam piping from west wall to HP turbine (4 lines @ deck) + valves
    for k in range(4 if steam else 0):
        yy = cy + (k - 1.5) * 1.4
        tube(mb, catmull([(x0 - 1.0, yy, Z + 16.0), (x0 + 6.0, yy, Z + 16.2), (x0 + 12.0, yy * 0.6 + cy * 0.4, zc + 2.2), (tx + 4.0, cy + (yy - cy) * 0.15, zc + 1.8)], 3), 0.42, 12, 'steel_insulation')
        box(mb, x0 + 7.0, yy, Z + 14.0, 1.5, 1.2, 2.6, 'steel_dark')
    # stairs ground->deck (two cores) and handrails around the deck hole
    straight_stairs(mb, x0 + 3.0, y0 + 3.0, Z, Z + dz, 2.0, 0.0)
    straight_stairs(mb, x1 - 25.0, y1 - 3.0, Z, Z + dz, 2.0, math.pi)
    hx0, hx1, hy0, hy1 = cx + hole[0], cx + hole[2], cy + hole[1], cy + hole[3]
    rail_line(mb, [(hx0, hy0), (hx1, hy0), (hx1, hy1), (hx0, hy1)], Z + dz, closed=True)
    # bridge crane (250t) at +26
    crane_bridge(mb, x0 + 1.5, x1 - 1.5, y0 + 2.0, y1 - 2.0, Z + 25.0, span_mat='paint_yellow')
    # lighting
    ceiling_lights(mb, x0 + 4.0, y0 + 4.0, x1 - 4.0, y1 - 4.0, Z + dz + 11.0, 12, 4, strip=False, i=9000.0, r=2400.0, every=2)
    ceiling_lights(mb, x0 + 4.0, y0 + 4.0, x1 - 4.0, y1 - 4.0, Z + 11.5, 10, 4, strip=True, i=2500.0, r=1100.0, every=3)
    # ground floor stuff: catwalks, pipe runs, cable trays
    pipe_rack_run(mb, x0 + 2.0, y0 + 2.0, x1 - 2.0, y0 + 2.0, Z + 6.0, 3, 0.8, 0.28)
    pipe_rack_run(mb, x0 + 2.0, y1 - 2.0, x1 - 2.0, y1 - 2.0, Z + 6.0, 3, 0.8, 0.28)
    return (x0, y0, x1, y1)


def build_diesel(mb, cx, cy, rng):
    sx, sy, H = 30.0, 14.0, 12.0
    ops = [O('S', -9, 3.0, 3.2), O('N', 8, 3.0, 3.2), O('W', 0, 5.0, 4.5), O('E', 0, 3.0, 3.2)]
    shell(mb, cx, cy, sx, sy, Z, H, 0.45, 'concrete', 0.0, ops=ops, parapet=0.8)
    for k in range(2):
        xx = cx - 7.0 + k * 11.0
        box(mb, xx, cy, Z, 7.0, 2.6, 0.8, 'concrete')
        tube(mb, [(xx - 2.5, cy, Z + 2.0), (xx + 1.0, cy, Z + 2.0)], 1.0, 16, 'steel_paint_green')
        for q in range(8):
            box(mb, xx - 2.3 + q * 0.6, cy, Z + 3.0, 0.25, 1.8, 0.8, 'steel_dark')
        tube(mb, [(xx + 1.0, cy, Z + 2.0), (xx + 3.4, cy, Z + 2.0)], 1.35, 20, 'steel_paint_blue')
        for q in range(4):
            tube(mb, [(xx - 2.0 + q * 0.7, cy + 1.0, Z + 3.4), (xx - 2.0 + q * 0.7, cy + 1.0, Z + 5.0), (xx - 2.0 + q * 0.7, cy + 4.0, Z + 5.0)], 0.12, 6, 'steel')
        tube(mb, [(xx + 0.5, cy - 1.2, Z + 3.0), (xx + 0.5, cy - 4.5, Z + 3.0), (xx + 0.5, cy - 4.5, Z + H + 4.5)], 0.45, 12, 'steel_dark')   # exhaust stack through roof
    # day tanks, air start, switchgear
    tank_v(mb, cx + 10.5, cy + 3.5, Z, 0.8, 2.5, 'steel_paint_green', base=False, ladder=False)
    cabinet_row(mb, cx + 9.0, cy - 5.5, Z, 4, 0.0, 0.9, 0.8, 2.2)
    ceiling_lights(mb, cx - 13.0, cy - 5.0, cx + 13.0, cy + 5.0, Z + H - 0.1, 5, 2, i=2500.0, r=1000.0, every=2)


def build_intake(mb, cx_pump=252.0, cy_c=116.0, dx=0.0):
    """Circulating-water intake pump house over the forebay basin (walkable top deck + screens).  dx shifts it in x."""
    px0, px1, py0, py1 = 226.0 + dx, 262.0 + dx, cy_c - 18.0, cy_c + 18.0
    # basin walls (concrete) on both sides of the channel, from sea floor to deck
    for (yw0, yw1) in ((cy_c - 16.5, cy_c - 16.0), (cy_c + 16.0, cy_c + 16.5)):
        box2(mb, px0 - 6.0, yw0, px1 + 22.0, yw1 + 0.0, -5.0, Z + 1.0, 'concrete')
    # pump house deck bridging the channel
    slab(mb, px0, cy_c - 18.0, px1, cy_c + 18.0, Z + 0.0 + 0.2, 0.8, 'concrete_worn')
    shell(mb, (px0 + px1) / 2, cy_c, px1 - px0, 20.0, Z + 0.2, 9.0, 0.5, 'concrete', 0.0,
          ops=[O('S', 0, 5.0, 5.0), O('N', 0, 5.0, 5.0), O('W', 0, 4.0, 4.0)], floor_mat='concrete_worn', parapet=0.6)
    # intake trash racks & traveling screens (vertical bar screens)
    for k in range(10):
        box(mb, px1 + 0.2, cy_c - 14.0 + k * 3.1, -4.5, 0.25, 2.9, 10.0, 'steel_dark')
        for b in range(8):
            box(mb, px1 + 0.45, cy_c - 14.0 + k * 3.1 + b * 0.36, -4.5, 0.04, 0.04, 9.5, 'steel')
    # pump motors (vertical) inside house
    for k in range(4):
        xx = px0 + 5.0 + k * 7.5
        cyl(mb, xx, cy_c, Z + 0.2, 1.1, 3.4, 16, 'steel_paint_blue', cap_top=True)
        cyl(mb, xx, cy_c, Z + 3.6, 0.7, 1.4, 12, 'steel_paint_blue', cap_top=True)
        cyl(mb, xx, cy_c, Z + 2.0, 1.5, 0.3, 16, 'steel_dark')
        tube(mb, [(xx, cy_c, Z + 0.2), (xx, cy_c - 7.0, Z + 0.2), (xx, cy_c - 7.0, Z - 4.0)], 0.7, 12, 'steel_dark') if False else None
    # gantry crane over screens + railings
    rail_line(mb, [(px1 + 0.5, cy_c - 17.5), (px1 + 0.5, cy_c + 17.5)], Z + 0.2)
    ceiling_lights(mb, px0 + 1, cy_c - 8.0, px1 - 1, cy_c + 8.0, Z + 8.9, 4, 2, i=2500.0, r=1000.0, every=3)
    for k in range(3):
        light(px1 + 1.0, cy_c - 10.0 + k * 10.0, Z + 6.0, 4000.0, 1500.0, (1.0, 0.9, 0.7))


def build_stack(mb, x, y, h=100.0):
    cyl(mb, x, y, Z, 3.2, 8.0, 24, 'concrete', r_top=2.8, cap_top=False)
    nb = 10
    for k in range(nb):
        mat = 'paint_red' if k % 2 == 0 else 'paint_white'
        z0_ = Z + 8.0 + k * (h - 8.0) / nb
        cyl(mb, x, y, z0_, 2.8 - 0.9 * (k / nb), (h - 8.0) / nb, 24, mat, r_top=2.8 - 0.9 * ((k + 1) / nb), cap_top=(k == nb - 1))
    for k in range(3):
        box(mb, x, y, Z + 40.0 + k * 25, 7.0, 0.3, 0.2, 'steel_dark') if False else None
    for zz in (Z + 30.0, Z + 60.0, Z + 90.0):
        cyl(mb, x, y, zz, 3.4 - 0.8 * ((zz - Z) / h), 0.25, 24, 'steel_dark', cap_top=True)
    cyl(mb, x, y, Z + h, 0.2, 3.0, 6, 'steel')
    cyl(mb, x, y, Z + h + 3.0, 0.45, 0.45, 8, 'led_red_big')

