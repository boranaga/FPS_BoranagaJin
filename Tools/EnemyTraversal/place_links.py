"""Places AEnemyTraversalLink actors in LV_Boranaga_5_2F from links_LV_Boranaga_5_2F.json (Docs/EnemyTraversal_Design.md 12.6).

Run it in the full editor with the map open. Links with the same label are replaced, everything else stays.
"""
import json, os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
LINKS = json.load(open(os.path.join(HERE, 'links_LV_Boranaga_5_2F.json'), encoding='utf-8'))
MAP = '/Game/LevelS/Boranaga/LV_Boranaga_5_2F'
ticks = 0


def place():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    names = {link['name'] for link in LINKS}
    before = len(actors.get_all_level_actors())
    removed = 0
    for actor in actors.get_all_level_actors():
        if isinstance(actor, unreal.EnemyTraversalLink) and actor.get_actor_label() in names:
            actors.destroy_actor(actor)
            removed += 1
    for link in LINKS:
        start = unreal.Vector(*link['a'])
        actor = actors.spawn_actor_from_class(unreal.EnemyTraversalLink, start)
        actor.set_actor_label(link['name'])
        actor.set_folder_path('EnemyTraversalLinks/%dF' % link['floor'])
        actor.set_editor_property('link_type', getattr(unreal.EnemyTraversalLinkType, link['type']))
        actor.set_editor_property('end_point', unreal.Vector(*link['b']) - start)
        actor.set_editor_property('backward', link['back'])
    after = len(actors.get_all_level_actors())
    unreal.log('LINKS removed %d placed %d, actors %d -> %d' % (removed, len(LINKS), before, after))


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
        unreal.log('LINKS saved %s' % unreal.EditorLoadingAndSavingUtils.save_map(world, MAP))
    finally:
        if os.environ.get('LINKS_QUIT'):
            unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
