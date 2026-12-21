"""Spawn plant workers (APWRNPC) with jobs/routes for the SONGS-frame layout.
Executed from ue_build_level.py (needs V, spawn, log, unreal in scope).

Frame (Blender metres): +x toward the Pacific, +y toward Unit 3 (SE), -y toward Unit 2 / the north access road.
Unit 3 containment (-20, +65.88), Unit 2 (-20, -65.88); aux buildings x 22..49; turbine halls x 51..95;
control building (-35, 0); protected-area fence x -66..~110, y +-148; sally port x -48..-32 and SAF x -17..-3 on the y=-148 side;
parking P1 x -72..-32 / y -200..-173; fire station (43,-182); warehouse (82,-186); training building (-20,184); switchyard bench x -164..-99.
"""
import random
import math

Z0 = 10.0                  # plant grade (Blender m)
ZB = 31.5                  # switchyard bench
CR_Z = Z0 + 11.0 + 0.1     # main control room floor
DY = float(man["frame"]["DY"]) if "frame" in man else 65.88
rng = random.Random(77)
FIRST_M = ["James", "Robert", "Michael", "David", "Daniel", "Carlos", "Luis", "Kevin", "Brian", "Anthony", "Mark", "Jose", "Steve", "Raj", "Wei", "Tom"]
FIRST_F = ["Maria", "Linda", "Sarah", "Jennifer", "Karen", "Angela", "Priya", "Emily", "Nicole", "Rosa", "Dana", "Megan"]
LAST = ["Alvarez", "Nguyen", "Patel", "Johnson", "Martinez", "Kim", "O'Brien", "Garcia", "Walker", "Reyes", "Chen", "Hughes", "Santos", "Miller", "Brooks", "Foster"]


def pname(female):
    return "%s %s" % (rng.choice(FIRST_F if female else FIRST_M), rng.choice(LAST))


def Stop(x, y, z, dwell, act, face=-999.0):
    s = unreal.PWRStop()
    s.set_editor_property("location", V(x, y, z))
    s.set_editor_property("dwell", float(dwell))
    s.set_editor_property("activity", act)
    s.set_editor_property("face_yaw", float(face))
    return s


NPC_COUNT = [0]


def npc(role, route, pingpong=False, start=0, speed=150.0, female=None, folder="NPC", z_off=1.1):
    """route = list of (x, y, z, dwell, activity[, face_yaw]) in Blender metres."""
    if female is None:
        female = rng.random() < 0.35
    x, y, z = route[start][0], route[start][1], route[start][2]
    a = spawn(unreal.PWRNPC, V(x, y, z + z_off), unreal.Rotator(0, 0, 0), label="NPC_%03d" % NPC_COUNT[0], folder=folder)
    NPC_COUNT[0] += 1
    sp_ = a.set_editor_property
    sp_("job_role", role)
    sp_("person_name", pname(female))
    sp_("female", female)
    sp_("pace_speed", float(speed))
    sp_("ping_pong", pingpong)
    sp_("stops", [Stop(*r) for r in (route[start:] + route[:start])])
    return a


R = unreal.PWRRole if hasattr(unreal, "PWRRole") else unreal.EPWRRole

# ---------------------------------------------------------------- security
# patrol road just inside the protected-area fence (fence x=-66, y=+-148, east side ~108-112)
ring = [(-60, -144), (-60, 0), (-60, 144), (40, 144), (98, 144), (98, 0), (98, -144), (40, -144)]
for k in range(4):
    r = [(x, y, Z0, 2.5, "Perimeter patrol") for (x, y) in ring]
    npc(R.SECURITY_OFFICER, r, start=k * 2, speed=170.0, folder="NPC/Security")
# vehicle sally port (y=-148, x -48..-32) and the gate house at (-26,-156)
npc(R.SECURITY_OFFICER, [(-40, -154, Z0, 30, "Checking badges at the vehicle sally port", 90.0), (-34, -154, Z0, 20, "Inspecting a vehicle", 270.0)], pingpong=True, speed=120.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-24, -153, Z0, 25, "Manning the gate house", 90.0), (-24, -159, Z0, 15, "Radio check", 90.0)], pingpong=True, speed=120.0, folder="NPC/Security")
# Security Access Facility (people portal / x-ray + metal detectors) cleanly at (-10,-148), spanning y=-161..-135!
npc(R.SECURITY_OFFICER, [(-13.2, -145.5, Z0, 22, "Monitoring walk-through metal detectors at the SAF", 90.0), (-6.8, -145.5, Z0, 18, "Reviewing X-ray baggage scans at the SAF", 90.0)], pingpong=True, speed=115.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-10.0, -158.0, Z0, 24, "Checking plant badges at the SAF north entrance", -90.0), (-10.0, -154.0, Z0, 14, "Directing arriving staff into screening lanes", 90.0)], pingpong=True, speed=115.0, folder="NPC/Security")

