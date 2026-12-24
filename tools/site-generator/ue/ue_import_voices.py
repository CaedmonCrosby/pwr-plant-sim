"""Import all generated neural player & NPC voice WAV clips into /Game/PWRSite/Audio/Voices/ as USoundWave assets."""
import json
import os
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VOICE_DIR = os.path.join(ROOT, "audio", "voices")
DEST_PATH = "/Game/PWRSite/Audio/Voices"
FORCE_REIMPORT = os.environ.get("PWR_FORCE_REIMPORT_VOICES", "1") == "1"

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

manifest_path = os.path.join(VOICE_DIR, "voice_manifest.json")
expected_wavs = None
if os.path.exists(manifest_path):
    with open(manifest_path, "r", encoding="utf-8") as mf:
        m = json.load(mf)
    profiles = m.get("profiles", [])
    lines = m.get("lines", {})
    expected_wavs = {f"{p}_{lid}.wav" for p in profiles for lid in lines.keys()}

all_wavs = sorted(f for f in os.listdir(VOICE_DIR) if f.lower().endswith(".wav"))
wavs = [f for f in all_wavs if (expected_wavs is None or f in expected_wavs)]

tasks = []
skipped = 0
for f in wavs:
    asset_name = os.path.splitext(f)[0]
    full_asset = f"{DEST_PATH}/{asset_name}"
    if not FORCE_REIMPORT and eal.does_asset_exist(full_asset):
        skipped += 1
        continue
    t = unreal.AssetImportTask()
    t.filename = os.path.join(VOICE_DIR, f)
    t.destination_path = DEST_PATH
    t.destination_name = asset_name
    t.automated = True
    t.replace_existing = True
    t.replace_existing_settings = True
    t.save = False
    tasks.append(t)

unreal.log(f"ue_import_voices: total={len(wavs)} to_import={len(tasks)} skipped={skipped} force={FORCE_REIMPORT}")

# Batch import in chunks of 120 and save cleanly
BATCH = 120
for i in range(0, len(tasks), BATCH):
    chunk = tasks[i:i + BATCH]
    at.import_asset_tasks(chunk)
    for t in chunk:
        eal.save_asset(f"{DEST_PATH}/{t.destination_name}", only_if_is_dirty=False)
    unreal.log(f"ue_import_voices: imported {min(i + BATCH, len(tasks))}/{len(tasks)}")

unreal.log("ue_import_voices: DONE")
