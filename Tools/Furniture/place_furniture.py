# Unreal editor script: on a copy of TestWorld_2 (TestWorld_2_v2), spawn the pieces in placement_plan.json.
# The source map is never saved, and an existing target is never overwritten.
import unreal, json, os

DST = "/Game/LevelS/Jin/TestWorld_2_v2"
FLOOR_TOP = -58117.0
plan = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "placement_plan.json"), encoding="utf-8"))
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def furniture():
    return [a for a in actors.get_all_level_actors() if a.get_actor_label().startswith("Furn_")]


# Switching maps crashes a commandlet, so run this in the full editor:
# UnrealEditor.exe <uproject> -ExecutePythonScript=<this file>
assert unreal.EditorLoadingAndSavingUtils.load_map(DST), "cannot open " + DST
assert not furniture(), "already filled"

locker = unreal.load_class(None, "/Game/Fab/Furniture/BP_SteelLocker.BP_SteelLocker_C")
for n, p in enumerate(plan):
    x, y, _ = p["pos"]
    loc = unreal.Vector(x, y, FLOOR_TOP + (135 if p["kind"] == "rack" else 0))
    rot = unreal.Rotator(roll=0, pitch=0, yaw=p["yaw"])
    if p["kind"] == "locker":
        a = actors.spawn_actor_from_class(locker, loc, rot)
    else:
        a = actors.spawn_actor_from_object(unreal.load_asset("/Game/Fab/Furniture/" + p["mesh"]), loc, rot)
    a.set_actor_label("Furn_%s_%02d" % (p["kind"], n))
    a.set_folder_path("Furniture_Auto")
assert levels.save_current_level()
unreal.log("PLACE placed=%d planned=%d" % (len(furniture()), len(plan)))
