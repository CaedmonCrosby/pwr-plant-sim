"""In-game test: walk into and crash a player-driven car into every kind of solid object, and check nothing is passed through.

Starts Play In Editor, so it needs -ExecCmds instead of run_ue.ps1:
  UnrealEditor-Cmd.exe PWRControlRoom.uproject "-ExecCmds=py <this file>" -unattended -nosplash -nullrhi
Result: tmp/ue_test_solid.txt. Saves nothing.
"""
import unreal, os, math, time, random, traceback

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG = open(ROOT + "/tmp/ue_test_solid.txt", "w")
SL = unreal.SystemLibrary
NONE = unreal.DrawDebugTrace.NONE
PAWN = unreal.Name("Pawn")
V = unreal.Vector
SPEEDS = (1500.0, 4000.0, 6800.0)
MODE = os.environ.get("PWR_TEST", "all")  # walk, drive or all
WALLS = ("Security", "PlantCommon", "PlantUnit1", "PlantUnit2", "SiteBuildings", "SiteRoads", "GBld_", "GTank_", "GFence_", "GPower_")
random.seed(7)


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


def hit(h):
    """(normal, impact point, component) or None"""
    if not h:
        return None
    t = h.to_tuple()
    return t[7], t[5], t[10], t[1]


def box(w, a, b, ext, yaw, ignore):
    return hit(SL.box_trace_single_by_profile(w, a, b, ext, unreal.Rotator(0, 0, yaw), PAWN, False, ignore, NONE, True))


def ground(w, x, y, z, ignore):
    h = hit(SL.line_trace_single_by_profile(w, V(x, y, z + 250), V(x, y, z - 400), PAWN, False, ignore, NONE, True))
    return h[1].z if h and h[0].z > 0.9 else None


def approach(w, comp, p, dirs, ignore, run=1500.0):
    """Find a clear, flat run-up that ends at this component. p is a point on the object near the ground."""
    for yaw in dirs:
        d = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0)
        zs = [ground(w, p.x - d.x * k, p.y - d.y * k, p.z, ignore) for k in (run, run * 0.66, run * 0.33)]
        if None in zs or max(zs) - min(zs) > 40.0:
            continue
        s = V(p.x - d.x * run, p.y - d.y * run, zs[0])
        up = V(0, 0, 105)
        h = box(w, s + up, V(p.x + d.x * 60, p.y + d.y * 60, zs[2]) + up, V(215, 85, 40), yaw, ignore)
        if h and h[2] == comp and not h[3] and abs(h[0].z) < 0.3:
            return s, yaw
    return None


def cases(w, ignore):
    out = []
    for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Actor):
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            m = c.static_mesh
            if not m or c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                continue
            k = m.get_name()
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                if k.startswith("car_"):
                    continue  # parked cars turn into live cars when hit
                n, got = c.get_instance_count(), 0
                for i in random.sample(range(n), min(n, 60)):
                    p = c.get_instance_transform(i, True).translation
                    y0 = random.uniform(0, 45)
                    r = approach(w, c, p, [y0 + 45 * j for j in range(8)], ignore)
                    if r:
                        out.append((k, c, r[0], r[1]))
                        got += 1
                        if got == 2:
                            break
                if not got:
                    log("NOCASE", k)
            elif k.startswith(WALLS):
                tf, tri = c.get_world_transform(), []
                for sec in range(m.get_num_sections(0)):
                    vs, ts, *_ = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(m, 0, sec)
                    for t in range(0, len(ts) - 2, 3):
                        A, B, C = vs[ts[t]], vs[ts[t + 1]], vs[ts[t + 2]]
                        nn = (B - A).cross(C - A)
                        ln = nn.length()
                        if ln > 20000.0 and abs(nn.z) / ln < 0.1:
                            tri.append(((A + B + C) / 3.0, math.degrees(math.atan2(nn.y, nn.x)), min(A.z, B.z, C.z)))
                random.shuffle(tri)
                got = {0: 0, 1: 0}
                want = 6 if k in ("Security", "PlantCommon", "SiteBuildings", "SiteRoads") else 2
                for cen, yaw, zmin in tri[:500]:
                    p = tf.transform_location(V(cen.x, cen.y, zmin + 20))
                    for side in (0, 1):
                        if got[side] < want:
                            r = approach(w, c, p, [yaw + 180 * side + random.choice((0, 30, -30))], ignore)
                            if r:
                                out.append((k + ("/A" if side == 0 else "/B"), c, r[0], r[1]))
                                got[side] += 1
                if not sum(got.values()):
                    log("NOCASE", k, "walls", len(tri))
    # glancing hits: same wall spots, about 55 degrees off the first heading
    for k, c, s, yaw in [o for o in out if "/" in o[0]]:
        d = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0)
        for turn in (55, -55):
            r = approach(w, c, s + d * 1500.0, [yaw + turn], ignore, 1000.0)
            if r:
                out.append((k + "/glance", c, r[0], r[1]))
    return out


