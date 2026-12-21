"""Import all generated neural NPC voice WAV clips into /Game/PWRSite/Audio/Voices/ as USoundWave assets."""
import os
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VOICE_DIR = os.path.join(ROOT, "audio", "voices")
DEST_PATH = "/Game/PWRSite/Audio/Voices"

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

wavs = sorted(f for f in os.listdir(VOICE_DIR) if f.lower().endswith(".wav"))
tasks = []
skipped = 0
for f in wavs:
    asset_name = os.path.splitext(f)[0]
    full_asset = f"{DEST_PATH}/{asset_name}"
    if eal.does_asset_exist(full_asset):
        skipped += 1
        continue
    t = unreal.AssetImportTask()
    t.filename = os.path.join(VOICE_DIR, f)
    t.destination_path = DEST_PATH
    t.destination_name = asset_name
    t.automated = True
    t.replace_existing = True
    t.save = False
    tasks.append(t)

unreal.log(f"ue_import_voices: total={len(wavs)} to_import={len(tasks)} skipped={skipped}")

# Batch import in chunks of 100 and save cleanly
BATCH = 100
for i in range(0, len(tasks), BATCH):
    chunk = tasks[i:i + BATCH]
    at.import_asset_tasks(chunk)
    for t in chunk:
        eal.save_asset(f"{DEST_PATH}/{t.destination_name}", only_if_is_dirty=False)
    unreal.log(f"ue_import_voices: imported {min(i + BATCH, len(tasks))}/{len(tasks)}")

unreal.log("ue_import_voices: DONE")
