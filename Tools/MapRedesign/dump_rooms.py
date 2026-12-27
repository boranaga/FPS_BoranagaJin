# Read-only: BP_Room volumes and every actor's class/transform from the original TestWorld_2 layout.
# Skips what was added by the dressing and map-kit passes. Saves nothing.
import unreal, json, os

HERE = os.path.dirname(os.path.abspath(__file__))
assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/TestWorld_2")
rooms, actors_out = [], []
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.actor_has_tag("KitDressing") or a.actor_has_tag("MapKit"):
        continue
    cls, l, r = a.get_class().get_name(), a.get_actor_location(), a.get_actor_rotation()
    if cls == "BP_Room_C":
        boxes = []
        for c in a.get_components_by_class(unreal.BoxComponent):
            e, p = c.get_scaled_box_extent(), c.get_world_location()
            boxes.append([c.get_name(), [round(p.x), round(p.y), round(p.z)], [round(e.x), round(e.y), round(e.z)]])
        o, e = a.get_actor_bounds(False)
        rooms.append({"label": a.get_actor_label(), "loc": [l.x, l.y, l.z], "boxes": boxes,
                      "origin": [o.x, o.y, o.z], "extent": [e.x, e.y, e.z],
                      "doors": [d.get_actor_label() for d in a.get_editor_property("doors") if d],
                      "pipes": len(a.get_editor_property("gas_pipes"))})
    meshes = [c.static_mesh.get_name() for c in a.get_components_by_class(unreal.StaticMeshComponent)
              if c.static_mesh and c.is_visible()]
    actors_out.append([a.get_actor_label(), cls, [round(l.x), round(l.y), round(l.z)], round(r.yaw), meshes[:2]])
json.dump({"rooms": rooms, "actors": actors_out}, open(os.path.join(HERE, "rooms.json"), "w"))
unreal.log("ROOMS %d actors %d" % (len(rooms), len(actors_out)))
