"""Spawn plant workers (APWRNPC) with authentic jobs, staffed stations & clean doorway routes!
Executed from ue_build_level.py (needs V, spawn, log, unreal, man in scope).

Every single staffed plant structure has a real assigned worker:
  - ALL 6 Elevated Security Guard Towers (stationed inside the Z+8.1 m cab overlooking the PA fence!)
  - Vehicle Sally Port & Gate House
  - Security Access Facility (glass booth officer + screening lane officers + north badge officer)
  - Control Building Level 0 Lobby Security Desk + Level 2 Main Control Room (4 ROs + 1 SRO)
  - ALL 3 Enclosed RCA Access Control Vestibules (Health Physics Technicians at Unit 2, Unit 3 & Radwaste desks!)
  - Unit 2 & Unit 3 Auxiliary Buildings, Containment Annulus, Turbine Halls, Fuel Handling Buildings,
    Emergency Diesel Generators, Switchyard Control, Site Fire Station, Warehouse, Chemistry Tanks & Commuters!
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


def npc(role, route, pingpong=False, start=0, speed=145.0, female=None, folder="NPC", z_off=1.0):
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

# ================================================================ 1) SECURITY: ALL 6 GUARD TOWERS + SAF + SALLY PORT + PATROL
# ALL 6 Elevated Security Guard Towers (exact coordinates from build_all.py; tower cab floor at Z0 + 8.15 m!)
GUARD_TOWERS = [
    (-62.0, -154.0, "NW Security Tower — watching Main Access Road & Sally Port",  90.0),
    (-62.0,  154.0, "SW Security Tower — watching South Perimeter & Training Bldg", -90.0),
    (106.0, -154.0, "NE Coastal Security Tower — watching Seawall & North Approach", 90.0),
    (106.0,  154.0, "SE Coastal Security Tower — watching South Seawall & Tank Farm", -90.0),
    ( 30.0, -154.0, "North-Central Security Tower — overlooking SAF & Fire Station", 90.0),
    ( 30.0,  154.0, "South-Central Security Tower — overlooking Tank Farm & Fence", -90.0),
]
for (tx, ty, act_t, yaw_t) in GUARD_TOWERS:
    # Subtle watch movement inside the 3.8 m tower cab (x-0.6..x+0.1 behind the console at x+0.9)
    npc(R.SECURITY_OFFICER, [
        (tx - 0.35, ty - 0.45, Z0 + 8.20, 28, act_t, yaw_t),
        (tx - 0.35, ty + 0.45, Z0 + 8.20, 24, "Scanning perimeter CCTV & isolation zone", yaw_t + 35.0),
    ], pingpong=True, speed=95.0, folder="NPC/Security/Towers", z_off=0.95)

# Perimeter PA road patrol (sticks strictly to clear paved roads — NEVER walks through walls!)
ring = [(-56.0, -138.0), (-56.0, -32.0), (-56.0, 32.0), (-56.0, 134.0), (40.0, 134.0), (101.5, 134.0), (101.5, 0.0), (101.5, -138.0), (40.0, -138.0)]
for k in range(3):
    r = [(x, y, Z0, 3.0, "Protected Area perimeter security patrol") for (x, y) in ring]
    npc(R.SECURITY_OFFICER, r, start=(k * 3) % len(ring), speed=155.0, folder="NPC/Security")

# Vehicle Sally Port & Gate House Officers
npc(R.SECURITY_OFFICER, [(-40.0, -154.0, Z0, 30, "Inspecting vehicles at the Sally Port", 90.0), (-34.5, -154.0, Z0, 20, "Verifying delivery manifests", 180.0)], pingpong=True, speed=115.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-26.0, -153.0, Z0, 32, "Manning the Vehicle Sally Port Gate House", 180.0), (-26.0, -154.2, Z0, 18, "Logging vehicle entry clearance", 90.0)], pingpong=True, speed=105.0, folder="NPC/Security")

# Security Access Facility (SAF): Glass Security Booth Officer + Screening Officers + North Entry Officer
# SAF is at (-10, -148) rotated 90 deg: local (-6, +6.4) -> world (-16.4, -154.0)
npc(R.SECURITY_OFFICER, [(-16.2, -153.8, Z0, 35, "Operating SAF ballistic-glass security booth & CCTV", 0.0), (-16.2, -151.8, Z0, 20, "Checking badge credentials from CAS booth", 0.0)], pingpong=True, speed=100.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-13.2, -145.5, Z0, 22, "Monitoring walk-through metal detectors at the SAF", 90.0), (-6.8, -145.5, Z0, 18, "Reviewing X-ray baggage scans at the SAF", 90.0)], pingpong=True, speed=115.0, folder="NPC/Security")
npc(R.SECURITY_OFFICER, [(-10.0, -158.0, Z0, 26, "Verifying plant ID badges at SAF North entrance", -90.0), (-10.0, -155.0, Z0, 14, "Directing arriving staff into screening lanes", 90.0)], pingpong=True, speed=110.0, folder="NPC/Security")

# ================================================================ 2) MAIN CONTROL ROOM (LEVEL 2) & CONTROL LOBBY DESK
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
# Control Building L0 Lobby Reception / Security Desk (desk moved to y=+4.8 so west->MCR path is 100% open!)
npc(R.SECURITY_OFFICER, [
    (-57.0, 4.8, Z0, 30, "Staffing Control Building lobby reception & MCR access log", 180.0),
    (-55.5, 4.8, Z0, 16, "Issuing MCR visitor keys at Control Lobby desk", 0.0),
], pingpong=True, speed=105.0, folder="NPC/Security", z_off=0.95)

# ================================================================ 3) ENCLOSED RCA ACCESS VESTIBULES — STAFFED BY HEALTH PHYSICISTS!
# Unit 2 Containment RCA Vestibule (-50.6, -67.35), Unit 3 RCA Vestibule (-50.6, +64.41), Radwaste RCA Vestibule (+5.1, 0.0)
npc(R.HEALTH_PHYSICIST, [
    (-51.0, -65.9, Z0, 30, "Staffing Unit 2 RCA Vestibule HP check-in & dosimetry desk", 90.0),
    (-50.2, -66.1, Z0, 18, "Monitoring Unit 2 whole-body PCM contamination portal", 90.0),
], pingpong=True, speed=100.0, folder="NPC/HP", z_off=0.95)
npc(R.HEALTH_PHYSICIST, [
    (-51.0,  65.9, Z0, 30, "Staffing Unit 3 RCA Vestibule HP check-in & dosimetry desk", 90.0),
    (-50.2,  65.7, Z0, 18, "Monitoring Unit 3 whole-body PCM contamination portal", 90.0),
], pingpong=True, speed=100.0, folder="NPC/HP", z_off=0.95)
npc(R.HEALTH_PHYSICIST, [
    (  4.7,   1.4, Z0, 30, "Staffing Radwaste RCA Vestibule HP desk & dosimeter rack", 90.0),
    (  5.6,   1.2, Z0, 18, "Logging Radwaste radiation work permits", 90.0),
], pingpong=True, speed=100.0, folder="NPC/HP", z_off=0.95)
# Inside Containment annulus HP survey technicians (both Unit 2 & Unit 3)
for cy in (DY, -DY):
    npc(R.HEALTH_PHYSICIST, [(-20 + 18.5 * math.cos(math.radians(a)), cy + 18.5 * math.sin(math.radians(a)), Z0, 14, "Performing containment annulus radiation survey") for a in (95, 130)], pingpong=True, speed=115.0, folder="NPC/HP", z_off=0.95)

# ================================================================ 4) AUX, TURBINE, FUEL HANDLING & DIESEL OPERATORS
# Aux Building corridor rounds (Unit 2 & Unit 3)
for cy in (DY, -DY):
    r = [(22.0, cy, Z0, 12, "Logging safety-injection pump pressures", 0.0), (44.0, cy, Z0, 12, "Checking CVCS charging tank levels", 0.0)]
    npc(R.FIELD_OPERATOR, r, pingpong=True, speed=135.0, folder="NPC/Operators", z_off=0.95)
# Turbine Hall operating-deck rounds (Unit 2 & Unit 3 — Operating Deck at Z0 + 13.0 m, along West yellow walkway x=56.5 clear of MSRs!)
for cy, sg in ((DY, 1), (-DY, -1)):
    npc(R.FIELD_OPERATOR, [
        (56.5, cy - sg * 26.0, Z0 + 13.0, 14, "Inspecting HP/LP turbine-generator bearings", 0.0),
        (56.5, cy + sg * 26.0, Z0 + 13.0, 14, "Checking main condenser vacuum & seal oil", 0.0),
    ], pingpong=True, speed=135.0, folder="NPC/Operators", z_off=0.95)
# Fuel Handling Buildings (Unit 2 & Unit 3 — operating deck at Z0 + 14.0 m overlooking Spent Fuel Pool!)
for cy in (DY + 44.0, -(DY + 44.0)):
    npc(R.FIELD_OPERATOR, [
        (16.0, cy - 6.0, Z0 + 14.0, 18, "Monitoring Spent Fuel Pool cooling & water clarity", 0.0),
        (16.0, cy + 6.0, Z0 + 14.0, 16, "Inspecting Fuel Handling Bridge Machine", 0.0),
    ], pingpong=True, speed=115.0, folder="NPC/Operators", z_off=0.95)
# Emergency Diesel Generator Buildings (Unit 2 & Unit 3)
for cy_d in (-112.0, 112.0):
    npc(R.MAINTENANCE, [
        (-48.5, cy_d - 5.0, Z0, 16, "Running Emergency Diesel Generator surveillance check", 180.0),
        (-48.5, cy_d + 5.0, Z0, 14, "Checking EDG lube-oil & starting-air pressure", 180.0),
    ], pingpong=True, speed=125.0, folder="NPC/Maintenance")

# ================================================================ 5) SITE FIRE STATION, WAREHOUSE, SWITCHYARD, CHEMISTRY & ENGINEERS
# Site Fire Station (43, -182) — staffed fire crew beside pumper trucks!
npc(R.FIREFIGHTER, [(37.0, -176.5, Z0, 16, "Checking Fire Engine #1 pump panel & hoses", 90.0), (49.0, -176.5, Z0, 16, "Inspecting Fire Station turnout gear & hydrants", 90.0)], pingpong=True, speed=135.0, folder="NPC/Fire")
npc(R.FIREFIGHTER, [(43.0, -180.0, Z0, 22, "Staffing Site Fire Station apparatus bay", -90.0), (43.0, -175.0, Z0, 14, "Running morning fire-apparatus check", 90.0)], pingpong=True, speed=125.0, folder="NPC/Fire")
# Site Warehouse (82, -186) — staffed logistics/parts technician!
npc(R.MAINTENANCE, [(78.0, -182.0, Z0, 18, "Managing spare-parts inventory in Site Warehouse", 0.0), (86.0, -176.0, Z0, 14, "Staging nuclear-grade maintenance valves", 180.0)], pingpong=True, speed=130.0, folder="NPC/Maintenance")
# 230 kV Switchyard bench & Switchyard Control House
npc(R.MAINTENANCE, [(-138.0, -55.0, ZB, 14, "Inspecting 230 kV SF6 breaker gas gauges"), (-138.0, 55.0, ZB, 14, "Checking switchyard relay protection panels")], pingpong=True, speed=140.0, folder="NPC/Maintenance")
# Chemistry technicians sampling Condensate & Demin Water Tanks
npc(R.CHEMIST, [(31.0,  28.0, Z0, 22, "Sampling demineralized water storage tank", 180.0), (31.0,  36.0, Z0, 12, "Logging boron & conductivity results")], pingpong=True, speed=120.0, folder="NPC/Chemistry")
npc(R.CHEMIST, [(31.0, -28.0, Z0, 22, "Sampling condensate storage tank", 180.0), (31.0, -36.0, Z0, 12, "Logging secondary water chemistry")], pingpong=True, speed=120.0, folder="NPC/Chemistry")
# System Engineers on clean walkways (strictly following paved sidewalks/plazas — zero wall-clipping!)
npc(R.ENGINEER, [(-49.5, -86.0, Z0, 10, "Reviewing Unit 2 work package on walkway"), (-49.5, -34.0, Z0, 10, "Heading to Control Building North plaza"), (-43.0, -21.5, Z0, 12, "Checking Control Building schedule board")], pingpong=True, speed=135.0, folder="NPC/Engineers")
npc(R.ENGINEER, [(-49.5,  34.0, Z0, 10, "Walking Unit 3 covered walkway"), (-49.5,  86.0, Z0, 12, "Inspecting Unit 3 outside plant systems")], pingpong=True, speed=135.0, folder="NPC/Engineers")
npc(R.ENGINEER, [(-20.0, 170.0, Z0, 12, "Preparing operator simulator scenario at Training Center"), (-45.0, 165.0, Z0, 10, "Walking outside Training Center")], pingpong=True, speed=135.0, folder="NPC/Engineers")

# ================================================================ 6) SHIFT COMMUTERS (Clean route through open SAF doors -> covered walkway -> Control Plaza!)
for k in range(5):
    ff = rng.random() < 0.4
    lane_x = [-14.5, -11.5, -8.5, -5.5][k % 4]
    r = [
        (-52.0 + k * 3.0, -188.0, Z0, 6, "Arriving at employee parking for shift"),
        (-10.0, -168.0, Z0, 2, "Crossing main access crosswalk to SAF"),
        (-10.0, -158.0, Z0, 3, "Entering Security Access Facility"),
        (lane_x, -151.0, Z0, 5, "Placing lunchbox & gear on X-ray belt"),
        (lane_x, -143.5, Z0, 4, "Passing through SAF metal detector"),
        (-10.0, -135.0, Z0, 2, "Exiting SAF into Protected Area"),
        (-3.5,  -128.0, Z0, 3, "Walking Protected Area covered walkway"),
        (-3.5,   -92.0, Z0, 3, "Heading west along Protected Area walkway"),
        (-49.5,  -88.0, Z0, 3, "Walking toward Control Building"),
        (-43.0,  -21.5, Z0, 8, "Arriving at Control Building for shift turnover"),
    ]
    npc(R.FIELD_OPERATOR if k % 2 == 0 else R.MAINTENANCE, r, pingpong=True, start=(k * 2) % len(r), speed=rng.uniform(125, 150), female=ff, folder="NPC/Commuters")

# Visitors on north parking / arrival plaza
for k in range(2):
    npc(R.VISITOR, [(12.0, -190.0, Z0, 10, "Waiting for guided plant tour"), (28.0, -192.0, Z0, 10, "Viewing containment domes from visitor lot")], pingpong=True, speed=110.0, start=k, folder="NPC/Visitors")

log("NPCs spawned", NPC_COUNT[0])
