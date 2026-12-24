"""Plant buildings with walkable interiors: auxiliary, fuel handling, control, turbine hall, diesel, intake."""
import math, random
from lib import *
from kit import *
from kit2 import *

Z = 10.0


def _entry_canopy(mb, x, y, z, w, depth, yaw_deg, label=None):
    """Architectural steel-and-glass exterior building entrance canopy + properly jamb-hinged open steel double doors."""
    loc = MB('ecan')
    # Local +X = outward from building wall
    box(loc, depth * 0.5, 0.0, 3.35, depth, w + 1.0, 0.22, 'steel_dark')
    box(loc, depth * 0.5, 0.0, 3.57, depth + 0.16, w + 1.16, 0.08, 'steel_galv')
    for sy in (-w * 0.5 - 0.35, w * 0.5 + 0.35):
        box(loc, depth - 0.25, sy, 0.0, 0.18, 0.18, 3.35, 'steel_dark')
        box(loc, depth - 0.25, sy, 0.0, 0.34, 0.34, 0.18, 'concrete')
    # Concrete threshold landing pad
    box(loc, depth * 0.55, 0.0, 0.0, depth + 0.8, w + 1.4, 0.04, 'concrete_new')
    # Heavy steel door jambs + open double industrial doors anchored directly at the jamb hinges (opened 90 deg outward)
    box(loc, 0.05, -w * 0.5, 0.0, 0.28, 0.14, 3.15, 'steel_dark')
    box(loc, 0.05,  w * 0.5, 0.0, 0.28, 0.14, 3.15, 'steel_dark')
    box(loc, 0.05,  0.0,    3.08, 0.28, w + 0.18, 0.14, 'steel_dark')
    dw = min(1.15, w * 0.42)
    box(loc, 0.10 + dw * 0.5, -w * 0.5 + 0.07, 0.04, dw, 0.07, 2.95, 'steel', rot=math.radians(6.0))
    box(loc, 0.10 + dw * 0.5,  w * 0.5 - 0.07, 0.04, dw, 0.07, 2.95, 'steel', rot=math.radians(-6.0))
    # Under-canopy LED downlight bar
    box(loc, depth * 0.5, 0.0, 3.31, 0.30, w * 0.75, 0.04, 'lamp')
    if label:
        sign(loc, label, depth + 0.06, 0.0, 3.46, w + 0.6, 0.42, 0.0, bg='paint_black', fg='paint_yellow', border='paint_white')
    mb.merge(loc, x, y, z, math.radians(yaw_deg))
    ang = math.radians(yaw_deg)
    light(x + math.cos(ang) * depth * 0.5, y + math.sin(ang) * depth * 0.5, z + 3.05, 1400.0, 950.0, (1.0, 0.96, 0.90), night=True)


def build_aux(mb, cx, cy, rng, mirror=1, name='AUX'):
    """Auxiliary building: 3 storeys, clean switchback stairwell shaft, unblocked architectural entrances,
    corridor + equipment rooms, 3D fire cabinets, balanced non-blowout lighting."""
    x0, x1 = cx + 26.5, cx + 26.5 + 44.0
    y0, y1 = cy - 26.0, cy + 26.0
    H = 27.0
    sx, sy = x1 - x0, y1 - y0
    mx, my = (x0 + x1) / 2, (y0 + y1) / 2

    # Clean dedicated switchback stairwell shaft at west end of central corridor:
    # x in [x0 + 2.8, x0 + 12.6], y in [cy - 2.35, cy + 2.35] (exact floor cut-outs on L1 & L2!)
    st_x0 = x0 + 2.8
    st_len = 9.8
    st_w = 2.05
    hole_local = (st_x0 - mx - 0.08, -(st_w + 0.22), st_x0 + st_len - mx + 0.08, (st_w + 0.22))
    holes = [(9.0, hole_local), (18.0, hole_local)]

    # Prominent, unblocked architectural entrances on South, North, and East (zero hidden alley doors!)
    ops = [
        O('E',   0.0, 4.2, 4.0),
        O('S',   4.0, 3.4, 3.2),
        O('N',   4.0, 3.4, 3.2),
        O('S',  15.0, 3.8, 3.8),
        O('N',  15.0, 3.8, 3.8),
    ]
    for k in range(5):
        ops.append(O('S', -10 + k * 6, 1.8, 0.9, sill=6.5 + 9 * (k % 3), glass=True, mull=1))
        ops.append(O('N', -10 + k * 6, 1.8, 0.9, sill=6.5 + 9 * (k % 3), glass=True, mull=1))

    shell(mb, mx, my, sx, sy, Z, H, 0.6, 'concrete', 0.0, ops=ops, floors=holes, parapet=1.2, floor_mat='concrete_worn')

    uname = 'UNIT 3' if mirror > 0 else 'UNIT 2'
    sign(mb, "AUXILIARY BUILDING", mx, y0 - 0.08, Z + 5.8, 16.0, 1.0, -90.0, bg='steel_dark', fg='paint_white', border='paint_yellow')
    sign(mb, uname, mx, y0 - 0.08, Z + 4.6, 6.0, 0.68, -90.0, bg='paint_black', fg='paint_yellow')
    sign(mb, "AUXILIARY BUILDING — " + uname, mx, y1 + 0.08, Z + 5.6, 18.0, 0.95, 90.0, bg='steel_dark', fg='paint_white', border='paint_yellow')

    # Architectural entrance canopies + open doors on South, North, and East
    _entry_canopy(mb, mx + 4.0, y0, Z, 3.4, 2.8, -90.0, "AUXILIARY BLDG ENTRY — " + uname)
    _entry_canopy(mb, mx + 4.0, y1, Z, 3.4, 2.8,  90.0, "AUXILIARY BLDG ENTRY — " + uname)
    _entry_canopy(mb, x1,       cy, Z, 4.2, 2.8,   0.0, "AUX EQUIPMENT ACCESS")

    # Enclosed elevated pipeway connector between Containment east wall and Aux west wall (no dark empty crack!)
    box2(mb, cx + 23.6, cy - 6.0, x0 + 0.2, cy + 6.0, Z + 10.5, Z + 16.5, 'concrete')
    box2(mb, cx + 23.6, cy - 6.2, x0 + 0.2, cy + 6.2, Z + 16.5, Z + 16.9, 'steel_dark')

    # Roof HVAC & filter units
    for i in range(5):
        box(mb, x0 + 7 + i * 8, cy + (6 if i % 2 else -6), Z + H, 3.2, 2.2, 1.9, 'steel_paint_blue')
        cyl(mb, x0 + 7 + i * 8, cy + (-6 if i % 2 else 6), Z + H, 0.9, 1.5, 12, 'steel_dark')

    # Clean switchback stairwells (L0 -> L1 -> L2) inside the exact open shaft + top safety guardrails!
    for zr in (0.0, 9.0):
        hx0, hy0, hx1, hy1 = switchback_stairs(mb, st_x0, cy, Z + zr, Z + zr + 9.0, shaft_len=st_len, lane_w=st_w, mat='concrete', rmat='paint_yellow')
        z_top = Z + zr + 9.0
        # Guardrail along the 3 closed edges of the floor opening above (west entry edge stays open!)
        rail_line(mb, [(hx0, hy0), (hx1, hy0), (hx1, hy1), (hx0, hy1)], z_top, mat='paint_yellow', h=1.05)
        light(st_x0 + st_len * 0.5, cy, Z + zr + 4.8, 1200.0, 850.0, (1.0, 0.96, 0.90))
        light(st_x0 + st_len * 0.5, cy, Z + zr + 8.4, 1300.0, 900.0, (1.0, 0.96, 0.90))

    # Rooms per storey (cleanly clear of exterior doorway lobbies!)
    kinds = [
        ['pumps', 'pumps', 'hx', 'tanks', 'pumps', 'valves'],
        ['elec', 'hvac', 'battery', 'elec', 'valves', 'storage'],
        ['hvac', 'tanks', 'hx', 'hvac', 'elec', 'storage'],
    ]
    LABELS = {
        'pumps': 'PUMP ROOM', 'hx': 'HEAT EXCHANGERS', 'tanks': 'TANKS', 'valves': 'VALVE GALLERY',
        'elec': 'ELECTRICAL', 'hvac': 'HVAC', 'battery': 'BATTERY', 'storage': 'STORAGE',
    }
    bx0 = st_x0 + st_len + 2.6   # wide 2.6 m landing east of stairwell!
    bw = (x1 - 1.0 - bx0) / 3.0
    for st in range(3):
        zf = Z + 9.0 * st
        # Central corridor walls (wider 4.4 m corridor!) with wide framed doorways
        for side in (-1, 1):
            yw = cy + side * 2.2
            doors = [((i + 0.5) * bw, 1.8, 2.5) for i in range(3)]
            partition(mb, bx0, yw, x1 - 0.6, yw, zf, 9.0 - 0.35, 0.25, 'plaster_white', doors)
            # Yellow floor walkway edge stripe along corridor
            box(mb, (bx0 + x1 - 0.8) * 0.5, cy + side * 1.85, zf + 0.015, x1 - 0.8 - bx0, 0.09, 0.008, 'paint_yellow')
        # Cross walls separating rooms
        for i in range(1, 3):
            for side in (-1, 1):
                ya, yb = (cy + side * 2.2, cy + side * (sy / 2 - 0.6))
                partition(mb, bx0 + i * bw, ya, bx0 + i * bw, yb, zf, 9.0 - 0.35, 0.25, 'plaster_white')
        # Fill rooms — inset 3.2 m from exterior doorways on Level 0 so every entrance opens into a clean lobby!
        for i in range(3):
            for k, side in enumerate((-1, 1)):
                kind = kinds[st][i * 2 + k]
                xa, xb = bx0 + i * bw + 0.35, bx0 + (i + 1) * bw - 0.35
                inset_ext = 3.6 if (st == 0 and i in (1, 2)) else 0.9
                if side < 0:
                    ya, yb = cy - sy / 2 + inset_ext, cy - 2.5
                else:
                    ya, yb = cy + 2.5, cy + sy / 2 - inset_ext
                fill_room(mb, kind, xa, ya, xb, yb, zf, 9.0, rng)
                room_label(mb, LABELS.get(kind, kind.upper()), (xa + xb) / 2, cy + side * 2.34, zf + 2.4, 90.0 if side < 0 else -90.0, "L%d" % st, w=min(2.8, xb - xa - 0.4))
        # West rooms (flanking the stairwell shaft, well clear of stair entries!)
        fill_room(mb, 'valves', x0 + 1.0, cy + 3.4, st_x0 + st_len, y1 - 1.0, zf, 9.0, rng)
        fill_room(mb, 'elec',   x0 + 1.0, y0 + 1.0, st_x0 + st_len, cy - 3.4, zf, 9.0, rng)
        room_label(mb, "PENETRATION / VALVES", (x0 + 1.0 + st_x0 + st_len) / 2, cy + 3.3, zf + 2.3, -90.0, "L%d" % st, w=4.0)
        room_label(mb, "MCC / ELECTRICAL",     (x0 + 1.0 + st_x0 + st_len) / 2, cy - 3.3, zf + 2.3,  90.0, "L%d" % st, w=4.0)
        # Corridor overhead pipe rack, 3D fire cabinet, and balanced non-blowout lighting
        fire_cabinet(mb, bx0 - 0.14, cy - 2.6, zf + 1.05, yaw_deg=180.0)
        pipe_rack_run(mb, bx0, cy, x1 - 1.0, cy, zf + 7.4, 3)
        ceiling_lights(mb, bx0, cy - 0.6, x1 - 1.0, cy + 0.6, zf + 8.6, 5, 1, i=1250.0, r=850.0, every=2)
    return (x0, y0, x1, y1)


