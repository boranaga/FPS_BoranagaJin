# Unreal editor script: TestWorld_2_v2 + the sleep pods in pod_plan.json, saved as TestWorld_2_v3.
# The source map is never saved, and an existing target is never overwritten.
# UnrealEditor.exe <uproject> -ExecutePythonScript=<this file>
import unreal, json, os

SRC, DST = "/Game/LevelS/Jin/TestWorld_2_v2", "/Game/LevelS/Jin/TestWorld_2_v3"
FLOOR_TOP = -58117.0
plan = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "pod_plan.json"), encoding="utf-8"))
utils = unreal.EditorLoadingAndSavingUtils
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

assert not unreal.EditorAssetLibrary.does_asset_exist(DST), "already exists: " + DST
world = utils.load_map(SRC)
assert world, "cannot open " + SRC
mesh = unreal.load_asset("/Game/Fab/Furniture/SM_Furn_SteelBed_v2")
assert mesh


def furniture():
    return [a for a in actors.get_all_level_actors() if a.get_actor_label().startswith("Furn_")]


before = len(furniture())
removed = 0
for p in plan:
    for g in p.get("gone", []):
        hit = [a for a in furniture() if abs(a.get_actor_location().x - g["pos"][0]) < 10
               and abs(a.get_actor_location().y - g["pos"][1]) < 10]
        if len(hit) != 1:
            unreal.log_warning("POD room %d: expected one %s to remove, found %d" % (p["n"], g["kind"], len(hit)))
            continue
        unreal.log("POD room %d: removed %s" % (p["n"], hit[0].get_actor_label()))
        actors.destroy_actor(hit[0])
        removed += 1

for p in plan:
    x, y, _ = p["pos"]
    a = actors.spawn_actor_from_object(mesh, unreal.Vector(x, y, FLOOR_TOP),
                                       unreal.Rotator(roll=0, pitch=0, yaw=p["yaw"]))
    a.set_actor_label("Furn_pod_%02d" % p["n"])
    a.set_folder_path("Furniture_Auto")
    c, e = a.get_actor_bounds(False)
    near = []
    for o in actors.get_all_level_actors():
        if o == a:
            continue
        if o.get_actor_label().startswith("Furn_"):
            l = o.get_actor_location()
            oc, oe = unreal.Vector(l.x, l.y, l.z + 50), unreal.Vector(30, 30, 50)
        elif isinstance(o, unreal.StaticMeshActor):
            oc, oe = o.get_actor_bounds(False)
        else:  # Blueprint bounds are oversized: only its location
            oc, oe = o.get_actor_location(), unreal.Vector(0, 0, 0)
            if o.get_class().get_name() == "BP_Room_C":
                continue
        if (abs(c.x - oc.x) < e.x + oe.x - 8 and abs(c.y - oc.y) < e.y + oe.y - 8
                and abs(c.z - oc.z) < e.z + oe.z - 8):
            near.append(o.get_actor_label())
    unreal.log("POD room %d at (%d,%d) yaw=%d overlaps=%s" % (p["n"], x, y, p["yaw"], near))

after = len(furniture())
assert utils.save_map(world, DST), "save failed"
unreal.log("POD before=%d removed=%d after=%d done" % (before, removed, after))
