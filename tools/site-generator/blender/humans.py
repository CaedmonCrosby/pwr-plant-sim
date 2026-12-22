"""High-detail 3D human uniforms/gear & sculpted hand-held nuclear plant equipment props.

Exported into pwr_props.fbx and socketed cleanly onto UE5 mannequin bones (`head`, `spine_03`, `spine_01`, `hand_r`, `hand_l`):
  - ANSI Type-I Hard Hats (smooth 10-ring dome, curved oval visor peak, 3 stiffening ribs, inner suspension, reflective emblem)
  - Structured Nuclear Security Peaked Cap (smooth crown, curved glossy leather visor, gold braid, brass shield emblem)
  - Contoured ANSI Class-2 High-Visibility Mesh Safety Vest (`vest_hivis`, curved wrap-around torso panels, reflective H-stripes, zipper, pockets)
  - Tactical Nuclear Security Duty Vest (`gear_security_vest`, curved carrier, chest shield, shoulder mic, rear patch)
  - Industrial/Tactical Duty Belt (`gear_duty_belt`, leather waist belt, steel buckle, hip radio holster, flashlight pouch, EPD dosimeter)
  - Wrap-Around ANSI Z87.1 Safety Glasses (`gear_safety_glasses`, curved lenses, nose bridge, temples)
  - Natural tight-fitting hair silhouettes (short, buzz, long, pony)
  - Sculpted, smooth-shaded, multi-part 3D hand-held industrial props (ZERO blocky placeholders!):
      * prop_pipe_wrench    : Ridgid-style 18" cast-iron pipe wrench (tapered I-beam handle, eyelet, fluted thumbwheel, serrated jaws)
      * prop_radio          : Motorola APX-style nuclear security UHF transceiver (chamfered body, whip antenna, knobs, LCD, keypad, PTT)
      * prop_geiger         : Ludlum Model 3 survey meter (chamfered yellow housing, recessed analog meter, tubular handle, coiled cable, GM wand)
      * prop_badge_lanyard  : Laminated NRC/SONGS photo security badge + bulldog clip + woven lanyard + digital EPD dosimeter
      * prop_keycard        : Machined brass Medeco high-security MCR key + beveled RFID proximity fob on chrome split ring
      * prop_flashlight     : Machined tactical aluminum LED flashlight (knurled barrel bands, fluted bezel, parabolic reflector, LED lens)
      * prop_contraband_case: Chamfered Pelican-style hard equipment case (contoured ribs, pressure valve, chrome draw latches, rubber handle)
"""
from lib import *
from kit import PROPS
import math


# ---------------------------------------------------------------------------
# Smooth / Chamfered Industrial Modeling Helpers (always solid, bottom=True!)
# ---------------------------------------------------------------------------

def sbox(mb, cx, cy, z0, sx, sy, sz, mat, rot=0.0, top=None, side=None, uvs=1.0):
    """Solid box with bottom=True so hand-held/rotated props never have missing undersides."""
    box(mb, cx, cy, z0, sx, sy, sz, mat, rot=rot, top=top, side=side, bottom=True, uvs=uvs)


def chamfer_box(mb, cx, cy, z0, sx, sy, sz, mat, bev=0.004, rot=0.0, smooth=False):
    """3D beveled/chamfered industrial housing block (chamfered XY corners + top/bottom bevel)."""
    hx, hy = sx * 0.5, sy * 0.5
    b = min(bev, hx * 0.35, hy * 0.35, sz * 0.25)
    c, s = math.cos(rot), math.sin(rot)

    def T(lx, ly, lz):
        return (cx + lx * c - ly * s, cy + lx * s + ly * c, lz)

    def oct_ring(dx, dy, bb):
        return [
            (dx - bb, -dy), (dx, -dy + bb),
            (dx,  dy - bb), (dx - bb,  dy),
            (-dx + bb, dy), (-dx,  dy - bb),
            (-dx, -dy + bb), (-dx + bb, -dy),
        ]

    # 4 Z-levels: bottom inset, bottom full, top full, top inset
    levels = [
        (z0,           oct_ring(hx - b * 0.75, hy - b * 0.75, b * 0.65)),
        (z0 + b,       oct_ring(hx,            hy,            b)),
        (z0 + sz - b,  oct_ring(hx,            hy,            b)),
        (z0 + sz,      oct_ring(hx - b * 0.75, hy - b * 0.75, b * 0.65)),
    ]
    for li in range(len(levels) - 1):
        za, ra = levels[li]
        zb, rb = levels[li + 1]
        n = len(ra)
        for k in range(n):
            kn = (k + 1) % n
            q = [T(ra[k][0], ra[k][1], za), T(ra[kn][0], ra[kn][1], za),
                 T(rb[kn][0], rb[kn][1], zb), T(rb[k][0], rb[k][1], zb)]
            mb.face(q, mat, smooth=smooth)
    # Top & bottom octagonal caps
    mb.face([T(p[0], p[1], z0 + sz) for p in levels[-1][1]], mat, smooth=False)
    mb.face([T(p[0], p[1], z0) for p in reversed(levels[0][1])], mat, smooth=False)


def loft_x(mb, stations, mat, smooth=True, cap_start=True, cap_end=True):
    """Loft a list of (x, [(y, z), ...]) closed counter-clockwise YZ loops along +X."""
    for si in range(len(stations) - 1):
        x0, r0 = stations[si]
        x1, r1 = stations[si + 1]
        n = len(r0)
        for k in range(n):
            kn = (k + 1) % n
            # Outward normal when (y,z) is CCW looking from +X: (x0,k)->(x1,k)->(x1,kn)->(x0,kn)
            q = [(x0, r0[k][0], r0[k][1]),
                 (x1, r1[k][0], r1[k][1]),
                 (x1, r1[kn][0], r1[kn][1]),
                 (x0, r0[kn][0], r0[kn][1])]
            mb.face(q, mat, smooth=smooth)
    if cap_start:
        x0, r0 = stations[0]
        mb.face([(x0, y, z) for (y, z) in reversed(r0)], mat, smooth=False)
    if cap_end:
        x1, r1 = stations[-1]
        mb.face([(x1, y, z) for (y, z) in r1], mat, smooth=False)


def oval_ring(hy, hz, z_off=0.0, n=12):
    """CCW elliptical (y, z) ring centered at (0, z_off) for loft_x."""
    return [(hy * math.cos(2 * math.pi * k / n), z_off + hz * math.sin(2 * math.pi * k / n)) for k in range(n)]


