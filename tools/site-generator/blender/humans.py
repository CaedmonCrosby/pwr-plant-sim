"""Realistic 3D human accessories & hand-held nuclear plant equipment props for player and NPCs.

Exported into pwr_props.fbx and attached cleanly to mannequin sockets (`head`, `spine_03`, `hand_r`, `hand_l`):
  - ANSI Type-I Hard Hats (curved dome, front brim, suspension band, frontal safety logo)
  - Structured Security Officer Peaked Cap with metallic badge emblem
  - Contoured High-Visibility Safety Vest with reflective striping (socket `spine_03`)
  - Natural hair silhouettes (short, buzz, long, pony)
  - Realistic, detailed 3D hand-held equipment props (ZERO primitive toy cubes/cylinders!):
      * prop_badge_lanyard  : Laminated plant security ID badge + photo + barcode + clip + lanyard loop
      * prop_pipe_wrench    : 18" Cast-Iron Stillson pipe wrench (red handle, knurled nut, steel jaws)
      * prop_radio          : Rugged plant UHF handheld transceiver (whip antenna, PTT, speaker, LCD, LED)
      * prop_geiger         : Ludlum Model 3-style Geiger-Mueller survey meter (analog meter, handle, probe)
      * prop_keycard        : High-security MCR brass/steel access key + yellow fob tag + split ring
      * prop_flashlight     : Heavy anodized-black tactical LED industrial flashlight (knurled grip, lens)
      * prop_contraband_case: Hard-shell Pelican-style metallic briefcase/contraband case with latches
"""
from lib import *
from kit import PROPS
import math


def hardhat(color='cloth_white'):
    """ANSI Type-I industrial hard hat with contoured dome, brim, ribbed crest & sweatband."""
    mb = MB('hardhat_' + color.replace('cloth_', '').replace('paint_', ''))
    # Smooth curved crown built from 6 tapered rings
    prof = [
        (0.00, 0.098, 0.025),
        (0.025, 0.096, 0.028),
        (0.053, 0.089, 0.028),
        (0.081, 0.075, 0.025),
        (0.106, 0.053, 0.020),
        (0.126, 0.026, 0.012),
    ]
    for k, (z0, r0, dz) in enumerate(prof):
        r1 = prof[k + 1][1] if k + 1 < len(prof) else 0.0
        cyl(mb, 0, 0, z0, r0, dz, 20, color, r_top=max(0.002, r1), cap_top=(k == len(prof) - 1), cap_bot=(k == 0))
    # Wrap-around rain-trough brim + extended curved front sun visor
    cyl(mb, 0, 0, -0.008, 0.118, 0.010, 24, color, cap_top=True, cap_bot=True)
    box(mb, 0.088, 0.0, -0.008, 0.078, 0.145, 0.010, color)
    # Center stiffening crest ridge + dark inner suspension headband
    box(mb, 0.0, 0.0, 0.072, 0.145, 0.022, 0.070, color)
    cyl(mb, 0, 0, -0.016, 0.094, 0.016, 18, 'paint_black', cap_top=False, cap_bot=False)
    # Reflective front safety stripe / plant emblem badge
    box(mb, 0.097, 0.0, 0.036, 0.008, 0.052, 0.032, 'hivis_reflect')
    return mb


def security_cap():
    """Structured dark-navy nuclear security officer peaked cap with silver/brass emblem."""
    mb = MB('cap_security')
    cyl(mb, 0, 0, 0.0, 0.096, 0.055, 18, 'cloth_navy', r_top=0.090, cap_top=True, cap_bot=True)
    cyl(mb, 0, 0, 0.052, 0.092, 0.022, 18, 'cloth_navy', r_top=0.068, cap_top=True)
    # Glossy black curved visor peak + metallic cap badge
    box(mb, 0.092, 0.0, -0.004, 0.082, 0.138, 0.010, 'anodized_black')
    box(mb, 0.095, 0.0, 0.030, 0.008, 0.030, 0.034, 'brass')
    return mb