def build_fuel(mb, wmb, cx, cy, rng):
    """High-detail Fuel Handling Building: deep stainless Spent Fuel Pool, fuel assemblies, multi-tier
    refuel bridge crane, dry cask loading pit & rail dolly, decon pit, clean switchback stairwell & roof trusses."""
    sx, sy, H = 46.0, 32.0, 30.0
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    ops = [O('S', -14, 6.0, 6.0), O('W', 0, 3.4, 3.4), O('E', 0, 3.4, 3.4), O('N', 10, 3.4, 3.4)]
    for k in range(6):
        ops.append(O('S', -18 + k * 7, 2.2, 1.0, sill=22.0, glass=True, mull=1))
        ops.append(O('N', -18 + k * 7, 2.2, 1.0, sill=22.0, glass=True, mull=1))

    # Clean switchback stairwell at SW corner (Z -> Z+7 -> Z+14 operating deck) + exact pool cavity opening!
    st_x0 = x0 + 2.2
    st_cy = y0 + 4.0
    st_len = 9.2
    st_w = 1.9
    st_hole = (st_x0 - cx - 0.1, st_cy - cy - (st_w + 0.22), st_x0 + st_len - cx + 0.1, st_cy - cy + (st_w + 0.22))
    # Pool cavity cut-out + Cask Loading Pit cut-out in operating floor Z+14
    holes = [(14.0, [st_hole, (-7.0, -5.0, 7.0, 5.0), (9.0, -3.5, 14.5, 3.5)])]
    shell(mb, cx, cy, sx, sy, Z, H, 0.9, 'concrete', 0.0, ops=ops, floors=holes, parapet=1.5)

    sign(mb, "FUEL HANDLING BUILDING", cx, y0 - 0.08, Z + 6.4, 15.0, 1.0, -90.0, bg='steel_dark', fg='paint_white', border='paint_yellow')
    sign(mb, "SPENT FUEL POOL  —  RADIATION CONTROLLED AREA", cx, y0 - 0.08, Z + 5.1, 14.0, 0.65, -90.0, bg='paint_yellow', fg='paint_black')
    _entry_canopy(mb, x0, cy, Z, 3.4, 2.6, 180.0, "FUEL HANDLING ENTRY")
    _entry_canopy(mb, x1, cy, Z, 3.4, 2.6,   0.0, "FUEL BLDG EAST")

    # ---- Ground floor (Z): Pool Cooling Pumps, HX, Demineralizer Skids (inset clear of doors & stairs!)
    fill_room(mb, 'pumps',  x0 + 13.0, y0 + 1.4, cx - 1.5, cy - 3.5, Z, 14.0, rng)
    fill_room(mb, 'hx',     cx + 1.5,  y0 + 1.4, x1 - 1.4, cy - 3.5, Z, 14.0, rng)
    fill_room(mb, 'valves', x0 + 2.0,  cy + 3.5, cx - 1.5, y1 - 1.4, Z, 14.0, rng)
    fill_room(mb, 'hvac',   cx + 1.5,  cy + 3.5, x1 - 1.4, y1 - 1.4, Z, 14.0, rng)
    room_label(mb, "SFP COOLING PUMPS",     (x0 + 13.0 + cx - 1.5) / 2, cy - 3.6, Z + 2.3, -90.0)
    room_label(mb, "SFP HEAT EXCHANGERS",   (cx + 1.5 + x1 - 1.4) / 2,  cy - 3.6, Z + 2.3, -90.0)
    room_label(mb, "FUEL TRANSFER VALVES",  (x0 + 2.0 + cx - 1.5) / 2,  cy + 3.4, Z + 2.3,  90.0)
    room_label(mb, "FUEL BLDG HEPA / HVAC", (cx + 1.5 + x1 - 1.4) / 2,  cy + 3.4, Z + 2.3,  90.0)

    # Clean 2-stage switchback stairwell (Z -> Z+7 -> Z+14 operating deck)
    hx0, hy0, hx1, hy1 = switchback_stairs(mb, st_x0, st_cy, Z, Z + 7.0, shaft_len=st_len, lane_w=st_w)
    switchback_stairs(mb, st_x0, st_cy, Z + 7.0, Z + 14.0, shaft_len=st_len, lane_w=st_w)
    rail_line(mb, [(hx0, hy0), (hx1, hy0), (hx1, hy1), (hx0, hy1)], Z + 14.0, mat='paint_yellow', h=1.05)

    # ---- Operating Floor (Z+14): Deep Stainless-Steel-Lined Spent Fuel Pool!
    px0, px1, py0, py1 = cx - 7.0, cx + 7.0, cy - 5.0, cy + 5.0
    # Heavy 1.8 m thick reinforced concrete pool basin walls down to Z+5.5 (deep 8.5 m pool!)
    box2(mb, px0 - 1.8, py0 - 1.8, px1 + 1.8, py1 + 1.8, Z + 0.0, Z + 5.5, 'concrete')
    box2(mb, px0, py0, px1, py1, Z + 5.5, Z + 5.65, 'steel_galv')  # stainless steel pool floor liner!
    for (ax, ay, bx, by) in (
        (px0 - 1.8, py0 - 1.8, px1 + 1.8, py0),
        (px0 - 1.8, py1,       px1 + 1.8, py1 + 1.8),
        (px0 - 1.8, py0,       px0,       py1),
        (px1,       py0,       px1 + 1.8, py1),
    ):
        box2(mb, ax, ay, bx, by, Z + 5.5, Z + 14.35, 'concrete')
    # Stainless steel pool wall liner cladding + raised curb & safety yellow stripe around pool rim
    box2(mb, px0, py0, px1, py0 + 0.08, Z + 5.65, Z + 14.35, 'steel_galv')
    box2(mb, px0, py1 - 0.08, px1, py1, Z + 5.65, Z + 14.35, 'steel_galv')
    box2(mb, px0, py0, px0 + 0.08, py1, Z + 5.65, Z + 14.35, 'steel_galv')
    box2(mb, px1 - 0.08, py0, px1, py1, Z + 5.65, Z + 14.35, 'steel_galv')
    box2(mb, px0 - 0.35, py0 - 0.35, px1 + 0.35, py0, Z + 14.0, Z + 14.38, 'steel')
    box2(mb, px0 - 0.35, py1, px1 + 0.35, py1 + 0.35, Z + 14.0, Z + 14.38, 'steel')
    box2(mb, px0 - 0.35, py0, px0, py1, Z + 14.0, Z + 14.38, 'steel')
    box2(mb, px1, py0, px1 + 0.35, py1, Z + 14.0, Z + 14.38, 'steel')
    # Crystal-clear translucent borated pool water at Z+14.05
    box2(wmb, px0 + 0.08, py0 + 0.08, px1 - 0.08, py1 - 0.08, Z + 14.00, Z + 14.05, 'pool_water')

    # High-density stainless steel Spent Fuel Storage Racks (4.2 m tall) + individual zirconium fuel assemblies!
    for i in range(5):
        for j in range(2):
            rx = px0 + 1.0 + i * 2.45
            ry = py0 + 0.9 + j * 4.3
            # Stainless rack frame + seismic baseplate
            box(mb, rx + 1.0, ry + 1.9, Z + 5.65, 2.05, 3.85, 0.20, 'steel_dark')
            box(mb, rx + 1.0, ry + 1.9, Z + 5.85, 1.96, 3.76, 4.15, 'steel')
            # Grid of square fuel assembly top nozzles (metallic + subtle Cherenkov blue glow on freshly offloaded cells!)
            for a in range(6):
                for b in range(11):
                    if rng.random() < 0.82:
                        fx = rx + 0.20 + a * 0.31
                        fy = ry + 0.22 + b * 0.32
                        box(mb, fx, fy, Z + 10.0, 0.22, 0.22, 0.14, 'steel_galv')
                        if rng.random() < 0.35:
                            box(mb, fx, fy, Z + 10.14, 0.14, 0.14, 0.04, 'mcr_led_blue')

    # ---- Detailed Fuel Handling Bridge Machine spanning the Spent Fuel Pool (upgraded with glazed cab, festoons & guide rollers!)
    bx = cx - 0.5
    for ry in (py0 - 1.15, py1 + 1.15):
        box2(mb, px0 - 2.5, ry - 0.22, px1 + 8.5, ry + 0.22, Z + 14.0, Z + 14.35, 'steel_dark')
        box2(mb, px0 - 2.5, ry - 0.07, px1 + 8.5, ry + 0.07, Z + 14.35, Z + 14.48, 'steel')
    # Submerged stainless quartz pool niche floodlights along North & South pool walls (real Cherenkov lighting!)
    for qx in (px0 + 3.0, cx, px1 - 3.0):
        for qy, qd in ((py0 + 0.10, 1.0), (py1 - 0.10, -1.0)):
            box(mb, qx, qy, Z + 12.6, 0.55, 0.10, 0.36, 'steel_dark')
            box(mb, qx, qy + qd * 0.06, Z + 12.64, 0.44, 0.03, 0.26, 'mcr_led_blue')
    # Twin safety-yellow box-girder bridge deck + operator walkway + railings + glazed operator booth + telescoping mast
    for ox in (-0.85, 0.85):
        box2(mb, bx + ox - 0.22, py0 - 1.35, bx + ox + 0.22, py1 + 1.35, Z + 15.2, Z + 16.0, 'paint_yellow')
        for ry in (py0 - 1.15, py1 + 1.15):
            box(mb, bx + ox, ry, Z + 14.48, 0.58, 0.58, 0.72, 'steel_dark')
    box2(mb, bx - 0.65, py0 - 1.2, bx + 0.65, py1 + 1.2, Z + 15.95, Z + 16.05, 'metal_plate')
    rail_line(mb, [(bx - 0.9, py0 - 1.1), (bx - 0.9, py1 + 1.1)], Z + 16.0, mat='paint_yellow', h=1.05)
    rail_line(mb, [(bx + 0.9, py0 - 1.1), (bx + 0.9, py1 + 1.1)], Z + 16.0, mat='paint_yellow', h=1.05)
    # Trolley hoist carriage + glazed operator control booth + glowing X/Y coordinate console + amber beacon
    box(mb, bx, cy + 0.5, Z + 16.05, 1.5, 2.2, 1.35, 'steel_paint_blue')
    box(mb, bx - 0.15, cy - 1.65, Z + 16.05, 1.35, 1.55, 1.05, 'mcr_panel_sage')
    box(mb, bx - 0.15, cy - 1.65, Z + 17.10, 1.28, 1.48, 1.05, 'glass')
    box(mb, bx - 0.15, cy - 1.65, Z + 18.15, 1.42, 1.62, 0.10, 'steel_dark')
    box(mb, bx - 0.48, cy - 1.65, Z + 17.15, 0.08, 0.85, 0.40, 'mcr_crt_cyan')
    cyl(mb, bx - 0.15, cy - 1.65, Z + 18.25, 0.09, 0.16, 10, 'mcr_led_amber', cap_top=True)
    cyl(mb, bx, cy + 0.5, Z + 10.6, 0.17, 8.8, 12, 'steel_galv', cap_top=True)
    cyl(mb, bx, cy + 0.5, Z + 10.2, 0.28, 0.55, 12, 'paint_yellow', cap_top=True)

    # ---- Dry Cask Loading Pit (East of SFP) + Finned HI-TRAC Spent Fuel Transfer Cask + Rigging Spreader Beam!
    cx_pit = cx + 11.75
    box2(mb, cx + 9.0, cy - 3.5, cx + 14.5, cy + 3.5, Z + 9.0, Z + 9.2, 'steel_galv')
    box2(mb, cx + 9.0, cy - 3.5, cx + 14.5, cy - 3.3, Z + 9.0, Z + 14.2, 'concrete')
    box2(mb, cx + 9.0, cy + 3.3, cx + 14.5, cy + 3.5, Z + 9.0, Z + 14.2, 'concrete')
    box2(mb, cx + 14.3, cy - 3.5, cx + 14.5, cy + 3.5, Z + 9.0, Z + 14.2, 'concrete')
    box2(mb, cx + 7.0, cy - 1.2, cx + 9.0, cy + 1.2, Z + 9.0, Z + 14.0, 'steel_galv')
    # Massive finned cylindrical HI-TRAC stainless transfer cask with lifting trunnions & bolted shield lid!
    cyl(mb, cx_pit, cy, Z + 9.2, 1.38, 5.2, 24, 'steel', cap_top=True)
    for z_fin in (Z + 10.0, Z + 11.0, Z + 12.0, Z + 13.0, Z + 13.8):
        cyl(mb, cx_pit, cy, z_fin, 1.50, 0.14, 24, 'steel_dark', cap_top=True)
    cyl(mb, cx_pit, cy, Z + 14.4, 1.52, 0.30, 24, 'steel_galv', cap_top=True)
    for sg_t in (-1.0, 1.0):
        tube(mb, [(cx_pit, cy + sg_t * 1.35, Z + 13.8), (cx_pit, cy + sg_t * 1.72, Z + 13.8)], 0.16, 12, 'paint_yellow')
    rail_line(mb, [(cx + 8.6, cy - 3.9), (cx + 14.9, cy - 3.9), (cx + 14.9, cy + 3.9), (cx + 8.6, cy + 3.9)], Z + 14.0, closed=True)

    # Contamination Area Step-Off Pad, Portable HEPA Filter Cart & Radiation Area Monitor on Operating Deck!
    box(mb, cx - 10.5, cy - 8.2, Z + 14.01, 2.2, 1.4, 0.02, 'hazard_stripe')
    box(mb, cx - 14.2, cy + 8.4, Z + 14.0, 1.6, 0.9, 1.45, 'steel_paint_green')  # portable HEPA filter cart
    cyl(mb, cx - 14.2, cy + 8.4, Z + 15.45, 0.24, 0.45, 10, 'steel_galv', cap_top=True)
    # Wall-mounted Radiation Area Monitor (RAM) with glowing amber strobe
    box(mb, cx - 9.8, py1 + 2.6, Z + 15.2, 0.45, 0.28, 0.55, 'mcr_panel_sage')
    cyl(mb, cx - 9.8, py1 + 2.6, Z + 15.80, 0.08, 0.14, 10, 'mcr_led_amber', cap_top=True)

    # ---- Fuel Pool Chemistry & Radiation Monitoring Console Station (North-West Deck, clear of SW stairwell!)
    box(mb, cx - 14.5, cy + 13.2, Z + 14.0, 5.2, 1.15, 2.05, 'mcr_panel_sage')
    box(mb, cx - 14.5, cy + 12.60, Z + 15.05, 4.8, 0.04, 0.72, 'mcr_bench_dark')
    for ci_f in range(3):
        fx_c = cx - 16.1 + ci_f * 1.60
        box(mb, fx_c, cy + 12.56, Z + 15.16, 0.82, 0.02, 0.48, 'mcr_crt_cyan' if ci_f != 1 else 'mcr_crt_green')
    box(mb, cx - 14.5, cy + 11.4, Z + 14.0, 3.6, 0.85, 0.78, 'mcr_desk_walnut')
    # Yellow-and-black RCA boundary rope stanchions separating south clean aisle from pool deck
    for sk in range(5):
        sy_st = py0 - 3.4
        sx_st = px0 - 1.5 + sk * 4.2
        cyl(mb, sx_st, sy_st, Z + 14.0, 0.16, 0.05, 8, 'rubber', cap_top=True)
        cyl(mb, sx_st, sy_st, Z + 14.05, 0.03, 0.94, 8, 'paint_yellow', cap_top=True)
        if sk < 4:
            tube(mb, [(sx_st, sy_st, Z + 14.88), (sx_st + 2.10, sy_st, Z + 14.74), (sx_st + 4.2, sy_st, Z + 14.88)], 0.018, 6, 'paint_yellow', caps=False)

    # ---- Spent Fuel Cask Decontamination & Washdown Bay (East-North Deck — fills empty right half!)
    dx0, dx1 = cx + 15.4, x1 - 1.8
    dy0, dy1 = cy + 4.8, y1 - 2.2
    box2(mb, dx0, dy0, dx1, dy1, Z + 14.0, Z + 14.06, 'metal_plate')
    box2(mb, dx0, dy0, dx1, dy0 + 0.18, Z + 14.0, Z + 14.22, 'hazard_stripe')
    box2(mb, dx0, dy0, dx0 + 0.18, dy1, Z + 14.0, Z + 14.22, 'hazard_stripe')
    # Stainless decontamination spray cabinet, jib boom & coiled washdown hose reel
    box(mb, dx1 - 1.2, (dy0 + dy1) * 0.5, Z + 14.06, 1.35, 3.2, 2.2, 'steel_galv')
    cyl(mb, dx0 + 1.2, dy1 - 1.2, Z + 14.06, 0.14, 3.6, 10, 'paint_yellow', cap_top=True)
    box(mb, dx0 + 2.6, dy1 - 1.2, Z + 17.45, 3.0, 0.22, 0.24, 'paint_yellow')
    cyl(mb, dx0 + 1.2, dy0 + 1.2, Z + 15.2, 0.32, 0.24, 12, 'paint_red', cap_top=True)  # washdown hose reel

    # ---- Cask Lid & Heavy Rigging Spreader-Beam Laydown Pad (East-South Deck — fills empty right half!)
    lx0, lx1 = cx + 15.4, x1 - 1.8
    ly0, ly1 = y0 + 2.2, cy - 4.8
    box2(mb, lx0, ly0, lx1, ly1, Z + 14.0, Z + 14.04, 'hazard_stripe')
    box2(mb, lx0 + 0.25, ly0 + 0.25, lx1 - 0.25, ly1 - 0.25, Z + 14.04, Z + 14.07, 'metal_plate')
    # Bolted stainless HI-TRAC shield lid resting on heavy timber cribbing
    for dy_c in (-0.95, 0.95):
        box(mb, (lx0 + lx1) * 0.5, (ly0 + ly1) * 0.5 + dy_c, Z + 14.07, 2.6, 0.28, 0.28, 'wood_dark')
    cyl(mb, (lx0 + lx1) * 0.5, (ly0 + ly1) * 0.5, Z + 14.35, 1.48, 0.36, 22, 'steel_galv', cap_top=True)
    cyl(mb, (lx0 + lx1) * 0.5, (ly0 + ly1) * 0.5, Z + 14.71, 0.22, 0.26, 10, 'paint_yellow', cap_top=True)
    # Yellow 125-ton lifting spreader beam resting on stands + red rolling tool chest
    box(mb, lx0 + 1.1, (ly0 + ly1) * 0.5, Z + 14.07, 0.45, 4.4, 0.58, 'paint_yellow')
    box(mb, lx1 - 1.1, ly0 + 1.2, Z + 14.07, 1.35, 0.68, 1.12, 'paint_red')

    # High-contrast submerged stainless fuel rack top-frame crossbars (clearly visible through translucent blue pool water!)
    for ix_r in range(6):
        rx_g = px0 + 0.8 + ix_r * 2.45
        box(mb, rx_g, cy, Z + 10.16, 0.12, 9.2, 0.08, 'steel_galv')
    for iy_r in range(3):
        ry_g = py0 + 0.8 + iy_r * 4.2
        box(mb, cx, ry_g, Z + 10.16, 13.0, 0.12, 0.08, 'steel_galv')

    # Fuel Transfer Canal (west toward containment) + New Fuel Storage Vault (along North wall, clear of East laydown!)
    box2(mb, px0 - 1.8 - 6.5, cy - 1.1, px0 - 1.8, cy + 1.1, Z + 12.2, Z + 14.35, 'concrete')
    for k in range(5):
        box(mb, cx + 1.5 + k * 2.2, y1 - 3.2, Z + 14.0, 1.45, 2.4, 1.6, 'steel_paint_green')
    sign(mb, "SPENT FUEL POOL — DEPTH 12m", cx, py1 + 2.2, Z + 16.5, 8.0, 0.55, -90.0, bg='paint_yellow', fg='paint_black', border='paint_black')

    # Overhead 125-ton Fuel Cask Crane + Steel Roof Trusses + 3D High-Bay Pendant Bells + Climbable Ladder!
    crane_bridge(mb, x0 + 1.5, x1 - 1.5, y0 + 3.0, y1 - 3.0, Z + 24.5, hook=True)
    for k in range(7):
        tx = x0 + 4.0 + k * 6.3
        box(mb, tx, cy, Z + H - 0.85, 0.30, sy - 2.0, 0.65, 'steel_dark')
        for py_l in (cy - 9.5, cy, cy + 9.5):
            cyl(mb, tx, py_l, Z + H - 1.8, 0.03, 0.95, 6, 'steel_dark')
            cyl(mb, tx, py_l, Z + H - 2.15, 0.36, 0.35, 12, 'steel_galv', r_top=0.14, cap_top=True)
            cyl(mb, tx, py_l, Z + H - 2.20, 0.32, 0.05, 12, 'lamp_mh', cap_top=True)
    register_ladder(mb, x1 - 1.2, y1 - 3.2, Z + 14.0, Z + 24.5, yaw_deg=0.0, cage=True)

    # Pool perimeter guardrails & crisp balanced lighting (including vivid Cherenkov blue glow!)
    rail_line(mb, [(px0 - 2.4, py0 - 2.4), (px1 + 2.4, py0 - 2.4), (px1 + 2.4, py1 + 2.4), (px0 - 2.4, py1 + 2.4)], Z + 14.0, closed=True)
    ceiling_lights(mb, x0 + 2.5, y0 + 2.5, x1 - 2.5, y1 - 2.5, Z + 28.4, 5, 3, i=2600.0, r=2000.0, every=2)
    light(cx, cy, Z + 13.4, 3400.0, 1650.0, (0.18, 0.66, 1.0))   # vivid underwater Cherenkov blue glow!
    light(cx + 15.0, cy, Z + 21.0, 1600.0, 1400.0, (1.0, 0.97, 0.92))
    light(cx, cy, Z + 6.5,  1400.0, 1000.0, (1.0, 0.96, 0.90))
    return (x0, y0, x1, y1)