def curved_arc_band(mb, cx, cy, z0, h, r_in, r_out, a0, a1, seg, mat, smooth=True):
    """Solid curved cylindrical-arc band (e.g., curved visor peak, safety glasses lens, contoured belt)."""
    pts_in0, pts_out0, pts_in1, pts_out1 = [], [], [], []
    for k in range(seg + 1):
        a = a0 + (a1 - a0) * k / seg
        ca, sa = math.cos(a), math.sin(a)
        pts_in0.append((cx + r_in * ca, cy + r_in * sa, z0))
        pts_out0.append((cx + r_out * ca, cy + r_out * sa, z0))
        pts_in1.append((cx + r_in * ca, cy + r_in * sa, z0 + h))
        pts_out1.append((cx + r_out * ca, cy + r_out * sa, z0 + h))
    for k in range(seg):
        mb.face([pts_out0[k], pts_out0[k + 1], pts_out1[k + 1], pts_out1[k]], mat, smooth=smooth)
        mb.face([pts_in0[k + 1], pts_in0[k], pts_in1[k], pts_in1[k + 1]], mat, smooth=smooth)
        mb.face([pts_in1[k], pts_out1[k], pts_out1[k + 1], pts_in1[k + 1]], mat, smooth=False)
        mb.face([pts_out0[k], pts_in0[k], pts_in0[k + 1], pts_out0[k + 1]], mat, smooth=False)
    # End caps
    mb.face([pts_in0[0], pts_out0[0], pts_out1[0], pts_in1[0]], mat, smooth=False)
    mb.face([pts_out0[-1], pts_in0[-1], pts_in1[-1], pts_out1[-1]], mat, smooth=False)


def lathe_x(mb, prof, mat, seg=22, smooth=True):
    """Revolve [(x, r), ...] profile around +X axis (ideal for flashlights, nozzles, handles, nuts)."""
    for i in range(len(prof) - 1):
        x0, r0 = prof[i]
        x1, r1 = prof[i + 1]
        for k in range(seg):
            a0 = 2.0 * math.pi * k / seg
            a1 = 2.0 * math.pi * (k + 1) / seg
            p00 = (x0, r0 * math.cos(a0), r0 * math.sin(a0))
            p01 = (x0, r0 * math.cos(a1), r0 * math.sin(a1))
            p11 = (x1, r1 * math.cos(a1), r1 * math.sin(a1))
            p10 = (x1, r1 * math.cos(a0), r1 * math.sin(a0))
            mb.face([p00, p10, p11, p01], mat, smooth=smooth)


# ============================================================================== HEADWEAR & HAIR

def hardhat(color='cloth_white'):
    """MSA V-Gard style ANSI Type-I industrial hard hat: smooth 10-ring elliptical crown,
    curved rain-trough brim, sculpted curved oval front visor, V-shaped crown ribs, inner suspension."""
    mb = MB('hardhat_' + color.replace('cloth_', '').replace('paint_', ''))
    # Elliptical slightly elongated front-to-back crown (rx = 1.08 * ry for real skull shape!)
    n_seg = 28
    rings = [
        (-0.010, 0.104, 0.095),
        ( 0.008, 0.105, 0.096),
        ( 0.028, 0.103, 0.094),
        ( 0.050, 0.098, 0.089),
        ( 0.072, 0.089, 0.081),
        ( 0.092, 0.077, 0.070),
        ( 0.109, 0.060, 0.055),
        ( 0.122, 0.040, 0.037),
        ( 0.131, 0.018, 0.016),
        ( 0.135, 0.002, 0.002),
    ]
    for ri in range(len(rings) - 1):
        z0, rx0, ry0 = rings[ri]
        z1, rx1, ry1 = rings[ri + 1]
        for k in range(n_seg):
            a0 = 2.0 * math.pi * k / n_seg
            a1 = 2.0 * math.pi * (k + 1) / n_seg
            p00 = (rx0 * math.cos(a0), ry0 * math.sin(a0), z0)
            p01 = (rx0 * math.cos(a1), ry0 * math.sin(a1), z0)
            p11 = (rx1 * math.cos(a1), ry1 * math.sin(a1), z1)
            p10 = (rx1 * math.cos(a0), ry1 * math.sin(a0), z1)
            mb.face([p00, p01, p11, p10], color, smooth=True)
    # Curved wrap-around rain-trough brim extending smoothly into a forward curved sun visor peak!
    brim_in, brim_out_t, brim_out_b = [], [], []
    for k in range(n_seg + 1):
        a = 2.0 * math.pi * k / n_seg
        ca, sa = math.cos(a), math.sin(a)
        front_ext = 0.052 * (max(0.0, ca) ** 2.2)
        drop_z = -0.010 * (max(0.0, ca) ** 1.6)
        rx_o = 0.118 + front_ext
        ry_o = 0.107 + front_ext * 0.25
        brim_in.append((0.102 * ca, 0.093 * sa, -0.008))
        brim_out_t.append((rx_o * ca, ry_o * sa, -0.006 + drop_z))
        brim_out_b.append((rx_o * ca, ry_o * sa, -0.014 + drop_z))
    for k in range(n_seg):
        mb.face([brim_in[k], brim_out_t[k], brim_out_t[k + 1], brim_in[k + 1]], color, smooth=True)
        mb.face([brim_out_t[k], brim_out_b[k], brim_out_b[k + 1], brim_out_t[k + 1]], color, smooth=True)
        mb.face([brim_out_b[k], brim_in[k], brim_in[k + 1], brim_out_b[k + 1]], color, smooth=True)
    # Classic MSA V-Gard tapered center crest ridge + 2 subtle side stiffening ribs
    crest = [
        (-0.088, [(-0.010, 0.072), (0.010, 0.072), (0.007, 0.092), (-0.007, 0.092)]),
        (-0.040, [(-0.014, 0.118), (0.014, 0.118), (0.009, 0.143), (-0.009, 0.143)]),
        ( 0.025, [(-0.014, 0.122), (0.014, 0.122), (0.009, 0.146), (-0.009, 0.146)]),
        ( 0.082, [(-0.010, 0.078), (0.010, 0.078), (0.006, 0.098), (-0.006, 0.098)]),
    ]
    loft_x(mb, crest, color, smooth=True)
    # Dark inner suspension ratchet headband + reflective safety emblem patch on brow
    cyl(mb, 0.0, 0.0, -0.022, 0.094, 0.018, 22, 'rubber', cap_top=False, cap_bot=False)
    curved_arc_band(mb, 0.0, 0.0, 0.028, 0.028, 0.100, 0.105, -0.26, 0.26, 8, 'hivis_reflect', smooth=True)
    return mb


