"""Import the generated ambient WAVs and place looping spatial sources. Exec'd from ue_build_level.py (needs V, spawn, log, unreal, PROJ)."""
import os

ADEST = "/Game/PWRSite/Audio"
AUD = PROJ + r"\out\audio"
eal_ = unreal.EditorAssetLibrary
snds = {}
try:
    for nm in ("pwr_ocean", "pwr_wind", "pwr_plant_hum", "pwr_traffic"):
        path = "%s/%s" % (ADEST, nm)
        if not eal_.does_asset_exist(path):
            f = AUD + "\\" + nm + ".wav"
            if not os.path.exists(f):
                log("audio file missing", f); continue
            t = unreal.AssetImportTask()
            t.filename = f; t.destination_path = ADEST; t.automated = True; t.replace_existing = True; t.save = True
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        s = unreal.load_asset(path)
        if s is not None:
            try: s.set_editor_property("looping", True)
            except Exception as e: log("loop prop", e)
            snds[nm] = s
    log("audio assets", list(snds.keys()))

    def src(nm, x, y, z, vol, inner, falloff, label):
        if nm not in snds: return
        a = spawn(unreal.AmbientSound, V(x, y, z), label=label, folder="Audio")
        c = a.get_editor_property("audio_component")
        c.set_editor_property("sound", snds[nm])
        c.set_editor_property("volume_multiplier", vol)
        c.set_editor_property("override_attenuation", True)
        ao = c.get_editor_property("attenuation_overrides")
        ao.set_editor_property("attenuate", True)
        ao.set_editor_property("attenuation_shape", unreal.AttenuationShape.SPHERE)
        ao.set_editor_property("attenuation_shape_extents", unreal.Vector(inner, 0, 0))
        ao.set_editor_property("falloff_distance", falloff)
        ao.set_editor_property("distance_algorithm", unreal.SoundDistanceModel.NATURAL_SOUND)
        c.set_editor_property("attenuation_overrides", ao)
        c.set_editor_property("auto_activate", True)

    # surf along the shore
    for k, y in enumerate((-900, -600, -300, 0, 300, 600, 900)):
        src("pwr_ocean", 135.0, y, 2.0, 1.0, 3500.0, 40000.0, "Snd_Surf_%d" % k)
    # wind over the whole site
    for k, (x, y) in enumerate(((0, 0), (-300, -400), (-300, 400))):
        src("pwr_wind", x, y, 20.0, 0.55, 20000.0, 90000.0, "Snd_Wind_%d" % k)
    # transformers / turbine halls / aux
    for k, (x, y) in enumerate(((-20, 65.88), (-20, -65.88), (73, 65.88), (73, -65.88), (-35, 0), (-131, 5), (35, 0))):
        src("pwr_plant_hum", x, y, 8.0, 0.55, 2500.0, 9000.0, "Snd_Hum_%d" % k)
    # I-5 inland
    for k, y in enumerate((-900, -450, 0, 450, 900)):
        src("pwr_traffic", -290.0, y, 12.0, 0.85, 8000.0, 60000.0, "Snd_I5_%d" % k)
    log("audio sources placed")
except Exception:
    log("AUDIO EXC", traceback.format_exc())
