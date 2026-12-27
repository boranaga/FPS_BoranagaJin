# Read-only: dump every actor of TestWorld_2_v3 to JSON. Saves nothing.
import unreal, json, os

HERE = os.path.dirname(os.path.abspath(__file__))
assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/TestWorld_2_v3")
rows, mats = [], {}


def v(x):
    return [round(x.x, 2), round(x.y, 2), round(x.z, 2)]


def material_info(m):
    path = m.get_path_name().split(".")[0]
    if path not in mats:
        base = m.get_base_material()
        mats[path] = {"base": base.get_path_name().split(".")[0], "two_sided": bool(base.get_editor_property("two_sided")),
                      "blend": str(base.get_editor_property("blend_mode"))}
    return path


for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    o, e = a.get_actor_bounds(False, True)
    r = a.get_actor_rotation()
    p = a.get_attach_parent_actor()
    comps = []
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        sm = c.static_mesh
        if not sm:
            continue
        bb = sm.get_bounding_box()
        t = c.get_world_transform()
        pts = [unreal.MathLibrary.transform_location(t, unreal.Vector(x, y, z))
               for x in (bb.min.x, bb.max.x) for y in (bb.min.y, bb.max.y) for z in (bb.min.z, bb.max.z)]
        box = [[round(min(getattr(q, k) for q in pts)) for k in "xyz"], [round(max(getattr(q, k) for q in pts)) for k in "xyz"]]
        item = {"box": box, "mesh": sm.get_path_name().split(".")[0], "class": c.get_class().get_name(),
                "visible": bool(c.is_visible()),
                "mats": [material_info(c.get_material(i)) for i in range(c.get_num_materials()) if c.get_material(i)]}
        if isinstance(c, unreal.InstancedStaticMeshComponent):
            item["instances"] = c.get_instance_count()
        comps.append(item)
    rows.append({"name": a.get_name(), "label": a.get_actor_label(), "class": a.get_class().get_name(),
                 "folder": str(a.get_folder_path()), "parent": p.get_actor_label() if p else None,
                 "loc": v(a.get_actor_location()), "rot": [round(r.roll, 1), round(r.pitch, 1), round(r.yaw, 1)],
                 "scale": v(a.get_actor_scale3d()), "origin": v(o), "extent": v(e), "meshes": comps})
json.dump({"actors": rows, "materials": mats}, open(os.path.join(HERE, "v3_dump.json"), "w"), indent=1)
unreal.log("MAPDUMP actors=%d materials=%d" % (len(rows), len(mats)))