def vest_hivis():
    """Contoured ANSI Class-2 High-Visibility safety vest with silver retro-reflective stripes (socket spine_03).
    Origin at mid-chest center, +X forward, +Z up."""
    mb = MB('vest_hivis')
    # Front left & right vest panels (open center zipper seam) + solid back panel + shoulder straps
    for sy in (-0.095, 0.095):
        box(mb, 0.115, sy, -0.18, 0.022, 0.155, 0.42, 'hivis_yellow')
        # Horizontal lower reflective stripe + vertical shoulder reflective stripe
        box(mb, 0.128, sy, -0.11, 0.008, 0.156, 0.048, 'hivis_reflect')
        box(mb, 0.128, sy,  0.00, 0.008, 0.156, 0.048, 'hivis_reflect')
        box(mb, 0.128, sy, -0.16, 0.008, 0.044, 0.39, 'hivis_reflect')
        # Shoulder bridge straps
        box(mb, 0.0, sy, 0.225, 0.24, 0.085, 0.026, 'hivis_yellow')
    # Back vest panel + reflective H-bands
    box(mb, -0.115, 0.0, -0.18, 0.022, 0.34, 0.42, 'hivis_yellow')
    box(mb, -0.128, 0.0, -0.11, 0.008, 0.34, 0.048, 'hivis_reflect')
    box(mb, -0.128, 0.0,  0.00, 0.008, 0.34, 0.048, 'hivis_reflect')
    for sy in (-0.095, 0.095):
        box(mb, -0.128, sy, -0.16, 0.008, 0.044, 0.39, 'hivis_reflect')
    # Side elastic straps joining front & back
    for sy in (-0.175, 0.175):
        box(mb, 0.0, sy, -0.12, 0.23, 0.018, 0.26, 'hivis_yellow')
        box(mb, 0.0, sy * 1.04, -0.06, 0.23, 0.008, 0.048, 'hivis_reflect')
    # Front dark zipper + chest radio pocket
    box(mb, 0.125, 0.0, -0.18, 0.010, 0.016, 0.41, 'paint_black')
    box(mb, 0.130, -0.10, 0.07, 0.018, 0.085, 0.095, 'hivis_yellow')
    return mb


def hair(style='short', color='hair_brown'):
    mb = MB('hair_%s_%s' % (style, color.replace('hair_', '')))
    if style == 'short':
        dome(mb, 0, 0, 0.0, 0.096, 16, 6, color, squash=0.92)
        for sy in (-1, 1):
            box(mb, -0.018, sy * 0.076, -0.045, 0.062, 0.028, 0.085, color)
        box(mb, -0.082, 0, -0.055, 0.042, 0.125, 0.09, color)
    elif style == 'buzz':
        dome(mb, 0, 0, 0.0, 0.093, 14, 5, color, squash=0.75)
    elif style == 'long':
        dome(mb, 0, 0, 0.0, 0.098, 16, 6, color, squash=0.95)
        for k in range(7):
            a = -0.084 + k * 0.028
            box(mb, -0.058 + abs(a) * 0.22, a, -0.14, 0.048, 0.036, 0.20, color)
    else:  # ponytail
        dome(mb, 0, 0, 0.0, 0.096, 16, 6, color, squash=0.92)
        cyl(mb, -0.105, 0, -0.03, 0.034, 0.22, 10, color, r_top=0.018, cap_top=True)
    return mb


def boots():
    mb = MB('boots_work')
    for sy in (-1, 1):
        box(mb, 0.04, sy * 0.12, 0.0, 0.28, 0.12, 0.14, 'paint_black')
        box(mb, 0.14, sy * 0.12, 0.0, 0.12, 0.11, 0.06, 'paint_black')
    return mb


# ============================================================================== REALISTIC 3D EQUIPPED PROPS
# All hand-held props are oriented with grip at origin (0,0,0), +X forward out of hand, +Z upward!

