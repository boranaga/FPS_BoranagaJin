# Move the patrol points that ended up inside a prop to the nearest open floor (patrol_fix.json).
import unreal, os, json
HERE = os.path.dirname(os.path.abspath(__file__))
fix = json.load(open(os.path.join(HERE, "patrol_fix.json")))
assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/TestWorld_2")
moved = 0
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.get_class().get_name() != "BP_EnemyPatrolPoint_C":
        continue
    p = a.get_actor_location()
    for x, y, nx, ny in fix:
        if abs(p.x - x) < 2 and abs(p.y - y) < 2:
            a.set_actor_location(unreal.Vector(nx, ny, p.z), False, False)
            unreal.log("PFIX %s -> (%d,%d)" % (a.get_actor_label(), nx, ny))
            moved += 1
assert moved == len(fix), (moved, len(fix))
assert unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("PFIX done %d" % moved)