def security_cap():
    """Structured dark-navy nuclear security officer peaked cap with curved glossy leather visor,
    gold braid chin-band & brass security shield emblem."""
    mb = MB('cap_security')
    n_seg = 24
    # Smooth structured crown (slightly flared top band like real law-enforcement / security cap)
    rings = [
        (-0.008, 0.102, 0.094),
        ( 0.020, 0.100, 0.093),
        ( 0.046, 0.104, 0.097),
        ( 0.068, 0.108, 0.100),
        ( 0.078, 0.088, 0.082),
        ( 0.084, 0.048, 0.044),
        ( 0.086, 0.002, 0.002),
    ]
    for ri in range(len(rings) - 1):
        z0, rx0, ry0 = rings[ri]
        z1, rx1, ry1 = rings[ri + 1]
        for k in range(n_seg):
            a0 = 2.0 * math.pi * k / n_seg
            a1 = 2.0 * math.pi * (k + 1) / n_seg
            mb.face([(rx0 * math.cos(a0), ry0 * math.sin(a0), z0),
                     (rx0 * math.cos(a1), ry0 * math.sin(a1), z0),
                     (rx1 * math.cos(a1), ry1 * math.sin(a1), z1),
                     (rx1 * math.cos(a0), ry1 * math.sin(a0), z1)], 'cloth_navy', smooth=True)
    # Curved glossy black leather front visor peak (sloping gently downward!)
    vis_seg = 14
    vin, vout_t, vout_b = [], [], []
    for k in range(vis_seg + 1):
        a = -1.18 + 2.36 * k / vis_seg
        ca, sa = math.cos(a), math.sin(a)
        ext = 0.068 * (max(0.0, ca) ** 1.3)
        drop = -0.018 * (max(0.0, ca) ** 1.5)
        vin.append((0.100 * ca, 0.093 * sa, -0.004))
        vout_t.append(((0.100 + ext) * ca, (0.093 + ext * 0.20) * sa, -0.003 + drop))
        vout_b.append(((0.100 + ext) * ca, (0.093 + ext * 0.20) * sa, -0.010 + drop))
    for k in range(vis_seg):
        mb.face([vin[k], vout_t[k], vout_t[k + 1], vin[k + 1]], 'anodized_black', smooth=True)
        mb.face([vout_t[k], vout_b[k], vout_b[k + 1], vout_t[k + 1]], 'anodized_black', smooth=True)
        mb.face([vout_b[k], vin[k], vin[k + 1], vout_b[k + 1]], 'anodized_black', smooth=True)
    # Gold/brass braided strap band + raised brass octagonal officer cap shield emblem
    curved_arc_band(mb, 0.0, 0.0, 0.002, 0.009, 0.100, 0.104, -1.15, 1.15, 14, 'brass', smooth=True)
    chamfer_box(mb, 0.104, 0.0, 0.022, 0.010, 0.030, 0.036, 'brass', bev=0.003)
    chamfer_box(mb, 0.108, 0.0, 0.028, 0.005, 0.016, 0.020, 'car_chrome', bev=0.002)
    return mb


def hair(style='short', color='hair_brown'):
    """Natural tight-fitting hair silhouette proportioned cleanly for UE5 Manny/Quinn skull (zero face clipping)."""
    mb = MB('hair_%s_%s' % (style, color.replace('hair_', '')))
    # Elliptical skull-hugging cap shifted slightly back (-X) so hairline sits above forehead!
    n_seg, n_rings = 20, 7
    rx, ry, rz = 0.100, 0.091, 0.092
    ox = -0.008
    for j in range(n_rings):
        p0 = -0.18 + (math.pi * 0.5 + 0.18) * j / n_rings
        p1 = -0.18 + (math.pi * 0.5 + 0.18) * (j + 1) / n_rings
        c0, s0 = math.cos(p0), math.sin(p0)
        c1, s1 = math.cos(p1), math.sin(p1)
        for i in range(n_seg):
            a0 = 2.0 * math.pi * i / n_seg
            a1 = 2.0 * math.pi * (i + 1) / n_seg
            # Trim front face opening below brow so hair NEVER covers eyes or nose!
            am = 0.5 * (a0 + a1)
            if math.cos(am) > 0.35 and p0 < 0.22:
                continue
            pts = [
                (ox + rx * c0 * math.cos(a0), ry * c0 * math.sin(a0), rz * s0),
                (ox + rx * c0 * math.cos(a1), ry * c0 * math.sin(a1), rz * s0),
                (ox + rx * c1 * math.cos(a1), ry * c1 * math.sin(a1), rz * s1),
                (ox + rx * c1 * math.cos(a0), ry * c1 * math.sin(a0), rz * s1),
            ]
            mb.face(pts, color, smooth=True)
    if style == 'short':
        # Tapered nape + subtle sideburns behind temples
        curved_arc_band(mb, ox, 0.0, -0.055, 0.055, 0.072, 0.096, 1.95, 4.33, 12, color, smooth=True)
    elif style == 'long':
        # Layered shoulder-length back/side fall
        for k in range(9):
            ang = 1.65 + 2.98 * k / 8.0
            px = ox + 0.092 * math.cos(ang)
            py = 0.088 * math.sin(ang)
            cyl(mb, px, py, -0.175, 0.024, 0.175, 8, color, r_top=0.028, cap_top=True, cap_bot=True)
    elif style == 'pony':
        # Smooth tied ponytail streaming cleanly off the back of the head
        curved_arc_band(mb, ox, 0.0, -0.045, 0.045, 0.074, 0.095, 2.0, 4.28, 10, color, smooth=True)
        cyl(mb, ox - 0.098, 0.0, -0.015, 0.024, 0.022, 10, 'rubber', cap_top=True, cap_bot=True)
        tube(mb, [(ox - 0.102, 0.0, -0.004), (ox - 0.135, 0.0, -0.065), (ox - 0.140, 0.0, -0.175)], 0.025, 10, color, caps=True)
    return mb


# ============================================================================== SOCKETED 3D UNIFORM DUTY GEAR