# ---------------------------------------------------------------- main control room (Level 2 of the control building)
# Two SONGS 9-bay horseshoes centered at (-35.8, -8.8) [Unit 2] and (-35.8, +8.8) [Unit 3], R=5.4 m opening WEST.
# Note: face_yaw is UE yaw (-blender_yaw). Facing EAST (+X into center reactor/pzr bays) = 0 deg!
u2_board = [
    (-32.2, -11.4, CR_Z, 16, "Monitoring Unit 2 RCS & RC Pumps (CR-54)", 45.0),
    (-31.7,  -8.8, CR_Z, 18, "Monitoring Unit 2 Reactor & CEA Rods (CR-56)", 0.0),
    (-32.2,  -6.2, CR_Z, 16, "Monitoring Unit 2 Steam Gen & Turbine (CR-60)", -45.0),
]
u3_board = [
    (-32.2,   6.2, CR_Z, 16, "Monitoring Unit 3 RCS & RC Pumps (CR-54)", 45.0),
    (-31.7,   8.8, CR_Z, 18, "Monitoring Unit 3 Reactor & CEA Rods (CR-56)", 0.0),
    (-32.2,  11.4, CR_Z, 16, "Monitoring Unit 3 Steam Gen & Turbine (CR-60)", -45.0),
]
for k in range(2):
    npc(R.CONTROL_ROOM_OPERATOR, u2_board, pingpong=True, start=k, speed=105.0, folder="NPC/ControlRoom", z_off=0.95)
    npc(R.CONTROL_ROOM_OPERATOR, u3_board, pingpong=True, start=k, speed=105.0, folder="NPC/ControlRoom", z_off=0.95)
npc(R.SHIFT_SUPERVISOR, [
    (-21.2,  0.0, CR_Z + 0.08, 22, "Reviewing the shift log in SRO Command", 180.0),
    (-25.2,  0.0, CR_Z,         2, "Stepping out onto the control floor", 180.0),
    (-41.5,  0.0, CR_Z,         2, "Walking to Unit 2", 90.0),
    (-41.5, -5.8, CR_Z,         2, "Entering Unit 2 operating area", 0.0),
    (-35.2, -5.8, CR_Z,         2, "Stepping into Unit 2 horseshoe", 90.0),
    (-35.2, -8.8, CR_Z,        16, "Briefing Unit 2 Reactor Operators", 0.0),
    (-35.2, -5.8, CR_Z,         2, "Exiting Unit 2 operating area", 180.0),
    (-41.5, -5.8, CR_Z,         2, "Crossing to Unit 3", -90.0),
    (-41.5,  5.8, CR_Z,         2, "Entering Unit 3 operating area", 0.0),
    (-35.2,  5.8, CR_Z,         2, "Stepping into Unit 3 horseshoe", -90.0),
    (-35.2,  8.8, CR_Z,        16, "Briefing Unit 3 Reactor Operators", 0.0),
    (-35.2,  5.8, CR_Z,         2, "Exiting Unit 3 operating area", 180.0),
    (-41.5,  5.8, CR_Z,         2, "Returning to SRO Command", 90.0),
    (-41.5,  0.0, CR_Z,         2, "Walking the central corridor", 0.0),
    (-25.2,  0.0, CR_Z,        10, "Checking Plant Overview status", 0.0),
], speed=110.0, folder="NPC/ControlRoom", z_off=0.95)

# ---------------------------------------------------------------- aux building operators (corridor rounds)
for cy in (DY, -DY):
    r = [(22.0, cy, Z0, 8, "Logging pump readings", 0.0), (47.0, cy, Z0, 8, "Checking tank levels", 0.0)]
    npc(R.FIELD_OPERATOR, r, pingpong=True, speed=140.0, folder="NPC/Operators", z_off=0.95)
    npc(R.FIELD_OPERATOR, r, pingpong=True, start=1, speed=140.0, folder="NPC/Operators", z_off=0.95)
# turbine hall rounds (deck at the unit centre line, long axis along y)
for cy, sg in ((DY, 1), (-DY, -1)):
    npc(R.FIELD_OPERATOR, [(62.0, cy - sg * 30.0, Z0, 10, "Walking down the turbine-generator", 0.0), (62.0, cy + sg * 30.0, Z0, 10, "Checking generator seal oil", 0.0)], pingpong=True, speed=140.0, folder="NPC/Operators", z_off=0.95)

# ---------------------------------------------------------------- radiation protection near containments + inside the annulus
for cy in (DY, -DY):
    npc(R.HEALTH_PHYSICIST, [(-50, cy + 14, Z0, 12, "Surveying the airlock area", 0.0), (-50, cy - 14, Z0, 12, "Taking a smear survey", 0.0)], pingpong=True, speed=130.0, folder="NPC/HP")
npc(R.HEALTH_PHYSICIST, [(-20 + 18.3 * math.cos(math.radians(a)), DY + 18.3 * math.sin(math.radians(a)), Z0, 10, "Surveying inside containment") for a in (95, 125)], pingpong=True, speed=120.0, folder="NPC/HP", z_off=0.95)

