import unreal, os, json, traceback, math

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs(PROJ + "/tmp", exist_ok=True); os.makedirs(PROJ + "/out", exist_ok=True); os.makedirs(PROJ + "/shots", exist_ok=True)
LOG = open(PROJ + r"\tmp\ue_level.txt", "w")
def log(*a):
    s = " ".join(str(x) for x in a)
    LOG.write(s + "\n"); LOG.flush()
    unreal.log("PWR " + s)

man = json.load(open(PROJ + r"\out\manifest.json"))
MESH = "/Game/PWRSite/Meshes/"
MATS = "/Game/PWRSite/Materials/"
eal = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

def V(x, y, z):  # blender metres -> UE cm
    return unreal.Vector(100.0 * x, -100.0 * y, 100.0 * z)

def spawn(cls, loc=None, rot=None, label=None, folder=None):
    a = eas.spawn_actor_from_class(cls, loc or unreal.Vector(0, 0, 0), rot or unreal.Rotator(0, 0, 0))
    if label: a.set_actor_label(label)
    if folder: a.set_folder_path(folder)
    return a

def sp(obj, k, v):
    try: obj.set_editor_property(k, v)
    except Exception as e: log("prop fail", k, str(e)[:80])

def load(name):
    p = MESH + name
    if not eal.does_asset_exist(p):
        return None
    return unreal.load_asset(p)