ST = dict(phase="load", t0=time.time(), busy=False, n=0)


def game():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def cmd(w, s):
    SL.execute_console_command(w, s, unreal.GameplayStatics.get_player_controller(w, 0))


def start_run():
    S = ST
    k, comp, s, yaw = S["cases"][S["ci"]]
    d = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0)
    S.update(d=d, prev=None, t=0.0, sunk=0, crossed=False, contact=False, maxz=0.0, jumped=False)
    if S["mode"] == "drive":
        car = S["car"]
        car.repair_car()
        car.set_actor_location_and_rotation(s + V(0, 0, 4), unreal.Rotator(0, 0, yaw), False, True)
        car.launch_crash_test(SPEEDS[S["si"]])
    else:
        pl = S["player"]
        at = s + d * 900.0
        pl.set_actor_location(at + V(0, 0, 100), False, True)


def step_run(w, dt):
    """Returns True when this run is over."""
    S = ST
    k, comp, s, yaw = S["cases"][S["ci"]]
    who = S["car"] if S["mode"] == "drive" else S["player"]
    S["t"] += dt
    loc = who.get_actor_location()
    ign = S["ignore"]
    if S["mode"] == "drive":
        mid = loc + V(0, 0, 105)
        S["maxz"] = max(S["maxz"], loc.z - s.z)
        r = who.get_actor_rotation()
        h = box(w, mid, mid + V(0, 0, 1), V(165, 40, 20), r.yaw, ign)
        if h and h[2] == comp:
            S["sunk"] += 1
        if S["prev"] is not None and 1.0 < (mid - S["prev"]).length() < 500.0:
            h = hit(SL.line_trace_single_by_profile(w, S["prev"], mid, PAWN, True, ign, NONE, True))
            if h and h[2] == comp:
                S["crossed"] = True
        S["prev"] = mid
        if who.speed_cms() < SPEEDS[S["si"]] * 0.6:
            S["contact"] = True
        if S["contact"] and S["t"] > 0.4:
            who.launch_crash_test(700.0)  # keep the foot down against it
        lim = 1500.0 / SPEEDS[S["si"]] + 1.0
    else:
        who.add_movement_input(S["d"], 1.0, True)
        if S["prev"] is not None and (loc - S["prev"]).length() > 200.0:
            S["jumped"] = True  # the game moved the player somewhere else; this run says nothing
        elif S["prev"] is not None and (loc - S["prev"]).length() > 0.5:
            h = hit(SL.line_trace_single_by_profile(w, S["prev"], loc, PAWN, True, ign, NONE, True))
            if h and h[2] == comp:
                S["crossed"] = True
        S["prev"] = loc
        lim = 3.0
    return S["t"] > lim


def tick(dt):
    if ST["busy"]:
        return
    ST["busy"] = True
    try:
        _tick(dt)
    except Exception:
        log("EXC", traceback.format_exc())
        ST["phase"] = "quit"
    ST["busy"] = False


