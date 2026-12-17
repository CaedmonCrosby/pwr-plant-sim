import unreal
lel = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
lel.load_level("/Game/PWRSite/PWRSite")
w = unreal.EditorLevelLibrary.get_editor_world()
ws = w.get_world_settings()
unreal.log("PWRI gm=" + str(ws.get_editor_property("default_game_mode")))
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
acts = eas.get_all_level_actors()
n = [a for a in acts if a.get_class().get_name() == "PWRNPC"]
unreal.log("PWRI npcs=%d actors=%d" % (len(n), len(acts)))
if n:
    a = n[0]
    unreal.log("PWRI npc0 %s role=%s name=%s stops=%d loc=%s" % (a.get_actor_label(), a.get_editor_property("job_role"), a.get_editor_property("person_name"), len(a.get_editor_property("stops")), a.get_actor_location()))
ps = [a for a in acts if isinstance(a, unreal.PlayerStart)]
for p in ps:
    unreal.log("PWRI playerstart %s" % p.get_actor_location())
