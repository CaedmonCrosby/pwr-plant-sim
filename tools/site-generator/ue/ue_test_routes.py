"""In-game test: do workers, carts and patrol cars still get around, and can parked vehicles be driven out of their spots?

Run: powershell -File run_ue_ingame.ps1 ue_test_routes.py   (result: tmp/ue_test_routes.txt). Saves nothing.
Compare two versions by running it on each; movement depends on schedules, so look for a mover that stops only in one.
"""
import unreal, os, time, traceback

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG = open(ROOT + "/tmp/ue_test_routes.txt", "w")
GS = unreal.GameplayStatics
V = unreal.Vector
SECS = 240.0
ST = dict(phase="load", t0=time.time(), busy=False)


def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n")
    LOG.flush()


def next_car(w):
    S = ST
    S["ci"] += 1
    if S["ci"] >= len(S["cars"]):
        log("DONE")
        S["phase"] = "quit"
        return
    car = S["cars"][S["ci"]]
    pl = S["player"]
    pl.set_actor_location(car.get_actor_location() + car.get_actor_right_vector() * -170.0 + V(0, 0, 110), False, True)
    S.update(phase="enter", t=0.0, start=car.get_actor_location())
    car.enter(pl)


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
    GS.set_game_paused(w, False)
    if S["phase"] == "pie":
        S.update(phase="settle", mark=now)
    elif S["phase"] == "settle" and now - S["mark"] > 12:
        pc = GS.get_player_controller(w, 0)
        unreal.SystemLibrary.execute_console_command(w, "PWRCloseMenu", pc)
        unreal.SystemLibrary.execute_console_command(w, "t.MaxFPS 0", pc)
        S["player"] = me
        S["m"] = {}
        for a in GS.get_all_actors_of_class(w, unreal.PWRNPC):
            if len(a.get_editor_property("stops")) > 1:
                S["m"][a] = dict(name=a.get_actor_label(), last=a.get_actor_location(), dist=0.0, still=0.0, worst=0.0)
        for a in GS.get_all_actors_of_class(w, unreal.PWRVehicle):
            if len(a.get_editor_property("ai_path")) > 1:
                S["m"][a] = dict(name=a.get_actor_label(), last=a.get_actor_location(), dist=0.0, still=0.0, worst=0.0)
        S.update(phase="watch", t=0.0, n=0.0)
    elif S["phase"] == "watch":
        S["t"] += dt
        S["n"] += dt
        if S["n"] >= 1.0:
            for a, r in S["m"].items():
                p = a.get_actor_location()
                d = (p - r["last"]).length()
                r["dist"] += d
                r["still"] = 0.0 if d > 15.0 else r["still"] + S["n"]
                if r["still"] > r["worst"]:
                    r["worst"], r["at"] = r["still"], p
                r["last"] = p
            S["n"] = 0.0
        if S["t"] >= SECS:
            for r in sorted(S["m"].values(), key=lambda r: r["name"]):
                p = r.get("at") or r["last"]
                log("MOVE", r["name"], "metres", round(r["dist"] / 100), "longest stop s", round(r["worst"]), "at %d,%d,%d" % (p.x, p.y, p.z))
            S["cars"] = [v for v in GS.get_all_actors_of_class(w, unreal.PWRVehicle)
                         if v.get_actor_label() in ("Car_015_hatch", "Car_028_sedan") or v.get_actor_label().startswith("UtilityCart_0")]
            S["ci"] = -1
            next_car(w)
    elif S["phase"] == "enter":
        S["t"] += dt
        if S["t"] > 6.0:
            S.update(phase="push", t=0.0, best={-1: 0.0, 1: 0.0})
    elif S["phase"] == "push":
        car = S["cars"][S["ci"]]
        S["t"] += dt
        way = -1 if S["t"] < 3.0 else 1
        car.launch_crash_test(300.0 * way)
        go = (car.get_actor_location() - S["start"]).dot(car.get_actor_forward_vector()) * way
        S["best"][way] = max(S["best"][way], go)
        if S["t"] > 8.0:
            log("PARKED", car.get_actor_label(), "back m", round(S["best"][-1] / 100, 1), "forward m", round(S["best"][1] / 100, 1), "in car", me == car)
            car.launch_crash_test(0.0)
            car.exit()
            S.update(phase="leave", t=0.0)
    elif S["phase"] == "leave":
        S["t"] += dt
        if S["t"] > 5.0:
            next_car(w)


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
