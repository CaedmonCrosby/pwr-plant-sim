"""Human accessory meshes for NPCs/player: hard hats, hair, boots — not alien spheres.

Exported as props and attached to the mannequin head/feet in C++. Bodies stay on the mannequin
skeleton so walk/run anims keep working; we kill the toy look with real hat shapes, hair, and
skin/cloth materials.
"""
from lib import *
from kit import PROPS
import math


def hardhat(color='cloth_white'):
    """ANSI-style hard hat: solid dome + brim. Origin at crown (sits on head)."""
    mb = MB('hardhat_' + color.replace('cloth_', '').replace('paint_', ''))
    # solid dome shell (lathe-ish via stacked cylinders — reads as a hat, not a disc)
    cyl(mb, 0, 0, 0.0, 0.095, 0.04, 16, color, cap_top=False, cap_bot=True)
    cyl(mb, 0, 0, 0.04, 0.088, 0.04, 16, color, cap_top=False, cap_bot=False)
    cyl(mb, 0, 0, 0.08, 0.070, 0.035, 16, color, cap_top=False, cap_bot=False)
    cyl(mb, 0, 0, 0.115, 0.040, 0.025, 12, color, cap_top=True, cap_bot=False)
    # brim
    cyl(mb, 0, 0, -0.01, 0.13, 0.012, 20, color, cap_top=True, cap_bot=True)
    # front peak
    box(mb, 0.09, 0, -0.01, 0.07, 0.14, 0.012, color)
    # ridge
    box(mb, 0, 0, 0.06, 0.035, 0.018, 0.08, color)
    return mb


def hair(style='short', color='hair_brown'):
    mb = MB('hair_%s_%s' % (style, color.replace('hair_', '')))
    if style == 'short':
        dome(mb, 0, 0, 0.0, 0.095, 14, 5, color, squash=0.9)
        # sideburns / nape
        for sy in (-1, 1):
            box(mb, -0.02, sy * 0.07, -0.04, 0.06, 0.03, 0.08, color)
        box(mb, -0.08, 0, -0.05, 0.04, 0.12, 0.08, color)
    elif style == 'buzz':
        dome(mb, 0, 0, 0.0, 0.092, 12, 4, color, squash=0.7)
    elif style == 'long':
        dome(mb, 0, 0, 0.0, 0.098, 14, 5, color, squash=0.95)
        for k in range(6):
            a = -0.4 + k * 0.16
            box(mb, -0.05 + a * 0.1, a, -0.12, 0.05, 0.04, 0.18, color)
    else:  # ponytail
        dome(mb, 0, 0, 0.0, 0.095, 14, 5, color, squash=0.9)
        cyl(mb, -0.1, 0, -0.02, 0.035, 0.22, 8, color, cap_top=True)
    return mb


def boots():
    mb = MB('boots_work')
    for sy in (-1, 1):
        box(mb, 0.04, sy * 0.12, 0.0, 0.28, 0.12, 0.14, 'paint_black')
        box(mb, 0.14, sy * 0.12, 0.0, 0.12, 0.11, 0.06, 'paint_black')
    return mb


def make_human_props():
    for c in ('cloth_white', 'cloth_navy', 'cloth_orange', 'paint_yellow', 'cloth_khaki'):
        nm = c.replace('cloth_', '').replace('paint_', '')
        PROPS['hardhat_' + nm] = hardhat(c)
    for style in ('short', 'buzz', 'long', 'pony'):
        for c in ('hair_black', 'hair_brown', 'hair_blonde', 'hair_grey'):
            PROPS['hair_%s_%s' % (style, c.replace('hair_', ''))] = hair(style, c)
    PROPS['boots_work'] = boots()
