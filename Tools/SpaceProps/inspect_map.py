# Read-only: list the actors of AssetTset with their bounds. Saves nothing.
import unreal
assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/AssetTset")
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    o, e = a.get_actor_bounds(False)
    mesh = ""
    if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh:
        mesh = a.static_mesh_component.static_mesh.get_path_name().split(".")[0]
    unreal.log("MAPA %s|%s|c=(%d,%d,%d)|e=(%d,%d,%d)|%s" % (a.get_actor_label(), a.get_class().get_name(),
               o.x, o.y, o.z, e.x, e.y, e.z, mesh))
unreal.log("MAPA done")