def _tick(dt):
    S, now = ST, time.time()
    if S["phase"] == "load":
        S["phase"] = "pie"
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        return
    if S["phase"] == "pie":
        w = game()
        if w and unreal.GameplayStatics.get_player_pawn(w, 0):
            S.update(phase="settle", mark=now)
            log("PIE up", round(now - S["t0"], 1))
        elif now - S["t0"] > 240:
            log("PIE never started")
            S["phase"] = "quit"
        return
    if S["phase"] == "quit":
        S["phase"] = "gone"
        LOG.close()
        SL.quit_editor()
        return
    if S["phase"] == "gone":
        return
    w = game()
    unreal.GameplayStatics.set_game_paused(w, False)
    if S["phase"] == "settle":
        if now - S["mark"] > 12:
            cmd(w, "PWRCloseMenu")
            cmd(w, "t.MaxFPS 0")
            S["player"] = unreal.GameplayStatics.get_player_pawn(w, 0)
            S["ignore"] = [S["player"]] + list(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PWRVehicle)) + \
                list(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PWRNPC))
            S["cases"] = cases(w, S["ignore"])
            log("cases", len(S["cases"]), "player", S["player"].get_class().get_name())
            S.update(mode="walk", ci=0, si=0, bad=0, runs=0, moved=0, skipped=0)
            S["phase"] = "run"
            if MODE == "drive":
                S["ci"] = len(S["cases"])
                finish(w)
            else:
                start_run()
        return
    if S["phase"] == "car":
        if now - S["mark"] > 1.5:
            v = unreal.GameplayStatics.get_player_pawn(w, 0)
            if not isinstance(v, unreal.PWRVehicle):
                log("no car", v)
                S["phase"] = "quit"
                return
            S["car"] = v
            S["ignore"].append(v)
            S.update(mode="drive", ci=0, si=0, bad=0, runs=0, moved=0, phase="run")
            start_run()
        return
    # run
    if not step_run(w, min(dt, 0.05)):
        return
    k, comp, s, yaw = S["cases"][S["ci"]]
    who = S["car"] if S["mode"] == "drive" else S["player"]
    loc = who.get_actor_location()
    prog = (loc - s).dot(S["d"]) - (900.0 if S["mode"] == "walk" else 0.0)
    S["runs"] += 1
    S["moved"] += prog > 60.0
    if S["mode"] == "walk" and S["jumped"]:
        S["skipped"] = S.get("skipped", 0) + 1
        log("SKIP walk", k, "player was moved away, end %d,%d,%d" % (loc.x, loc.y, loc.z))
    # walked well past where the object stands (the run-up ends about 6 m short of it)
    past = S["mode"] == "walk" and not S["jumped"] and prog > 760.0
    bad = (S["crossed"] or S["sunk"] > 2 or past) and not (S["mode"] == "walk" and S["jumped"])
    if bad:
        S["bad"] += 1
        log("BAD", S["mode"], k, "speed", SPEEDS[S["si"]] if S["mode"] == "drive" else "-", "crossed", S["crossed"],
            "sunk frames", S["sunk"], "rise", round(S["maxz"]), "from %d,%d,%d yaw %d end %d,%d,%d" % (s.x, s.y, s.z, yaw, loc.x, loc.y, loc.z))
    if S["runs"] % 50 == 0:
        log("..", S["mode"], S["runs"], "bad", S["bad"])
    if S["mode"] == "drive" and S["si"] + 1 < len(SPEEDS):
        S["si"] += 1
    else:
        S["si"] = 0
        S["ci"] += 1
    if S["ci"] < len(S["cases"]):
        start_run()
        return
    finish(w)


def finish(w):
    S, now = ST, time.time()
    log("RESULT", S["mode"], "runs", S["runs"], "really moved", S["moved"], "bad", S["bad"], "skipped", S.get("skipped", 0))
    if S["mode"] == "walk" and MODE != "walk":
        S["player"].set_actor_location(S["cases"][0][2] + V(0, 0, 100), False, True)
        cmd(w, "PWRCabinTest sedan")
        S.update(phase="car", mark=now)
    elif S["mode"] == "walk":
        log("DONE", round(now - S["t0"]))
        S["phase"] = "quit"
    else:
        log("DONE", round(now - S["t0"]))
        S["phase"] = "quit"


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/PWRSite/PWRSite")
HANDLE = unreal.register_slate_post_tick_callback(tick)
log("registered")
