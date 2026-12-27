# Read-only: hierarchy, groups, meshes and bounds of the pre-existing actors in AssetTset. Saves nothing.
import unreal
assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/AssetTset")
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    label = a.get_actor_label()
    if label.startswith("SP_Show_") or label.startswith("SM_SP_"):
        continue
    meshes = []
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if c.static_mesh:
            meshes.append(c.static_mesh.get_path_name().split(".")[0])
    o, e = a.get_actor_bounds(False, True)
    p, l = a.get_attach_parent_actor(), a.get_actor_location()
    unreal.log("TREE %s|%s|parent=%s|loc=(%d,%d,%d)|c=(%d,%d,%d)|e=(%d,%d,%d)|folder=%s|hidden=%s|%s" % (
        label, a.get_class().get_name(), p.get_actor_label() + "#" + p.get_name() if p else "-", l.x, l.y, l.z,
        o.x, o.y, o.z, e.x, e.y, e.z, a.get_folder_path(), a.get_name(), ",".join(meshes[:3])))
