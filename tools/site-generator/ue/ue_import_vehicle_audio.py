import os
import unreal

ADEST = "/Game/PWRSite/Audio/Vehicles"
SRC = r"C:\Users\caedc\PWR Sim\pwr-plant-sim\out\audio\vehicles\ready"

tasks = []
names = [
    "car_engine_0",
    "car_engine_1",
    "car_engine_2",
    "car_engine_3",
    "car_engine_4",
    "car_engine_5",
    "car_starter",
]

for nm in names:
    fp = os.path.join(SRC, nm + ".wav")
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
        is_loop = nm.startswith("car_engine_")
        try:
            snd.set_editor_property("looping", is_loop)
        except Exception as e:
            unreal.log_warning(f"Failed setting looping on {nm}: {e}")
        unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False)
        unreal.log(f"Imported & saved {asset_path} (looping={is_loop})")
    else:
        unreal.log_error(f"Failed to load imported sound {asset_path}")