# ---------------------------------------------------------------- maintenance + fire brigade
# road along y~-166 from the access road to the east parking, and the yard south of it
npc(R.MAINTENANCE, [(-58, -168, Z0, 6, "Staging tools from the shop"), (36, -168, Z0, 12, "Pre-job brief at the maintenance shop")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
npc(R.MAINTENANCE, [(30, -172, Z0, 8, "Hanging a clearance tag"), (96, -172, Z0, 10, "Walking down a work package")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
# outside the PA fence on the SE (Unit 3) side: tank farm and training building
npc(R.MAINTENANCE, [(-50, 160, Z0, 8, "Replacing a light fixture"), (20, 160, Z0, 8, "Checking fuel-oil tank farm valves")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
# diesel generator buildings (cleanly along West PA edge at (-57, +-112), east door at x=-50)
npc(R.MAINTENANCE, [(-48.5, -118, Z0, 12, "Running the emergency diesel monthly test"), (-48.5, -106, Z0, 8, "Checking diesel fuel oil day tank")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
# Control Building L0 Lobby & Protected Area central spine staff
npc(R.SECURITY_OFFICER, [(-57, -1, Z0, 22, "Staffing the Control Building lobby security desk", 180.0), (-54, -1, Z0, 14, "Checking Control Building access logs", 0.0)], pingpong=True, speed=115.0, folder="NPC/Security")
npc(R.ENGINEER, [(-43, -22, Z0, 8, "Walking along the Control Building north plaza"), (-10, -124, Z0, 8, "Reviewing Protected Area work permits")], pingpong=True, speed=140.0, folder="NPC/Engineers")
# switchyard bench (230 kV)
npc(R.MAINTENANCE, [(-138, -60, ZB, 8, "Inspecting 230 kV breaker SF6 gauges"), (-138, 60, ZB, 10, "Walking down the switchyard")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
npc(R.FIREFIGHTER, [(36, -176, Z0, 10, "Fire watch: extinguisher walkdown"), (60, -176, Z0, 12, "Hydrant flow check")], pingpong=True, speed=150.0, folder="NPC/Fire")
npc(R.FIREFIGHTER, [(78, -178, Z0, 10, "Inspecting the fire pumps"), (50, -178, Z0, 10, "Running the truck checks")], pingpong=True, speed=150.0, folder="NPC/Fire")

# ---------------------------------------------------------------- engineers, chemistry
npc(R.ENGINEER, [(-62, -40, Z0, 6, "Walking to the control building"), (-62, 45, Z0, 10, "Walking down a system in the field")], pingpong=True, speed=140.0, folder="NPC/Engineers")
npc(R.ENGINEER, [(-20, 170, Z0, 6, "Heading to the training building"), (-50, 160, Z0, 8, "Reviewing drawings on a tablet")], pingpong=True, speed=140.0, folder="NPC/Engineers")
npc(R.ENGINEER, [(-60, -60, Z0, 6, "Heading to the control building"), (-48, -20, Z0, 10, "Discussing a work order")], pingpong=True, speed=140.0, folder="NPC/Engineers")
npc(R.CHEMIST, [(31, 28, Z0, 20, "Sampling the demineralized water tank", 180.0), (31, 38, Z0, 12, "Logging chemistry results")], pingpong=True, speed=120.0, folder="NPC/Chemistry")
npc(R.CHEMIST, [(31, -28, Z0, 20, "Sampling the condensate storage tank", 180.0), (31, -38, Z0, 12, "Logging chemistry results")], pingpong=True, speed=120.0, folder="NPC/Chemistry")

# ---------------------------------------------------------------- commuters + visitors
# P1 -> crosswalk -> SAF (-10,-148) -> Protected Area covered walkway (-3.5) toward Control Building!
for k in range(7):
    ff = rng.random() < 0.4
    lane_x = [-14.5, -11.5, -8.5, -5.5][k % 4]
    entry_x = -10.5 + (k % 3) * 0.5
    r = [
        (-52.0 + k * 2.5, -186.0, Z0, 4, "Arriving for shift"),
        (entry_x, -165.0 + (k % 2) * 1.2, Z0, 2, "Entering the Security Access Facility"),
        (lane_x, -152.0, Z0, 5, "Placing gear on the X-ray conveyor"),
        (lane_x, -143.5, Z0, 4, "Passing through the SAF metal detector"),
        (-3.5, -130.0 + (k % 3) * 2.5, Z0, 3, "Walking the Protected Area covered walkway"),
        (-3.5, -94.0, Z0, 3, "Heading toward Control Building"),
        (-49.5, -86.0, Z0, 4, "Approaching Control Building Plaza"),
    ]
    npc(R.FIELD_OPERATOR if k % 3 == 0 else R.MAINTENANCE, r, pingpong=True, start=k % len(r), speed=rng.uniform(125, 160), female=ff, folder="NPC/Commuters")
# visitors on the beach side of the north parking and along the sea wall
for k in range(3):
    npc(R.VISITOR, [(12, -190, Z0, 8, "Waiting for a plant tour"), (60, -194, Z0, 10, "Taking photos of the plant"), (24, -176, Z0, 6, "Heading to the parking lot")], speed=115.0, start=k, folder="NPC/Visitors")

log("NPCs spawned", NPC_COUNT[0])
