import unreal, json, time, math, os

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(PROJ + "/tmp", exist_ok=True); os.makedirs(PROJ + "/out", exist_ok=True); os.makedirs(PROJ + "/shots", exist_ok=True)
LOG = open(PROJ + r"\tmp\ue_shots.txt", "w")
def log(*a):
    LOG.write(" ".join(str(x) for x in a) + "\n"); LOG.flush()

WAIT = float(os.environ.get("PWR_WAIT", "240"))
# (name, eye blender xyz, target blender xyz)
VIEWS = json.load(open(PROJ + r"\tmp\views.json"))

unreal.EditorLevelLibrary.load_level("/Game/PWRSite/PWRSite")

def V(p):
    return unreal.Vector(100.0 * p[0], -100.0 * p[1], 100.0 * p[2])

def look(eye, tgt):
    e, t = V(eye), V(tgt)
    d = t - e
    yaw = math.degrees(math.atan2(d.y, d.x))
    pitch = math.degrees(math.atan2(d.z, math.hypot(d.x, d.y)))
    return unreal.Rotator(0, pitch, yaw)

cams = []
for name, eye, tgt in VIEWS:
    c = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.CameraActor, V(eye), look(eye, tgt))
    c.set_actor_label("CAM_" + name)
    cams.append((name, c))

state = {"t0": time.time(), "i": 0, "phase": 0, "mark": time.time(), "busy": False}
world = unreal.EditorLevelLibrary.get_editor_world()

def tick(dt):
    if state["busy"]:
        return
    state["busy"] = True
    try:
        _tick()
    except Exception:
        import traceback; log("TICKERR", traceback.format_exc())
    state["busy"] = False

def _tick():
    now = time.time()
    if now - state["t0"] < WAIT:
        return
    i = state["i"]
    if i >= len(VIEWS):
        if state["phase"] != 99:
            state["phase"] = 99
            log("ALL DONE")
            unreal.SystemLibrary.execute_console_command(world, "QUIT_EDITOR")
        return
    name, eye, tgt = VIEWS[i]
    if state["phase"] == 0:
        unreal.EditorLevelLibrary.set_level_viewport_camera_info(V(eye), look(eye, tgt))
        state["phase"] = 1; state["mark"] = now
    elif state["phase"] == 1 and now - state["mark"] > 12:
        unreal.SystemLibrary.execute_console_command(world, "HighResShot 1920x1080 filename=%s/shots/%s.png" % (PROJ.replace(chr(92), "/"), name))
        log("shot", name, now - state["t0"])
        state["phase"] = 2; state["mark"] = now
    elif state["phase"] == 2 and now - state["mark"] > 8:
        state["i"] += 1; state["phase"] = 0

h = unreal.register_slate_post_tick_callback(tick)
log("registered", len(VIEWS), "wait", WAIT)
