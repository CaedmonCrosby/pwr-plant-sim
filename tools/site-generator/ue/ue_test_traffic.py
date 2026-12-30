"""In-game test: is every highway car near the player solid?

Stands the player beside the highway, then drives along it, and counts lightweight (no collision) cars within reach.
Run: powershell -File run_ue_ingame.ps1 ue_test_traffic.py   (result: tmp/ue_test_traffic.txt). Saves nothing.
"""
import unreal, os, math, time, traceback

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG = open(ROOT + "/tmp/ue_test_traffic.txt", "w")
V = unreal.Vector
GS = unreal.GameplayStatics
ST = dict(phase="load", t0=time.time(), busy=False)


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


def begin(name, secs):
    ST.update(phase=name, t=0.0, secs=secs, frames=0, ghost12=0, ghost22=0, solid22=0, maxlive=0, seen=set())


def sample(w, dt):
    S = ST
    S["t"] += dt
    S["frames"] += 1
    me = GS.get_player_pawn(w, 0)
    p = me.get_actor_location()
    g12 = g22 = 0
    for c in S["traffic"].get_components_by_class(unreal.InstancedStaticMeshComponent):
        for i in range(c.get_instance_count()):
            t = c.get_instance_transform(i, True)
            if t.scale3d.x > 0.5:
                d = (t.translation - p).length()
                g12 += d < 1200.0
                g22 += d < 2200.0
    S["ghost12"] += g12 > 0
    S["ghost22"] += g22 > 0
    live = [v for v in GS.get_all_actors_of_class(w, unreal.PWRVehicle) if v != me and v.get_editor_property("traffic_promoted")]
    S["maxlive"] = max(S["maxlive"], len(live))
    near = [v for v in live if (v.get_actor_location() - p).length() < 2200.0]
    S["solid22"] += len(near) > 0
    S["seen"].update(v.get_name() for v in near)
    if S["t"] >= S["secs"]:
        log("RESULT", S["phase"], "frames", S["frames"], "| frames with a ghost car within 12 m:", S["ghost12"], "within 22 m:", S["ghost22"],
            "| frames with a solid car within 22 m:", S["solid22"], "different solid cars met:", len(S["seen"]), "| most solid at once:", S["maxlive"])
        return True
    return False


def _tick(dt):
    S, now = ST, time.time()
    if S["phase"] == "load":
        S["phase"] = "pie"
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        return
    if S["phase"] in ("quit", "gone"):
        if S["phase"] == "quit":
            S["phase"] = "gone"
            LOG.close()
            unreal.SystemLibrary.quit_editor()
        return
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    me = GS.get_player_pawn(w, 0) if w else None
    if not me:
        if now - S["t0"] > 240:
            S["phase"] = "quit"
        return
    pc = GS.get_player_controller(w, 0)
    GS.set_game_paused(w, False)
    if S["phase"] == "pie":
        S.update(phase="settle", mark=now)
    elif S["phase"] == "settle" and now - S["mark"] > 12:
        unreal.SystemLibrary.execute_console_command(w, "PWRCloseMenu", pc)
        unreal.SystemLibrary.execute_console_command(w, "t.MaxFPS 0", pc)
        S["traffic"] = GS.get_all_actors_of_class(w, unreal.PWRTraffic)[0]
        paths = [list(p.get_editor_property("points")) for p in S["traffic"].get_editor_property("paths")]
        log("lanes", len(paths), "points", [len(p) for p in paths][:12])
        lane = paths[0]
        i = len(lane) // 2
        a, b = lane[i], lane[i + 1]
        d = (b - a).normal()
        S.update(at=a, d=d, lane=lane, li=i)
        # beside the lane, on whichever side has no other lane within 3 m
        for side in (520.0, -520.0, 900.0, -900.0, 1300.0, -1300.0):
            q = V(a.x - d.y * side, a.y + d.x * side, a.z)
            if min((q - x).length() for p in paths for x in p) > 300.0:
                break
        me.set_actor_location(q + V(0, 0, 120), False, True)
        log("player at", q, "lane point", a)
        begin("stand", 40.0)
    elif S["phase"] == "stand":
        if sample(w, dt):
            me.set_actor_location_and_rotation(S["at"] + V(0, 0, 150), unreal.Rotator(0, 0, math.degrees(math.atan2(S["d"].y, S["d"].x))), False, True)
            unreal.SystemLibrary.execute_console_command(w, "PWRCabinTest sedan", pc)
            S.update(phase="car", mark=now)
    elif S["phase"] == "car" and now - S["mark"] > 1.5:
        if not isinstance(me, unreal.PWRVehicle):
            log("no car")
            S["phase"] = "quit"
        else:
            begin("drive", 40.0)
    elif S["phase"] == "drive":
        if not isinstance(me, unreal.PWRVehicle):  # wrecked and thrown out
            S["secs"] = 0
            sample(w, dt)
            S["phase"] = "quit"
            return
        lane, loc = S["lane"], me.get_actor_location()
        while S["li"] + 2 < len(lane) and (lane[S["li"] + 1] - loc).dot(S["d"]) < 800.0:
            S["li"] += 1
            S["d"] = (lane[S["li"] + 1] - lane[S["li"]]).normal()
        aim = lane[S["li"] + 1] - loc
        me.set_actor_rotation(unreal.Rotator(me.get_actor_rotation().roll, me.get_actor_rotation().pitch, math.degrees(math.atan2(aim.y, aim.x))), True)
        me.launch_crash_test(3600.0)
        if S["t"] % 8 < dt:
            me.repair_car()
        if S["li"] + 2 >= len(lane):
            S["secs"] = 0
        if sample(w, dt):
            log("DONE")
            S["phase"] = "quit"


def tick(dt):
    if ST["busy"]:
        return
    ST["busy"] = True
    try:
        _tick(min(dt, 0.05))
    except Exception:
        log("EXC", traceback.format_exc())
        ST["phase"] = "quit"
    ST["busy"] = False


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/PWRSite/PWRSite")
HANDLE = unreal.register_slate_post_tick_callback(tick)