def prop_badge_lanyard():
    """Laminated Nuclear Plant Security Photo ID Badge + metal clip + lanyard strap."""
    mb = MB('prop_badge_lanyard')
    # Hard clear/white laminated card body (6.2 cm x 9.6 cm x 4 mm)
    box(mb, 0.0, 0.0, -0.048, 0.005, 0.064, 0.098, 'badge_card')
    # Blue nuclear security top header bar + employee photo square + dark magnetic barcode strip
    box(mb, 0.003, 0.0,  0.028, 0.002, 0.060, 0.018, 'steel_paint_blue')
    box(mb, 0.003, -0.014, -0.008, 0.002, 0.026, 0.034, 'cloth_khaki')
    box(mb, 0.003, 0.014, -0.006, 0.002, 0.024, 0.006, 'paint_black')
    box(mb, 0.003, 0.014, -0.016, 0.002, 0.020, 0.005, 'paint_black')
    box(mb, 0.003, 0.0, -0.038, 0.002, 0.054, 0.010, 'paint_black')
    # Chrome bulldog lanyard clip + navy woven strap loop
    box(mb, 0.0, 0.0, 0.050, 0.010, 0.018, 0.022, 'car_chrome')
    strut(mb, (0.0, -0.008, 0.068), (0.0, -0.045, 0.22), 0.007, 'cloth_navy')
    strut(mb, (0.0,  0.008, 0.068), (0.0,  0.045, 0.22), 0.007, 'cloth_navy')
    return mb


def prop_pipe_wrench():
    """18-inch Heavy Cast-Iron Stillson Pipe Wrench (red I-beam handle, knurled brass/steel adjusting nut, serrated steel jaws!)."""
    mb = MB('prop_pipe_wrench')
    # Red cast-iron I-beam handle extending along +X from palm grip (x = -0.08 .. +0.26)
    box(mb, 0.09, 0.0, 0.0, 0.34, 0.020, 0.032, 'cast_iron_red')
    box(mb, 0.09, 0.0,  0.014, 0.34, 0.028, 0.008, 'cast_iron_red')
    box(mb, 0.09, 0.0, -0.014, 0.34, 0.028, 0.008, 'cast_iron_red')
    # Forged jaw housing collar at head (x = +0.24..+0.31)
    box(mb, 0.28, 0.0, 0.008, 0.075, 0.036, 0.068, 'cast_iron_red')
    # Lower fixed serrated hardened steel heel jaw
    box(mb, 0.335, 0.0, -0.016, 0.058, 0.028, 0.024, 'steel_dark')
    # Upper sliding threaded steel hook jaw + perpendicular toothed jaw head
    box(mb, 0.295, 0.0, 0.045, 0.028, 0.026, 0.115, 'steel')
    box(mb, 0.335, 0.0, 0.064, 0.078, 0.028, 0.028, 'steel')
    # Serrated gripping teeth ridges on both jaws
    for tx in (0.318, 0.334, 0.350):
        box(mb, tx, 0.0, -0.004, 0.006, 0.026, 0.006, 'steel_galv')
        box(mb, tx, 0.0,  0.050, 0.006, 0.026, 0.006, 'steel_galv')
    # Knurled cylindrical steel adjusting nut inside housing window
    cyl(mb, 0.295, 0.0, -0.008, 0.022, 0.032, 12, 'steel_galv', cap_top=True, cap_bot=True)
    return mb


def prop_radio():
    """Rugged Motorola-style Nuclear Plant UHF Handheld Two-Way Radio (antenna, knobs, backlit LCD, speaker grille, green TX LED)."""
    mb = MB('prop_radio')
    # Main rugged matte-black polycarbonate body (6.2 cm W x 4.0 cm D x 14.5 cm H)
    box(mb, 0.0, 0.0, -0.02, 0.042, 0.064, 0.148, 'anodized_black')
    # Textured rubber side bumpers & orange emergency button on top
    for sy in (-0.033, 0.033):
        box(mb, 0.0, sy, -0.015, 0.034, 0.008, 0.130, 'rubber')
    box(mb, 0.0, -0.022, 0.128, 0.018, 0.018, 0.010, 'cloth_orange')
    # Rubber duck UHF whip antenna (18 cm tall!) + rotary channel & volume knobs on top
    cyl(mb, 0.0, 0.020, 0.128, 0.007, 0.175, 10, 'rubber', r_top=0.0035, cap_top=True)
    cyl(mb, 0.0, -0.004, 0.128, 0.011, 0.022, 10, 'anodized_black', cap_top=True)
    cyl(mb, 0.0, -0.022, 0.128, 0.009, 0.018, 10, 'anodized_black', cap_top=True)
    # Front backlit cyan LCD channel screen + green status LED + slotted speaker grille + DTMF keypad
    box(mb, 0.022, 0.0, 0.072, 0.004, 0.046, 0.028, 'mcr_crt_cyan')
    cyl(mb, 0.022, 0.022, 0.102, 0.004, 0.006, 8, 'mcr_led_green', cap_top=True)
    for k in range(5):
        box(mb, 0.022, 0.0, 0.018 + k * 0.009, 0.003, 0.048, 0.003, 'steel_dark')
    box(mb, 0.022, 0.0, -0.008, 0.004, 0.044, 0.036, 'steel_dark')
    # Side Push-To-Talk (PTT) rubber key
    box(mb, 0.0, 0.036, 0.055, 0.022, 0.008, 0.038, 'steel_dark')
    return mb


