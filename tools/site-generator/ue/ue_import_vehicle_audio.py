import os
import unreal

ADEST = "/Game/PWRSite/Audio/Vehicles"
SRC = r"C:\Users\caedc\PWR Sim\pwr-plant-sim\out\audio\vehicles\ready"
SRC_V2 = r"C:\Users\caedc\PWR Sim\pwr-plant-sim\out\audio\vehicles\ready_v2"

tasks = []
v2_names = []
for prefix in ("eng_i4", "eng_v8", "eng_sport", "eng_ev"):
    for idx in range(4):
        v2_names.append(f"{prefix}_{idx}")

names = ["car_starter"] + v2_names

for nm in names:
    base_dir = SRC_V2 if nm.startswith("eng_") else SRC
    fp = os.path.join(base_dir, nm + ".wav")
    if not os.path.exists(fp):
        unreal.log_warning(f"Missing vehicle wav: {fp}")
        continue
    t = unreal.AssetImportTask()
    t.filename = fp
    t.destination_path = ADEST
    t.automated = True
    t.replace_existing = True
    t.save = True
    tasks.append(t)

if tasks:
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

for nm in names:
    asset_path = f"{ADEST}/{nm}"
    snd = unreal.load_asset(asset_path)
    if snd is not None:
        is_loop = nm.startswith("eng_")
        try:
            snd.set_editor_property("looping", is_loop)
            if is_loop:
                snd.set_editor_property("virtualization_mode", unreal.SoundVirtualizationMode.PLAY_WHEN_SILENT)
        except Exception as e:
            unreal.log_warning(f"Failed setting properties on {nm}: {e}")
        unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False)
        unreal.log(f"Imported & saved {asset_path} (looping={is_loop})")
    else:
        unreal.log_error(f"Failed to load imported sound {asset_path}")
