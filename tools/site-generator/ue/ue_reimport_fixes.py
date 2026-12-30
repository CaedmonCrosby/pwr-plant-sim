"""Headless UE 5.8 re-import script for all 9 realism fixes:
1. Imports all real-world Foley SFX WAVs -> /Game/PWRSite/Audio/SFX/
2. Re-imports all 4 real-world ambient WAV loops -> /Game/PWRSite/Audio/ (looping=True)
3. Re-imports updated terrain (24 tiles), core, support, markings, and geo (roads, markings, tanks, buildings)
   with Nanite disabled on terrain/core/support (fixes terrain seam cracks & shadow/wall glitches!)
4. Loads World Partition actors in PWRSite.umap, deletes stale GTank_*/GRoad_*/GMark_*/GBld_* actors
   (e.g., GTank_9_9 / GTank_9_10 that sat on South PA Perimeter Ave!), spawns any new tiles, and saves.
"""
import unreal, os, sys, json, glob, traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pwr_collision

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "out")
SFX_DIR = os.path.join(ROOT, "audio", "sfx")
AMB_DIR = os.path.join(OUT, "audio")
MANIFEST = json.load(open(os.path.join(OUT, "manifest.json")))

DEST = "/Game/PWRSite/Meshes"
MATS = "/Game/PWRSite/Materials"

AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LLS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

MI_CACHE = {}
MISSING_MATS = set()


def log(*a):
    unreal.log_warning("[PWR_FIX] " + " ".join(str(x) for x in a))


def get_mi(slot_name):
    n = str(slot_name)
    if n in MI_CACHE:
        return MI_CACHE[n]
    p = f"{MATS}/MI_{n}.MI_{n}"
    m = unreal.load_asset(p) if EAL.does_asset_exist(p) else None
    MI_CACHE[n] = m
    return m


def import_wavs(wav_files, dest_pkg, loop_names=()):
    tasks = []
    for wf in sorted(wav_files):
        t = unreal.AssetImportTask()
        t.filename = wf
        t.destination_path = dest_pkg
        t.destination_name = os.path.splitext(os.path.basename(wf))[0]
        t.automated = True
        t.replace_existing = True
        t.replace_existing_settings = True
        t.save = False
        tasks.append(t)
    if not tasks:
        return 0
    AT.import_asset_tasks(tasks)
    saved = 0
    for t in tasks:
        ap = f"{dest_pkg}/{t.destination_name}"
        sw = unreal.load_asset(ap)
        if sw:
            if t.destination_name in loop_names:
                sw.set_editor_property("looping", True)
            EAL.save_loaded_asset(sw, only_if_is_dirty=False)
            saved += 1
    return saved


def import_fbx_entry(entry):
    fn = entry["file"]
    fbx_path = os.path.join(OUT, fn + ".fbx")
    if not os.path.exists(fbx_path):
        log("MISSING FBX:", fbx_path)
        return []
    t = unreal.AssetImportTask()
    t.filename = fbx_path
    t.destination_path = DEST
    t.automated = True
    t.replace_existing = True
    t.replace_existing_settings = True
    t.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.combine_meshes = False
    d.auto_generate_collision = False
    d.generate_lightmap_u_vs = False
    d.remove_degenerates = True
    d.build_nanite = False
    d.set_editor_property("import_uniform_scale", 1.0)
    t.options = ui
    AT.import_asset_tasks([t])

    coll = entry.get("collision", "none")
    want_nanite = bool(entry.get("nanite", False))
    paths = list(t.imported_object_paths)
    saved_paths = []
    for p in paths:
        mesh = unreal.load_asset(p)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        # Batch-assign ALL MI_* material slots in ONE call (avoids 40x synchronous distance-field rebuilds)
        sm = list(mesh.get_editor_property("static_materials"))
        for slot in sm:
            sn = str(slot.material_slot_name)
            mi = get_mi(sn)
            if mi is None:
                MISSING_MATS.add(sn)
            else:
                slot.material_interface = mi
        mesh.set_editor_property("static_materials", sm)

        # Collision setup
        bs = mesh.get_editor_property("body_setup")
        if pwr_collision.is_solid_prop(mesh.get_name()):
            pwr_collision.make_solid(mesh)
        elif bs:
            if coll == "complex":
                pwr_collision.use_visible_triangles(mesh)
            else:
                bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
                if coll == "none" and MEL:
                    try:
                        MEL.remove_collisions(mesh)
                    except Exception:
                        pass

        # Strict Nanite toggle (False on all terrain tiles, core, support, roads, buildings, tanks)
        try:
            ns = mesh.get_editor_property("nanite_settings")
            ns.enabled = want_nanite
            mesh.set_editor_property("nanite_settings", ns)
        except Exception as e:
            log("nanite_settings warn", p, e)

        try:
            mesh.set_editor_property("max_lumen_mesh_cards", 32)
        except Exception:
            pass
        mesh.set_editor_property("allow_cpu_access", False)
        EAL.save_loaded_asset(mesh, only_if_is_dirty=False)
        saved_paths.append(p)
    return saved_paths


