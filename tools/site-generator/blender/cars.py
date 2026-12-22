"""High-detail modern passenger vehicles + separate hinged driver doors + alloy wheels.

Car frame (Blender): +x forward, +y left (becomes -y left / US driver side in UE FBX), +z up,
origin on the ground under the longitudinal center of the car.

Exports per (color, kind):
  - carb_<color>_<kind>      : drivable body shell (with recessed wheel wells, interior cabin,
                               front/rear sculpted fascias, and driver-door opening on +y)
  - cardoor_<color>_<kind>   : hinged left (driver) door pivoted at its front hinge (0,0,0)
  - wheel_<kind>             : sculpted tire + deep twin-spoke alloy rim + brake rotor & caliper
  - car_<color>_<kind>       : merged static/traffic car (body + closed driver door + 4 wheels)
"""
import math
import numpy as np
from lib import *


def pchip(pts):
    xs = np.array([p[0] for p in pts], dtype=float)
    ys = np.array([p[1] for p in pts], dtype=float)
    h = np.diff(xs)
    d = np.diff(ys) / h
    m = np.zeros(len(xs))
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, len(xs) - 1):
        if d[i - 1] * d[i] <= 0:
            m[i] = 0.0
        else:
            w1 = 2 * h[i] + h[i - 1]
            w2 = h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def f(x):
        x = min(max(x, xs[0]), xs[-1])
        i = min(int(np.searchsorted(xs, x, 'right')) - 1, len(xs) - 2)
        t = (x - xs[i]) / h[i]
        t2, t3 = t * t, t * t * t
        return float((2 * t3 - 3 * t2 + 1) * ys[i]
                     + (t3 - 2 * t2 + t) * h[i] * m[i]
                     + (-2 * t3 + 3 * t2) * ys[i + 1]
                     + (t3 - t2) * h[i] * m[i + 1])
    return f


KINDS = {
    'sedan': dict(
        L=4.82, W=1.88, R=0.34, tw=0.235, rear_ax=0.98, front_ax=3.86, track=1.60, mass=1500.0, cg=0.48,
        belt=[(0.0, 0.86), (0.14, 0.95), (0.55, 0.99), (1.15, 1.00), (2.20, 0.98), (3.30, 0.97),
              (3.95, 0.95), (4.42, 0.87), (4.68, 0.76), (4.82, 0.56)],
        hw=[(0.0, 0.70), (0.12, 0.86), (0.40, 0.92), (1.00, 0.94), (3.70, 0.94),
            (4.35, 0.92), (4.66, 0.84), (4.82, 0.66)],
        bot=[(0.0, 0.28), (0.25, 0.21), (0.55, 0.16), (4.10, 0.16), (4.55, 0.19), (4.82, 0.24)],
        cab=[(0.92, 0.99), (1.28, 1.18), (1.68, 1.35), (2.05, 1.42), (2.60, 1.43),
             (2.96, 1.37), (3.26, 1.18), (3.56, 0.97)],
        roof=(1.78, 2.86), wins=[(1.48, 2.34), (2.46, 3.22)],
        doors=(3.34, 2.40, 1.42), mir=3.18, spoiler=True, dual_exhaust=True),
    'hatch': dict(
        L=4.22, W=1.82, R=0.32, tw=0.215, rear_ax=0.72, front_ax=3.32, track=1.56, mass=1240.0, cg=0.47,
        belt=[(0.0, 0.82), (0.16, 0.94), (0.55, 0.98), (2.95, 0.97), (3.52, 0.93),
              (3.92, 0.83), (4.12, 0.72), (4.22, 0.54)],
        hw=[(0.0, 0.68), (0.14, 0.84), (0.40, 0.90), (0.95, 0.91), (3.35, 0.91),
            (3.88, 0.88), (4.10, 0.80), (4.22, 0.64)],
        bot=[(0.0, 0.28), (0.25, 0.20), (0.50, 0.15), (3.62, 0.15), (4.00, 0.18), (4.22, 0.23)],
        cab=[(0.42, 0.97), (0.54, 1.18), (0.78, 1.38), (1.18, 1.46), (2.15, 1.47),
             (2.55, 1.42), (2.86, 1.24), (3.16, 0.97)],
        roof=(1.05, 2.42), wins=[(0.82, 1.80), (1.92, 2.74)],
        doors=(2.84, 1.86, 0.94), mir=2.70, roof_spoiler=True, dual_exhaust=True),
    'suv': dict(
        L=4.90, W=1.96, R=0.38, tw=0.255, rear_ax=0.98, front_ax=3.86, track=1.68, mass=2050.0, cg=0.64,
        belt=[(0.0, 0.98), (0.16, 1.09), (0.55, 1.13), (3.45, 1.13), (4.10, 1.11),
              (4.52, 1.03), (4.76, 0.90), (4.90, 0.68)],
        hw=[(0.0, 0.76), (0.14, 0.90), (0.42, 0.97), (4.25, 0.98), (4.65, 0.91), (4.90, 0.74)],
        bot=[(0.0, 0.38), (0.30, 0.30), (0.60, 0.23), (4.10, 0.23), (4.58, 0.27), (4.90, 0.34)],
        cab=[(0.40, 1.12), (0.54, 1.48), (0.82, 1.75), (1.35, 1.80), (2.90, 1.80),
             (3.22, 1.71), (3.52, 1.45), (3.82, 1.12)],
        roof=(0.86, 2.98), wins=[(0.74, 1.46), (1.58, 2.40), (2.52, 3.30)],
        doors=(3.38, 2.46, 1.50), mir=3.24, roof_rails=True, roof_spoiler=True, dual_exhaust=True),
    'pickup': dict(
        L=5.82, W=2.04, R=0.41, tw=0.275, rear_ax=1.26, front_ax=4.82, track=1.74, mass=2400.0, cg=0.68,
        belt=[(0.0, 1.08), (0.12, 1.14), (0.45, 1.16), (3.00, 1.16), (3.90, 1.16),
              (4.50, 1.18), (5.12, 1.15), (5.52, 1.06), (5.72, 0.92), (5.82, 0.72)],
        hw=[(0.0, 0.84), (0.12, 0.96), (0.38, 1.01), (5.24, 1.02), (5.62, 0.95), (5.82, 0.80)],
        bot=[(0.0, 0.44), (0.32, 0.34), (0.62, 0.27), (5.05, 0.27), (5.52, 0.31), (5.82, 0.38)],
        cab=[(2.98, 1.16), (3.04, 1.54), (3.18, 1.84), (3.52, 1.97), (4.00, 1.97),
             (4.24, 1.90), (4.48, 1.56), (4.70, 1.18)],
        roof=(3.28, 4.06), wins=[(3.16, 3.68), (3.80, 4.30)],
        doors=(4.38, 3.74, 3.08), mir=4.22, bed=(0.12, 2.94, 0.88), dual_exhaust=True),
    'van': dict(
        L=5.32, W=2.02, R=0.35, tw=0.225, rear_ax=1.06, front_ax=4.36, track=1.72, mass=2200.0, cg=0.76,
        belt=[(0.0, 0.88), (0.14, 0.98), (0.50, 1.04), (4.40, 1.04), (4.82, 0.99),
              (5.12, 0.84), (5.32, 0.62)],
        hw=[(0.0, 0.82), (0.14, 0.94), (0.40, 1.00), (4.55, 1.00), (4.94, 0.94), (5.32, 0.78)],
        bot=[(0.0, 0.38), (0.30, 0.28), (0.60, 0.23), (4.80, 0.23), (5.32, 0.30)],
        cab=[(0.08, 1.04), (0.16, 1.56), (0.32, 2.02), (0.65, 2.12), (3.72, 2.12),
             (4.14, 2.00), (4.50, 1.56), (4.88, 1.04)],
        roof=(0.55, 4.02), wins=[(3.44, 4.38)],
        doors=(4.48, 3.38, 2.30), mir=4.30, dual_exhaust=False),
    'cart': dict(
        L=2.86, W=1.34, R=0.24, tw=0.16, rear_ax=0.62, front_ax=2.26, track=1.14, mass=520.0, cg=0.40,
        belt=[(0.0, 0.68), (2.86, 0.68)],
        hw=[(0.0, 0.65), (2.86, 0.65)],
        bot=[(0.0, 0.24), (2.86, 0.24)],
        cab=[(0.9, 0.68), (2.1, 1.82)],
        roof=(0.95, 2.15), wins=[],
        doors=(2.05, 1.15, 0.90), mir=2.05, is_cart=True),
}