def room_label(mb, title, x, y, z, facing_yaw, sub=None, w=3.6):
    """Door / wall plaque so a room is obvious from the corridor."""
    sign(mb, title, x, y, z + 0.55, w, 0.42, facing_yaw, bg='paint_black', fg='paint_white', border='paint_yellow')
    if sub:
        sign(mb, sub, x, y, z + 0.18, w, 0.28, facing_yaw, bg='paint_black', fg='paint_yellow')


def build_control(mb, cx, cy, rng):
    """Control building with wide-open west storefront double doors, clean switchback stairwell
    straight up to Level 2 Main Control Room vestibule, reception desk & stainless elevator bank."""
    sx, sy = 56.0, 36.0
    z0 = Z
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    H = 17.0
    # IMPORTANT: West entrance ('W', 0, 3.6, 3.2) has NO blocking glass pane — completely open walkable doorway!
    ops = [
        O('W',  0.0, 3.6, 3.2),
        O('W', -6.0, 3.2, 2.2, sill=0.9, glass='glass_blue', mull=2),
        O('W',  6.0, 3.2, 2.2, sill=0.9, glass='glass_blue', mull=2),
        O('S', -8.0, 3.2, 3.0),
        O('N', -8.0, 3.2, 3.0),
        O('E',  0.0, 3.2, 3.0),
    ]
    for k in range(7):
        ops.append(O('S', -22 + k * 7.5, 1.8, 1.3, sill=11.5, glass=True, mull=1))
        ops.append(O('N', -22 + k * 7.5, 1.8, 1.3, sill=11.5, glass=True, mull=1))

    # Clean switchback stairwell shaft (x0 + 3.0 .. x0 + 11.2, y = cy - 2.35 .. cy + 2.35)
    # + REAL Control Room Elevator Hoistway Shaft (x0 + 12.0 .. x0 + 14.8, y = cy + 5.85 .. cy + 8.75 -> center (-49.6, +7.25)!)
    # Leaves a huge 4.8 m open landing at x0 + 11.2 .. x0 + 16.0 straight into Level 2 MCR double doors!
    st_x0 = x0 + 3.0
    st_len = 8.2
    st_w = 1.95
    st_hole = (st_x0 - cx - 0.10, -(st_w + 0.22), st_x0 + st_len - cx + 0.10, (st_w + 0.22))
    el_x0, el_x1 = x0 + 12.0, x0 + 14.8
    el_y0, el_y1 = cy + 5.85, cy + 8.75
    el_hole = (el_x0 - cx, el_y0 - cy, el_x1 - cx, el_y1 - cy)
    holes = [(5.5, [st_hole, el_hole]), (11.0, [st_hole, el_hole])]

    shell(mb, cx, cy, sx, sy, z0, H, 0.7, 'concrete', 0.0, ops=ops, floors=holes, parapet=1.0)

    # Architectural entrance canopies on West (Main), North, and South doors (West depth 1.8 m clears PA fence at x=-66!)
    _entry_canopy(mb, x0,      cy, z0, 3.6, 1.8, 180.0, "CONTROL BUILDING — MAIN ENTRANCE")
    _entry_canopy(mb, cx - 8., y0, z0, 3.6, 2.6, -90.0, "CONTROL BUILDING — MAIN CONTROL ROOM (L2)")
    _entry_canopy(mb, cx - 8., y1, z0, 3.6, 2.6,  90.0, "CONTROL BUILDING — SOUTH ENTRY")

    # Exterior building ID + clear wayfinding to Level 2 Main Control Room
    sign(mb, "CONTROL BUILDING", x0 - 0.08, cy, z0 + 5.2, 15.0, 1.15, 180.0, bg='steel_dark', fg='paint_white', border='paint_yellow')
    sign(mb, "MAIN CONTROL ROOM  (LEVEL 2)", x0 - 0.08, cy, z0 + 3.9, 13.0, 0.72, 180.0, bg='paint_black', fg='paint_yellow')
    sign(mb, "CONTROL BUILDING  —  MAIN CONTROL ROOM (LEVEL 2)", cx - 8.0, y0 - 0.08, z0 + 4.8, 18.0, 0.95, -90.0, bg='paint_black', fg='paint_yellow', border='paint_white')

    # Clean switchback stairwells (L0 -> L1 -> L2) with upper-floor guardrails around shaft
    for zr in (0.0, 5.5):
        hx0, hy0, hx1, hy1 = switchback_stairs(mb, st_x0, cy, z0 + zr, z0 + zr + 5.5, shaft_len=st_len, lane_w=st_w)
        rail_line(mb, [(hx0, hy0), (hx1, hy0), (hx1, hy1), (hx0, hy1)], z0 + zr + 5.5, mat='paint_yellow', h=1.05)

    # Real 3-storey Elevator Hoistway Enclosure (West, East, South solid shaft walls; North face open at each floor landing for APWRElevator!)
    box2(mb, el_x0 - 0.22, el_y0 - 0.10, el_x0,        el_y1 + 0.22, z0, z0 + H - 0.4, 'plaster_white')
    box2(mb, el_x1,        el_y0 - 0.10, el_x1 + 0.22, el_y1 + 0.22, z0, z0 + H - 0.4, 'plaster_white')
    box2(mb, el_x0 - 0.22, el_y1,        el_x1 + 0.22, el_y1 + 0.22, z0, z0 + H - 0.4, 'plaster_white')

    # Room-appropriate painted interior walls, tile floors, cove baseboards, chair rails & suspended acoustic ceilings
    # across ALL 3 levels of the Control Building Lobby & MCR Approach Corridor (eliminates raw concrete & floating walls!)
    st_cut = (st_x0 - 0.12, cy - (st_w + 0.24), st_x0 + st_len + 0.12, cy + (st_w + 0.24))
    for lv_i, zr_e in enumerate((0.0, 5.5, 11.0)):
        ze = z0 + zr_e
        fh_lv = 5.15 if lv_i < 2 else 4.35
        # Tile floor across lobby / vestibule with exact stairwell cut-out on L1 & L2
        if lv_i == 0:
            box2(mb, x0 + 0.72, cy - 6.0, x0 + 16.0, cy + 6.0, ze, ze + 0.04, 'tile_floor')
        else:
            slab(mb, x0 + 0.72, cy - 6.0, x0 + 16.0, cy + 6.0, ze + 0.04, 0.04, 'tile_floor', hole=st_cut)
        # Suspended acoustic tile ceiling with exact stairwell cut-out + clean recessed LED troffers
        slab(mb, x0 + 0.72, cy - 6.0, x0 + 16.0, cy + 6.0, ze + fh_lv - 0.12, 0.12, 'mcr_ceil_tile', hole=st_cut)
        for lx in (x0 + 2.2, x0 + 12.6, x0 + 15.0):
            box(mb, lx, cy, ze + fh_lv - 0.27, 1.5, 0.55, 0.03, 'mcr_bench_dark')
            box(mb, lx, cy, ze + fh_lv - 0.30, 1.38, 0.44, 0.02, 'lamp')
        # Painted interior lobby walls along South (y = cy + 5.85, with elevator landing doorway opening!) & North (y = cy - 5.95, with corridor doorway!)
        # South vestibule wall: west of elevator (x0+0.72 .. el_x0) + elevator header above 2.50 m + east of elevator (el_x1 .. x0+16.0)
        box2(mb, x0 + 0.72, cy + 5.82, el_x0,        cy + 6.02, ze + 0.04, ze + fh_lv - 0.12, 'plaster_white')
        box2(mb, el_x0,     cy + 5.82, el_x1,        cy + 6.02, ze + 2.52, ze + fh_lv - 0.12, 'plaster_white')
        box2(mb, el_x1,     cy + 5.82, x0 + 16.0,    cy + 6.02, ze + 0.04, ze + fh_lv - 0.12, 'plaster_white')
        # Dark stainless elevator landing surround portal framing APWRElevator doors cleanly!
        box(mb, el_x0 + 0.18, cy + 5.84, ze + 0.04, 0.34, 0.26, 2.50, 'mcr_bench_dark')
        box(mb, el_x1 - 0.18, cy + 5.84, ze + 0.04, 0.34, 0.26, 2.50, 'mcr_bench_dark')
        box(mb, 0.5 * (el_x0 + el_x1), cy + 5.84, ze + 2.48, (el_x1 - el_x0), 0.26, 0.16, 'mcr_bench_dark')
        # North vestibule wall with wide 2.8 m open passage into North corridor/equipment rooms
        partition(mb, x0 + 0.72, cy - 5.95, x0 + 16.0, cy - 5.95, ze + 0.04, fh_lv - 0.16, 0.20, 'plaster_white',
                  doors=[(12.8, 2.8, 2.6)])
        # West interior painted plaster wall lining (flush inside concrete shell at x0+0.70, skipping main entrance & windows on L0)
        if lv_i > 0:
            box2(mb, x0 + 0.70, cy - 5.90, x0 + 0.80, cy + 5.85, ze + 0.04, ze + fh_lv - 0.12, 'plaster_white')
            box(mb, x0 + 0.82, cy, ze + 0.04, 0.03, 11.6, 0.16, 'mcr_bench_dark')
            box(mb, x0 + 0.82, cy, ze + 1.08, 0.025, 11.6, 0.06, 'mcr_trim_alum')
            fire_cabinet(mb, x0 + 0.80, cy - 3.6, ze + 1.05, yaw_deg=0.0)
        else:
            fire_cabinet(mb, x0 + 0.70, cy - 2.6, ze + 1.05, yaw_deg=0.0)
        # Baseboards & brushed-aluminum chair rails along North & South vestibule walls
        box(mb, x0 + 6.4, cy + 5.80, ze + 0.04, 11.0, 0.04, 0.16, 'mcr_bench_dark')
        box(mb, x0 + 6.4, cy + 5.80, ze + 1.08, 11.0, 0.03, 0.06, 'mcr_trim_alum')
        box(mb, x0 + 6.4, cy - 5.83, ze + 0.04, 11.0, 0.04, 0.16, 'mcr_bench_dark')
        box(mb, x0 + 6.4, cy - 5.83, ze + 1.08, 11.0, 0.03, 0.06, 'mcr_trim_alum')
        # Elevator floor placard mounted directly on painted South hoistway header wall!
        sign(mb, "ELEVATOR  |  LEVEL %d" % lv_i + (" — MAIN CONTROL ROOM" if lv_i == 2 else ""),
             0.5 * (el_x0 + el_x1), cy + 5.79, ze + 3.05, 4.4, 0.36, -90.0, bg='paint_black', fg='paint_yellow', border='paint_white')

    light(x0 + 2.2,  cy,       z0 + 4.2, 1450.0, 1000.0, (1.0, 0.97, 0.92))
    light(x0 + 13.5, cy - 1.5, z0 + 4.2, 1450.0, 1000.0, (1.0, 0.97, 0.92))
    light(x0 + 13.5, cy + 1.5, z0 + 4.2, 1450.0, 1000.0, (1.0, 0.97, 0.92))

    # Level 0 Lobby Security Check-in Counter positioned cleanly against painted South wall (y = cy + 4.8, zero obstruction!)
    box(mb, x0 + 6.5, cy + 4.8, z0 + 0.04, 3.6, 1.1, 0.96, 'mcr_bench_dark')
    box(mb, x0 + 6.5, cy + 4.8, z0 + 1.00, 3.7, 1.2, 0.06, 'mcr_desk_walnut')
    box(mb, x0 + 5.9, cy + 4.8, z0 + 1.06, 0.52, 0.05, 0.34, 'paint_black')
    box(mb, x0 + 5.9, cy + 4.76, z0 + 1.06, 0.46, 0.020, 0.28, 'mcr_crt_cyan')
    # Wall-mounted Plant Status LCD TV flush against painted South wall (y = cy + 5.78) + lobby visitor seating along North wall
    box(mb, x0 + 6.5, cy + 5.76, z0 + 1.65, 1.85, 0.08, 1.05, 'paint_black')
    box(mb, x0 + 6.5, cy + 5.70, z0 + 1.71, 1.72, 0.024, 0.93, 'mcr_crt_cyan')
    for vx_c in (x0 + 4.4, x0 + 6.4):
        box(mb, vx_c, cy - 5.1, z0 + 0.04, 0.72, 0.68, 0.42, 'mcr_chair_fabric')
        box(mb, vx_c, cy - 5.4, z0 + 0.44, 0.72, 0.12, 0.46, 'mcr_chair_fabric')
    box(mb, x0 + 5.4, cy - 5.05, z0 + 0.04, 0.70, 0.65, 0.44, 'mcr_desk_walnut')

    # Directional wayfinding signs mounted flush on painted North vestibule wall (y = cy - 5.82) — ZERO floating signs!
    sign(mb, "STAIRS & ELEVATOR TO MAIN CONTROL ROOM (LEVEL 2) ->", x0 + 6.2, cy - 5.80, z0 + 2.75, 8.2, 0.50, 90.0, bg='paint_black', fg='paint_yellow', border='paint_white')
    sign(mb, "L0: SWITCHGEAR & BATTERY  |  L1: RELAY  |  L2: MAIN CONTROL ROOM", x0 + 6.2, cy - 5.80, z0 + 2.18, 8.2, 0.34, 90.0, bg='paint_black', fg='paint_white')
    sign(mb, "LEVEL 1  —  UPSTAIRS OR ELEVATOR TO MAIN CONTROL ROOM ->", x0 + 6.2, cy - 5.80, z0 + 8.1, 8.2, 0.46, 90.0, bg='paint_black', fg='paint_yellow')

    # Level 0 & Level 1 equipment rooms (cleanly clear of lobby & north/south doors)
    fill_room(mb, 'elec',    x0 + 1.0,  y0 + 1.0, cx - 12.0, cy - 6.2, z0, 5.5, rng)
    room_label(mb, "480V SWITCHGEAR", (x0 + 1.0 + cx - 12.0) / 2, cy - 6.3, z0 + 2.0, -90.0, "LEVEL 0")
    fill_room(mb, 'battery', cx + 1.0,  y0 + 1.0, x1 - 1.0,  cy - 4.5, z0, 5.5, rng)
    room_label(mb, "BATTERY ROOM", (cx + 1.0 + x1 - 1.0) / 2, cy - 4.6, z0 + 2.0, -90.0, "125 VDC")
    fill_room(mb, 'elec',    x0 + 17.5, cy + 4.5, x1 - 1.0,  y1 - 1.0, z0, 5.5, rng)
    room_label(mb, "4.16 kV SWITCHGEAR", (x0 + 17.5 + x1 - 1.0) / 2, cy + 4.4, z0 + 2.0, 90.0, "LEVEL 0")

    fill_room(mb, 'elec',    x0 + 17.5, y0 + 1.0, x1 - 1.0, cy - 3.5, z0 + 5.5, 5.5, rng)
    room_label(mb, "RELAY / COMPUTER", (x0 + 17.5 + x1 - 1.0) / 2, cy - 3.6, z0 + 7.5, -90.0, "LEVEL 1")
    fill_room(mb, 'elec',    x0 + 17.5, cy + 3.5, x1 - 1.0, y1 - 1.0, z0 + 5.5, 5.5, rng)
    room_label(mb, "CABLE SPREADING", (x0 + 17.5 + x1 - 1.0) / 2, cy + 3.4, z0 + 7.5, 90.0, "LEVEL 1")
    for k in range(10):
        cable_tray(mb, x0 + 18.0 + k * 3.6, y0 + 1.0, x0 + 18.0 + k * 3.6, y1 - 1.0, z0 + 10.3, 0.6)

    # Level 2 & Level 1 stairwell vestibule lighting
    zc = z0 + 11.0
    light(x0 + 13.5, cy, zc + 3.5, 1450.0, 1000.0, (1.0, 0.97, 0.92))
    light(x0 + 13.5, cy, z0 + 5.5 + 3.6, 1350.0, 950.0, (1.0, 0.97, 0.92))
    return (x0, y0, x1, y1)


