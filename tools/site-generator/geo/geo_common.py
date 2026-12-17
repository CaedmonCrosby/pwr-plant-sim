"""Shared geo maths: real lat/lon <-> 'plant frame' used by the whole site generator.

Plant frame: +x points to the Pacific (SSW), +y runs along the coast towards the SE (Unit 3 side), z up, metres.
Origin: the point half way between the Unit 2 and Unit 3 containment centres, moved 20 m inland (the unit
containment axis is x = -20 in the plant frame).
Real containment centres (OSM, power=plant ways 'Unit 2'/'Unit 3' centroids):
  Unit 2: 33.36915 N? -> derived from ENU offsets relative to (33.3689, -117.5553)
"""
import math

LAT0, LON0 = 33.3689, -117.5553
KX = 111320.0 * math.cos(math.radians(LAT0))
KY = 110574.0

# Real-ENU (east, north) metres of the two containment centres relative to (LAT0, LON0), from OSM
U2_ENU = (-19.0, 34.0)
U3_ENU = (92.0, -37.0)

_d = (U3_ENU[0] - U2_ENU[0], U3_ENU[1] - U2_ENU[1])
UNIT_SPACING = math.hypot(*_d)
# plant +y direction (towards Unit 3) in ENU
MY = (_d[0] / UNIT_SPACING, _d[1] / UNIT_SPACING)
# plant +x direction (towards the sea) = rotate MY by +90 deg (x_p = R(-90)(y_p))
NX = (MY[1], -MY[0])
if NX[0] > 0:  # sea must be to the west/south
    NX = (-NX[0], -NX[1])
    MY = (-MY[0], -MY[1])
_mid = ((U2_ENU[0] + U3_ENU[0]) / 2, (U2_ENU[1] + U3_ENU[1]) / 2)
CONT_X = -20.0
T = (_mid[0] - CONT_X * NX[0], _mid[1] - CONT_X * NX[1])


def enu_to_plant(e, n):
    px, py = e - T[0], n - T[1]
    return (px * NX[0] + py * NX[1], px * MY[0] + py * MY[1])


def plant_to_enu(x, y):
    return (T[0] + x * NX[0] + y * MY[0], T[1] + x * NX[1] + y * MY[1])


def ll_to_enu(lat, lon):
    return ((lon - LON0) * KX, (lat - LAT0) * KY)


def enu_to_ll(e, n):
    return (LAT0 + n / KY, LON0 + e / KX)


def ll_to_plant(lat, lon):
    return enu_to_plant(*ll_to_enu(lat, lon))


if __name__ == '__main__':
    print('spacing', UNIT_SPACING, 'NX', NX, 'MY', MY, 'T', T)
    print('U2 ->', enu_to_plant(*U2_ENU), 'U3 ->', enu_to_plant(*U3_ENU))