def vest_hivis():
    """Contoured torso-hugging ANSI Class-2 High-Visibility Mesh Safety Vest (socket spine_03).
    Curved elliptical shell wrapping chest/back/sides + silver retroreflective H-stripes + zipper + pockets."""
    mb = MB('vest_hivis')
    # Smooth curved elliptical torso shell (open V-neck front, snug around Manny/Quinn torso!)
    n_seg = 24
    z_rings = [
        (-0.20, 0.126, 0.172),
        (-0.10, 0.130, 0.176),
        ( 0.02, 0.134, 0.180),
        ( 0.14, 0.130, 0.174),
        ( 0.21, 0.118, 0.158),
    ]
    th = 0.014
    for ri in range(len(z_rings) - 1):
        z0, rx0, ry0 = z_rings[ri]
        z1, rx1, ry1 = z_rings[ri + 1]
        for k in range(n_seg):
            a0 = 2.0 * math.pi * k / n_seg
            a1 = 2.0 * math.pi * (k + 1) / n_seg
            am = 0.5 * (a0 + a1)
            # Armhole cutouts on left/right upper sides + subtle V-neck at upper front
            if z0 >= 0.01 and abs(math.sin(am)) > 0.78:
                continue
            if z0 >= 0.12 and math.cos(am) > 0.78:
                continue
            ca0, sa0 = math.cos(a0), math.sin(a0)
            ca1, sa1 = math.cos(a1), math.sin(a1)
            # Outer & inner faces
            mb.face([(rx0 * ca0, ry0 * sa0, z0), (rx0 * ca1, ry0 * sa1, z0),
                     (rx1 * ca1, ry1 * sa1, z1), (rx1 * ca0, ry1 * sa0, z1)], 'hivis_yellow', smooth=True)
            mb.face([((rx0 - th) * ca1, (ry0 - th) * sa1, z0), ((rx0 - th) * ca0, (ry0 - th) * sa0, z0),
                     ((rx1 - th) * ca0, (ry1 - th) * sa0, z1), ((rx1 - th) * ca1, (ry1 - th) * sa1, z1)], 'hivis_yellow', smooth=True)
    # Shoulder bridge straps connecting front & back smoothly
    for sy in (-0.110, 0.110):
        chamfer_box(mb, 0.0, sy, 0.200, 0.220, 0.072, 0.024, 'hivis_yellow', bev=0.006, smooth=True)
    # Wrap-around horizontal silver retroreflective safety bands (2 rings around lower torso)
    for zb in (-0.135, -0.025):
        for k in range(n_seg):
            a0 = 2.0 * math.pi * k / n_seg
            a1 = 2.0 * math.pi * (k + 1) / n_seg
            rx, ry = 0.137, 0.183
            mb.face([(rx * math.cos(a0), ry * math.sin(a0), zb),
                     (rx * math.cos(a1), ry * math.sin(a1), zb),
                     (rx * math.cos(a1), ry * math.sin(a1), zb + 0.044),
                     (rx * math.cos(a0), ry * math.sin(a0), zb + 0.044)], 'hivis_reflect', smooth=True)
    # Front & rear vertical reflective shoulder stripes
    for sy in (-0.095, 0.095):
        sbox(mb,  0.128, sy, -0.17, 0.012, 0.042, 0.37, 'hivis_reflect')
        sbox(mb, -0.128, sy, -0.17, 0.012, 0.042, 0.37, 'hivis_reflect')
    # Dark front center zipper + pull tab + left/right chest utility pockets + radio mic loop
    sbox(mb, 0.134, 0.0, -0.19, 0.010, 0.016, 0.33, 'paint_black')
    sbox(mb, 0.140, 0.0,  0.11, 0.008, 0.012, 0.020, 'car_chrome')
    chamfer_box(mb, 0.134, -0.095, 0.045, 0.018, 0.082, 0.096, 'hivis_yellow', bev=0.004)
    chamfer_box(mb, 0.134,  0.095, 0.055, 0.016, 0.076, 0.084, 'hivis_yellow', bev=0.004)
    sbox(mb, 0.142, 0.095, 0.138, 0.008, 0.032, 0.010, 'anodized_black')  # shoulder mic tab
    return mb


def gear_security_vest():
    """Contoured dark-navy/black Tactical Nuclear Security Officer Duty Vest (socket spine_03):
    curved MOLLE-ribbed armor carrier, shoulder pads, brass/silver security shield, radio mic, rear patch."""
    mb = MB('gear_security_vest')
    n_seg = 24
    z_rings = [
        (-0.17, 0.128, 0.168),
        (-0.06, 0.134, 0.174),
        ( 0.06, 0.136, 0.176),
        ( 0.17, 0.126, 0.164),
    ]
    for ri in range(len(z_rings) - 1):
        z0, rx0, ry0 = z_rings[ri]
        z1, rx1, ry1 = z_rings[ri + 1]
        for k in range(n_seg):
            a0 = 2.0 * math.pi * k / n_seg
            a1 = 2.0 * math.pi * (k + 1) / n_seg
            am = 0.5 * (a0 + a1)
            if z0 >= 0.04 and abs(math.sin(am)) > 0.74:
                continue
            if z0 >= 0.10 and math.cos(am) > 0.76:
                continue
            mb.face([(rx0 * math.cos(a0), ry0 * math.sin(a0), z0),
                     (rx0 * math.cos(a1), ry0 * math.sin(a1), z0),
                     (rx1 * math.cos(a1), ry1 * math.sin(a1), z1),
                     (rx1 * math.cos(a0), ry1 * math.sin(a0), z1)], 'anodized_black', smooth=True)
    # Padded tactical shoulder straps + side cummerbund buckles
    for sy in (-0.108, 0.108):
        chamfer_box(mb, 0.0, sy, 0.168, 0.215, 0.068, 0.026, 'anodized_black', bev=0.006, smooth=True)
    # Front horizontal MOLLE webbing straps + twin mag/utility pouches
    for zm in (-0.12, -0.07, -0.02, 0.03):
        sbox(mb, 0.136, 0.0, zm, 0.008, 0.220, 0.020, 'cloth_navy')
    for sy in (-0.065, 0.065):
        chamfer_box(mb, 0.144, sy, -0.14, 0.028, 0.068, 0.105, 'anodized_black', bev=0.005)
    # Polished brass & chrome security officer shield badge on left chest + shoulder radio speaker mic!
    chamfer_box(mb, 0.138, 0.088, 0.082, 0.010, 0.038, 0.048, 'brass', bev=0.003)
    chamfer_box(mb, 0.142, 0.088, 0.090, 0.005, 0.020, 0.026, 'car_chrome', bev=0.002)
    chamfer_box(mb, 0.134, -0.098, 0.115, 0.024, 0.046, 0.060, 'rubber', bev=0.004)
    # Rear silver reflective "SECURITY" identification patch bar
    chamfer_box(mb, -0.138, 0.0, 0.065, 0.010, 0.200, 0.052, 'hivis_reflect', bev=0.003)
    return mb