try:
    lel = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ok = lel.new_level("/Game/PWRSite/PWRSite")
    log("new level", ok)
    if not ok:
        raise RuntimeError("could not create /Game/PWRSite/PWRSite; aborting so no other map is modified")

    # ---------- static chunks ----------
    for f in man["files"]:
        if f["file"] == "pwr_props":
            continue
        names = f["meshes"]
        if len(names) == 1:
            names = [f["file"]]  # single-object FBX gets the file name
        for n in names:
            m = load(n)
            if m is None:
                log("MISSING MESH", n); continue
            a = spawn(unreal.StaticMeshActor, label=n, folder="Site")
            c = a.static_mesh_component
            c.set_mobility(unreal.ComponentMobility.STATIC)
            c.set_static_mesh(m)
            log("chunk", n)

    # ---------- instanced props ----------
    CULL = {"tuft": (0, 15000), "shrub_a": (0, 40000), "shrub_b": (0, 40000),
            "rock_a": (0, 120000), "rock_b": (0, 120000), "rock_c": (0, 120000)}
    NOSHADOW = {"tuft"}
    tot = 0
    for name, lst in man["instances"].items():
        m = load(name)
        if m is None:
            log("MISSING PROP", name); continue
        a = spawn(unreal.Actor, label="INST_" + name, folder="Instances")
        c = unreal.new_object(unreal.HierarchicalInstancedStaticMeshComponent, a, "Inst")
        a.set_editor_property("root_component", c)
        c.set_static_mesh(m)
        if name in CULL:
            c.set_editor_property("instance_start_cull_distance", CULL[name][0])
            c.set_editor_property("instance_end_cull_distance", CULL[name][1])
        elif name.startswith("tree") or name.startswith("palm"):
            c.set_editor_property("instance_end_cull_distance", 250000)
        if name in NOSHADOW:
            c.set_cast_shadow(False)
        # trees / vegetation: no collision (walk through foliage); tall solid props keep simple none too
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        tfs = []
        for (x, y, z, rot, s) in lst:
            tfs.append(unreal.Transform(V(x, y, z), unreal.Rotator(0, 0, -rot), unreal.Vector(s, s, s)))
        c.add_instances(tfs, False, False)
        tot += len(tfs)
    log("instances total", tot)

    # ---------- lights ----------
    for i, L in enumerate(man["lights"]):
        sp_ = L.get("sp")
        if sp_:
            # spot: (pitch deg, blender yaw deg, outer cone deg); UE yaw = -blender yaw
            a = spawn(unreal.SpotLight, V(L["x"], L["y"], L["z"]), unreal.Rotator(0, float(sp_[0]), -float(sp_[1])), label="L%03d" % i, folder="Lights")
            c = a.get_component_by_class(unreal.SpotLightComponent)
            c.set_editor_property("outer_cone_angle", float(sp_[2]))
            c.set_editor_property("inner_cone_angle", float(sp_[2]) * 0.55)
        else:
            a = spawn(unreal.PointLight, V(L["x"], L["y"], L["z"]), label="L%03d" % i, folder="Lights")
            c = a.get_component_by_class(unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        c.set_intensity(float(L["i"]))
        c.set_attenuation_radius(float(L["r"]))
        c.set_light_color(unreal.LinearColor(*L["c"], 1.0))
        c.set_cast_shadows(not L.get("n"))
        c.set_editor_property("use_inverse_squared_falloff", True)
        c.set_editor_property("source_radius", 12.0)
        c.set_editor_property("soft_source_radius", 12.0)
        c.set_editor_property("source_length", 0.0)
        c.set_editor_property("max_draw_distance", 0.0)
        if L.get("n"):
            a.tags = [unreal.Name("NightLight")]
    log("lights", len(man["lights"]))

    # ---------- ocean + seabed ----------
    plane = unreal.load_asset("/Engine/BasicShapes/Plane")
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    SEA_Z = float(man["frame"].get("sea_level", 0.9))
    # Plane is 100 uu square -> scale = size_in_metres (1 m = 100 uu).  Terrain tiles cover x -2200..900, y +-2400.
    # one giant plane is dropped from Lumen (rendered dark), so the far sea is tiled in 8 km squares out to ~40 km
    sea_tiles = [("OceanNear", 450, 0, 900, 4800)]
    for i_ in range(5):
        for j_ in range(-3, 4):
            sea_tiles.append(("OceanFar_%d_%d" % (i_, j_ + 3), 4900 + 8000 * i_, 8000 * j_, 8000, 8000))
    for nm, cx, cy, sx, sy in sea_tiles:
        ow = spawn(unreal.StaticMeshActor, V(cx, cy, SEA_Z), label=nm, folder="Env")
        ow.static_mesh_component.set_static_mesh(plane)
        ow.static_mesh_component.set_material(0, unreal.load_asset(MATS + "MI_sea") or unreal.load_asset(MATS + "MI_sea"))
        ow.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        ow.static_mesh_component.set_cast_shadow(False)
        ow.set_actor_scale3d(unreal.Vector(sx, sy, 1))
    sb = spawn(unreal.StaticMeshActor, V(4450, 0, SEA_Z - 35.0), label="Seabed", folder="Env")
    sb.static_mesh_component.set_static_mesh(plane)
    sb.static_mesh_component.set_material(0, unreal.load_asset(MATS + "MI_sand") or unreal.load_asset(MATS + "MI_rock_dark"))
    sb.set_actor_scale3d(unreal.Vector(7100, 12000, 1))

    # ---------- invisible boundary walls ----------
    def wall(cx, cy, sx, sy, label):
        w = spawn(unreal.StaticMeshActor, V(cx, cy, 100), label=label, folder="Env")
        w.static_mesh_component.set_static_mesh(cube)
        w.set_actor_scale3d(unreal.Vector(sx, sy, 600))
        w.set_actor_hidden_in_game(True)
        w.static_mesh_component.set_visibility(False)
    # cube is 1 m; scale in metres * 1 (cube 100uu -> scale = metres)
    wall(-2195, 0, 4, 4900, "Wall_W")
    wall(-650, 2395, 3100, 4, "Wall_N")
    wall(-650, -2395, 3100, 4, "Wall_S")
    wall(885, 0, 4, 4900, "Wall_E")

    # ---------- sky / atmosphere ----------
    sun = spawn(unreal.DirectionalLight, rot=unreal.Rotator(0, -24, -40), label="Sun", folder="Sky")
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sp(sc, "atmosphere_sun_light", True)
    sc.set_intensity(10.0)
    sc.set_cast_shadows(True)
    sp(sc, "cast_volumetric_shadow", True)
    for k, v in (("light_source_angle", 0.5357), ("light_source_soft_angle", 1.0)):
        try: sc.set_editor_property(k, v)
        except Exception as e: log("sun prop fail", k, e)

    # moon: second directional light (no atmosphere), driven by APWRWeather at night
    moon = spawn(unreal.DirectionalLight, rot=unreal.Rotator(0, -40, 120), label="Moon", folder="Sky")
    moon.tags = [unreal.Name("Moon")]
    mc = moon.get_component_by_class(unreal.DirectionalLightComponent)
    mc.set_mobility(unreal.ComponentMobility.MOVABLE)
    mc.set_intensity(0.0)
    mc.set_cast_shadows(True)
    mc.set_light_color(unreal.LinearColor(0.55, 0.69, 1.0, 1.0))
    sp(mc, "atmosphere_sun_light", False)

    # night sky dome (stars + Milky Way); APWRWeather fades it in below the horizon sun
    try:
        # instanced emissive points on a 3.6 km sphere (a single huge emissive sphere broke Lumen GI and drew slivers)
        import random as _rnd
        rs_ = _rnd.Random(5)
        R_ = 40000.0
        sdome = spawn(unreal.Actor, V(0, 0, 0), label="StarField", folder="Sky")
        sdome.tags = [unreal.Name("Stars")]
        dc = unreal.new_object(unreal.InstancedStaticMeshComponent, sdome, "StarsISM")
        sdome.set_editor_property("root_component", dc)
        dc.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
        dc.set_material(0, unreal.load_asset(MATS + "M_StarPoint"))
        dc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        dc.set_cast_shadow(False)
        for pk, pv in (("affect_dynamic_indirect_lighting", False), ("affect_distance_field_lighting", False),
                       ("visible_in_real_time_sky_captures", False), ("visible_in_reflection_captures", False),
                       ("visible_in_ray_tracing", False), ("receives_decals", False), ("cast_contact_shadow", False)):
            try: dc.set_editor_property(pk, pv)
            except Exception as e: log("star prop fail", pk, e)
        dc.set_mobility(unreal.ComponentMobility.MOVABLE)
        nx_, ny_, nz_ = 0.35, -0.25, 0.90
        nl_ = math.sqrt(nx_ * nx_ + ny_ * ny_ + nz_ * nz_)
        nx_, ny_, nz_ = nx_ / nl_, ny_ / nl_, nz_ / nl_
        stars_ = []

        def rdir():
            z = rs_.uniform(-1.0, 1.0); ph = rs_.uniform(0, 2 * math.pi); r = math.sqrt(1 - z * z)
            return r * math.cos(ph), r * math.sin(ph), z
        for _ in range(3000):                      # real stars, mostly faint, a few bright
            d = rdir()
            m_ = rs_.random() ** 4
            stars_.append((d, 2.7 + 4.6 * m_))
        n_mw = 0
        while n_mw < 9000:                        # Milky Way: sub-pixel stars concentrated along a great circle
            d = rdir(); dist = d[0] * nx_ + d[1] * ny_ + d[2] * nz_
            if rs_.random() < math.exp(-(dist / 0.17) ** 2):
                stars_.append((d, rs_.uniform(1.4, 2.3))); n_mw += 1
        tf_ = [unreal.Transform(unreal.Vector(R_ * d[0], R_ * d[1], R_ * d[2]), unreal.Rotator(rs_.uniform(0, 90), rs_.uniform(0, 90), 0), unreal.Vector(s * 0.19, s * 0.19, s * 0.19)) for (d, s) in stars_]
        dc.add_instances(tf_, False, False)
        sdome.set_actor_hidden_in_game(True)
        log("star field ok", len(tf_))
    except Exception:
        log("STAR EXC", traceback.format_exc())

    # Empirically the instanced star field only renders when a plain static mesh also references M_StarPoint
    # (forces the material to load/compile); keep a tiny cube buried under the plant pad.
    tc = spawn(unreal.StaticMeshActor, unreal.Vector(0, 0, -300), label="StarShaderWarmup", folder="Sky")
    tcc = tc.static_mesh_component
    tcc.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    tcc.set_material(0, unreal.load_asset(MATS + "M_StarPoint"))
    tc.set_actor_scale3d(unreal.Vector(0.3, 0.3, 0.3))
    spawn(unreal.SkyAtmosphere, label="SkyAtmosphere", folder="Sky")
    sk = spawn(unreal.SkyLight, V(0, 0, 100), label="SkyLight", folder="Sky")
    skc = sk.get_component_by_class(unreal.SkyLightComponent)
    skc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sp(skc, "real_time_capture", True)
    sp(skc, "cast_shadows", True)
    skc.set_intensity(1.0)
    cl = spawn(unreal.VolumetricCloud, V(0, 0, 0), label="Clouds", folder="Sky")
    try:
        cm = unreal.load_asset("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst")
        ccomp = cl.get_component_by_class(unreal.VolumetricCloudComponent)
        ccomp.set_editor_property("material", cm)
        log("cloud material", cm)
    except Exception:
        log("CLOUD EXC", traceback.format_exc())
    fog = spawn(unreal.ExponentialHeightFog, V(0, 0, 0), label="Fog", folder="Sky")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    sp(fc, "fog_density", 0.006)
    sp(fc, "fog_height_falloff", 0.25)
    sp(fc, "fog_cutoff_distance", 0.0)
    for k in ("enable_volumetric_fog", "volumetric_fog"):
        try: fc.set_editor_property(k, True); log("vfog via", k); break
        except Exception: pass
    sp(fc, "volumetric_fog_distance", 60000.0)
    sp(fc, "volumetric_fog_scattering_distribution", 0.35)

    # post process: max-quality Lumen, VSM, camera feel
    pp = spawn(unreal.PostProcessVolume, label="PostProcess", folder="Sky")
    pp.set_editor_property("unbound", True)
    s = pp.get_editor_property("settings")
    def ov(name, val):
        try:
            s.set_editor_property("override_" + name, True)
            s.set_editor_property(name, val)
        except Exception as e:
            log("pp fail", name, e)
    ov("dynamic_global_illumination_method", unreal.DynamicGlobalIlluminationMethod.LUMEN)
    ov("reflection_method", unreal.ReflectionMethod.LUMEN)
    ov("lumen_scene_lighting_quality", 4.0)
    ov("lumen_scene_detail", 4.0)
    ov("lumen_scene_view_distance", 80000.0)
    ov("lumen_final_gather_quality", 4.0)
    ov("lumen_max_trace_distance", 80000.0)
    ov("lumen_final_gather_lighting_update_speed", 4.0)
    ov("lumen_reflection_quality", 4.0)
    ov("auto_exposure_bias", 0.5)
    ov("auto_exposure_speed_up", 6.0)
    ov("auto_exposure_speed_down", 3.0)
    ov("bloom_intensity", 0.18)
    ov("ambient_occlusion_intensity", 0.5)
    ov("ambient_occlusion_radius", 80.0)
    ov("motion_blur_amount", 0.3)
    ov("vignette_intensity", 0.35)
    ov("film_grain_intensity", 0.05)
    ov("scene_fringe_intensity", 0.0)
    ov("lens_flare_intensity", 0.0)
    ov("auto_exposure_min_brightness", -1.0)
    ov("auto_exposure_max_brightness", 9.0)
    pp.set_editor_property("settings", s)

    # ---------- moving traffic (APWRTraffic follows the generator's lane polylines) ----------
    try:
        tf = spawn(unreal.PWRTraffic, V(0, 0, 0), label="Traffic", folder="Env")
        paths = []
        for p in man.get("traffic", []):
            pa = unreal.PWRTrafficPath()
            pa.set_editor_property("points", [V(q[0], q[1], q[2]) for q in p["pts"]])
            pa.set_editor_property("speed", float(p["v"]))
            pa.set_editor_property("gap", float(p["gap"]))
            paths.append(pa)
        tf.set_editor_property("paths", paths)
        cm = [load(n) for n in man.get("car_meshes", [])]
        tf.set_editor_property("car_meshes", [m for m in cm if m])
        log("traffic lanes", len(paths), "car meshes", len([m for m in cm if m]))
    except Exception:
        log("TRAFFIC EXC", traceback.format_exc())

    # ---------- drivable plant vehicles (APWRVehicle) ----------
    try:
        import math as _m
        kinds = man.get("vehicle_kinds", {})
        routes = man.get("plant_routes", [])
        raw_route = routes[0]["pts"] if routes else []
        route_pts = [V(q[0], q[1], q[2]) for q in raw_route]

        def _setup_car(pos_v, rot_r, kind, color, label):
            body = load("carb_%s_%s" % (color, kind)) or load("car_%s_%s" % (color, kind))
            wheel = load("wheel_%s" % kind) or load("wheel_sedan")
            if body is None:
                log("MISSING VEHICLE BODY", color, kind)
                return None
            info = kinds.get(kind, {})
            a = spawn(unreal.PWRVehicle, pos_v, rot_r, label=label, folder="Vehicles")
            a.body.set_static_mesh(body)
            a.set_editor_property("kind", kind)
            a.set_editor_property("mass_kg", float(info.get("mass", 1500)))
            fx = float(info.get("front_x", 1.4)) * 100.0
            rx = float(info.get("rear_x", -1.4)) * 100.0
            ty = float(info.get("track", 1.55)) * 50.0
            rr = float(info.get("R", 0.34)) * 100.0
            a.configure_wheels(fx, rx, ty, rr, wheel)
            try:
                a.set_editor_property("wheel_mesh_asset", wheel)
                a.set_editor_property("wheel_front_x", fx)
                a.set_editor_property("wheel_rear_x", rx)
                a.set_editor_property("wheel_track_y", ty)
                a.set_editor_property("wheel_radius_cm", rr)
            except Exception:
                pass
            return a

        # 1) Parked cars in parking lots ONLY (y < -175) — never AI, never blocking the access road!
        n_parked = 0
        road_specs = []
        for i, v in enumerate(man.get("vehicles", [])):
            kind = v.get("kind", "sedan")
            color = v.get("color", "car_white")
            if float(v["y"]) < -175.0:
                if _setup_car(V(v["x"], v["y"], v["z"]), unreal.Rotator(0, 0, -float(v.get("rot", 0.0))),
                              kind, color, "Car_%03d_%s" % (i, kind)):
                    n_parked += 1
            else:
                road_specs.append((color, kind))

        # 2) Dedicated AI drivers spawned cleanly ON PLANT_LOOP (evenly spaced, facing exact lane tangent!)
        n_ai = 0
        if route_pts and len(raw_route) >= 8:
            num_ai = 4
            for k in range(num_ai):
                idx = (k * len(raw_route)) // num_ai
                p0 = raw_route[idx]
                p1 = raw_route[(idx + 1) % len(raw_route)]
                # Blender -> UE: X stays X, Y is negated in V(), so tangent in UE is (dx, -dy)
                dx = p1[0] - p0[0]
                dy = -(p1[1] - p0[1])
                yaw_deg = _m.degrees(_m.atan2(dy, dx))
                color, kind = road_specs[k % len(road_specs)] if road_specs else ("car_white", "sedan")
                a = _setup_car(V(p0[0], p0[1], p0[2]), unreal.Rotator(0, 0, yaw_deg),
                               kind, color, "Car_AI_%02d_%s" % (k, kind))
                if a:
                    a.set_editor_property("ai_path", route_pts)
                    a.set_editor_property("ai_speed", 950.0)
                    try:
                        a.set_editor_property("ai_drive", True)
                    except Exception:
                        a.b_ai_drive = True
                    n_ai += 1
        log("vehicles parked", n_parked, "AI", n_ai)
    except Exception:
        log("VEHICLE EXC", traceback.format_exc())

    # ---------- game mode (C++ character: third person, sprint, climb) + workers ----------
    try:
        ws = unreal.EditorLevelLibrary.get_editor_world().get_world_settings()
        ws.set_editor_property("default_game_mode", unreal.PWRGameMode)
        log("game mode override set")
    except Exception as e:
        log("game mode fail", e)
    try:
        exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ue_npcs.py")).read())
    except Exception:
        log("NPC EXC", traceback.format_exc())

    # ---------- ambient audio (procedural wavs) ----------
    try:
        exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ue_audio.py")).read())
    except Exception:
        log("AUDIO EXC", traceback.format_exc())

    # ---------- dynamic weather / time of day ----------
    try:
        wx = spawn(unreal.PWRWeather, V(0, 0, 0), label="Weather", folder="Sky")
        wx.set_editor_property("time_of_day", 10.5)
        wx.set_editor_property("overcast", 0.15)
        log("weather spawned")
    except Exception:
        log("WEATHER EXC", traceback.format_exc())

    # ---------- player start ----------
    sp = man["spawn"]
    spawn(unreal.PlayerStart, V(sp["x"], sp["y"], sp["z"] + 1.2), unreal.Rotator(0, 0, -float(sp.get("yaw", 0.0))), label="PlayerStart", folder="Env")

    log("save", unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True))
    lel.save_current_level()
    log("DONE")
except Exception:
    log("EXC", traceback.format_exc())
LOG.close()
