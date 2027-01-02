"""Places the AEnemyTacticalPoint actors for ambushes from the ceiling in LV_Boranaga_5_2F (Docs/EnemyTraversal_Design.md 16.9).

Run it in the full editor with the map open. Points with the same label are replaced, everything else stays. POINTS_QUIT=1 closes the editor.
"""
import json
import math
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
POINTS = json.load(open(os.path.join(HERE, 'ceiling_points_LV_Boranaga_5_2F.json'), encoding='utf-8'))
MAP = '/Game/LevelS/Boranaga/LV_Boranaga_5_2F'
ticks = 0


def place():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    names = {p['name'] for p in POINTS}
    level = actors.get_all_level_actors()
    before = len(level)
    rooms = {a.get_actor_label(): a for a in level if isinstance(a, unreal.Room)}
    waits = sorted({a.get_editor_property('MaxWaitSeconds') for a in level if isinstance(a, unreal.EnemyTacticalPoint)})
    for actor in level:
        if isinstance(actor, unreal.EnemyTacticalPoint) and actor.get_actor_label() in names:
            actors.destroy_actor(actor)
    for p in POINTS:
        at = unreal.Vector(*p['at'])
        middle = rooms[p['room']].get_actor_bounds(False)[0]
        yaw = math.degrees(math.atan2(middle.y - at.y, middle.x - at.x))
        actor = actors.spawn_actor_from_class(unreal.EnemyTacticalPoint, at, unreal.Rotator(0, 0, yaw))
        actor.set_actor_label(p['name'])
        actor.set_folder_path('EnemyCeilingPoints/%dF' % p['floor'])
        actor.set_editor_property('PointTypes', unreal.EnemyTacticalPointType.CEILING_AMBUSH.value)
    unreal.log('POINTS placed %d, actors %d -> %d, wait times in the map %s' % (len(POINTS), before, len(actors.get_all_level_actors()), waits))


def tick(_):
    global ticks
    ticks += 1
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    # An unfinished NavMesh must not be saved.
    if ticks < 40 or unreal.NavigationSystemV1.is_navigation_being_built(world):
        return
    unreal.unregister_slate_post_tick_callback(handle)
    try:
        assert world.get_path_name().startswith(MAP), world.get_path_name()
        place()
        unreal.log('POINTS saved %s' % unreal.EditorLoadingAndSavingUtils.save_map(world, MAP))
    finally:
        if os.environ.get('POINTS_QUIT'):
            unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