def gear_duty_belt():
    """Industrial / Tactical Leather & Nylon Duty Belt (socket spine_01 / pelvis):
    curved waist belt, brushed steel buckle, hip UHF radio holster + whip, flashlight pouch & digital EPD dosimeter."""
    mb = MB('gear_duty_belt')
    n_seg = 28
    rx, ry = 0.124, 0.168
    th, h = 0.012, 0.048
    for k in range(n_seg):
        a0 = 2.0 * math.pi * k / n_seg
        a1 = 2.0 * math.pi * (k + 1) / n_seg
        ca0, sa0, ca1, sa1 = math.cos(a0), math.sin(a0), math.cos(a1), math.sin(a1)
        mb.face([(rx * ca0, ry * sa0, -h * 0.5), (rx * ca1, ry * sa1, -h * 0.5),
                 (rx * ca1, ry * sa1,  h * 0.5), (rx * ca0, ry * sa0,  h * 0.5)], 'leather_dark', smooth=True)
        mb.face([((rx - th) * ca0, (ry - th) * sa0, h * 0.5), (rx * ca0, ry * sa0, h * 0.5),
                 (rx * ca1, ry * sa1, h * 0.5), ((rx - th) * ca1, (ry - th) * sa1, h * 0.5)], 'leather_dark', smooth=False)
        mb.face([(rx * ca0, ry * sa0, -h * 0.5), ((rx - th) * ca0, (ry - th) * sa0, -h * 0.5),
                 ((rx - th) * ca1, (ry - th) * sa1, -h * 0.5), (rx * ca1, ry * sa1, -h * 0.5)], 'leather_dark', smooth=False)
    # Front brushed-steel quick-release belt buckle
    chamfer_box(mb, rx + 0.004, 0.0, -0.028, 0.016, 0.068, 0.056, 'steel_galv', bev=0.004)
    sbox(mb, rx + 0.010, 0.0, -0.018, 0.006, 0.036, 0.036, 'anodized_black')
    # Right-hip UHF radio holster + compact whip antenna
    chamfer_box(mb, 0.010, -ry - 0.016, -0.075, 0.062, 0.042, 0.118, 'anodized_black', bev=0.005)
    cyl(mb, 0.024, -ry - 0.018, 0.040, 0.005, 0.135, 8, 'rubber', r_top=0.0025, cap_top=True)
    # Left-hip utility tool pouch + flashlight holster
    chamfer_box(mb, 0.020, ry + 0.015, -0.068, 0.075, 0.038, 0.105, 'leather_dark', bev=0.005)
    cyl(mb, -0.050, ry + 0.015, -0.090, 0.017, 0.140, 10, 'anodized_black', cap_top=True, cap_bot=True)
    # Front-left clipped digital Electronic Personal Dosimeter (EPD) with glowing cyan LCD!
    chamfer_box(mb, 0.096, 0.105, -0.042, 0.022, 0.046, 0.072, 'steel_dark', bev=0.004, rot=0.55)
    sbox(mb, 0.106, 0.112, -0.012, 0.006, 0.032, 0.022, 'mcr_crt_cyan', rot=0.55)
    return mb


def gear_safety_glasses():
    """Wrap-around ANSI Z87.1 industrial safety glasses (socket head): curved lenses, black frame & temples."""
    mb = MB('gear_safety_glasses')
    # Curved wrap-around tinted polycarbonate shield lens spanning brow/eyes
    curved_arc_band(mb, 0.010, 0.0, -0.018, 0.036, 0.098, 0.103, -0.68, 0.68, 14, 'glass_safety', smooth=True)
    # Upper black brow frame bar + center nose bridge pad
    curved_arc_band(mb, 0.010, 0.0,  0.016, 0.007, 0.096, 0.105, -0.72, 0.72, 14, 'anodized_black', smooth=True)
    sbox(mb, 0.106, 0.0, -0.018, 0.010, 0.016, 0.026, 'rubber')
    # Slender left & right wrap-around temple arms resting cleanly above ears
    for sy in (-1.0, 1.0):
        tube(mb, [(0.082, sy * 0.068, 0.012), (0.030, sy * 0.092, 0.010), (-0.045, sy * 0.086, 0.004), (-0.068, sy * 0.080, -0.018)],
             0.0045, 6, 'anodized_black', caps=True)
    return mb


def boots():
    mb = MB('boots_work')
    for sy in (-1, 1):
        chamfer_box(mb, 0.04, sy * 0.12, 0.0, 0.28, 0.115, 0.135, 'leather_dark', bev=0.012)
        chamfer_box(mb, 0.14, sy * 0.12, 0.0, 0.12, 0.110, 0.055, 'rubber', bev=0.010)
    return mb


# ============================================================================== SCULPTED 3D HAND-HELD INDUSTRIAL PROPS
# All hand-held props are oriented with palm grip at origin (0,0,0), +X forward out of hand, +Z upward!

def prop_pipe_wrench():
    """Ridgid-style 18-inch Heavy-Duty Cast-Iron Pipe Wrench:
    - Tapered contoured cast-iron I-beam handle with rounded butt & hanging eyelet
    - Forged beveled jaw housing with machined thumbwheel window
    - Fluted knurled steel adjusting thumbwheel nut
    - Cylindrical threaded steel hook-jaw shank + angled tapered upper & lower serrated steel jaws!"""
    mb = MB('prop_pipe_wrench')

    # 1) Sculpted tapered cast-iron red I-beam handle (x = -0.10 .. +0.23)
    # Recessed center web + upper/lower rounded flanges that flare gently toward the head!
    web_st = [
        (-0.095, oval_ring(0.0075, 0.011, 0.0, 10)),
        (-0.060, oval_ring(0.0080, 0.013, 0.0, 10)),
        ( 0.040, oval_ring(0.0085, 0.015, 0.0, 10)),
        ( 0.160, oval_ring(0.0095, 0.017, 0.0, 10)),
        ( 0.235, oval_ring(0.0120, 0.022, 0.0, 10)),
    ]
    loft_x(mb, web_st, 'cast_iron_red', smooth=True)
    for sz_f in (-1.0, 1.0):
        fl_st = [
            (-0.095, oval_ring(0.0120, 0.0045, sz_f * 0.0105, 10)),
            (-0.040, oval_ring(0.0135, 0.0052, sz_f * 0.0130, 10)),
            ( 0.080, oval_ring(0.0145, 0.0058, sz_f * 0.0155, 10)),
            ( 0.190, oval_ring(0.0160, 0.0065, sz_f * 0.0185, 10)),
            ( 0.238, oval_ring(0.0175, 0.0072, sz_f * 0.0220, 10)),
        ]
        loft_x(mb, fl_st, 'cast_iron_red', smooth=True)
    # Rounded hanging eyelet ring at rear handle butt (x = -0.105)
    eye_pts = [(-0.104 + 0.013 * math.cos(2 * math.pi * k / 14), 0.0, 0.013 * math.sin(2 * math.pi * k / 14)) for k in range(15)]
    tube(mb, eye_pts, 0.0055, 8, 'cast_iron_red', caps=False)

    # 2) Forged jaw housing with open center window around the knurled thumbwheel (x = 0.235 .. 0.315)
    chamfer_box(mb, 0.252, 0.0, -0.028, 0.036, 0.036, 0.068, 'cast_iron_red', bev=0.005, smooth=True)
    chamfer_box(mb, 0.304, 0.0, -0.028, 0.026, 0.036, 0.068, 'cast_iron_red', bev=0.005, smooth=True)
    chamfer_box(mb, 0.278, 0.0,  0.024, 0.072, 0.036, 0.018, 'cast_iron_red', bev=0.004, smooth=True)
    chamfer_box(mb, 0.278, 0.0, -0.032, 0.072, 0.036, 0.016, 'cast_iron_red', bev=0.004, smooth=True)
    # Steel spring pin + pivot rivet on jaw housing
    cyl(mb, 0.254, -0.020, 0.004, 0.005, 0.040, 10, 'steel_galv', cap_top=True, cap_bot=True)

    # 3) Fluted cylindrical knurled steel thumbwheel adjusting nut inside housing window (x = 0.278)
    cyl(mb, 0.278, 0.0, -0.016, 0.020, 0.036, 18, 'steel_galv', cap_top=True, cap_bot=True)
    for k in range(12):
        ang = 2.0 * math.pi * k / 12.0
        cyl(mb, 0.278 + 0.020 * math.cos(ang), 0.020 * math.sin(ang), -0.015, 0.0025, 0.034, 6, 'steel_dark', cap_top=True, cap_bot=True)

    # 4) Lower fixed hardened-steel heel jaw (tapered chamfered profile + 5 serrated teeth!)
    heel_st = [
        (0.308, [(-0.013, -0.026), (0.013, -0.026), (0.014, -0.006), (-0.014, -0.006)]),
        (0.348, [(-0.012, -0.022), (0.012, -0.022), (0.013, -0.005), (-0.013, -0.005)]),
        (0.372, [(-0.010, -0.015), (0.010, -0.015), (0.011, -0.004), (-0.011, -0.004)]),
    ]
    loft_x(mb, heel_st, 'steel_dark', smooth=False)
    for tx in (0.320, 0.331, 0.342, 0.353, 0.364):
        sbox(mb, tx, 0.0, -0.006, 0.0045, 0.025, 0.005, 'steel_galv')

    # 5) Cylindrical threaded sliding hook-jaw shank + forged tapered upper hook jaw + 6 fine serrated teeth!
    cyl(mb, 0.278, 0.0, -0.052, 0.0125, 0.146, 16, 'steel', cap_top=True, cap_bot=True)
    # Thread rings on exposed shank below & above nut
    for zt in (-0.044, -0.036, 0.046, 0.054, 0.062):
        cyl(mb, 0.278, 0.0, zt, 0.0142, 0.0035, 14, 'steel_dark', cap_top=True, cap_bot=True)
    # Tapered forged upper hook-jaw head curving forward to meet heel jaw
    hook_st = [
        (0.264, [(-0.013, 0.058), (0.013, 0.058), (0.011, 0.095), (-0.011, 0.095)]),
        (0.305, [(-0.014, 0.056), (0.014, 0.056), (0.012, 0.092), (-0.012, 0.092)]),
        (0.352, [(-0.013, 0.048), (0.013, 0.048), (0.011, 0.078), (-0.011, 0.078)]),
        (0.380, [(-0.011, 0.040), (0.011, 0.040), (0.009, 0.058), (-0.009, 0.058)]),
    ]
    loft_x(mb, hook_st, 'steel', smooth=True)
    for tx in (0.318, 0.329, 0.340, 0.351, 0.362, 0.372):
        zt = 0.052 - (tx - 0.318) * 0.22
        sbox(mb, tx, 0.0, zt, 0.0045, 0.024, 0.005, 'steel_galv')
    return mb