def _sm(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def _orient(pts, ref):
    a, b, c = pts[0], pts[1], pts[2]
    n = cross(sub(b, a), sub(c, a))
    cen = (sum(p[0] for p in pts) / len(pts),
           sum(p[1] for p in pts) / len(pts),
           sum(p[2] for p in pts) / len(pts))
    if dot(n, sub(cen, ref)) < 0:
        return pts[::-1]
    return pts


def _facing(pts, want):
    a, b, c = pts[0], pts[1], pts[2]
    n = cross(sub(b, a), sub(c, a))
    return pts if dot(n, want) >= 0 else pts[::-1]


def door_hinge(kind):
    """Return (hinge_x, hinge_y, door_rear_x, door_front_x) in car local metres (+y = left/driver in Blender)."""
    K = KINDS[kind]
    L = K['L']
    fhw = pchip(K['hw'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    hx = s_front - L / 2.0
    hy = fhw(s_front) * 0.965
    return hx, hy, s_mid - L / 2.0, s_front - L / 2.0


def _add_wheel_wells(mb, K):
    """Add dark recessed inner wheel-well tubs and sculpted fender-arch flare lips on all 4 corners."""
    L, R = K['L'], K['R']
    fhw = pchip(K['hw'])
    fbot = pchip(K['bot'])
    Ra = R + 0.085
    depth = 0.34
    n_arc = 16
    for ax in (K['rear_ax'], K['front_ax']):
        cx = ax - L / 2.0
        hw = fhw(ax)
        bot = fbot(ax) + 0.01
        for side in (1, -1):
            y_out = side * (hw * 0.99)
            y_in = side * (hw - depth)
            # Inner semicircular tub ceiling + back wall
            pts_out, pts_in = [], []
            for k in range(n_arc + 1):
                ang = math.pi * (1.0 - k / n_arc)  # pi (rear) -> 0 (front)
                px = cx + Ra * math.cos(ang)
                pz = max(bot, R + Ra * math.sin(ang))
                pts_out.append((px, y_out, pz))
                pts_in.append((px, y_in, pz))
            for k in range(n_arc):
                q = [pts_out[k], pts_out[k + 1], pts_in[k + 1], pts_in[k]]
                mb.face(_orient(q, (cx, side * (hw - 0.12), R - 0.35)), 'paint_black', smooth=True)
            # Back wall closing inner tub so you never see through the car behind the wheel
            center_in = (cx, y_in, R * 0.75)
            for k in range(n_arc):
                tri = [pts_in[k], pts_in[k + 1], center_in]
                mb.face(_facing(tri, (0.0, side, 0.0)), 'paint_black', smooth=False)
            # Flared wheel-arch outer lip trim
            lip_out = side * (hw * 1.022)
            for k in range(n_arc):
                ang0 = math.pi * (1.0 - k / n_arc)
                ang1 = math.pi * (1.0 - (k + 1) / n_arc)
                p0 = (cx + Ra * math.cos(ang0), y_out, max(bot, R + Ra * math.sin(ang0)))
                p1 = (cx + Ra * math.cos(ang1), y_out, max(bot, R + Ra * math.sin(ang1)))
                q0 = (cx + (Ra + 0.045) * math.cos(ang0), lip_out, max(bot, R + (Ra + 0.045) * math.sin(ang0)))
                q1 = (cx + (Ra + 0.045) * math.cos(ang1), lip_out, max(bot, R + (Ra + 0.045) * math.sin(ang1)))
                mb.face(_facing([p0, p1, q1, q0], (0.0, side, 0.25)), 'paint_black', smooth=True)


def steer_pos(kind):
    """Return (x, y, z) of the steering wheel hub in car local metres (+y = left/driver in Blender)."""
    K = KINDS[kind]
    if K.get('is_cart'):
        return (0.44, 0.30, 1.04)
    L = K['L']
    fbelt = pchip(K['belt'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    x_dash = s_front - L / 2.0 + 0.08
    z_belt = fbelt(s_mid)
    return (x_dash - 0.25, 0.38, z_belt - 0.01)


def driver_eye_pos(kind):
    """Return (x, y, z) of the 1st-person driver eye point in car local metres (+y = left/driver in Blender)."""
    K = KINDS[kind]
    if K.get('is_cart'):
        return (-0.06, 0.30, 1.44)
    L = K['L']
    fbelt, fcab = pchip(K['belt']), pchip(K['cab'])
    s_front, s_mid = K['doors'][0], K['doors'][1]
    x_seat = (s_front + s_mid) * 0.5 - L / 2.0 - 0.16
    z_roof = fcab(0.5 * (s_front + s_mid))
    z_belt = fbelt(s_mid)
    return (x_seat, 0.38, z_belt + (z_roof - z_belt) * 0.62)


def steerwheel(kind):
    """Separate 3-spoke sport/industrial steering wheel mesh pivoted at its hub (0,0,0) so C++ rotates it live!
    Wheel plane is tilted back 22 deg toward the driver (-X); rotates cleanly around its local X axis."""
    K = KINDS[kind]
    r = 0.155 if K.get('is_cart') else 0.175
    mb = MB('steerwheel_' + kind)
    n_sw = 24
    pts = []
    for k in range(n_sw + 1):
        a = 2.0 * math.pi * k / n_sw
        pts.append((0.0, math.cos(a) * r, math.sin(a) * r))
    tube(mb, pts, 0.0185, 8, 'rubber', caps=False)
    # Ergonomic 9 & 3 o'clock leather thumb-rest swells on the rim
    for sg_t in (-1.0, 1.0):
        box(mb, 0.0, sg_t * (r - 0.008), 0.025, 0.036, 0.024, 0.055, 'leather_dark')
    # Sculpted center airbag pad + chrome emblem + brushed-metal 3-spoke frame + thumb control pods
    cyl(mb, 0.0, 0.0, -0.02, 0.058, 0.044, 16, 'car_interior', cap_top=True, cap_bot=True)
    box(mb, -0.025, 0.0, 0.0, 0.012, 0.042, 0.024, 'car_chrome')
    for a_deg in (0.0, 180.0, -90.0):
        ar = math.radians(a_deg)
        strut(mb, (0.0, 0.0, 0.0), (0.0, math.cos(ar) * (r - 0.01), math.sin(ar) * (r - 0.01)), 0.018, 'steel_galv')
    if not K.get('is_cart'):
        for sg_b in (-1.0, 1.0):
            box(mb, -0.012, sg_b * 0.088, 0.0, 0.018, 0.036, 0.028, 'paint_black')
            box(mb, -0.022, sg_b * 0.088, 0.0, 0.005, 0.022, 0.010, 'car_dash_glow')
    # Top 12-o'clock centering stripe
    box(mb, 0.0, 0.0, r, 0.038, 0.018, 0.022, 'paint_yellow' if K.get('is_cart') else 'paint_red')
    return mb


def _add_interior(mb, K, include_wheel=False):
    """Build detailed 1st-person cabin interior: dark floor tub, multi-tier dashboard with twin recessed
    circular tachometer/speedometer pods, HVAC louver vents & plant GPS screen, steering-column stalks,
    pedals, center console with cupholders/armrest, A-pillars, sun visors, overhead dome light,
    rear-view mirror, and contoured side-bolstered bucket seats with chrome headrest rods."""
    L = K['L']
    fbelt, fhw, fbot, fcab = pchip(K['belt']), pchip(K['hw']), pchip(K['bot']), pchip(K['cab'])
    s_front, s_mid, s_rear = K['doors'][0], K['doors'][1], K['doors'][2]
    x_dash = s_front - L / 2.0 + 0.08
    x_seat_f = (s_front + s_mid) * 0.5 - L / 2.0 - 0.14
    x_seat_r = (s_mid + s_rear) * 0.5 - L / 2.0 - 0.10
    hw_cab = fhw(s_mid) * 0.80
    z_floor = fbot(s_mid) + 0.18
    z_belt = fbelt(s_mid)
    z_roof = fcab(0.5 * (s_front + s_mid))

    # Interior floor, firewall bulkhead, footwell pedals & sculpted center console tunnel
    cab_len = max(1.1, (s_front - s_rear) + 0.25)
    cab_cx = 0.5 * (s_front + s_rear) - L / 2.0
    box(mb, cab_cx, 0.0, z_floor, cab_len, hw_cab * 1.9, 0.06, 'car_interior')
    box(mb, cab_cx + 0.15, 0.0, z_floor + 0.06, cab_len * 0.78, 0.25, 0.26, 'car_interior')
    # Driver brushed-aluminum brake & gas pedals + dead pedal in footwell
    for py_p, pw_p, ph_p in ((0.27, 0.065, 0.12), (0.38, 0.095, 0.085), (0.52, 0.08, 0.15)):
        box(mb, x_dash + 0.05, py_p, z_floor + 0.14, 0.025, pw_p, ph_p, 'steel_galv')
    # Center console leather armrest lid + twin recessed cupholders + chrome-trimmed gear shifter & handbrake
    box(mb, x_seat_f - 0.06, 0.0, z_floor + 0.32, 0.44, 0.22, 0.085, 'leather_dark')
    for cx_cup in (x_dash - 0.50, x_dash - 0.40):
        cyl(mb, cx_cup, 0.0, z_floor + 0.315, 0.042, 0.018, 12, 'paint_black', cap_top=True)
    box(mb, x_dash - 0.26, 0.0, z_floor + 0.32, 0.18, 0.14, 0.04, 'paint_black')
    strut(mb, (x_dash - 0.26, 0.0, z_floor + 0.34), (x_dash - 0.22, 0.0, z_floor + 0.50), 0.016, 'car_chrome')
    cyl(mb, x_dash - 0.22, 0.0, z_floor + 0.49, 0.029, 0.048, 12, 'leather_dark', cap_top=True)
    strut(mb, (x_dash - 0.34, 0.08, z_floor + 0.33), (x_dash - 0.48, 0.08, z_floor + 0.42), 0.016, 'paint_black')

    # Multi-tier sculpted Dashboard + soft curved upper cowl + twin recessed circular gauge pods!
    box(mb, x_dash, 0.0, z_belt - 0.30, 0.38, hw_cab * 1.92, 0.28, 'car_interior')
    box(mb, x_dash - 0.02, 0.0, z_belt - 0.04, 0.34, hw_cab * 1.86, 0.065, 'paint_black')
    # Driver hooded gauge cluster binnacle (+Y driver side) with twin circular speedometer/tachometer pods + red needles!
    box(mb, x_dash - 0.08, 0.38, z_belt - 0.02, 0.20, 0.48, 0.145, 'paint_black')
    box(mb, x_dash - 0.175, 0.38, z_belt + 0.015, 0.012, 0.42, 0.105, 'car_interior')
    for gy_pod in (0.27, 0.49):
        # Recessed circular chrome bezel + illuminated dial ring + red pointer needle (oriented facing -X)
        box(mb, x_dash - 0.184, gy_pod, z_belt + 0.015, 0.018, 0.115, 0.105, 'paint_black')
        box(mb, x_dash - 0.194, gy_pod, z_belt + 0.015, 0.008, 0.095, 0.088, 'car_dash_glow')
        box(mb, x_dash - 0.199, gy_pod, z_belt + 0.022, 0.005, 0.010, 0.046, 'paint_red')
    # Central digital gear/trip MID screen between tachometer & speedometer
    box(mb, x_dash - 0.194, 0.38, z_belt + 0.015, 0.008, 0.075, 0.082, 'mcr_crt_cyan')

    # Center stack: Plant GPS Infotainment Touchscreen + flanking HVAC louver vents + 3 rotary climate knobs + hazard button!
    box(mb, x_dash - 0.16, 0.0, z_belt - 0.06, 0.045, 0.32, 0.19, 'paint_black')
    box(mb, x_dash - 0.184, 0.0, z_belt - 0.055, 0.010, 0.27, 0.145, 'mcr_crt_cyan')
    # Flanking slatted HVAC air vents (driver side, center pair, passenger side)
    for vy_v in (-0.62, -0.22, 0.18, 0.66):
        box(mb, x_dash - 0.178, vy_v, z_belt - 0.07, 0.024, 0.11, 0.075, 'paint_black')
        for vz_s in (-0.020, 0.0, 0.020):
            box(mb, x_dash - 0.191, vy_v, z_belt - 0.07 + vz_s, 0.008, 0.095, 0.008, 'steel_galv')
    # 3 rotary HVAC dials + red hazard triangle switch below infotainment screen
    for ky_d in (-0.075, 0.0, 0.075):
        box(mb, x_dash - 0.186, ky_d, z_belt - 0.185, 0.022, 0.036, 0.036, 'car_chrome')
    box(mb, x_dash - 0.186, 0.0, z_belt - 0.142, 0.016, 0.028, 0.018, 'paint_red')
    # Brushed aluminum dash trim accent bar & passenger glovebox seam
    box(mb, x_dash - 0.185, -0.38, z_belt - 0.07, 0.015, 0.44, 0.026, 'car_chrome')
    box(mb, x_dash - 0.182, -0.38, z_belt - 0.20, 0.018, 0.42, 0.16, 'car_interior')

    # Steering column housing + turn-signal (left) & wiper (right) stalks!
    sw_x, sw_y, sw_z = steer_pos('sedan') if K is KINDS['sedan'] else (x_dash - 0.25, 0.38, z_belt - 0.01)
    strut(mb, (x_dash + 0.04, sw_y, z_belt - 0.10), (sw_x + 0.02, sw_y, sw_z), 0.044, 'paint_black')
    strut(mb, (sw_x + 0.06, sw_y + 0.03, sw_z - 0.01), (sw_x + 0.05, sw_y + 0.16, sw_z + 0.03), 0.009, 'paint_black')  # turn-signal stalk
    strut(mb, (sw_x + 0.06, sw_y - 0.03, sw_z - 0.01), (sw_x + 0.05, sw_y - 0.15, sw_z + 0.02), 0.009, 'paint_black')  # wiper stalk
    if include_wheel:
        # Static merged traffic car gets a baked-in steering wheel
        mb.merge(steerwheel('sedan'), sw_x, sw_y, sw_z)

    # Interior A-pillars framing the windshield + twin folded sun visors + overhead dome light console + rear-view mirror!
    x_wind_top = K['roof'][1] - L / 2.0 + 0.06
    for sy in (-1.0, 1.0):
        strut(mb, (x_dash + 0.04, sy * hw_cab * 0.94, z_belt),
              (x_wind_top, sy * hw_cab * 0.78, z_roof - 0.04), 0.038, 'car_interior')
        # Folded sun visor panel against upper windshield header
        box(mb, x_wind_top - 0.03, sy * 0.36, z_roof - 0.065, 0.13, 0.34, 0.024, 'fabric_grey')
    box(mb, x_wind_top - 0.04, 0.0, z_roof - 0.05, 0.14, hw_cab * 1.56, 0.06, 'car_interior')
    # Overhead map/dome light console
    box(mb, x_wind_top - 0.16, 0.0, z_roof - 0.055, 0.16, 0.18, 0.03, 'paint_black')
    box(mb, x_wind_top - 0.16, 0.0, z_roof - 0.068, 0.10, 0.12, 0.01, 'lamp')
    strut(mb, (x_wind_top - 0.02, 0.0, z_roof - 0.06), (x_wind_top - 0.06, 0.0, z_roof - 0.16), 0.014, 'paint_black')
    box(mb, x_wind_top - 0.08, 0.0, z_roof - 0.18, 0.035, 0.22, 0.065, 'paint_black')
    box(mb, x_wind_top - 0.098, 0.0, z_roof - 0.18, 0.008, 0.19, 0.048, 'car_chrome')

    # Contoured front bucket seats with sculpted thigh/rib side bolsters & twin chrome headrest rods!
    for sy in (0.39, -0.39):
        box(mb, x_seat_f + 0.06, sy, z_floor + 0.08, 0.48, 0.44, 0.13, 'car_interior')
        box(mb, x_seat_f - 0.18, sy, z_floor + 0.20, 0.13, 0.42, 0.56, 'car_interior')
        for sb in (-0.21, 0.21):
            box(mb, x_seat_f + 0.05, sy + sb, z_floor + 0.13, 0.44, 0.08, 0.11, 'leather_dark')
            box(mb, x_seat_f - 0.15, sy + sb, z_floor + 0.24, 0.14, 0.08, 0.44, 'leather_dark')
        for hr in (-0.06, 0.06):
            cyl(mb, x_seat_f - 0.19, sy + hr, z_floor + 0.74, 0.008, 0.08, 6, 'car_chrome', cap_top=True)
        box(mb, x_seat_f - 0.20, sy, z_floor + 0.80, 0.11, 0.23, 0.18, 'leather_dark')

    # Rear bench seat (except cargo van)
    if K.get('wins') and len(K['wins']) >= 2:
        box(mb, x_seat_r + 0.05, 0.0, z_floor + 0.08, 0.46, hw_cab * 1.68, 0.15, 'car_interior')
        box(mb, x_seat_r - 0.20, 0.0, z_floor + 0.22, 0.14, hw_cab * 1.64, 0.54, 'car_interior')
        for sy in (-0.42, 0.42):
            box(mb, x_seat_r - 0.22, sy, z_floor + 0.78, 0.10, 0.22, 0.16, 'leather_dark')


def cart_body(color='car_white', include_wheel=False):
    """High-detail drivable Industrial Electric Plant Utility Cart (Taylor-Dunn / Cushman style):
    Sculpted front nose cowl with LED headlights & rubber bumper, open walk-in floorboard with pedals,
    sculpted dashboard with battery-state LCD, 2-person vinyl bench seat + hip bolsters, tubular steel
    canopy with brushed aluminum roof, clear windshield frame, amber safety strobe beacon, side mirrors,
    and rear diamond-plate aluminum utility cargo bed carrying a red steel toolbox & orange safety cones!"""
    mb = MB('carb_%s_cart' % color)
    # Heavy powder-coated steel chassis frame + lower rocker skirts + rubber front/rear bumpers
    box(mb, 0.0, 0.0, 0.26, 2.70, 1.24, 0.14, 'steel_dark')
    box(mb, 1.38, 0.0, 0.28, 0.12, 1.30, 0.16, 'rubber')
    box(mb, -1.38, 0.0, 0.28, 0.12, 1.30, 0.16, 'rubber')
    # Walk-in rubber ribbed footwell mat + accelerator & brake pedals
    box(mb, 0.45, 0.0, 0.40, 0.85, 1.16, 0.03, 'rubber')
    box(mb, 0.78, 0.22, 0.45, 0.06, 0.08, 0.12, 'steel_galv')
    box(mb, 0.78, 0.36, 0.46, 0.06, 0.10, 0.10, 'steel_galv')
    # Sculpted sloped front cowl & wheel fenders (painted body color)
    box(mb, 0.98, 0.0, 0.40, 0.80, 1.26, 0.48, color)
    box(mb, 1.22, 0.0, 0.40, 0.34, 1.22, 0.34, color)
    # Front tubular steel brush guard + dark grille recess + twin bright LED headlights + amber turn signals
    box(mb, 1.39, 0.0, 0.56, 0.04, 0.82, 0.16, 'paint_black')
    for sy_bg in (-0.48, 0.48):
        strut(mb, (1.42, sy_bg, 0.36), (1.44, sy_bg, 0.76), 0.022, 'steel_dark')
    strut(mb, (1.44, -0.50, 0.76), (1.44, 0.50, 0.76), 0.022, 'steel_dark')
    strut(mb, (1.43, -0.50, 0.54), (1.43, 0.50, 0.54), 0.018, 'steel_dark')
    for sy in (-0.44, 0.44):
        box(mb, 1.38, sy, 0.62, 0.06, 0.20, 0.12, 'car_headlight')
        box(mb, 1.37, sy * 1.20, 0.62, 0.06, 0.07, 0.10, 'car_amber')
    # Sculpted Dashboard + Battery Charge LED Bar + F/N/R toggle + key switch + steering column!
    box(mb, 0.62, 0.0, 0.86, 0.26, 1.20, 0.16, 'car_interior')
    box(mb, 0.50, 0.30, 0.96, 0.06, 0.30, 0.11, 'paint_black')
    box(mb, 0.465, 0.30, 0.97, 0.012, 0.24, 0.07, 'car_dash_glow')
    # Segmented Battery State-of-Charge bar + F/N/R switch + chrome key cylinder + clipboard clip
    box(mb, 0.48, -0.15, 0.94, 0.04, 0.24, 0.09, 'paint_black')
    for bi in range(4):
        box(mb, 0.456, -0.22 + bi * 0.046, 0.96, 0.008, 0.032, 0.028, 'mcr_led_green' if bi < 3 else 'mcr_led_amber')
    box(mb, 0.46, 0.06, 0.94, 0.035, 0.045, 0.055, 'steel_dark')   # F/N/R toggle housing
    cyl(mb, 0.45, 0.14, 0.94, 0.016, 0.025, 8, 'car_chrome', cap_top=True)  # ignition key switch
    box(mb, 0.54, -0.38, 1.02, 0.20, 0.15, 0.016, 'wood')           # plant rounds clipboard on passenger dash
    box(mb, 0.54, -0.38, 1.036, 0.16, 0.12, 0.006, 'paint_white')
    # Steering column (+Y driver side)
    strut(mb, (0.72, 0.30, 0.50), (0.46, 0.30, 1.03), 0.036, 'paint_black')
    if include_wheel:
        mb.merge(steerwheel('cart'), 0.44, 0.30, 1.04)
    # Contoured 2-seat bench + seat base battery box + hip guard bars + backrests
    box(mb, -0.05, 0.0, 0.40, 0.58, 1.18, 0.34, color)
    box(mb, 0.00, 0.0, 0.74, 0.48, 1.14, 0.13, 'car_interior')
    box(mb, -0.22, 0.0, 0.88, 0.13, 1.12, 0.42, 'car_interior')
    for sy in (-0.58, 0.58):
        strut(mb, (-0.18, sy, 0.82), (0.18, sy, 0.86), 0.022, 'steel_dark')
        strut(mb, (0.18, sy, 0.86), (0.18, sy, 0.72), 0.022, 'steel_dark')
    # Tubular black steel overhead canopy struts + brushed roof canopy + amber revolving safety beacon!
    for sx_p, sy_p in ((0.68, -0.56), (0.68, 0.56), (-0.30, -0.56), (-0.30, 0.56)):
        strut(mb, (sx_p, sy_p, 0.88), (sx_p - (0.12 if sx_p > 0 else 0.0), sy_p, 1.84), 0.026, 'steel_dark')
    box(mb, 0.14, 0.0, 1.84, 1.38, 1.26, 0.06, color)
    box(mb, 0.14, 0.0, 1.81, 1.32, 1.20, 0.025, 'car_interior')
    # Roof amber safety strobe beacon + side mirrors
    cyl(mb, 0.14, 0.0, 1.90, 0.055, 0.04, 12, 'steel_dark', cap_top=True)
    cyl(mb, 0.14, 0.0, 1.94, 0.062, 0.11, 12, 'car_amber', cap_top=True)
    for sy in (-0.64, 0.64):
        box(mb, 0.58, sy, 1.48, 0.06, 0.14, 0.11, 'paint_black')
    # Windshield surround frame (leaving center glass clear for crisp 1st-person driving view!)
    box(mb, 0.61, 0.0, 1.04, 0.03, 1.12, 0.03, 'steel_dark')
    box(mb, 0.56, 0.0, 1.78, 0.03, 1.12, 0.03, 'steel_dark')
    # Rear diamond-plate aluminum cargo flatbed + side stake rails + red mechanic toolbox + 2 orange traffic cones!
    box(mb, -0.82, 0.0, 0.44, 1.08, 1.24, 0.10, 'metal_plate')
    box(mb, -1.34, 0.0, 0.54, 0.06, 1.24, 0.28, 'steel_galv')
    for sy in (-0.59, 0.59):
        box(mb, -0.82, sy, 0.54, 1.06, 0.05, 0.28, 'steel_galv')
    # Rear LED taillights + "PLANT OPS" license tag
    for sy in (-0.46, 0.46):
        box(mb, -1.38, sy, 0.48, 0.04, 0.18, 0.09, 'car_taillight')
    # Red steel plant mechanic toolbox + 2 safety cones in cargo bed!
    box(mb, -0.68, -0.22, 0.54, 0.52, 0.30, 0.28, 'cast_iron_red')
    box(mb, -0.68, -0.22, 0.82, 0.16, 0.04, 0.05, 'car_chrome')
    for cy_c in (0.24, 0.42):
        box(mb, -0.96, cy_c, 0.54, 0.22, 0.22, 0.03, 'paint_black')
        cyl(mb, -0.96, cy_c, 0.57, 0.08, 0.34, 10, 'cloth_orange', r_top=0.02, cap_top=True)
        cyl(mb, -0.96, cy_c, 0.72, 0.058, 0.06, 10, 'hivis_reflect', r_top=0.048, cap_top=False)
    return mb


def car_door_left(color, kind):
    """Build separate hinged left (driver) door mesh pivoted at its front hinge (0,0,0) in Blender."""
    K = KINDS[kind]
    if K.get('is_cart'):
        # Open-sided electric utility cart has a minimal hinged safety hip-bar (zero bulky door!)
        mb = MB('cardoor_%s_%s' % (color, kind))
        box(mb, -0.35, 0.0, 0.76, 0.55, 0.03, 0.03, 'steel_dark')
        return mb
    L = K['L']
    fbelt, fhw, fbot, fcab = pchip(K['belt']), pchip(K['hw']), pchip(K['bot']), pchip(K['cab'])
    hx, hy, _, _ = door_hinge(kind)
    s0, s1 = K['doors'][1], K['doors'][0]  # rear -> front of driver door
    mb = MB('cardoor_%s_%s' % (color, kind))

    ns = 14
    S = [s0 + (s1 - s0) * i / (ns - 1) for i in range(ns)]
    secs = []
    for s in S:
        belt, hw, bot = fbelt(s), fhw(s), fbot(s)
        k = max(0.0, fcab(s) - belt)
        zs = bot + 0.06
        hgb = hw * 0.90
        tumble = 0.17 * min(1.0, k / 0.35) * (hw / 0.93)
        hgt = hgb - tumble
        # Outer door skin from rocker to roof rail (relative to hinge)
        dx = (s - L / 2.0) - hx
        pts = [
            (hw * 0.94 - hy, zs),
            (hw * 1.00 - hy, zs + (belt - zs) * 0.28),
            (hw * 1.015 - hy, zs + (belt - zs) * 0.62),  # crisp shoulder crease
            (hw * 0.98 - hy, belt - 0.05),
            (hw * 0.94 - hy, belt),
            (hgb - hy, belt + 0.025),
            (hgt - hy, belt + 0.94 * k),
        ]
        secs.append((dx, pts, k, belt, hw))

    NP = len(secs[0][1])
    for si in range(ns - 1):
        dx0, p0, k0, _, _ = secs[si]
        dx1, p1, k1, _, _ = secs[si + 1]
        sm = 0.5 * (S[si] + S[si + 1])
        kk = 0.5 * (k0 + k1)
        for i in range(NP - 1):
            q = [(dx0, p0[i][0], p0[i][1]), (dx1, p1[i][0], p1[i][1]),
                 (dx1, p1[i + 1][0], p1[i + 1][1]), (dx0, p0[i + 1][0], p0[i + 1][1])]
            mat = color
            if i == 4:
                mat = 'paint_black'  # beltline rubber seal
            elif i == 5:
                in_win = any(a <= sm <= b for a, b in K['wins'])
                mat = 'car_glass' if (kk > 0.14 and in_win) else 'paint_black'
            mb.face(_facing(q, (0.0, 1.0, 0.15)), mat, smooth=True)
            # Inner door panel (slightly inset in -Y)
            qi = [(dx0, p0[i][0] - 0.05, p0[i][1]), (dx0, p0[i + 1][0] - 0.05, p0[i + 1][1]),
                  (dx1, p1[i + 1][0] - 0.05, p1[i + 1][1]), (dx1, p1[i][0] - 0.05, p1[i][1])]
            imat = 'car_glass' if mat == 'car_glass' else 'car_interior'
            mb.face(_facing(qi, (0.0, -1.0, 0.0)), imat, smooth=False)

    # Interior door card details (armrest shelf, grab handle, chrome latch, window switches & speaker grille)
    sm_c = 0.5 * (s0 + s1)
    cx_d = (sm_c - L / 2.0) - hx
    cy_in = fhw(sm_c) * 0.94 - hy - 0.065
    zb_d = fbelt(sm_c)
    box(mb, cx_d, cy_in, zb_d - 0.24, (s1 - s0) * 0.68, 0.075, 0.055, 'leather_dark')         # padded armrest
    box(mb, cx_d + 0.14, cy_in - 0.015, zb_d - 0.21, 0.16, 0.032, 0.022, 'paint_black')       # power window switch pod
    box(mb, cx_d + 0.14, cy_in - 0.015, zb_d - 0.198, 0.10, 0.012, 0.008, 'car_dash_glow')    # backlit switches
    box(mb, cx_d + 0.24, cy_in - 0.010, zb_d - 0.10, 0.11, 0.022, 0.034, 'car_chrome')        # interior chrome door latch
    box(mb, cx_d + 0.26, cy_in - 0.005, zb_d - 0.44, 0.16, 0.020, 0.16, 'paint_black')        # lower door speaker grille

    # Door handle + aerodynamic driver side mirror (attached to door so mirror swings with door!)
    sh = s0 + (s1 - s0) * 0.24
    box(mb, (sh - L / 2.0) - hx, fhw(sh) * 1.01 - hy + 0.015, fbelt(sh) - 0.13, 0.16, 0.032, 0.032, 'car_chrome')
    sm_x = K['mir']
    mx = (sm_x - L / 2.0) - hx
    my = (fhw(sm_x) * 0.96 + 0.13) - hy
    mz = fbelt(sm_x) + 0.11
    strut(mb, (mx + 0.02, fhw(sm_x) * 0.92 - hy, mz - 0.05), (mx, my - 0.04, mz), 0.026, 'paint_black')
    box(mb, mx, my, mz - 0.04, 0.12, 0.19, 0.10, color)
    box(mb, mx - 0.055, my + 0.01, mz - 0.03, 0.015, 0.15, 0.075, 'car_glass')
    return mb


def car_body(color, kind, detail=True, open_driver_door=True):
    """Build sculpted modern car body shell (with wheel wells, interior, bumpers, grille, lights)."""
    K = KINDS[kind]
    if K.get('is_cart'):
        return cart_body(color, include_wheel=(not open_driver_door))
    L, W, R = K['L'], K['W'], K['R']
    mb = MB('carb_%s_%s' % (color, kind))
    fbelt, fhw, fbot = pchip(K['belt']), pchip(K['hw']), pchip(K['bot'])
    fcab = pchip(K['cab'])
    cab0, cab1 = K['cab'][0][0], K['cab'][-1][0]
    bed = K.get('bed')
    axles = (K['rear_ax'], K['front_ax'])
    Ra = R + 0.085
    wz = R
    d_front, d_mid = K['doors'][0], K['doors'][1]

    # Dense station spacing for crisp curves and realistic 3D crash crumpling
    ns = int(L / 0.055) + 1
    S = [L * i / (ns - 1) for i in range(ns)]

    def section(s):
        belt, hw, bot = fbelt(s), fhw(s), fbot(s)
        # Smooth automotive plan-view taper at nose & tail so cars never look boxy/rectangular
        end_d = min(s, L - s)
        end_round = _sm(end_d / 0.58)
        hw_eff = hw * (0.64 + 0.36 * end_round)

        zs = bot + 0.03
        flare = 0.0
        for ax in axles:
            d = abs(s - ax)
            if d < Ra:
                zs = max(zs, wz + math.sqrt(Ra * Ra - d * d))
                flare = max(flare, 0.038 * math.sqrt(max(0.0, 1.0 - (d / Ra) ** 2)))
            elif d < Ra + 0.16:
                flare = max(flare, 0.018 * (1.0 - (d - Ra) / 0.16))

        k = max(0.0, fcab(s) - belt) if cab0 <= s <= cab1 else 0.0
        c = _sm(k / 0.10)
        hgb = hw_eff * 0.89
        # Sleeker greenhouse tumblehome + gentle front/rear roof taper
        cab_mid = 0.5 * (cab0 + cab1)
        cab_half = max(0.4, 0.5 * (cab1 - cab0))
        cab_taper = 1.0 - 0.08 * min(1.0, ((s - cab_mid) / cab_half) ** 2)
        tumble = 0.24 * min(1.0, k / 0.35) * (hw_eff / 0.93)
        hgt = (hgb - tumble) * cab_taper

        # Sculpted hood power-dome bulge & gentle nose drop
        hood_bulge = 0.034 * _sm((s - cab1) / 0.35) * _sm((L - 0.22 - s) / 0.35) if s > cab1 else 0.0
        nose_drop = -0.045 * (1.0 - _sm((L - s) / 0.45)) if s > L * 0.7 else 0.0
        belt_s = belt + nose_drop

        nc = [
            (hw_eff * 0.86, belt_s + 0.010),
            (hw_eff * 0.64, belt_s + 0.032 + hood_bulge * 0.4),
            (hw_eff * 0.32, belt_s + 0.048 + hood_bulge),
            (0.0, belt_s + 0.056 + hood_bulge),
        ]
        cc = [
            (hgb, belt_s + 0.014),
            (hgt, belt_s + 0.92 * k + 0.014),
            (hgt * 0.50, belt_s + k + 0.032),
            (0.0, belt_s + k + 0.046),
        ]
        top = [(nc[i][0] + (cc[i][0] - nc[i][0]) * c, nc[i][1] + (cc[i][1] - nc[i][1]) * c) for i in range(4)]

        # Sculpted 12-point half cross-section with athletic fender flare & shoulder crease
        pts = [
            (0.0, bot),
            (hw_eff * 0.82, zs),
            (hw_eff * 0.95 + flare * 0.6, zs + 0.06),
            (hw_eff * 0.995 + flare, zs + (belt_s - zs) * 0.34),
            (hw_eff * 1.018 + flare * 0.7, zs + (belt_s - zs) * 0.66),
            (hw_eff * 0.970, belt_s - 0.06),
            (hw_eff * 0.925, belt_s),
        ] + top
        if bed and bed[0] <= s <= bed[1]:
            wall = 0.13
            fl = bed[2]
            pts = pts[:7] + [
                (hw_eff * 0.92, belt + 0.008),
                (hw_eff - wall, belt + 0.008),
                (hw_eff - wall, fl),
                (0.0, fl),
            ]
        return dict(s=s, pts=pts, k=k, belt=belt, hw=hw_eff, bot=bot, zs=zs,
                    inbed=bool(bed and bed[0] <= s <= bed[1]))

    secs = [section(s) for s in S]
    NP = len(secs[0]['pts'])
    for si in range(ns - 1):
        A, B = secs[si], secs[si + 1]
        s0, s1 = A['s'], B['s']
        sm = 0.5 * (s0 + s1)
        inbed = A['inbed'] and B['inbed']
        for side in (1, -1):
            for i in range(NP - 1):
                # Cut out driver-side (+1 in Blender -> -Y left in UE) door skin so hinged door swings open cleanly!
                if open_driver_door and side == 1 and d_mid <= sm <= d_front and (2 <= i <= 7):
                    continue

                def P(sec, j):
                    y, z = sec['pts'][j]
                    return (sec['s'] - L / 2.0, side * y, z)

                q = [P(A, i), P(B, i), P(B, i + 1), P(A, i + 1)]
                mat = color
                if i == 0:
                    mat = 'paint_black'  # underbody
                elif i == 1:
                    mat = 'paint_black'  # dark side rocker skirt / lower bumper valance
                elif i == 2 and (sm < 0.34 or sm > L - 0.34):
                    mat = 'paint_black'  # front splitter & rear diffuser valance
                kk = 0.5 * (A['k'] + B['k'])
                if i == 6 and kk > 0.03:
                    mat = 'paint_black'  # black rubber beltline window trim
                if i == 7 and kk > 0.14 and any(a <= sm <= b for a, b in K['wins']):
                    mat = 'car_glass'    # tinted side windows (A/B/C pillars stay body color!)
                if i in (8, 9) and kk > 0.12 and (sm < K['roof'][0] or sm > K['roof'][1]):
                    mat = 'car_glass'    # raked front windshield & rear glass
                if inbed and i >= 7:
                    mat = color if i == 7 else 'paint_black'
                    want = (0.0, -side, 0.0) if i == 8 else (0.0, 0.0, 1.0)
                    f = _facing(q, want)
                else:
                    ref = (0.5 * (A['s'] + B['s']) - L / 2.0, 0.0, 0.5 * (A['bot'] + A['belt'] + A['k']) * 0.88)
                    f = _orient(q, ref)
                mb.face(f, mat, smooth=True)

    # Smooth curved nose & tail caps (bowed outward along X so ends look sculpted, NOT flat!)
    for (sec, front) in ((secs[0], False), (secs[-1], True)):
        sign_x = 1.0 if front else -1.0
        for i in range(NP - 1):
            if sec['inbed'] and i >= 7:
                continue
            y0, z0 = sec['pts'][i]
            y1, z1 = sec['pts'][i + 1]
            # Split into 4 curved lateral segments across the nose/tail
            ts = (-1.0, -0.55, 0.0, 0.55, 1.0)
            for k in range(len(ts) - 1):
                u0, u1 = ts[k], ts[k + 1]
                bulge0 = 0.11 * (1.0 - u0 * u0) * (0.4 + 0.6 * _sm((z0 - sec['bot']) / 0.45))
                bulge1 = 0.11 * (1.0 - u1 * u1) * (0.4 + 0.6 * _sm((z0 - sec['bot']) / 0.45))
                bulge0_t = 0.11 * (1.0 - u0 * u0) * (0.4 + 0.6 * _sm((z1 - sec['bot']) / 0.45))
                bulge1_t = 0.11 * (1.0 - u1 * u1) * (0.4 + 0.6 * _sm((z1 - sec['bot']) / 0.45))
                bx = sec['s'] - L / 2.0
                q = [
                    (bx + sign_x * bulge0, u0 * y0, z0),
                    (bx + sign_x * bulge1, u1 * y0, z0),
                    (bx + sign_x * bulge1_t, u1 * y1, z1),
                    (bx + sign_x * bulge0_t, u0 * y1, z1),
                ]
                mat = 'paint_black' if i <= 1 else color
                mb.face(_facing(q, (sign_x, 0.0, 0.0)), mat, smooth=True)

    if not detail:
        return mb

    # ---- Recessed wheel wells + visible cabin interior
    _add_wheel_wells(mb, K)
    _add_interior(mb, K, include_wheel=(not open_driver_door))

    # ---- Sculpted Front Fascia: grille, slats, chrome surround, badge, multi-element headlights, fogs, plate
    zf = fbelt(L - 0.12)
    hwf = fhw(L - 0.14)
    xf = L / 2.0
    # Lower bumper air intake + splitter
    box(mb, xf + 0.04, 0.0, fbot(L - 0.1) + 0.09, 0.10, hwf * 1.48, 0.14, 'paint_black')
    # Upper radiator grille (dark mesh + 3 horizontal chrome/dark slats + chrome frame + center emblem)
    gr_w = hwf * (1.02 if kind in ('pickup', 'suv') else 0.88)
    gr_h = 0.28 if kind in ('pickup', 'suv') else 0.19
    gr_z = zf - 0.12 - gr_h * 0.5
    box(mb, xf + 0.06, 0.0, gr_z, 0.09, gr_w, gr_h, 'paint_black')
    box(mb, xf + 0.075, 0.0, gr_z + gr_h * 0.48, 0.06, gr_w + 0.04, 0.022, 'car_chrome')
    box(mb, xf + 0.075, 0.0, gr_z - gr_h * 0.48, 0.06, gr_w + 0.04, 0.022, 'car_chrome')
    for slat in (-0.22, 0.0, 0.22):
        box(mb, xf + 0.08, 0.0, gr_z + gr_h * slat, 0.05, gr_w * 0.94, 0.016, 'steel_dark')
    box(mb, xf + 0.095, 0.0, gr_z, 0.03, 0.11, 0.07, 'car_chrome')  # grille emblem

    # Multi-element wrap-around headlights (housing + bright projector/DRL + outer amber turn signal + fogs)
    for sd in (-1, 1):
        hy = sd * hwf * 0.68
        # Dark recessed headlight housing
        box(mb, xf - 0.01, hy, zf - 0.12, 0.16, 0.40, 0.12, 'paint_black')
        # Main bright headlight lens + DRL bar
        box(mb, xf + 0.03, hy - sd * 0.03, zf - 0.10, 0.10, 0.30, 0.085, 'car_headlight', top='car_headlight')
        # Outer wrap-around amber turn indicator
        box(mb, xf - 0.03, hy + sd * 0.15, zf - 0.11, 0.13, 0.09, 0.08, 'car_amber')
        # Lower fog light bezel + bulb
        box(mb, xf + 0.02, hy + sd * 0.02, fbot(L - 0.1) + 0.12, 0.08, 0.18, 0.08, 'paint_black')
        box(mb, xf + 0.05, hy + sd * 0.02, fbot(L - 0.1) + 0.12, 0.04, 0.11, 0.05, 'car_headlight')

    # Front license plate
    plate = 'ABCDEFGHJKLMNPRSTUVWXYZ'
    tag = '%d%s%s%s%03d' % (
        (len(kind) * 3) % 7 + 1,
        plate[(len(color) * 3) % 23],
        plate[(len(kind) * 5) % 23],
        plate[(len(color) + len(kind)) % 23],
        (len(color) * 137 + len(kind) * 71) % 1000,
    )
    box(mb, xf + 0.085, 0.0, fbot(L - 0.1) + 0.15, 0.03, 0.36, 0.14, 'paint_white')
    text(mb, tag, xf + 0.102, 0.0, fbot(L - 0.1) + 0.19, 0.055, 0.0, 'paint_black')

    # ---- Sculpted Rear Fascia: wrap-around taillights, brake light, diffuser, dual exhaust, spoiler
    zr = fbelt(0.14)
    hwr = fhw(0.14)
    xr = -L / 2.0
    # Rear lower diffuser
    box(mb, xr - 0.03, 0.0, fbot(0.15) + 0.08, 0.12, hwr * 1.56, 0.16, 'paint_black')
    # Wrap-around taillights (red brake bar + white reverse + amber blinker)
    for sd in (-1, 1):
        ty = sd * hwr * 0.67
        box(mb, xr + 0.01, ty, zr - 0.13, 0.14, 0.44, 0.13, 'paint_black')
        box(mb, xr - 0.03, ty, zr - 0.11, 0.09, 0.40, 0.085, 'car_taillight')
        box(mb, xr - 0.035, ty - sd * 0.11, zr - 0.16, 0.06, 0.12, 0.035, 'paint_white')  # reverse lens
        box(mb, xr + 0.01, ty + sd * 0.18, zr - 0.12, 0.12, 0.07, 0.075, 'car_amber')     # side marker
        # Lower bumper reflector
        box(mb, xr - 0.04, ty + sd * 0.04, fbot(0.15) + 0.18, 0.05, 0.18, 0.03, 'car_taillight')
    # Center trunk trim bar & license plate
    pz = 0.48 if kind != 'pickup' else 0.62
    box(mb, xr - 0.06, 0.0, pz, 0.03, 0.36, 0.14, 'paint_white')
    text(mb, tag, xr - 0.078, 0.0, pz + 0.04, 0.055, 180.0, 'paint_black')
    box(mb, xr - 0.05, 0.0, zr - 0.06, 0.05, hwr * 0.72, 0.025, 'car_chrome')

    # Exhaust tips (dual chrome on sedan/hatch/suv/pickup, single on van)
    ze = fbot(0.2) + 0.06
    ex_ys = (-0.54, 0.54) if K.get('dual_exhaust') else (-0.55,)
    for ey in ex_ys:
        tube(mb, [(xr + 0.20, ey, ze), (xr - 0.08, ey, ze)], 0.044, 10, 'car_chrome', caps=True)
        tube(mb, [(xr - 0.06, ey, ze), (xr - 0.085, ey, ze)], 0.032, 8, 'paint_black', caps=True)

    # Lip spoiler / roof spoiler / roof rails
    if K.get('spoiler'):
        box(mb, xr + 0.10, 0.0, zr + 0.02, 0.14, hwr * 1.48, 0.035, color)
    if K.get('roof_spoiler'):
        sr = K['roof'][0] - 0.10
        box(mb, sr - L / 2.0, 0.0, fcab(K['roof'][0]) + 0.02, 0.22, fhw(sr) * 1.38, 0.05, 'paint_black')
    if K.get('roof_rails'):
        r0, r1 = K['roof']
        rcx = 0.5 * (r0 + r1) - L / 2.0
        rlen = (r1 - r0) * 0.88
        rz = fcab(0.5 * (r0 + r1)) + 0.055
        for sd in (-1, 1):
            ry = sd * fhw(0.5 * (r0 + r1)) * 0.62
            box(mb, rcx, ry, rz, rlen, 0.045, 0.04, 'steel_dark')

    # Door shut lines, passenger handles & passenger mirror (driver door handle+mirror are on cardoor_L!)
    for sx in K['doors']:
        for sd in (-1, 1):
            hwx = fhw(sx)
            zs = fbot(sx) + 0.14
            hb = fbelt(sx)
            box(mb, sx - L / 2.0, sd * (hwx * 1.005), zs + 0.02, 0.012, 0.010, hb - zs - 0.06, 'paint_black')
    for idx_d, (a, b) in enumerate(zip(K['doors'][:-1], K['doors'][1:])):
        for sd in (-1, 1):
            if open_driver_door and sd == 1 and idx_d == 0:
                continue  # driver handle is on hinged cardoor_L
            sx = (a + b) * 0.5 - 0.14
            box(mb, sx - L / 2.0, sd * (fhw(sx) * 1.01 + 0.012), fbelt(sx) - 0.13, 0.16, 0.030, 0.030, 'car_chrome')

    # Passenger-side mirror (sd == -1; driver mirror sd == +1 is on hinged cardoor_L unless closed)
    mir_sides = (-1,) if open_driver_door else (-1, 1)
    for sd in mir_sides:
        sx = K['mir']
        y = sd * (fhw(sx) * 0.96 + 0.13)
        zb = fbelt(sx) + 0.11
        strut(mb, (sx - L / 2.0 + 0.02, sd * fhw(sx) * 0.92, zb - 0.05),
              (sx - L / 2.0, y - sd * 0.04, zb), 0.026, 'paint_black')
        box(mb, sx - L / 2.0, y, zb - 0.04, 0.12, 0.19, 0.10, color)
        box(mb, sx - L / 2.0 - 0.055, y + sd * 0.01, zb - 0.03, 0.015, 0.15, 0.075, 'car_glass')

    # Windshield wipers + modern shark-fin roof antenna
    wx = cab1 - 0.06 - L / 2.0
    wz_w = fbelt(cab1) + 0.04
    box(mb, wx, 0.28, wz_w, 0.03, 0.52, 0.02, 'paint_black')
    box(mb, wx - 0.02, -0.26, wz_w, 0.03, 0.48, 0.02, 'paint_black')
    arx = K['roof'][0] + 0.35 - L / 2.0
    arz = fcab(K['roof'][0] + 0.35) + 0.045
    box(mb, arx, 0.0, arz, 0.18, 0.045, 0.075, 'paint_black')
    return mb


# --------------------------------------------------------------------------------------------- wheels
def _revolve(mb, prof, mat, n=28, smooth=True, ref=None, want=None):
    """Revolve a (r, y) profile around the y axis (wheel axle)."""
    for i in range(len(prof) - 1):
        (r0, y0), (r1, y1) = prof[i], prof[i + 1]
        for k in range(n):
            a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
            q = [(r0 * math.cos(a0), y0, r0 * math.sin(a0)), (r0 * math.cos(a1), y0, r0 * math.sin(a1)),
                 (r1 * math.cos(a1), y1, r1 * math.sin(a1)), (r1 * math.cos(a0), y1, r1 * math.sin(a0))]
            if want is not None:
                q = _facing(q, want)
            elif ref is not None:
                cen = (sum(p[0] for p in q) / 4, sum(p[1] for p in q) / 4, sum(p[2] for p in q) / 4)
                am = (a0 + a1) / 2
                rr = ref(am, cen)
                q = _orient(q, rr)
            mb.face(q, mat, smooth=smooth)


def wheel(kind):
    """High-detail tire + deep 5-twin-spoke alloy rim + slotted brake rotor & painted caliper."""
    K = KINDS[kind]
    R, tw = K['R'], K['tw']
    h = tw / 2.0
    Rr = R * 0.64  # modern alloy rim size
    mb = MB('wheel_' + kind)
    n = 32
    tr = (R + Rr) / 2.0
    tire = [
        (Rr + 0.008, -h * 0.90), (Rr + 0.045, -h), (R * 0.90, -h),
        (R * 0.965, -h * 0.92), (R * 0.996, -h * 0.64), (R, -h * 0.28),
        (R, h * 0.28), (R * 0.996, h * 0.64), (R * 0.965, h * 0.92),
        (R * 0.90, h), (Rr + 0.045, h), (Rr + 0.008, h * 0.90),
    ]
    _revolve(mb, tire, 'rubber', n, True, ref=lambda am, cen: (tr * math.cos(am), 0.0, tr * math.sin(am)))
    # Deep alloy rim barrel + outer lip
    _revolve(mb, [(Rr + 0.008, h * 0.90), (Rr - 0.018, h * 0.94), (Rr - 0.022, -h * 0.88)],
             'car_chrome', n, True, ref=lambda am, cen: (cen[0] * 4.0, cen[1], cen[2] * 4.0))
    _revolve(mb, [(Rr - 0.022, -h * 0.55), (0.0, -h * 0.55)], 'paint_black', n, False, want=(0, 1, 0))
    # Brake rotor + red/performance caliper
    _revolve(mb, [(0.075, h * 0.08), (Rr * 0.84, h * 0.08), (Rr * 0.84, h * 0.26)],
             'steel', n, False, want=(0, 1, 0))
    box(mb, 0.02, h * 0.18, Rr * 0.58, 0.18, 0.08, 0.11, 'paint_red', rot=0.0)
    # 5 twin-spokes (10 sculpted spokes total!)
    y_o = h * 0.91
    for s_ in range(5):
        base_a = 2 * math.pi * s_ / 5.0 + 0.25
        for sub_a in (-0.13, 0.13):
            a = base_a + sub_a
            ca, sa = math.cos(a), math.sin(a)
            pa = lambda r, off: (r * ca - off * sa, y_o, r * sa + off * ca)
            pb = lambda r, off: (r * ca - off * sa, y_o - 0.04, r * sa + off * ca)
            w0, w1 = 0.013, 0.020
            mb.face(_facing([pa(0.055, -w0), pa(Rr * 0.96, -w1), pa(Rr * 0.96, w1), pa(0.055, w0)], (0, 1, 0)),
                    'car_chrome', smooth=False)
            mb.face(_facing([pa(Rr * 0.96, w1), pa(Rr * 0.96, -w1), pb(Rr * 0.96, -w1), pb(Rr * 0.96, w1)],
                            (ca, 0, sa)), 'steel_dark', smooth=False)
    # Center hub cap + 5 lug nuts
    _revolve(mb, [(0.0, y_o + 0.016), (0.062, y_o + 0.010), (0.075, y_o - 0.008)],
             'steel_dark', n, True, ref=lambda am, cen: (cen[0], -2.0, cen[2]))
    for k in range(5):
        a = 2 * math.pi * k / 5.0
        box(mb, 0.042 * math.cos(a), y_o + 0.008, 0.042 * math.sin(a), 0.014, 0.018, 0.014, 'car_chrome')
    # Outer rim lip ring
    _revolve(mb, [(Rr * 0.95, y_o), (Rr + 0.010, y_o - 0.004), (Rr + 0.010, h * 0.78)],
             'car_chrome', n, True, ref=lambda am, cen: (cen[0] * 0.2, cen[1] - 0.5, cen[2] * 0.2))
    return mb


def wheel_positions(kind):
    """[(x, y, z, steer)] front-left, front-right, rear-left, rear-right (Blender frame)."""
    K = KINDS[kind]
    L = K['L']
    xf, xr = K['front_ax'] - L / 2.0, K['rear_ax'] - L / 2.0
    t = K['track'] / 2.0
    z = K['R']
    return [(xf, t, z, True), (xf, -t, z, True), (xr, t, z, False), (xr, -t, z, False)]


def car_full(color, kind):
    """Static / traffic merged car (body + closed driver door + 4 wheels)."""
    mb = MB('car_%s_%s' % (color, kind))
    mb.merge(car_body(color, kind, detail=True, open_driver_door=False))
    w = wheel(kind)
    for (x, y, z, st) in wheel_positions(kind):
        mb.merge(w, x, y, z, rot=0.0 if y > 0 else math.pi)
    return mb


def vehicle_info(kind):
    K = KINDS[kind]
    L = K['L']
    hx, hy, _, _ = door_hinge(kind)
    sx, sy, sz = steer_pos(kind)
    ex, ey, ez = driver_eye_pos(kind)
    return dict(
        L=L, W=K['W'], R=K['R'], track=K['track'], mass=K['mass'],
        front_x=round(K['front_ax'] - L / 2.0, 3),
        rear_x=round(K['rear_ax'] - L / 2.0, 3),
        door_hinge_x=round(hx, 3),
        door_hinge_y=round(hy, 3),
        steer_x=round(sx, 3), steer_y=round(sy, 3), steer_z=round(sz, 3),
        eye_x=round(ex, 3), eye_y=round(ey, 3), eye_z=round(ez, 3),
        is_cart=bool(K.get('is_cart', False)),
    )
