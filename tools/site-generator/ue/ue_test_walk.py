"""In-game: walk the player into every kind of solid object and fail only if a step crosses something solid.

A step fails when a capsule sweep of that step hits, and the player ends up on the far side of the hit.
Sliding along a wall stays on the near side and is fine.
Run: $env:PWR_TEST='walk'; powershell -File run_ue_ingame.ps1 ue_test_walk.py
Result: tmp/ue_test_walk.txt. Saves nothing.
"""
import unreal, os, math, time, random, traceback

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG = open(ROOT + "/tmp/ue_test_walk.txt", "w")
SL = unreal.SystemLibrary
NONE = unreal.DrawDebugTrace.NONE
PAWN = unreal.Name("Pawn")
V = unreal.Vector
WALLS = ("Security", "PlantCommon", "PlantUnit1", "PlantUnit2", "SiteBuildings", "SiteRoads", "GBld_", "GTank_", "GFence_", "GPower_")
random.seed(7)


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


def ground(w, x, y, z, ignore):
    h = SL.line_trace_single_by_profile(w, V(x, y, z + 250), V(x, y, z - 400), PAWN, False, ignore, NONE, True)
    if not h:
        return None
    t = h.to_tuple()
    return t[5].z if t[7].z > 0.9 else None


def approach(w, comp, p, dirs, ignore, run=900.0):
    for yaw in dirs:
        d = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0)
        z = ground(w, p.x - d.x * run, p.y - d.y * run, p.z, ignore)
        if z is None:
            continue
        s = V(p.x - d.x * run, p.y - d.y * run, z)
        h = SL.capsule_trace_single_by_profile(w, s + V(0, 0, 100), V(p.x + d.x * 40, p.y + d.y * 40, z + 100),
                                               38.0, 92.0, PAWN, False, ignore, NONE, True)
        if h and h.to_tuple()[10] == comp and not h.to_tuple()[1]:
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
                    continue
                n, got = c.get_instance_count(), 0
                for i in random.sample(range(n), min(n, 40)):
                    p = c.get_instance_transform(i, True).translation
                    y0 = random.uniform(0, 90)
                    r = approach(w, c, p, [y0 + 90 * j for j in range(4)], ignore)
                    if r:
                        out.append((k, r[0], r[1]))
                        got += 1
                        if got == 2:
                            break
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
                got = 0
                want = 8 if k in ("Security", "PlantCommon", "PlantUnit1", "PlantUnit2", "SiteBuildings") else 2
                for cen, yaw, zmin in tri[:400]:
                    if got >= want:
                        break
                    p = tf.transform_location(V(cen.x, cen.y, zmin + 20))
                    r = approach(w, c, p, [yaw, yaw + 180], ignore)
                    if r:
                        out.append((k, r[0], r[1]))
                        got += 1
    return out


ST = dict(phase="load", t0=time.time(), busy=False)


def game():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def start_run():
    S = ST
    k, s, yaw = S["cases"][S["ci"]]
    d = V(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0)
    S["player"].set_actor_location(s + V(0, 0, 110), False, True)
    S.update(d=d, prev=None, t=0.0, still=0.0, crossed=None, far=0.0, origin=s)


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
            SL.quit_editor()
        return
    w = game()
    me = unreal.GameplayStatics.get_player_pawn(w, 0) if w else None
    if not me:
        if now - S["t0"] > 240:
            log("PIE never started")
            S["phase"] = "quit"
        return
    unreal.GameplayStatics.set_game_paused(w, False)
    if S["phase"] == "pie":
        S.update(phase="settle", mark=now)
        log("PIE up")
        return
    if S["phase"] == "settle":
        if now - S["mark"] > 12:
            pc = unreal.GameplayStatics.get_player_controller(w, 0)
            SL.execute_console_command(w, "PWRCloseMenu", pc)
            S["player"] = me
            S["ignore"] = [me] + list(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PWRVehicle)) + \
                list(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.PWRNPC))
            S["cases"] = cases(w, S["ignore"])
            log("cases", len(S["cases"]))
            S.update(ci=0, bad=0, runs=0, moved=0, phase="run")
            start_run()
        return
    # run
    me.add_movement_input(S["d"], 1.0, True)
    loc = me.get_actor_location()
    S["t"] += dt
    if S["prev"] is not None:
        step = loc - S["prev"]
        dist = step.length()
        S["still"] = S["still"] + dt if dist < 1.5 else 0.0
        S["far"] = max(S["far"], (loc - S["origin"]).dot(S["d"]))
        if 2.0 < dist < 120.0:
            h = SL.capsule_trace_single_by_profile(w, S["prev"], loc, 30.0, 80.0, PAWN, False, S["ignore"], NONE, True)
            if h:
                t = h.to_tuple()
                if not t[1]:
                    # ended on the far side of the surface the sweep hit
                    if (loc - t[5]).dot(t[7]) < -8.0:
                        S["crossed"] = "%s at %d,%d" % (t[9].get_actor_label() if t[9] else "?", t[5].x, t[5].y)
    S["prev"] = loc
    if S["crossed"] or S["still"] > 0.45 or S["t"] > 4.5:
        k = S["cases"][S["ci"]][0]
        S["runs"] += 1
        S["moved"] += S["far"] > 80.0
        if S["crossed"]:
            S["bad"] += 1
            log("BAD", k, S["crossed"], "end %d,%d" % (loc.x, loc.y))
        elif S["far"] < 80.0:
            log("NOMOVE", k)
        if S["runs"] % 40 == 0:
            log("..", S["runs"], "bad", S["bad"])
        S["ci"] += 1
        if S["ci"] < len(S["cases"]):
            start_run()
        else:
            log("RESULT walk runs", S["runs"], "moved", S["moved"], "bad", S["bad"])
            log("DONE", round(now - S["t0"]))
            S["phase"] = "quit"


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


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/PWRSite/PWRSite")
HANDLE = unreal.register_slate_post_tick_callback(tick)