def prop_radio():
    """Motorola APX-style Nuclear Security UHF Handheld Transceiver:
    chamfered polycarbonate chassis, rubber grip ribs, tapered flexible whip antenna with brass collar,
    dual fluted rotary knobs, emergency orange button, recessed backlit LCD, speaker grille, keypad & PTT."""
    mb = MB('prop_radio')
    # Chamfered main rugged body (4.0 cm D x 6.2 cm W x 14.8 cm H)
    chamfer_box(mb, 0.0, 0.0, -0.024, 0.040, 0.062, 0.148, 'anodized_black', bev=0.006, smooth=True)
    # Rear battery pack contour + spring-steel belt clip
    chamfer_box(mb, -0.022, 0.0, -0.018, 0.012, 0.052, 0.116, 'steel_dark', bev=0.003)
    sbox(mb, -0.030, 0.0, 0.010, 0.005, 0.022, 0.078, 'steel_galv')
    # Molded rubber side bumpers with horizontal grip ridges
    for sy in (-0.032, 0.032):
        chamfer_box(mb, 0.0, sy, -0.016, 0.030, 0.009, 0.128, 'rubber', bev=0.003)
        for zg in (-0.004, 0.012, 0.028, 0.044):
            sbox(mb, 0.0, sy * 1.12, zg, 0.024, 0.004, 0.005, 'steel_dark')
    # Tapered flexible UHF whip antenna with machined brass/chrome base collar + rounded tip
    cyl(mb, 0.0, 0.019, 0.122, 0.0095, 0.014, 14, 'steel_galv', cap_top=True, cap_bot=True)
    cyl(mb, 0.0, 0.019, 0.136, 0.0068, 0.168, 12, 'rubber', r_top=0.0032, cap_top=True)
    cyl(mb, 0.0, 0.019, 0.302, 0.0044, 0.008, 10, 'rubber', cap_top=True, cap_bot=True)
    # Fluted top channel selector + volume rotary knobs + orange emergency alert button
    cyl(mb, 0.0, -0.004, 0.122, 0.0115, 0.024, 14, 'anodized_black', r_top=0.0095, cap_top=True)
    cyl(mb, 0.0, -0.023, 0.122, 0.0092, 0.019, 14, 'anodized_black', r_top=0.0078, cap_top=True)
    chamfer_box(mb, 0.0, 0.002, 0.124, 0.016, 0.014, 0.009, 'cloth_orange', bev=0.002)
    # Front recessed bezel + backlit cyan LCD + green status LED + slotted speaker grille + 3x4 keypad
    chamfer_box(mb, 0.020, 0.0, 0.068, 0.006, 0.050, 0.036, 'steel_dark', bev=0.002)
    sbox(mb, 0.023, 0.0, 0.073, 0.003, 0.042, 0.026, 'mcr_crt_cyan')
    cyl(mb, 0.021, 0.020, 0.110, 0.0038, 0.005, 10, 'mcr_led_green', cap_top=True)
    for k in range(6):
        sbox(mb, 0.021, 0.0, 0.020 + k * 0.0075, 0.003, 0.044, 0.003, 'steel_dark')
    for row in range(3):
        for col in (-1, 0, 1):
            sbox(mb, 0.021, col * 0.013, -0.014 + row * 0.010, 0.004, 0.009, 0.006, 'steel_galv')
    # Large tactile side Push-To-Talk (PTT) bar
    chamfer_box(mb, 0.0, 0.036, 0.050, 0.022, 0.008, 0.042, 'steel_dark', bev=0.002)
    return mb


