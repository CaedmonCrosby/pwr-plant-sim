"""Import / re-import all upgraded 44.1 kHz studio SFX (/Game/PWRSite/Audio/SFX)
and expressive human voice WAV clips (/Game/PWRSite/Audio/Voices) into UE 5.8.

Run with:
  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<this_script> -NullRHI -unattended -nop4 -nosplash
"""
import os
import traceback
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SFX_DIR = os.path.join(ROOT, "audio", "sfx")
VOICE_DIR = os.path.join(ROOT, "audio", "voices")
DEST_SFX = "/Game/PWRSite/Audio/SFX"
DEST_VOICES = "/Game/PWRSite/Audio/Voices"

LOOPING_SFX = {"sfx_police_siren_wail", "sfx_police_siren_yelp", "sfx_elev_motor_loop"}

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()


def log(*a):
    unreal.log_warning("PWR_AUDIO " + " ".join(str(x) for x in a))


def import_dir(src_dir, dest_path, looping_set=None):
    if not os.path.isdir(src_dir):
        log("MISSING DIR:", src_dir)
        return 0
    wavs = sorted(f for f in os.listdir(src_dir) if f.lower().endswith(".wav"))
    tasks = []
    for f in wavs:
        nm = os.path.splitext(f)[0]
        t = unreal.AssetImportTask()
        t.filename = os.path.join(src_dir, f)
        t.destination_path = dest_path
        t.destination_name = nm
        t.automated = True
        t.replace_existing = True
        t.save = False
        tasks.append(t)

    log(f"Importing {len(tasks)} WAVs -> {dest_path}")
    BATCH = 120
    for i in range(0, len(tasks), BATCH):
        chunk = tasks[i : i + BATCH]
        at.import_asset_tasks(chunk)
        for t in chunk:
            asset_path = f"{dest_path}/{t.destination_name}"
            if looping_set and t.destination_name in looping_set:
                sw = unreal.load_asset(asset_path)
                if sw is not None:
                    try:
                        sw.set_editor_property("looping", True)
                    except Exception:
                        pass
            eal.save_asset(asset_path, only_if_is_dirty=False)
        log(f"  {dest_path}: {min(i + BATCH, len(tasks))}/{len(tasks)}")
    return len(tasks)


def run():
    n_sfx = import_dir(SFX_DIR, DEST_SFX, looping_set=LOOPING_SFX)
    n_vox = import_dir(VOICE_DIR, DEST_VOICES)
    log(f"DONE audio import! sfx={n_sfx} voices={n_vox}")


try:
    run()
except Exception:
    log("ERROR:\n" + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