def main():
    # 1. Import ALL real-world SFX WAVs -> /Game/PWRSite/Audio/SFX
    sfx_wavs = glob.glob(os.path.join(SFX_DIR, "*.wav"))
    n_sfx = import_wavs(
        sfx_wavs,
        "/Game/PWRSite/Audio/SFX",
        loop_names=("sfx_mcr_hvac", "sfx_elev_motor_loop", "sfx_police_siren_wail", "sfx_police_siren_yelp"),
    )
    log(f"Imported & saved {n_sfx}/{len(sfx_wavs)} real Foley SFX WAVs")

    # 2. Re-import ALL 4 real-world ambient WAV loops -> /Game/PWRSite/Audio
    amb_wavs = glob.glob(os.path.join(AMB_DIR, "pwr_*.wav"))
    n_amb = import_wavs(
        amb_wavs,
        "/Game/PWRSite/Audio",
        loop_names=("pwr_ocean", "pwr_wind", "pwr_traffic", "pwr_plant_hum"),
    )
    log(f"Re-imported & saved {n_amb}/{len(amb_wavs)} real ambient WAV loops")

    # 3. Re-import all updated world geometry FBX files
    target_files = {
        "pwr_core", "pwr_support", "pwr_markings",
        "pwr_geo_groad", "pwr_geo_gmark", "pwr_geo_gtank", "pwr_geo_gbld",
    }
    valid_geo_meshes = set()
    for entry in MANIFEST["files"]:
        fn = entry["file"]
        if fn.startswith("pwr_geo_"):
            names = entry.get("meshes", [])
            if len(names) == 1:
                valid_geo_meshes.add(fn)
            else:
                for m in names:
                    valid_geo_meshes.add(m)
        if fn.startswith("pwr_terrain_") or fn in target_files:
            paths = import_fbx_entry(entry)
            log(f"Re-imported {fn}: {len(paths)} meshes (nanite={entry.get('nanite')})")

    if MISSING_MATS:
        log("Missing MI slots:", sorted(MISSING_MATS))

    # 4. Open PWRSite.umap, load ALL World Partition actors, remove stale GTank_*/GRoad_*/GMark_*/GBld_* actors
    level_path = "/Game/PWRSite/PWRSite"
    LLS.load_level(level_path)
    wpbl = unreal.WorldPartitionBlueprintLibrary
    descs = wpbl.get_actor_descs()
    log(f"World Partition total actor descs: {len(descs)}")
    guids = [d.guid for d in descs]
    if guids:
        wpbl.load_actors(guids)

    hlod_inst = EAL.load_asset("/Game/PWRSite/PWRSite_HLODLayer_Instanced") or EAL.load_asset("/Game/PWRSite/HLOD_PWRSite")
    actors = EAS.get_all_level_actors()
    existing_meshes = set()
    removed = 0
    sync_prefixes = ("GTank_", "GRoad_", "GMark_", "GBld_")
    for a in actors:
        if not isinstance(a, unreal.StaticMeshActor):
            continue
        lbl = a.get_actor_label()
        smc = a.static_mesh_component
        sm = smc.static_mesh if smc else None
        mname = sm.get_name() if sm else lbl
        if mname.startswith(sync_prefixes) and mname not in valid_geo_meshes:
            log(f"Deleting stale geo actor: label={lbl} mesh={mname}")
            EAS.destroy_actor(a)
            removed += 1
        else:
            existing_meshes.add(mname)
            existing_meshes.add(lbl)

    # Spawn any new GTank_ / GRoad_ / GMark_ / GBld_ tiles added by manifest
    spawned = 0
    for mname in sorted(valid_geo_meshes):
        if mname.startswith(sync_prefixes) and mname not in existing_meshes:
            ap = f"{DEST}/{mname}"
            mesh = unreal.load_asset(ap) if EAL.does_asset_exist(ap) else None
            if mesh:
                a = EAS.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
                a.set_actor_label(mname)
                a.set_folder_path("Site")
                a.static_mesh_component.set_static_mesh(mesh)
                a.static_mesh_component.set_mobility(unreal.ComponentMobility.STATIC)
                a.static_mesh_component.set_collision_profile_name(
                    unreal.Name("NoCollision") if mname.startswith("GMark_") else unreal.Name("BlockAll")
                )
                try:
                    a.set_editor_property("is_spatially_loaded", True)
                    if hlod_inst:
                        a.set_editor_property("hlod_layer", hlod_inst)
                except Exception:
                    pass
                log(f"Spawned new geo tile actor: {mname}")
                spawned += 1

    log(f"Level sync: removed {removed} stale actors, spawned {spawned} new tiles")
    LLS.save_current_level()

    # Delete orphaned stale GTank_* uassets (e.g. GTank_9_9, GTank_9_10) so nothing stale remains on disk
    for ap in EAL.list_assets(DEST, recursive=False, include_folder=False):
        nm = ap.split("/")[-1].split(".")[0]
        if nm.startswith("GTank_") and nm not in valid_geo_meshes:
            ok = EAL.delete_asset(ap)
            log(f"Deleted orphaned tank asset {nm}: {ok}")

    log("DONE saving PWRSite.umap!")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        log("FATAL:\n" + traceback.format_exc())
        raise