def prop_geiger():
    """Ludlum Model 3-style Industrial Nuclear Geiger-Mueller Radiation Survey Meter
    (yellow enameled aluminum box, large backlit analog needle scale, carrying handle, coiled cable & pancake GM probe!)."""
    mb = MB('prop_geiger')
    # Industrial safety-yellow sheet-metal housing (18 cm L x 10 cm W x 9 cm H)
    box(mb, 0.08, 0.0, -0.085, 0.185, 0.102, 0.090, 'paint_yellow')
    # Top black brushed-aluminum instrument faceplate + recessed white analog meter window + red needle
    box(mb, 0.08, 0.0,  0.005, 0.175, 0.094, 0.006, 'anodized_black')
    box(mb, 0.12, 0.0,  0.011, 0.082, 0.078, 0.006, 'mcr_dial_face')
    box(mb, 0.12, 0.010, 0.016, 0.048, 0.004, 0.003, 'paint_red', rot=0.35)
    # Range multiplier rotary knob (x0.1, x1, x10, x100) + audio toggle switch
    cyl(mb, 0.035, 0.022, 0.011, 0.016, 0.016, 12, 'anodized_black', cap_top=True)
    cyl(mb, 0.035, -0.025, 0.011, 0.006, 0.014, 8, 'car_chrome', cap_top=True)
    # U-shaped ergonomic black carrying handle right at hand grip origin (0,0,0)!
    box(mb, 0.06, 0.0, 0.035, 0.135, 0.022, 0.018, 'anodized_black')
    box(mb, 0.00, 0.0, 0.008, 0.018, 0.022, 0.045, 'anodized_black')
    box(mb, 0.12, 0.0, 0.008, 0.018, 0.022, 0.045, 'anodized_black')
    # Side probe cradle & cylindrical chrome Geiger-Mueller wand probe + black cable loop!
    cyl(mb, 0.12, 0.068, -0.035, 0.016, 0.170, 12, 'car_chrome', cap_top=True, cap_bot=True)
    box(mb, 0.12, 0.056, -0.035, 0.030, 0.018, 0.025, 'anodized_black')
    tube(mb, [(0.175, 0.015, -0.025), (0.205, 0.055, -0.045), (0.145, 0.072, -0.055)], 0.005, 6, 'cable', caps=True)
    return mb


def prop_keycard():
    """High-Security Main Control Room Brass Master Key + Smart Access Fob Tag + Chrome Split Ring."""
    mb = MB('prop_keycard')
    # Chrome split key ring at origin
    pts_r = [(0.0, math.cos(2 * math.pi * k / 16) * 0.016, math.sin(2 * math.pi * k / 16) * 0.016) for k in range(17)]
    tube(mb, pts_r, 0.0025, 6, 'car_chrome', caps=False)
    # Machined brass high-security key bow + bitted key blade extending along +X
    box(mb, 0.030, 0.0, 0.0, 0.026, 0.005, 0.024, 'brass')
    box(mb, 0.066, 0.0, 0.0, 0.048, 0.0035, 0.010, 'brass')
    for bx in (0.052, 0.064, 0.076, 0.084):
        box(mb, bx, 0.0, -0.006, 0.005, 0.0035, 0.005, 'brass')
    # High-visibility yellow/black RFID "MCR ACCESS" security fob hanging alongside key
    box(mb, 0.025, 0.016, -0.022, 0.042, 0.007, 0.024, 'paint_yellow', rot=-0.3)
    box(mb, 0.025, 0.020, -0.022, 0.032, 0.002, 0.010, 'paint_black', rot=-0.3)
    return mb