def prop_geiger():
    """Ludlum Model 3-style Industrial Nuclear Geiger-Mueller Radiation Survey Meter:
    chamfered yellow enameled aluminum housing, recessed analog dial + red needle, fluted range selector,
    curved tubular aluminum handle, 3D coiled black probe cable & chrome pancake GM detector wand!"""
    mb = MB('prop_geiger')
    # Chamfered safety-yellow enameled sheet-metal enclosure (19 cm L x 10.4 cm W x 9.2 cm H)
    chamfer_box(mb, 0.085, 0.0, -0.088, 0.190, 0.104, 0.092, 'paint_yellow', bev=0.008, smooth=True)
    # Top brushed-black instrument faceplate + 4 chrome bezel screws
    chamfer_box(mb, 0.085, 0.0, 0.002, 0.176, 0.094, 0.007, 'anodized_black', bev=0.002)
    for sx in (0.006, 0.164):
        for sy in (-0.040, 0.040):
            cyl(mb, sx, sy, 0.009, 0.0035, 0.0025, 8, 'car_chrome', cap_top=True)
    # Recessed angled white analog meter scale + curved black tick marks + red indicator needle
    chamfer_box(mb, 0.125, 0.0, 0.007, 0.084, 0.078, 0.009, 'steel_dark', bev=0.003)
    sbox(mb, 0.125, 0.0, 0.014, 0.074, 0.068, 0.004, 'mcr_dial_face')
    for k in range(5):
        ang = -0.65 + 1.30 * k / 4.0
        sbox(mb, 0.140 + 0.016 * math.cos(ang), 0.024 * math.sin(ang), 0.018, 0.008, 0.0025, 0.002, 'paint_black', rot=ang)
    sbox(mb, 0.124, 0.006, 0.018, 0.044, 0.0032, 0.0025, 'paint_red', rot=0.38)
    cyl(mb, 0.104, 0.0, 0.017, 0.006, 0.004, 10, 'paint_black', cap_top=True)
    # Fluted range multiplier selector dial (x0.1, x1, x10, x100) + chrome audio toggle + HV/BAT button
    cyl(mb, 0.036, 0.022, 0.009, 0.017, 0.016, 16, 'anodized_black', r_top=0.014, cap_top=True)
    sbox(mb, 0.036, 0.022, 0.024, 0.026, 0.004, 0.003, 'paint_white', rot=0.45)
    cyl(mb, 0.036, -0.026, 0.009, 0.0065, 0.015, 10, 'car_chrome', cap_top=True)
    cyl(mb, 0.064, -0.026, 0.009, 0.006, 0.007, 10, 'paint_red', cap_top=True)
    # Smooth curved tubular anodized-aluminum carrying handle centered at palm grip (0,0,0)!
    tube(mb, [(0.004, 0.0, 0.006), (0.004, 0.0, 0.036), (0.022, 0.0, 0.048),
              (0.104, 0.0, 0.048), (0.122, 0.0, 0.036), (0.122, 0.0, 0.006)], 0.0095, 12, 'anodized_black', caps=True)
    # Side spring clip + chrome cylindrical/pancake GM detector wand probe!
    chamfer_box(mb, 0.105, 0.056, -0.042, 0.032, 0.016, 0.028, 'steel_dark', bev=0.003)
    wand = MB('gm_wand')
    lathe_x(wand, [
        (-0.075, 0.000), (-0.075, 0.011), (-0.015, 0.012), (-0.010, 0.016),
        ( 0.075, 0.016), ( 0.088, 0.022), ( 0.108, 0.022), ( 0.108, 0.000),
    ], 'car_chrome', seg=16, smooth=True)
    mb.merge(wand, 0.115, 0.072, -0.032)
    # Black rubber grip sleeve on wand + 3D helical coiled probe cable!
    cyl(mb, 0.068, 0.072, -0.045, 0.013, 0.026, 12, 'rubber', cap_top=True, cap_bot=True)
    coil = []
    for k in range(25):
        t = k / 24.0
        ang = t * 5.0 * 2.0 * math.pi
        bx = 0.175 + 0.030 * math.sin(t * math.pi) - 0.130 * t
        by = 0.018 + 0.056 * t + 0.008 * math.cos(ang)
        bz = -0.020 - 0.024 * math.sin(t * math.pi) + 0.008 * math.sin(ang)
        coil.append((bx, by, bz))
    tube(mb, coil, 0.0038, 6, 'cable', caps=True)
    return mb


def prop_badge_lanyard():
    """Laminated NRC/SONGS Photo Security ID Badge + Chrome Bulldog Clip + Woven Lanyard + Digital EPD Dosimeter."""
    mb = MB('prop_badge_lanyard')
    # Chamfered hard laminated badge holder (6.4 cm W x 9.8 cm H x 5 mm thick)
    chamfer_box(mb, 0.0, 0.0, -0.049, 0.006, 0.064, 0.098, 'badge_card', bev=0.0015)
    # Blue NRC/SONGS security header bar + photo frame + ID lines + barcode strip (both sides!)
    for sx in (-0.0035, 0.0035):
        sbox(mb, sx,  0.000,  0.028, 0.0015, 0.058, 0.017, 'steel_paint_blue')
        sbox(mb, sx, -0.014, -0.010, 0.0015, 0.024, 0.034, 'cloth_khaki')
        sbox(mb, sx,  0.014, -0.004, 0.0015, 0.022, 0.005, 'paint_black')
        sbox(mb, sx,  0.014, -0.014, 0.0015, 0.018, 0.004, 'paint_black')
        sbox(mb, sx,  0.000, -0.040, 0.0015, 0.052, 0.010, 'paint_black')
    # Chrome bulldog clip + woven navy lanyard ribbon loop
    chamfer_box(mb, 0.0, 0.0, 0.049, 0.010, 0.018, 0.022, 'car_chrome', bev=0.002)
    tube(mb, [(0.0, -0.007, 0.068), (0.0, -0.028, 0.145), (0.0, -0.044, 0.220)], 0.005, 8, 'cloth_navy', caps=True)
    tube(mb, [(0.0,  0.007, 0.068), (0.0,  0.028, 0.145), (0.0,  0.044, 0.220)], 0.005, 8, 'cloth_navy', caps=True)
    # Mini black Electronic Personal Dosimeter (EPD) clipped alongside badge with glowing cyan dose display!
    chamfer_box(mb, -0.002, 0.044, -0.032, 0.014, 0.030, 0.054, 'anodized_black', bev=0.003)
    sbox(mb, 0.0055, 0.044, -0.006, 0.002, 0.022, 0.016, 'mcr_crt_cyan')
    return mb


def prop_keycard():
    """Machined Brass High-Security MCR Master Key + Beveled Safety-Yellow RFID Proximity Fob + Chrome Split Ring."""
    mb = MB('prop_keycard')
    # Smooth chrome split keyring at origin
    pts_r = [(0.0, math.cos(2 * math.pi * k / 20) * 0.016, math.sin(2 * math.pi * k / 20) * 0.016) for k in range(21)]
    tube(mb, pts_r, 0.0026, 8, 'car_chrome', caps=False)
    # Sculpted octagonal brass key bow + grooved chamfered key blade + 5 precision bitted teeth
    chamfer_box(mb, 0.028, 0.0, -0.013, 0.028, 0.0055, 0.026, 'brass', bev=0.004)
    chamfer_box(mb, 0.066, 0.0, -0.005, 0.052, 0.0038, 0.010, 'brass', bev=0.001)
    sbox(mb, 0.064, 0.0022, -0.0015, 0.044, 0.0012, 0.0025, 'steel_dark')  # milled keyway flute
    for bx, bh in ((0.048, 0.004), (0.056, 0.006), (0.064, 0.003), (0.072, 0.0065), (0.080, 0.0045)):
        sbox(mb, bx, 0.0, -0.005 - bh, 0.0045, 0.0036, bh, 'brass')
    # Beveled high-visibility yellow RFID proximity access fob + dark stripe + green LED dot
    chamfer_box(mb, 0.024, 0.018, -0.028, 0.044, 0.0085, 0.026, 'paint_yellow', bev=0.003, rot=-0.28)
    sbox(mb, 0.024, 0.0225, -0.020, 0.032, 0.002, 0.009, 'anodized_black', rot=-0.28)
    cyl(mb, 0.038, 0.018, -0.015, 0.0025, 0.004, 8, 'mcr_led_green', cap_top=True)
    return mb