def turbine_set(mb, x, cy, zc, rng, mirror=1):
    """High-detail Tandem-Compound 1100 MWe Turbine-Generator set on operating deck (HP + 3 LP + Generator + Exciter + Iso-Phase Bus)."""
    xs0 = x
    # ---- Sculpted Front-Standard Turbine Governor & Thrust-Bearing Pedestal (replaces flat dark box!)
    # Heavy bolted baseplate + stepped industrial blue cast-iron main housing + brushed stainless cover plate
    box(mb, xs0 - 1.45, cy, zc - 1.55, 2.45, 2.95, 0.28, 'steel_dark')
    box(mb, xs0 - 1.45, cy, zc - 1.27, 2.15, 2.55, 1.68, 'steel_paint_blue')
    box(mb, xs0 - 1.45, cy, zc + 0.41, 1.88, 2.18, 0.72, 'steel_paint_blue')
    # Bolted upper cap flange & inspection hatch on top of front standard
    box(mb, xs0 - 1.45, cy, zc + 1.13, 2.02, 2.32, 0.14, 'steel_dark')
    box(mb, xs0 - 1.45, cy, zc + 1.27, 1.35, 1.55, 0.16, 'steel')
    # Twin vertical hydraulic EHC governor servomotor cylinders & chrome rams flanking the front standard
    for sgn_g in (-1.0, 1.0):
        cyl(mb, xs0 - 1.55, cy + sgn_g * 1.48, zc - 1.15, 0.26, 1.55, 14, 'steel_dark', cap_top=True)
        cyl(mb, xs0 - 1.55, cy + sgn_g * 1.48, zc + 0.40, 0.11, 0.65, 12, 'steel_galv', cap_top=True)
        # Lube-oil sight-glass bullseyes + red handwheel trip/reset valves on pedestal flanks
        cyl(mb, xs0 - 0.85, cy + sgn_g * 1.32, zc - 0.25, 0.14, 0.08, 12, 'glass_blue', cap_top=True)
        tube(mb, [(xs0 - 1.95, cy + sgn_g * 1.34, zc - 0.85), (xs0 - 0.35, cy + sgn_g * 1.34, zc - 0.85)], 0.09, 10, 'steel')
        cyl(mb, xs0 - 1.85, cy + sgn_g * 1.44, zc - 0.85, 0.18, 0.04, 12, 'paint_red', cap_top=True)
    # Front Local Speed / Eccentricity / Bearing-Temp Gauge Cabinet (cleanly recessed sage bezel + glowing dials & cyan digital tach!)
    box(mb, xs0 - 2.58, cy, zc - 0.18, 0.24, 1.96, 1.28, 'mcr_panel_sage')
    box(mb, xs0 - 2.71, cy, zc - 0.08, 0.04, 1.82, 1.08, 'mcr_bench_dark')
    box(mb, xs0 - 2.74, cy - 0.42, zc + 0.22, 0.025, 0.68, 0.44, 'mcr_crt_cyan')
    for gi in range(4):
        gy_i = cy + 0.18 + gi * 0.21
        box(mb, xs0 - 2.74, gy_i, zc + 0.34, 0.02, 0.15, 0.15, 'mcr_dial_face')
        box(mb, xs0 - 2.74, gy_i, zc + 0.06, 0.02, 0.14, 0.10, 'mcr_led_green' if gi < 3 else 'mcr_led_amber')
    # Guarded red local manual turbine-trip push-pull handle
    box(mb, xs0 - 2.74, cy - 0.42, zc - 0.02, 0.06, 0.20, 0.16, 'paint_yellow')
    cyl(mb, xs0 - 2.77, cy - 0.42, zc + 0.04, 0.045, 0.05, 10, 'paint_red', cap_top=True)

    # Flanged Lube-Oil & Gland-Seal Steam Supply Headers along both sides of the turbine-generator pedestal
    for sgn_l in (-1.0, 1.0):
        tube(mb, [(xs0 - 0.8, cy + sgn_l * 4.45, zc - 1.22), (xs0 + 54.0, cy + sgn_l * 4.45, zc - 1.22)], 0.16, 10, 'steel_insulation')
        tube(mb, [(xs0 - 0.8, cy + sgn_l * 4.82, zc - 1.32), (xs0 + 54.0, cy + sgn_l * 4.82, zc - 1.32)], 0.11, 10, 'steel')
        for vx_l in range(6):
            vx_p = xs0 + 4.0 + vx_l * 9.0
            cyl(mb, vx_p, cy + sgn_l * 4.45, zc - 0.92, 0.22, 0.05, 12, 'paint_red', cap_top=True)
            cyl(mb, vx_p, cy + sgn_l * 4.45, zc - 1.22, 0.04, 0.32, 8, 'steel_dark', cap_top=True)

    # ---- High-Pressure (HP) Turbine Casing with bolted horizontal split flange & main steam stop/control valve chests
    tube(mb, [(xs0, cy, zc), (xs0 + 8.4, cy, zc)], 1.55, 24, 'steel_paint_blue')
    # Acoustic lagging banding rings on HP casing
    for b_i in range(4):
        tube(mb, [(xs0 + 1.2 + b_i * 2.0, cy, zc), (xs0 + 1.36 + b_i * 2.0, cy, zc)], 1.62, 24, 'steel_dark')
    box(mb, xs0 + 4.2, cy, zc - 0.14, 8.6, 3.6, 0.28, 'steel_dark')  # bolted horizontal split flange
    for sgn in (-1, 1):
        # Twin steam throttle/governor valve chests flanking HP turbine
        box(mb, xs0 + 3.5, cy + sgn * 3.2, zc - 1.5, 4.2, 1.35, 2.2, 'steel_insulation')
        for k in range(4):
            cyl(mb, xs0 + 2.0 + k * 1.0, cy + sgn * 3.2, zc + 0.7, 0.28, 0.65, 12, 'steel_dark', cap_top=True)
            tube(mb, [(xs0 + 2.0 + k * 1.0, cy + sgn * 3.0, zc + 0.4), (xs0 + 2.0 + k * 1.0, cy + sgn * 1.4, zc + 1.1)], 0.24, 10, 'steel_insulation')
    # Bearing pedestal between HP and LP1
    box(mb, xs0 + 9.4, cy, zc - 1.5, 1.6, 2.1, 2.5, 'steel_dark')
    tube(mb, [(xs0 + 8.4, cy, zc), (xs0 + 10.4, cy, zc)], 0.58, 16, 'steel')
    xx = xs0 + 10.4

    # ---- 3 Massive Double-Flow Low-Pressure (LP) Turbine Casings with ribbed exhaust hoods & bearing pedestals
    lp = []
    for i in range(3):
        tube(mb, [(xx, cy, zc), (xx + 8.4, cy, zc)], 2.95, 28, 'steel_paint_blue')
        box(mb, xx + 4.2, cy, zc - 0.18, 8.8, 6.4, 0.34, 'steel_dark')  # bolted LP split flange
        for r_k in range(5):
            box(mb, xx + 0.8 + r_k * 1.7, cy, zc - 3.6, 0.28, 7.6, 3.6, 'steel_dark')  # vertical exhaust hood stiffener ribs
        box2(mb, xx - 0.1, cy - 3.65, xx + 8.5, cy + 3.65, zc - 3.6, zc - 0.2, 'steel_paint_blue')
        # Top rupture-disc blowout diaphragms & manway hatches on LP hood
        for sgn in (-1, 1):
            cyl(mb, xx + 4.2, cy + sgn * 1.4, zc + 2.75, 0.52, 0.35, 14, 'steel', cap_top=True)
            cyl(mb, xx + 2.0, cy + sgn * 1.8, zc + 2.35, 0.36, 0.22, 12, 'steel_dark', cap_top=True)
        lp.append(xx + 4.2)
        # Coupling & bearing pedestal
        box(mb, xx + 9.5, cy, zc - 1.5, 1.5, 2.2, 2.5, 'steel_dark')
        tube(mb, [(xx + 8.4, cy, zc), (xx + 10.6, cy, zc)], 0.62, 16, 'steel')
        xx += 10.6

    # ---- Hydrogen-Cooled Main Generator (1150 MVA) + Cooler Bays + Terminal Box + Brushless Exciter
    tube(mb, [(xx, cy, zc), (xx + 13.6, cy, zc)], 2.48, 32, 'steel_paint_blue')
    # Heavy stator clamping rings & side H2 cooler housings
    for k in range(6):
        tube(mb, [(xx + 1.0 + k * 2.3, cy, zc), (xx + 1.35 + k * 2.3, cy, zc)], 2.66, 28, 'steel_dark')
    for sgn in (-1, 1):
        box(mb, xx + 6.8, cy + sgn * 2.45, zc - 1.2, 10.4, 0.85, 2.8, 'steel')
    box(mb, xx + 6.8, cy, zc + 2.4, 10.8, 2.6, 0.95, 'steel_dark')  # upper bus/cooler enclosure
    # ---- 3 Massive Cylindrical Aluminum Isolated-Phase Bus Ducts (22 kV, 30,000 A) exiting Generator toward GSU Wall!
    bus_dir = -1.0 if mirror > 0 else 1.0
    for ph in (-1, 0, 1):
        bx_p = xx + 6.8 + ph * 1.45
        tube(mb, [
            (bx_p, cy + bus_dir * 1.1, zc + 2.85),
            (bx_p, cy + bus_dir * 1.1, zc + 4.45),
            (bx_p, cy + bus_dir * 20.6, zc + 4.45),
        ], 0.50, 16, 'steel_insulation')
        # Flanged expansion bellows rings every 4 m along iso-phase bus
        for d_m in (5.0, 10.0, 15.0, 19.5):
            tube(mb, [(bx_p, cy + bus_dir * d_m, zc + 4.45), (bx_p, cy + bus_dir * (d_m + 0.18), zc + 4.45)], 0.58, 16, 'steel_dark')
    # Structural steel trapeze hanger frames supporting the 3 iso-phase bus ducts
    for d_m in (7.5, 14.5):
        box(mb, xx + 6.8, cy + bus_dir * d_m, zc + 3.72, 4.4, 0.24, 0.24, 'steel_dark')
        for s_x in (-2.0, 2.0):
            box(mb, xx + 6.8 + s_x, cy + bus_dir * d_m, zc - 2.6, 0.20, 0.20, 6.4, 'steel_dark')
    # Brushless Exciter + acoustic hood
    box(mb, xx + 15.6, cy, zc - 1.35, 4.2, 2.8, 2.9, 'steel')
    tube(mb, [(xx + 13.6, cy, zc), (xx + 17.8, cy, zc)], 1.25, 20, 'steel_dark')
    return lp, xx + 17.8