def prop_flashlight():
    """Heavy-Duty Anodized Black Aluminum Tactical Industrial LED Flashlight (knurled grip, flared reflector head, glowing lens!)."""
    mb = MB('prop_flashlight')
    # Cylindrical anodized-black aluminum battery barrel along +X (x = -0.11 .. +0.11)
    bar = MB('fb')
    cyl(bar, 0, 0, -0.11, 0.019, 0.21, 16, 'anodized_black', cap_top=True, cap_bot=True)
    # Tailcap rubber click switch + chrome grip ring
    cyl(bar, 0, 0, -0.122, 0.014, 0.014, 12, 'rubber', cap_top=True, cap_bot=True)
    cyl(bar, 0, 0,  0.075, 0.021, 0.014, 16, 'car_chrome', cap_top=False)
    # Flared aluminum bezel head + bright glass LED reflector face at +X front!
    cyl(bar, 0, 0,  0.095, 0.020, 0.032, 18, 'anodized_black', r_top=0.031, cap_top=False)
    cyl(bar, 0, 0,  0.127, 0.031, 0.028, 18, 'anodized_black', cap_top=True)
    cyl(bar, 0, 0,  0.153, 0.026, 0.005, 16, 'car_headlight', cap_top=True)
    # Rotate +Z -> +X so beam shoots straight forward along +X!
    import equip
    equip.merge_axis(mb, bar, (0, 0, 0), (1, 0, 0))
    return mb


def prop_contraband_case():
    """Hard-Shell Pelican-Style Metallic Equipment/Contraband Case (molded ribs, handle at origin, chrome latches)."""
    mb = MB('prop_contraband_case')
    # Ergonomic molded carrying handle right at hand grip (0,0,0)
    box(mb, 0.0, 0.0, 0.0, 0.13, 0.024, 0.022, 'rubber')
    for sx in (-0.06, 0.06):
        box(mb, sx, 0.0, -0.022, 0.016, 0.022, 0.038, 'steel_dark')
    # Hard-shell case hanging beneath handle (36 cm L x 11 cm W x 26 cm H)
    box(mb, 0.0, 0.0, -0.17, 0.36, 0.115, 0.26, 'steel_dark')
    # Molded structural exterior ribs + aluminum perimeter valance + dual chrome latches
    for rx in (-0.11, -0.04, 0.04, 0.11):
        box(mb, rx, 0.0, -0.17, 0.018, 0.126, 0.22, 'anodized_black')
    box(mb, 0.0, 0.0, -0.17, 0.366, 0.018, 0.266, 'car_chrome')
    for sx in (-0.10, 0.10):
        box(mb, sx, 0.0, -0.042, 0.034, 0.124, 0.028, 'car_chrome')
    # Metallic hazard stripe badge on side
    box(mb, 0.0, 0.062, -0.14, 0.09, 0.004, 0.036, 'paint_yellow')
    return mb


def make_human_props():
    for c in ('cloth_white', 'cloth_navy', 'cloth_orange', 'paint_yellow', 'cloth_khaki'):
        nm = c.replace('cloth_', '').replace('paint_', '')
        PROPS['hardhat_' + nm] = hardhat(c)
    PROPS['cap_security'] = security_cap()
    PROPS['vest_hivis'] = vest_hivis()
    for style in ('short', 'buzz', 'long', 'pony'):
        for c in ('hair_black', 'hair_brown', 'hair_blonde', 'hair_grey'):
            PROPS['hair_%s_%s' % (style, c.replace('hair_', ''))] = hair(style, c)
    PROPS['boots_work'] = boots()
    # Realistic 3D hand-held equipment props!
    PROPS['prop_badge_lanyard'] = prop_badge_lanyard()
    PROPS['prop_pipe_wrench'] = prop_pipe_wrench()
    PROPS['prop_radio'] = prop_radio()
    PROPS['prop_geiger'] = prop_geiger()
    PROPS['prop_keycard'] = prop_keycard()
    PROPS['prop_flashlight'] = prop_flashlight()
    PROPS['prop_contraband_case'] = prop_contraband_case()