def prop_flashlight():
    """Streamlight/Maglite-style Heavy Machined Aluminum Tactical LED Flashlight:
    smooth 24-segment lathed barrel, knurled grip bands, octagonal anti-roll collar,
    fluted bezel head, parabolic chrome reflector cone, and bright LED emitter lens."""
    mb = MB('prop_flashlight')
    # Smooth lathed anodized-black barrel & flared head along +X (x = -0.12 .. +0.165)
    body_prof = [
        (-0.118, 0.000), (-0.118, 0.017), (-0.112, 0.0205), (-0.088, 0.0205),
        (-0.084, 0.0185), ( 0.068, 0.0185), ( 0.074, 0.0215), ( 0.088, 0.0215),
        ( 0.094, 0.0200), ( 0.124, 0.0325), ( 0.158, 0.0325), ( 0.164, 0.0300),
        ( 0.164, 0.0265), ( 0.156, 0.0265),
    ]
    lathe_x(mb, body_prof, 'anodized_black', seg=24, smooth=True)
    # Recessed parabolic chrome reflector cone + glowing LED emitter face!
    refl_prof = [
        (0.156, 0.0265), (0.142, 0.0160), (0.136, 0.0085),
    ]
    lathe_x(mb, refl_prof, 'car_chrome', seg=20, smooth=True)
    lathe_x(mb, [(0.157, 0.0258), (0.159, 0.0240), (0.159, 0.000)], 'car_headlight', seg=20, smooth=True)
    # Rubber tailcap click switch + knurled machined grip rings + chrome accent collar
    lathe_x(mb, [(-0.128, 0.000), (-0.128, 0.0125), (-0.118, 0.0140)], 'rubber', seg=16, smooth=True)
    for kx in (-0.068, -0.048, -0.028, -0.008, 0.012, 0.032, 0.052):
        lathe_x(mb, [(kx, 0.0185), (kx + 0.003, 0.0202), (kx + 0.009, 0.0202), (kx + 0.012, 0.0185)],
                'steel_dark', seg=20, smooth=False)
    lathe_x(mb, [(0.075, 0.0216), (0.087, 0.0216)], 'car_chrome', seg=20, smooth=True)
    # Anti-roll octagonal lugs on head bezel
    for k in range(8):
        ang = 2.0 * math.pi * k / 8.0
        sbox(mb, 0.140, 0.032 * math.cos(ang), 0.032 * math.sin(ang) - 0.003, 0.024, 0.007, 0.006, 'anodized_black')
    return mb


def prop_contraband_case():
    """Pelican-style Heavy Hard-Shell Protective Equipment Case:
    chamfered shell, 5 contoured structural ribs, recessed aluminum frame gasket,
    dual chrome draw latches, circular pressure valve, corner bumpers & ergonomic curved rubber handle."""
    mb = MB('prop_contraband_case')
    # Smooth curved ergonomic rubber-overmolded handle centered at grip origin (0,0,0)
    tube(mb, [(-0.064, 0.0, -0.042), (-0.064, 0.0, -0.006), (-0.048, 0.0, 0.005),
              ( 0.048, 0.0,  0.005), ( 0.064, 0.0, -0.006), ( 0.064, 0.0, -0.042)], 0.011, 10, 'rubber', caps=True)
    for sx in (-0.064, 0.064):
        chamfer_box(mb, sx, 0.0, -0.048, 0.024, 0.028, 0.018, 'steel_dark', bev=0.003)
    # Main chamfered hard-shell polymer case body (38 cm L x 12 cm W x 26 cm H)
    chamfer_box(mb, 0.0, 0.0, -0.302, 0.380, 0.118, 0.258, 'steel_dark', bev=0.014, smooth=True)
    # 5 contoured structural exterior ribs + aluminum perimeter seal gasket
    for rx in (-0.125, -0.062, 0.0, 0.062, 0.125):
        chamfer_box(mb, rx, 0.0, -0.282, 0.020, 0.128, 0.218, 'anodized_black', bev=0.004)
    chamfer_box(mb, 0.0, 0.0, -0.306, 0.386, 0.018, 0.266, 'car_chrome', bev=0.003)
    # Dual chrome heavy draw latches + circular pressure equalization valve + hazard decal
    for sx in (-0.115, 0.115):
        chamfer_box(mb, sx, 0.0, -0.058, 0.036, 0.128, 0.030, 'car_chrome', bev=0.003)
    cyl(mb, 0.0, 0.061, -0.088, 0.011, 0.008, 12, 'steel_galv', cap_top=True)
    sbox(mb, 0.0, 0.063, -0.175, 0.095, 0.004, 0.038, 'hazard_stripe')
    return mb


def make_human_props():
    for c in ('cloth_white', 'cloth_navy', 'cloth_orange', 'paint_yellow', 'cloth_khaki'):
        nm = c.replace('cloth_', '').replace('paint_', '')
        PROPS['hardhat_' + nm] = hardhat(c)
    PROPS['cap_security'] = security_cap()
    PROPS['vest_hivis'] = vest_hivis()
    PROPS['gear_security_vest'] = gear_security_vest()
    PROPS['gear_duty_belt'] = gear_duty_belt()
    PROPS['gear_safety_glasses'] = gear_safety_glasses()
    for style in ('short', 'buzz', 'long', 'pony'):
        for c in ('hair_black', 'hair_brown', 'hair_blonde', 'hair_grey'):
            PROPS['hair_%s_%s' % (style, c.replace('hair_', ''))] = hair(style, c)
    PROPS['boots_work'] = boots()
    # Sculpted 3D hand-held industrial props!
    PROPS['prop_badge_lanyard'] = prop_badge_lanyard()
    PROPS['prop_pipe_wrench'] = prop_pipe_wrench()
    PROPS['prop_radio'] = prop_radio()
    PROPS['prop_geiger'] = prop_geiger()
    PROPS['prop_keycard'] = prop_keycard()
    PROPS['prop_flashlight'] = prop_flashlight()
    PROPS['prop_contraband_case'] = prop_contraband_case()
