"""Places AEnemyCrawlPassage actors in LV_Boranaga_5_2F from vents_LV_Boranaga_5_2F.json (Docs/EnemyTraversal_Design.md 15.8).

Run it in the full editor with the map open and the GeometryScripting plugin on. The walls round the openings get a copy of their mesh with
a hole (/Game/BORANAGA/Objects/EnemyVents), the originals are not changed. Running it again starts from the original meshes.
VENTS_SAVE=0 changes nothing on disk. VENTS_QUIT=1 closes the editor afterwards.
"""
import json
import os
import traceback
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
VENTS = json.load(open(os.path.join(HERE, 'vents_LV_Boranaga_5_2F.json'), encoding='utf-8'))
MAP = '/Game/LevelS/Boranaga/LV_Boranaga_5_2F'
FOLDER = '/Game/BORANAGA/Objects/EnemyVents'
METAL = os.environ.get('VENTS_METAL', '/Game/BORANAGA/Weapons/ThrowableWeapon/Materials/MI_Throwable_Metal')
SAVE = os.environ.get('VENTS_SAVE', '1') == '1'
SHEET = 4.0       # thickness of the duct
SKIPPED = ('Floor', 'Wires', 'Light', 'Pipe', 'Furn')  # never cut
eal = unreal.EditorAssetLibrary
V = unreal.Vector
hook = globals().get('after_placing')  # for checks that run before the editor closes
state = {'ticks': 0, 'placed': -1, 'cut': set(), 'assets': set()}


def log(text):
    unreal.log('VENTS ' + text)