def build_turbine(mb, cx, cy, rng, mirror=1, steam=True):
    """Turbine Hall (122 x 44 m): REAL double-sided structural pitched roof + deep Warren trusses + skylights,
    operating deck at +13 m, realistic HP/LP turbine-generator train, condensers, MSRs, bridge crane & switchback stairs."""
    sx, sy = 122.0, 44.0
    x0, x1, y0, y1 = cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2
    H = 30.0
    ops = [
        O('E',   0, 9.0, 8.5),
        O('W',   0, 4.0, 4.0),
        O('S', -50, 3.4, 3.4),
        O('N', -50, 3.4, 3.4),
        O('S',  30, 3.4, 3.4),
        O('N',  30, 3.4, 3.4),
    ]
    for k in range(11):
        ops.append(O('S', -50 + k * 10, 4.4, 1.8, sill=22.5, glass=True, mull=3))
        ops.append(O('N', -50 + k * 10, 4.4, 1.8, sill=22.5, glass=True, mull=3))

    shell(mb, cx, cy, sx, sy, Z, H, 0.55, 'concrete', 0.0, ops=ops, roof=False, floor_mat='concrete_worn', split=(12.0, 'corrugated'))

    # Realistic Architectural Entrances & Signage for Turbine Hall (West, South & North personnel entries + East heavy bay frame)
    uname_t = "UNIT 3" if mirror > 0 else "UNIT 2"
    _entry_canopy(mb, x0,        cy, Z, 4.0, 2.4, 180.0, "TURBINE HALL — %s MAIN ENTRY" % uname_t)
    _entry_canopy(mb, cx - 50.0, y0, Z, 3.4, 2.2, -90.0, "TURBINE HALL — %s ENTRY" % uname_t)
    _entry_canopy(mb, cx + 30.0, y0, Z, 3.4, 2.2, -90.0, "TURBINE HALL — GENERATOR BAY")
    _entry_canopy(mb, cx - 50.0, y1, Z, 3.4, 2.2,  90.0, "TURBINE HALL — %s ENTRY" % uname_t)
    _entry_canopy(mb, cx + 30.0, y1, Z, 3.4, 2.2,  90.0, "TURBINE HALL — ACCESS")
    # Heavy industrial roll-up bay door header + yellow safety jambs on East 9m equipment bay
    box(mb, x1 + 0.06, cy, Z + 8.35, 0.35, 9.4, 0.55, 'steel_dark')
    for sy_b in (-4.6, 4.6):
        box(mb, x1 + 0.06, cy + sy_b, Z, 0.35, 0.28, 8.6, 'paint_yellow')
    sign(mb, "TURBINE BUILDING — %s" % uname_t, x0 - 0.08, cy, Z + 6.8, 16.0, 1.10, 180.0, bg='steel_dark', fg='paint_white', border='paint_yellow')
    sign(mb, "TURBINE HALL — %s  (1,127 MWe)" % uname_t, cx, y0 - 0.08, Z + 7.2, 22.0, 1.15, -90.0, bg='steel_dark', fg='paint_white', border='paint_yellow')

    # ---- REAL DOUBLE-SIDED STRUCTURAL PITCHED INDUSTRIAL ROOF (solid from BOTH inside and outside!)
    rise = 5.2
    half_y = sy * 0.5 + 0.9   # overhanging eaves!
    slope_len = math.hypot(half_y, rise)
    roof_thick = 0.42
    # Sloped solid roof deck panels on South (-Y) and North (+Y) sides (each is a solid 6-face prism!)
    for sg in (-1.0, 1.0):
        # Build exact closed solid pitched slab along X
        ya_in,  za_in  = cy,                   Z + H + rise
        ya_out, za_out = cy + sg * half_y,     Z + H - 0.15
        # Top surface (exterior standing-seam corrugated metal) & bottom surface (interior light acoustic deck)
        p_t0 = (x0 - 0.7, ya_in,  za_in  + roof_thick)
        p_t1 = (x1 + 0.7, ya_in,  za_in  + roof_thick)
        p_t2 = (x1 + 0.7, ya_out, za_out + roof_thick)
        p_t3 = (x0 - 0.7, ya_out, za_out + roof_thick)
        p_b0 = (x0 - 0.7, ya_in,  za_in)
        p_b1 = (x1 + 0.7, ya_in,  za_in)
        p_b2 = (x1 + 0.7, ya_out, za_out)
        p_b3 = (x0 - 0.7, ya_out, za_out)
        if sg > 0:
            mb.face([p_t0, p_t1, p_t2, p_t3], 'corrugated')
            mb.face([p_b3, p_b2, p_b1, p_b0], 'plaster_grey')
            mb.face([p_b3, p_t3, p_t2, p_b2], 'steel_dark')  # fascia eave
            mb.face([p_b0, p_b3, p_t3, p_t0], 'steel_dark')  # west rake edge
            mb.face([p_b1, p_t1, p_t2, p_b2], 'steel_dark')  # east rake edge
        else:
            mb.face([p_t3, p_t2, p_t1, p_t0], 'corrugated')
            mb.face([p_b0, p_b1, p_b2, p_b3], 'plaster_grey')
            mb.face([p_b2, p_t2, p_t3, p_b3], 'steel_dark')
            mb.face([p_b3, p_b0, p_t0, p_t3], 'steel_dark')
            mb.face([p_b2, p_t2, p_t1, p_b1], 'steel_dark')

    # Solid double-sided gable end-wall triangles at West (x0) and East (x1) walls (no gaps under roof!)
    for (gx, out_sgn) in ((x0 + 0.25, -1.0), (x1 - 0.25, 1.0)):
        t_ext = [(gx + out_sgn * 0.26, y0, Z + H), (gx + out_sgn * 0.26, y1, Z + H), (gx + out_sgn * 0.26, cy, Z + H + rise)]
        t_int = [(gx - out_sgn * 0.26, y1, Z + H), (gx - out_sgn * 0.26, y0, Z + H), (gx - out_sgn * 0.26, cy, Z + H + rise)]
        if out_sgn > 0:
            mb.face(t_ext, 'corrugated')
            mb.face(t_int, 'plaster_grey')
        else:
            mb.face(t_ext[::-1], 'corrugated')
            mb.face(t_int[::-1], 'plaster_grey')

    # Ridge ventilation monitor + rooftop turbine hall exhaust fans (real nuclear turbine building silhouette!)
    box(mb, cx, cy, Z + H + rise + 0.35, sx - 6.0, 3.6, 1.35, 'steel_dark')
    box(mb, cx, cy, Z + H + rise + 1.70, sx - 5.2, 4.4, 0.24, 'corrugated')
    for k in range(8):
        fx = x0 + 12.0 + k * 14.0
        cyl(mb, fx, cy - 8.5, Z + H + rise * 0.58, 1.1, 1.6, 12, 'steel_galv', cap_top=True)
        cyl(mb, fx, cy + 8.5, Z + H + rise * 0.58, 1.1, 1.6, 12, 'steel_galv', cap_top=True)

    # 13 Deep Structural Steel Warren Roof Trusses + Longitudinal Steel Purlins + Crane Runway Girders!
    for k in range(13):
        xx = x0 + 3.5 + k * 9.5
        # Bottom tie chord at Z + H - 0.8 + pitched top chords + Warren web diagonals
        box(mb, xx, cy, Z + H - 0.9, 0.28, sy - 1.2, 0.34, 'steel_dark')
        for sg in (-1.0, 1.0):
            strut(mb, (xx, cy, Z + H + rise - 0.15), (xx, cy + sg * (sy * 0.5 - 0.6), Z + H - 0.05), 0.18, 'steel_dark')
            for j in range(1, 5):
                f = j / 5.0
                yy = cy + sg * (sy * 0.5 - 0.6) * f
                zt = Z + H + rise * (1.0 - f) - 0.15
                strut(mb, (xx, yy, Z + H - 0.75), (xx, yy, zt), 0.11, 'steel_dark')
                y_prev = cy + sg * (sy * 0.5 - 0.6) * ((j - 1) / 5.0)
                strut(mb, (xx, y_prev, Z + H - 0.75), (xx, yy, zt), 0.09, 'steel_dark')
        # Exterior & interior heavy concrete structural wall pilasters
        box(mb, xx, y0 - 0.3, Z, 1.2, 0.8, 29.0, 'concrete')
        box(mb, xx, y1 + 0.3, Z, 1.2, 0.8, 29.0, 'concrete')
        box(mb, xx, y0 + 0.9, Z, 0.85, 0.85, 25.0, 'steel_dark')
        box(mb, xx, y1 - 0.9, Z, 0.85, 0.85, 25.0, 'steel_dark')
    # Longitudinal crane runway girders along both long walls at Z + 24.5
    box(mb, cx, y0 + 1.35, Z + 24.2, sx - 2.0, 0.75, 1.15, 'steel_dark')
    box(mb, cx, y1 - 1.35, Z + 24.2, sx - 2.0, 0.75, 1.15, 'steel_dark')
    # Longitudinal roof purlins
    for sg in (-1.0, 1.0):
        for f in (0.25, 0.50, 0.75):
            py = cy + sg * (sy * 0.5 - 0.6) * f
            pz = Z + H + rise * (1.0 - f) - 0.10
            box(mb, cx, py, pz, sx - 1.2, 0.18, 0.24, 'steel_galv')

    # ---- Operating Deck (+13 m) with machine pit + two clean switchback stairwell openings!
    dz = 13.0
    zc = Z + dz + 2.0
    hole = (-sx / 2 + 12.0, -6.2, sx / 2 - 8.0, 6.2)
    st1_x0, st1_cy = x0 + 2.5, y0 + 4.4
    st2_x0, st2_cy = x1 - 12.5, y1 - 4.4
    st_len, st_w = 9.4, 1.9
    slab(mb, x0 + 0.5, y0 + 0.5, x1 - 0.5, y1 - 0.5, Z + dz, 0.6, 'concrete_worn',
         hole=[(cx + hole[0], cy + hole[1], cx + hole[2], cy + hole[3]),
               (st1_x0 - 0.1, st1_cy - (st_w + 0.22), st1_x0 + st_len + 0.1, st1_cy + (st_w + 0.22)),
               (st2_x0 - 0.1, st2_cy - (st_w + 0.22), st2_x0 + st_len + 0.1, st2_cy + (st_w + 0.22))])

    # Crisp safety-yellow pedestrian walkway borders around operating deck
    for yy_s in (y0 + 2.6, y1 - 2.6):
        box(mb, cx, yy_s, Z + dz + 0.015, sx - 6.0, 0.14, 0.008, 'paint_yellow')

    # Reinforced concrete turbine-generator pedestal table & massive columns
    mx0, mx1 = cx + hole[0] + 1.0, cx + hole[2] - 1.0
    box2(mb, mx0, cy - 5.2, mx1, cy + 5.2, Z + dz - 1.1, Z + dz + 1.2, 'concrete')
    ncol = int((mx1 - mx0) / 7.5) + 1
    for i in range(ncol + 1):
        xx = mx0 + 0.8 + i * (mx1 - mx0 - 1.6) / ncol
        for yy in (cy - 4.1, cy + 4.1):
            box(mb, xx, yy, Z, 1.6, 1.6, dz - 1.1, 'concrete')

    # ---- High-detail Tandem-Compound Turbine-Generator Train
    tx = mx0 + 2.5
    lp, xend = turbine_set(mb, tx, cy, zc + 0.6, rng, mirror)

    # ---- Ground Floor: Twin Surface Condensers + Circulating Water Pipes + Feedwater & Condensate Pumps
    for lx in lp:
        box2(mb, lx - 5.6, cy - 5.2, lx + 5.6, cy + 5.2, Z + 1.0, Z + 8.4, 'steel')
        # Ribbed condenser shell & bolted waterboxes
        box2(mb, lx - 6.2, cy - 5.2, lx - 5.6, cy + 5.2, Z + 1.0, Z + 8.4, 'steel_dark')
        box2(mb, lx + 5.6, cy - 5.2, lx + 6.2, cy + 5.2, Z + 1.0, Z + 8.4, 'steel_dark')
        tube(mb, [(lx - 4.8, cy - 5.2, Z + 2.6), (lx - 4.8, cy - 12.0, Z + 2.6), (lx - 4.8, cy - 17.5, Z + 1.8)], 1.15, 16, 'steel_dark')
        tube(mb, [(lx + 4.8, cy + 5.2, Z + 2.6), (lx + 4.8, cy + 12.0, Z + 2.6), (lx + 4.8, cy + 17.5, Z + 1.8)], 1.15, 16, 'steel_dark')

    # ---- Moisture Separator Reheaters (MSRs) + Crossover Steam Pipes + Inspection Catwalks + Climbable Ladders!
    # ---- Moisture Separator Reheaters (MSRs) + Crossover Steam Pipes + Top Inspection Catwalks + Climbable Ladders!
    for sy_ in (-10.2, 10.2):
        tube(mb, [(mx0 + 13.0, cy + sy_, zc + 0.6), (mx0 + 45.0, cy + sy_, zc + 0.6)], 2.15, 24, 'steel_insulation')
        # Aluminum lagging seam bands every 4 m on massive MSR vessel
        for b_k in range(8):
            tube(mb, [(mx0 + 14.5 + b_k * 4.0, cy + sy_, zc + 0.6), (mx0 + 14.68 + b_k * 4.0, cy + sy_, zc + 0.6)], 2.22, 24, 'steel_dark')
        for k in range(5):
            box(mb, mx0 + 15.5 + k * 7.0, cy + sy_, Z + dz, 1.4, 3.6, 2.5, 'steel_dark')
            cyl(mb, mx0 + 16.5 + k * 6.5, cy + sy_, zc + 2.75, 0.22, 0.75, 10, 'steel', cap_top=True)  # safety relief valves
        for lx in lp:
            tube(mb, [(lx, cy + sy_ * 0.92, zc + 2.5), (lx, cy + 2.2 * (1 if sy_ > 0 else -1), zc + 3.6), (lx, cy + 1.6 * (1 if sy_ > 0 else -1), zc + 1.8)], 0.72, 14, 'steel_insulation')
            # Bolted pipe flange collar on crossover elbow
            cyl(mb, lx, cy + sy_ * 0.92, zc + 2.68, 0.84, 0.14, 14, 'steel_dark', cap_top=True)
        # Top Diamond-Plate Inspection Catwalk along outer side of each MSR vessel (reachable from climbable ladder!)
        cw_y = cy + sy_ + (2.35 if sy_ > 0 else -2.35)
        cw_z = zc + 2.45
        box2(mb, mx0 + 13.5, cw_y - 0.55, mx0 + 44.5, cw_y + 0.55, cw_z - 0.10, cw_z, 'metal_plate')
        # Structural steel support brackets down to operating deck
        for b_i in range(6):
            bx_c = mx0 + 15.0 + b_i * 5.6
            box(mb, bx_c, cw_y, Z + dz, 0.14, 0.14, cw_z - (Z + dz), 'steel_dark')
        # Safety-yellow handrail along catwalk outer edge & ends
        out_y = cw_y + (0.52 if sy_ > 0 else -0.52)
        in_y  = cw_y - (0.52 if sy_ > 0 else -0.52)
        rail_line(mb, [(mx0 + 13.5, in_y), (mx0 + 13.5, out_y), (mx0 + 44.5, out_y), (mx0 + 44.5, in_y)], cw_z, mat='paint_yellow', h=1.05)
    register_ladder(mb, mx0 + 14.0, cy - 13.1, Z + dz, zc + 2.45, yaw_deg=90.0)
    register_ladder(mb, mx0 + 14.0, cy + 13.1, Z + dz, zc + 2.45, yaw_deg=-90.0)

    # ---- Feedwater Heaters + Deaerator + Lube-Oil Purifier Skid + Hazard Laydown Pad
    for k in range(4):
        tank_h(mb, x1 - 18.0 - k * 9.0, y0 + 7.2, Z + dz, 1.15, 8.0, 0.0, 'steel')
        tank_h(mb, x1 - 18.0 - k * 9.0, y1 - 7.2, Z + dz, 1.15, 8.0, 0.0, 'steel')
    tank_h(mb, mx0 + 8.0, y0 + 5.2, Z + dz + 0.2, 1.85, 18.0, 0.0, 'steel')

    # Hazard-striped Turbine Rotor & Casing Maintenance Laydown Pad on West Deck (x0+3.5..11.5, cy-4.5..+4.5)
    box2(mb, x0 + 3.2, cy - 4.8, x0 + 11.4, cy + 4.8, Z + dz, Z + dz + 0.02, 'hazard_stripe')
    box2(mb, x0 + 3.6, cy - 4.4, x0 + 11.0, cy + 4.4, Z + dz + 0.02, Z + dz + 0.04, 'metal_plate')
    # Steel rotor maintenance saddle cradles on laydown pad
    for sx_c in (x0 + 5.2, x0 + 9.4):
        box(mb, sx_c, cy, Z + dz + 0.04, 0.55, 3.2, 0.85, 'paint_yellow')
        box(mb, sx_c, cy - 1.1, Z + dz + 0.89, 0.55, 0.75, 0.45, 'steel_dark')
        box(mb, sx_c, cy + 1.1, Z + dz + 0.89, 0.55, 0.75, 0.45, 'steel_dark')

    # Lube-Oil Purifier & Hydrogen Seal-Oil Conditioning Skid (North Deck)
    box2(mb, x0 + 16.0, cy + 15.2, x0 + 23.0, cy + 19.2, Z + dz, Z + dz + 0.14, 'steel_dark')
    for ci in range(2):
        cyl(mb, x0 + 17.8 + ci * 2.4, cy + 17.2, Z + dz + 0.14, 0.68, 2.35, 16, 'steel_paint_green', cap_top=True)
        cyl(mb, x0 + 17.8 + ci * 2.4, cy + 17.2, Z + dz + 2.49, 0.34, 0.45, 12, 'steel_dark', cap_top=True)
    box(mb, x0 + 21.8, cy + 17.2, Z + dz + 0.14, 0.95, 1.8, 2.1, 'mcr_panel_sage')
    box(mb, x0 + 21.3, cy + 17.2, Z + dz + 1.25, 0.04, 0.65, 0.45, 'mcr_crt_green')

    # ---- Glass-Walled Turbine Operating Deck Local Control Booth (South Deck, looking out over Turbine Train!)
    bx0, bx1 = x0 + 15.5, x0 + 23.5
    by0, by1 = cy - 19.6, cy - 14.8
    bh = 3.2
    # Solid lower wainscot + roof slab + corner steel posts + wrap-around panoramic observation glass
    box2(mb, bx0, by0, bx1, by1, Z + dz, Z + dz + 0.05, 'tile_floor')
    box2(mb, bx0, by0, bx1, by1, Z + dz + bh, Z + dz + bh + 0.22, 'steel_dark')
    # Back south wall (solid sage enamel)
    box2(mb, bx0, by0, bx1, by0 + 0.18, Z + dz + 0.05, Z + dz + bh, 'mcr_panel_sage')
    # Lower knee wall along North, West, East (leave East doorway open!)
    box2(mb, bx0, by1 - 0.16, bx1, by1, Z + dz + 0.05, Z + dz + 1.05, 'mcr_panel_sage')
    box2(mb, bx0, by0, bx0 + 0.16, by1, Z + dz + 0.05, Z + dz + 1.05, 'mcr_panel_sage')
    box2(mb, bx1 - 0.16, by0, bx1, by0 + 2.4, Z + dz + 0.05, Z + dz + 1.05, 'mcr_panel_sage')
    # Panoramic observation glass + dark aluminum mullions on North & West walls
    box2(mb, bx0 + 0.18, by1 - 0.10, bx1 - 0.18, by1 - 0.04, Z + dz + 1.05, Z + dz + bh - 0.12, 'glass_blue')
    box2(mb, bx0 + 0.04, by0 + 0.18, bx0 + 0.10, by1 - 0.18, Z + dz + 1.05, Z + dz + bh - 0.12, 'glass_blue')
    for mx_b in (bx0, bx0 + 2.65, bx0 + 5.30, bx1):
        box(mb, mx_b, by1 - 0.08, Z + dz + 0.05, 0.12, 0.14, bh, 'steel_dark')
    box(mb, bx0 + 0.08, by0 + 2.4, Z + dz + 0.05, 0.14, 0.12, bh, 'steel_dark')
    # Interior SCADA desk, triple glowing monitors & annunciator bar inside the Control Booth
    box(mb, (bx0 + bx1) * 0.5, by1 - 0.95, Z + dz + 0.05, 5.6, 0.95, 0.85, 'mcr_bench_dark')
    box(mb, (bx0 + bx1) * 0.5, by1 - 0.95, Z + dz + 0.90, 5.7, 1.02, 0.05, 'mcr_desk_walnut')
    for mi, mcol in enumerate(('mcr_crt_cyan', 'mcr_crt_green', 'mcr_crt_amber')):
        mx_s = bx0 + 2.2 + mi * 1.8
        box(mb, mx_s, by1 - 0.72, Z + dz + 0.95, 0.82, 0.06, 0.52, 'paint_black')
        box(mb, mx_s, by1 - 0.76, Z + dz + 0.99, 0.74, 0.02, 0.44, mcol)
    box(mb, (bx0 + bx1) * 0.5, by0 + 0.25, Z + dz + 1.75, 4.8, 0.18, 0.85, 'mcr_panel_sage')
    box(mb, (bx0 + bx1) * 0.5, by0 + 0.36, Z + dz + 1.85, 4.4, 0.02, 0.55, 'mcr_tile_amber')
    box(mb, (bx0 + bx1) * 0.5, (by0 + by1) * 0.5, Z + dz + bh - 0.06, 2.2, 0.55, 0.04, 'lamp')
    light((bx0 + bx1) * 0.5, (by0 + by1) * 0.5, Z + dz + bh - 0.35, 950.0, 750.0, (1.0, 0.97, 0.90))
    sign(mb, "TURBINE OPERATING DECK — LOCAL CONTROL BOOTH", (bx0 + bx1) * 0.5, by1 + 0.04, Z + dz + bh + 0.12, 6.4, 0.34, 90.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')

    # Fire cabinets & deck safety signage
    fire_cabinet(mb, x0 + 0.8, cy - 8.5, Z + dz + 1.05, yaw_deg=0.0)
    fire_cabinet(mb, x1 - 0.8, cy + 8.5, Z + dz + 1.05, yaw_deg=180.0)
    sign(mb, "TURBINE OPERATING DECK  |  HEARING PROTECTION REQUIRED", x0 + 0.75, cy, Z + dz + 4.4, 8.2, 0.52, 0.0, bg='paint_black', fg='paint_yellow', border='paint_yellow')

    # Ground-floor Main Feedwater Pumps + Vertical Condensate Pumps
    for k in range(2):
        yy = cy + (-1 if k == 0 else 1) * 14.0
        tube(mb, [(x0 + 22.0, yy, Z + 1.3), (x0 + 28.0, yy, Z + 1.3)], 1.1, 16, 'steel_insulation')
        pump_h(mb, x0 + 31.0, yy, Z + 0.2, 0.0, 1.5, 'steel', 'steel_dark')
    for k in range(3):
        cyl(mb, x1 - 12.0, cy + (k - 1) * 6.0, Z, 0.9, 5.0, 12, 'steel')
        cyl(mb, x1 - 12.0, cy + (k - 1) * 6.0, Z + 5.0, 0.5, 1.0, 10, 'steel_dark')

    # Clean switchback stairwells (Ground -> Z+6.5 -> Deck Z+13) at BOTH ends + guardrails!
    for (sx_s, sy_s) in ((st1_x0, st1_cy), (st2_x0, st2_cy)):
        hx0, hy0, hx1, hy1 = switchback_stairs(mb, sx_s, sy_s, Z, Z + 6.5, shaft_len=st_len, lane_w=st_w)
        switchback_stairs(mb, sx_s, sy_s, Z + 6.5, Z + dz, shaft_len=st_len, lane_w=st_w)
        rail_line(mb, [(hx0, hy0), (hx1, hy0), (hx1, hy1), (hx0, hy1)], Z + dz, mat='paint_yellow', h=1.05)

    # Handrails around turbine pit
    hx0, hx1, hy0, hy1 = cx + hole[0], cx + hole[2], cy + hole[1], cy + hole[3]
    rail_line(mb, [(hx0, hy0), (hx1, hy0), (hx1, hy1), (hx0, hy1)], Z + dz, closed=True)

    # 250-ton Safety-Yellow Overhead Bridge Crane (matches Images #9 & #11!) + Climbable Access Ladder
    crane_bridge(mb, x0 + 2.0, x1 - 2.0, y0 + 2.0, y1 - 2.0, Z + 25.0, span_mat='paint_yellow')
    register_ladder(mb, x0 + 3.0, y0 + 2.1, Z + dz, Z + 25.0, yaw_deg=-90.0, cage=True)

    # 3D Hanging Metal-Halide High-Bay Luminaire Bells suspended below the 13 Warren roof trusses!
    for ix_l in range(10):
        lx_b = x0 + 8.5 + ix_l * ((sx - 17.0) / 9.0)
        for iy_l in (-13.5, 0.0, 13.5):
            ly_b = cy + iy_l
            zl_b = Z + H - 1.35
            cyl(mb, lx_b, ly_b, zl_b + 0.55, 0.04, 0.95, 6, 'steel_dark')
            cyl(mb, lx_b, ly_b, zl_b + 0.30, 0.24, 0.28, 10, 'steel_dark', cap_top=True)
            cyl(mb, lx_b, ly_b, zl_b, 0.52, 0.32, 14, 'steel_galv', r_top=0.22, cap_top=False)
            cyl(mb, lx_b, ly_b, zl_b - 0.03, 0.44, 0.06, 14, 'lamp_mh', cap_top=True)
    # Balanced high-bay industrial lighting + subtle deck-level fill bounce so turbine casings & flanges gleam (no crushed blacks!)
    ceiling_lights(mb, x0 + 6.0, y0 + 5.0, x1 - 6.0, y1 - 5.0, Z + H - 1.6, 10, 3, strip=False, i=2400.0, r=2600.0, every=3)
    for fx_t in (x0 + 18.0, x0 + 44.0, x0 + 70.0, x0 + 96.0):
        for fy_t in (cy - 10.5, cy + 10.5):
            light(fx_t, fy_t, Z + dz + 6.5, 1250.0, 1800.0, (0.98, 0.96, 0.92))
    ceiling_lights(mb, x0 + 6.0, y0 + 5.0, x1 - 6.0, y1 - 5.0, Z + 11.8, 8, 3, strip=True, i=1500.0, r=1200.0, every=3)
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
        tube(mb, [(xx - 2.5, cy, Z + 2.0), (xx + 1.0, cy, Z + 2.0)], 1.0, 16, 'steel')
        for q in range(8):
            box(mb, xx - 2.3 + q * 0.6, cy, Z + 3.0, 0.25, 1.8, 0.8, 'steel_dark')
        tube(mb, [(xx + 1.0, cy, Z + 2.0), (xx + 3.4, cy, Z + 2.0)], 1.35, 20, 'steel_dark')
        for q in range(4):
            tube(mb, [(xx - 2.0 + q * 0.7, cy + 1.0, Z + 3.4), (xx - 2.0 + q * 0.7, cy + 1.0, Z + 5.0), (xx - 2.0 + q * 0.7, cy + 4.0, Z + 5.0)], 0.12, 6, 'steel')
        tube(mb, [(xx + 0.5, cy - 1.2, Z + 3.0), (xx + 0.5, cy - 4.5, Z + 3.0), (xx + 0.5, cy - 4.5, Z + H + 4.5)], 0.45, 12, 'steel_dark')
    tank_v(mb, cx + 10.5, cy + 3.5, Z, 0.8, 2.5, 'steel', base=False, ladder=False)
    cabinet_row(mb, cx + 9.0, cy - 5.5, Z, 4, 0.0, 0.9, 0.8, 2.2)
    fire_cabinet(mb, cx - 14.3, cy - 4.0, Z + 1.05, yaw_deg=0.0)
    ceiling_lights(mb, cx - 13.0, cy - 5.0, cx + 13.0, cy + 5.0, Z + H - 0.1, 4, 2, i=1600.0, r=1000.0, every=2)


def build_intake(mb, cx_pump=252.0, cy_c=116.0, dx=0.0):
    """Circulating-water intake pump house over the forebay basin (walkable top deck + screens)."""
    px0, px1, py0, py1 = 226.0 + dx, 262.0 + dx, cy_c - 18.0, cy_c + 18.0
    for (yw0, yw1) in ((cy_c - 16.5, cy_c - 16.0), (cy_c + 16.0, cy_c + 16.5)):
        box2(mb, px0 - 6.0, yw0, px1 + 22.0, yw1, -5.0, Z + 1.0, 'concrete')
    slab(mb, px0, cy_c - 18.0, px1, cy_c + 18.0, Z + 0.2, 0.8, 'concrete_worn')
    shell(mb, (px0 + px1) / 2, cy_c, px1 - px0, 20.0, Z + 0.2, 9.0, 0.5, 'concrete', 0.0,
          ops=[O('S', 0, 5.0, 5.0), O('N', 0, 5.0, 5.0), O('W', 0, 4.0, 4.0)], floor_mat='concrete_worn', parapet=0.6)
    for k in range(10):
        box(mb, px1 + 0.2, cy_c - 14.0 + k * 3.1, -4.5, 0.25, 2.9, 10.0, 'steel_dark')
        for b in range(8):
            box(mb, px1 + 0.45, cy_c - 14.0 + k * 3.1 + b * 0.36, -4.5, 0.04, 0.04, 9.5, 'steel')
    for k in range(4):
        xx = px0 + 5.0 + k * 7.5
        cyl(mb, xx, cy_c, Z + 0.2, 1.1, 3.4, 16, 'steel', cap_top=True)
        cyl(mb, xx, cy_c, Z + 3.6, 0.7, 1.4, 12, 'steel_dark', cap_top=True)
        cyl(mb, xx, cy_c, Z + 2.0, 1.5, 0.3, 16, 'steel_dark')
    rail_line(mb, [(px1 + 0.5, cy_c - 17.5), (px1 + 0.5, cy_c + 17.5)], Z + 0.2)
    ceiling_lights(mb, px0 + 1, cy_c - 8.0, px1 - 1, cy_c + 8.0, Z + 8.9, 4, 2, i=1600.0, r=1000.0, every=3)
    for k in range(3):
        light(px1 + 1.0, cy_c - 10.0 + k * 10.0, Z + 6.0, 3200.0, 1600.0, (1.0, 0.88, 0.65), night=True)


def build_stack(mb, x, y, h=100.0):
    cyl(mb, x, y, Z, 3.2, 8.0, 24, 'concrete', r_top=2.8, cap_top=False)
    nb = 10
    for k in range(nb):
        mat = 'paint_red' if k % 2 == 0 else 'paint_white'
        z0_ = Z + 8.0 + k * (h - 8.0) / nb
        cyl(mb, x, y, z0_, 2.8 - 0.9 * (k / nb), (h - 8.0) / nb, 24, mat, r_top=2.8 - 0.9 * ((k + 1) / nb), cap_top=(k == nb - 1))
    for zz in (Z + 30.0, Z + 60.0, Z + 90.0):
        cyl(mb, x, y, zz, 3.4 - 0.8 * ((zz - Z) / h), 0.25, 24, 'steel_dark', cap_top=True)
    cyl(mb, x, y, Z + h, 0.2, 3.0, 6, 'steel')
    cyl(mb, x, y, Z + h + 3.0, 0.45, 0.45, 8, 'led_red_big')
