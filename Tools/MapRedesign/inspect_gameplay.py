# Read-only: the gameplay actors of TestWorld_2 and how they are set up. Saves nothing.
import unreal

assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/TestWorld_2")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()


def vec(v):
    return "(%d,%d,%d)" % (v.x, v.y, v.z)


shown = {}
for a in actors:
    cls = a.get_class().get_name()
    if cls == "StaticMeshActor" or "GasPipe" in cls or "LED" in cls or cls == "BP_DestructibleLight_C":
        continue
    shown[cls] = shown.get(cls, 0) + 1
    if cls == "BP_Room_C" and shown[cls] > 3:
        continue
    o, e = a.get_actor_bounds(False)
    info = "INSP %s|%s|loc=%s|scale=%s|c=%s|e=%s" % (cls, a.get_actor_label(), vec(a.get_actor_location()),
                                                    "(%.2f,%.2f,%.2f)" % tuple(a.get_actor_scale3d().to_tuple()),
                                                    vec(o), vec(e))
    if "Monster" in cls:
        for prop in ("patrol_points", "patrol_route"):
            try:
                info += "|%s=%s" % (prop, [p.get_actor_label() for p in a.get_editor_property(prop) if p])
            except Exception as ex:
                info += "|%s?" % prop
    unreal.log(info)
    if cls in ("BP_Room_C", "BP_DestructibleDoor_Slide_C", "BP_ExitDoor_1_C", "NavMeshBoundsVolume"):
        for c in a.get_components_by_class(unreal.SceneComponent):
            t = c.get_world_location()
            extra = ""
            if isinstance(c, unreal.BoxComponent):
                extra = "box=%s unscaled=%s" % (vec(c.get_scaled_box_extent()), vec(c.get_unscaled_box_extent()))
            if isinstance(c, unreal.StaticMeshComponent) and c.static_mesh:
                b = c.static_mesh.get_bounding_box()
                extra = "mesh=%s min=%s max=%s" % (c.static_mesh.get_name(), vec(b.min), vec(b.max))
            unreal.log("INSP    %s %s rel=%s %s" % (c.get_class().get_name(), c.get_name(),
                                                     vec(t - a.get_actor_location()), extra))