def read_mesh(asset):
    mesh = unreal.new_object(unreal.DynamicMesh)
    unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(asset, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    return mesh


def trim(mesh, where, tool, how):
    options = unreal.GeometryScriptMeshBooleanOptions()
    options.set_editor_property('fill_holes', False)
    options.set_editor_property('simplify_output', False)
    options.set_editor_property('allow_empty_result', True)
    unreal.GeometryScript_MeshBooleans.apply_mesh_boolean(mesh, where, tool, unreal.Transform(), how, options)


def floor_at(world, x, y, z):
    hit = unreal.SystemLibrary.line_trace_single(world, V(x, y, z + 60), V(x, y, z - 200), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z


def place(world):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    names = {vent['name'] for vent in VENTS}
    for actor in actors.get_all_level_actors():
        if isinstance(actor, unreal.EnemyCrawlPassage) and actor.get_actor_label() in names:
            actors.destroy_actor(actor)
    everything = actors.get_all_level_actors()
    by_label = {a.get_actor_label(): a for a in everything}
    log('actors %d' % len(everything))
    for vent in VENTS:
        a, b = vent['a'], vent['b']
        points = [a] + vent.get('corners', []) + [b]
        ways = []
        for m, n in ((points[0], points[1]), (points[-1], points[-2])):  # out of the duct
            ways.append((float((m[0] > n[0]) - (m[0] < n[0])), float((m[1] > n[1]) - (m[1] < n[1]))))
        guess = -57450.0 if vent['floor'] == 2 else -58050.0
        floors = [floor_at(world, m[0] + d[0] * 175, m[1] + d[1] * 175, guess) for m, d in zip((a, b), ways)]
        half = vent['inner'] / 2.0
        middle = max(floors) + SHEET + 2.0 + half
        side = vent['inner'] + SHEET * 2.0
        faces = [None, None]
        for end, (m, d) in enumerate(zip((a, b), ways)):
            # From the room into the wall. A short vent is cut from both sides up to its middle.
            depth = 130.0 if len(points) > 2 else min(130.0, max(abs(a[0] - b[0]), abs(a[1] - b[1])) / 2.0)
            center = V(m[0] + d[0] * (60 - depth) / 2, m[1] + d[1] * (60 - depth) / 2, middle)
            size = [60 + depth if abs(d[i]) > 0.5 else side for i in (0, 1)] + [side]
            tool = unreal.new_object(unreal.DynamicMesh)
            unreal.GeometryScript_Primitives.append_box(tool, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(center), size[0], size[1], size[2], 0, 0, 0, unreal.GeometryScriptPrimitiveOriginMode.CENTER)
            for actor in everything:
                part = actor.get_component_by_class(unreal.StaticMeshComponent) if isinstance(actor, unreal.StaticMeshActor) else None
                if not part or not part.static_mesh or actor.get_actor_label() in vent['hide']:
                    continue
                o, e, _ = unreal.SystemLibrary.get_component_bounds(part)
                if any(abs(p - q) >= r + s / 2 for p, q, r, s in zip((o.x, o.y, o.z), (center.x, center.y, center.z), (e.x, e.y, e.z), size)):
                    continue
                old = part.static_mesh
                source = eal.get_metadata_tag(old, 'VentSource') or old.get_path_name()
                if any(word in source for word in SKIPPED) or '/StarterBundle/' not in source:
                    log('  left alone: %s (%s)' % (actor.get_actor_label(), old.get_name()))
                    continue
                name = 'SM_VentWall_%s' % actor.get_actor_label()
                twice = old.get_name() == name and actor in state['cut']
                original = unreal.load_asset(source)
                mesh = read_mesh(old if twice else original)
                where = part.get_world_transform()
                inside = read_mesh(old if twice else original)
                trim(inside, where, tool, unreal.GeometryScriptBooleanOperation.TRIM_OUTSIDE)
                if inside.get_triangle_count() == 0:
                    continue
                unreal.GeometryScript_MeshTransforms.transform_mesh(inside, where)
                box = unreal.GeometryScript_MeshQueries.get_mesh_bounding_box(inside)
                axis = 'x' if abs(d[0]) > 0.5 else 'y'
                sign = d[0] + d[1]
                face = max(sign * getattr(box.min, axis), sign * getattr(box.max, axis))
                faces[end] = face if faces[end] is None else max(faces[end], face)
                before = mesh.get_triangle_count()
                trim(mesh, where, tool, unreal.GeometryScriptBooleanOperation.TRIM_INSIDE)
                path = FOLDER + '/' + name
                if not twice:
                    if part.static_mesh.get_name() == name:
                        part.set_static_mesh(original)
                    if eal.does_asset_exist(path):
                        eal.delete_asset(path)
                    asset = eal.duplicate_asset(source, path)
                else:
                    asset = old
                options = unreal.GeometryScriptCopyMeshToAssetOptions()
                options.set_editor_property('emit_transaction', False)
                unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, options, unreal.GeometryScriptMeshWriteLOD())
                # The old simple collision has no hole.
                asset.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
                eal.set_metadata_tag(asset, 'VentSource', source)
                part.set_static_mesh(asset)
                state['cut'].add(actor)
                state['assets'].add(path)
                log('  cut %s (%s): %d -> %d triangles, face at %.0f' % (actor.get_actor_label(), original.get_name(), before, mesh.get_triangle_count(), sign * face))
        for label in vent['hide']:
            actor = by_label.get(label)
            if actor:
                actors.destroy_actor(actor)
        for label, by in vent['move'].items():
            actor = by_label[label]
            tag = 'MovedForVent'
            if tag not in [str(t) for t in actor.tags]:
                actor.set_actor_location(actor.get_actor_location() + V(*by), False, False)
                actor.tags = list(actor.tags) + [tag]
        line = [V(p[0], p[1], middle) for p in points]
        for index, end in ((0, 0), (-1, 1)):
            d = ways[end]
            out = faces[end] + 1.0
            if abs(d[0]) > 0.5:
                line[index].x = d[0] * out
            else:
                line[index].y = d[1] * out
        actor = actors.spawn_actor_from_class(unreal.EnemyCrawlPassage, line[0])
        actor.set_actor_label(vent['name'])
        actor.set_folder_path('EnemyVents/%dF' % vent['floor'])
        actor.set_editor_property('inner_size', float(vent['inner']))
        actor.set_editor_property('duct_material', unreal.load_asset(METAL))
        path = actor.get_component_by_class(unreal.SplineComponent)
        path.set_spline_points(line, unreal.SplineCoordinateSpace.WORLD, True)
        path.set_editor_property('spline_has_been_edited', True)
        actor.set_editor_property('has_covers', True)
        log('%s floors %s line %s duct %d' % (vent['name'], [round(f, 1) for f in floors], [(round(p.x), round(p.y), round(p.z)) for p in line], actor.get_component_by_class(unreal.InstancedStaticMeshComponent).get_instance_count()))


def tick(_):
    state['ticks'] += 1
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    # An unfinished NavMesh must not be saved.
    if state['ticks'] < 40 or unreal.NavigationSystemV1.is_navigation_being_built(world):
        return
    if state['placed'] < 0:
        try:
            assert world.get_path_name().startswith(MAP), world.get_path_name()
            place(world)
            state['placed'] = state['ticks']
        except Exception:
            log('FAILED ' + traceback.format_exc())
            unreal.unregister_slate_post_tick_callback(handle)
            if os.environ.get('VENTS_QUIT'):
                unreal.SystemLibrary.quit_editor()
        return
    if state['ticks'] < state['placed'] + 60:
        return
    if hook and hook(world, state):
        return
    unreal.unregister_slate_post_tick_callback(handle)
    if SAVE:
        log('assets saved %s' % all([eal.save_asset(path, False) for path in sorted(state['assets'])]))
        log('saved %s' % unreal.EditorLoadingAndSavingUtils.save_map(world, MAP))
    if os.environ.get('VENTS_QUIT'):
        unreal.SystemLibrary.quit_editor()


handle = unreal.register_slate_post_tick_callback(tick)
