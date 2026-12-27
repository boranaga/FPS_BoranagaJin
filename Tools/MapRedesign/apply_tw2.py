# Apply plan.json to TestWorld_2 only. Adds the props (folder Dressing_Kits, tag KitDressing) and gives the
# static wall/floor/ceiling actors of this map two-sided copies of their materials (new instances under
# /Game/Fab/TwoSided). Shared materials and other maps are not changed.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os, json

HERE = os.path.dirname(os.path.abspath(__file__))
MAP = "/Game/LevelS/Jin/TestWorld_2"
TS = "/Game/Fab/TwoSided"
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
plan = json.load(open(os.path.join(HERE, "plan.json")))
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level = actors.get_all_level_actors()
assert not [a for a in level if a.actor_has_tag("KitDressing")], "already dressed"
before = len(level)

for i, p in enumerate(plan):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*p["loc"]),
                                      unreal.Rotator(roll=0, pitch=0, yaw=p["yaw"]))
    a.static_mesh_component.set_static_mesh(unreal.load_asset(p["mesh"]))
    a.set_actor_label("DK_%03d_%s" % (i, p["mesh"].rsplit("/", 1)[1].split("_", 2)[2]))
    a.set_folder_path("Dressing_Kits/" + p["theme"])
    a.set_editor_property("tags", [unreal.Name("KitDressing")])
    if not p["collide"]:
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)

# ---------------------------------------------------------------- two-sided, for this map only
cache, names = {}, set()


def two_sided(m):
    """The two-sided stand-in for material m, or None when m can stay."""
    path = m.get_path_name().split(".")[0]
    if path not in cache:
        cache[path] = None
        base = m.get_base_material()
        if (path.startswith("/Game/") and not path.startswith(TS)
                and not base.get_editor_property("two_sided")
                and base.get_editor_property("material_domain") == unreal.MaterialDomain.MD_SURFACE
                and base.get_editor_property("blend_mode") in (unreal.BlendMode.BLEND_OPAQUE,
                                                               unreal.BlendMode.BLEND_MASKED)):
            name, n = "TS_" + m.get_name(), 2
            while name in names:
                name, n = "TS_%s_%d" % (m.get_name(), n), n + 1
            names.add(name)
            assert not eal.does_asset_exist(TS + "/" + name), "already exists: " + name
            mi = tools.create_asset(name, TS, unreal.MaterialInstanceConstant,
                                    unreal.MaterialInstanceConstantFactoryNew())
            unreal.MaterialEditingLibrary.set_material_instance_parent(mi, m)
            o = mi.get_editor_property("base_property_overrides")
            o.set_editor_property("override_two_sided", True)
            o.set_editor_property("two_sided", True)
            mi.set_editor_property("base_property_overrides", o)
            unreal.MaterialEditingLibrary.update_material_instance(mi)
            assert eal.save_loaded_asset(mi, False)
            cache[path] = mi
    return cache[path]


comps = slots = 0
for a in actors.get_all_level_actors():
    if a.get_class() != unreal.StaticMeshActor.static_class():
        continue  # gameplay blueprints are left exactly as they are
    c = a.static_mesh_component
    if not c.static_mesh:
        continue
    hit = 0
    for i in range(c.get_num_materials()):
        m = c.get_material(i)
        new = two_sided(m) if m else None
        if new:
            c.set_material(i, new)
            hit += 1
    slots += hit
    comps += bool(hit)
assert unreal.EditorLoadingAndSavingUtils.save_current_level()

# ---------------------------------------------------------------- read back from disk
assert unreal.EditorLoadingAndSavingUtils.load_map("/Engine/Maps/Entry")
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
level = actors.get_all_level_actors()
added = [a for a in level if a.actor_has_tag("KitDressing")]
left = 0
for a in level:
    if a.get_class() == unreal.StaticMeshActor.static_class():
        c = a.static_mesh_component
        for i in range(c.get_num_materials()):
            m = c.get_material(i)
            if m and cache.get(m.get_path_name().split(".")[0]):
                left += 1
unreal.log("APPLY done before=%d after=%d added=%d instances=%d actors=%d slots=%d still_single=%d" % (
    before, len(level), len(added), len(names), comps, slots, left))
