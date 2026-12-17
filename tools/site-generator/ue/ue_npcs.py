"""Spawn plant workers (APWRNPC) with jobs/routes. Executed from ue_build_level.py (needs V, spawn, log, unreal in scope)."""
import random

Z0 = 10.0                  # plant grade (Blender m)
CR_Z = Z0 + 11.0 + 0.1     # main control room floor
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
ring = [(-92, -146), (-92, 146), (-76, 162), (226, 162), (242, 146), (242, -146), (226, -162), (-76, -162)]
for k in range(4):
    r = [(x, y, Z0, 2.5, "Perimeter patrol") for (x, y) in ring]
    npc(R.SECURITY_OFFICER, r, start=k * 2, speed=170.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-251, -42, Z0, 30, "Checking badges at the main gate", 0.0), (-251, -38, Z0, 20, "Inspecting a vehicle", 180.0)], pingpong=True, speed=120.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-259, -44, Z0, 25, "Manning the sally port", 0.0), (-259, -36, Z0, 15, "Radio check", 0.0)], pingpong=True, speed=120.0, folder="NPC/Security")

# ---------------------------------------------------------------- main control room (Level 2 of the control building)
board = [(-41.5, y, CR_Z, 14, "Monitoring the main control boards", 180.0) for y in (-7.0, -3.0, 1.0, 5.0, 9.0)]
for k in range(4):
    npc(R.CONTROL_ROOM_OPERATOR, board, start=k, speed=110.0, folder="NPC/ControlRoom", z_off=0.95)
npc(R.SHIFT_SUPERVISOR, [(-38.0, -12.0, CR_Z, 20, "Reviewing the shift log", 90.0), (-38.0, 12.0, CR_Z, 12, "Briefing the operators", 270.0), (-36.0, 0.0, CR_Z, 15, "Walking the control boards", 180.0)], speed=110.0, folder="NPC/ControlRoom", z_off=0.95)

# ---------------------------------------------------------------- aux building operators (corridor rounds)
for cy in (80.0, -80.0):
    r = [(22.0, cy, Z0, 8, "Logging pump readings", 0.0), (47.0, cy, Z0, 8, "Checking tank levels", 0.0)]
    npc(R.FIELD_OPERATOR, r, pingpong=True, speed=140.0, folder="NPC/Operators", z_off=0.95)
    npc(R.FIELD_OPERATOR, r, pingpong=True, start=1, speed=140.0, folder="NPC/Operators", z_off=0.95)

# ---------------------------------------------------------------- radiation protection near containments + inside the annulus
for cy in (80.0, -80.0):
    npc(R.HEALTH_PHYSICIST, [(-56, cy + 12, Z0, 12, "Surveying the airlock area", 0.0), (-56, cy - 12, Z0, 12, "Taking a smear survey", 0.0)], pingpong=True, speed=130.0, folder="NPC/HP")
npc(R.HEALTH_PHYSICIST, [(-20 + 18.3 * __import__('math').cos(__import__('math').radians(a)), 80 + 18.3 * __import__('math').sin(__import__('math').radians(a)), Z0, 10, "Surveying inside containment") for a in (95, 125)], pingpong=True, speed=120.0, folder="NPC/HP", z_off=0.95)

# ---------------------------------------------------------------- maintenance + fire brigade
npc(R.MAINTENANCE, [(-80, -173, Z0, 6, "Staging tools from the shop"), (40, -174, Z0, 12, "Pre-job brief at the maintenance shop")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
npc(R.MAINTENANCE, [(40, -174, Z0, 8, "Hanging a clearance tag"), (172, -170, Z0, 10, "Walking down a work package")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
npc(R.MAINTENANCE, [(-100, 166, Z0, 8, "Replacing a light fixture"), (60, 168, Z0, 8, "Checking switchyard fencing")], pingpong=True, speed=150.0, folder="NPC/Maintenance")
npc(R.FIREFIGHTER, [(100, -176, Z0, 10, "Fire watch: extinguisher walkdown"), (140, -171, Z0, 12, "Hydrant flow check")], pingpong=True, speed=150.0, folder="NPC/Fire")
npc(R.FIREFIGHTER, [(120, -171, Z0, 10, "Inspecting the fire pumps"), (100, -176, Z0, 10, "Running the truck checks")], pingpong=True, speed=150.0, folder="NPC/Fire")

# ---------------------------------------------------------------- engineers, chemistry
npc(R.ENGINEER, [(-130, -30, Z0, 6, "Walking to the control building"), (-130, 55, Z0, 10, "Walking down a system in the field")], pingpong=True, speed=140.0, folder="NPC/Engineers")
npc(R.ENGINEER, [(-200, 120, Z0, 6, "Heading to the training building"), (-125, 117, Z0, 8, "Reviewing drawings on a tablet")], pingpong=True, speed=140.0, folder="NPC/Engineers")
npc(R.ENGINEER, [(-110, -40, Z0, 6, "Heading to the control building"), (-70, -22, Z0, 10, "Discussing a work order")], pingpong=True, speed=140.0, folder="NPC/Engineers")
npc(R.CHEMIST, [(-42, 44, Z0, 20, "Sampling the demineralized water tank"), (-42, 34, Z0, 12, "Logging chemistry results")], pingpong=True, speed=120.0, folder="NPC/Chemistry")
npc(R.CHEMIST, [(-42, -44, Z0, 20, "Sampling the condensate storage tank"), (-42, -34, Z0, 12, "Logging chemistry results")], pingpong=True, speed=120.0, folder="NPC/Chemistry")

# ---------------------------------------------------------------- commuters + visitors
for k in range(7):
    ff = rng.random() < 0.4
    side = -47.0 if k % 2 else -33.0
    r = [(-245, side, Z0, 4, "Arriving for shift"), (-135, side, Z0, 6, "Walking in to the plant")]
    npc(R.FIELD_OPERATOR if k % 3 == 0 else R.MAINTENANCE, r, pingpong=True, start=k % 2, speed=rng.uniform(125, 165), female=ff, folder="NPC/Commuters")
for k in range(3):
    npc(R.VISITOR, [(-225, -104, Z0, 8, "Touring the visitor centre"), (-195, -60, Z0, 10, "Taking photos of the plant"), (-215, -50, Z0, 6, "Heading to the parking lot")], speed=115.0, start=k, folder="NPC/Visitors")

log("NPCs spawned", NPC_COUNT[0])
