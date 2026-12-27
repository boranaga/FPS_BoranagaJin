# Apply plan.json to TestWorld_2_v3 and make the materials it uses two-sided.
# Only adds actors (folder Dressing_Kits, tag KitDressing): nothing in the level is moved or removed.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os, json

HERE = os.path.dirname(os.path.abspath(__file__))
MAP = "/Game/LevelS/Jin/TestWorld_2_v3"
eal = unreal.EditorAssetLibrary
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
assert unreal.EditorLoadingAndSavingUtils.save_current_level()

# ---------------------------------------------------------------- materials that vanish from behind
masters = {}
for a in actors.get_all_level_actors():
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        if not c.static_mesh:
            continue
        for i in range(c.get_num_materials()):
            m = c.get_material(i)
            if m:
                base = m.get_base_material()
                masters[base.get_path_name().split(".")[0]] = base
for folder in ("/Game/Fab/QuaterniusSciFi/Materials", "/Game/Fab/VoxmillStation/Materials", "/Game/Fab/SpaceProps/Materials"):
    for path in eal.list_assets(folder, False):
        m = unreal.load_asset(path)
        if isinstance(m, unreal.Material):
            masters[path.split(".")[0]] = m
changed = 0
for path, m in sorted(masters.items()):
    if (path.startswith("/Game/") and not any(s in path for s in ("Weapon", "Landscape"))
            and not m.get_editor_property("two_sided")
            and m.get_editor_property("material_domain") == unreal.MaterialDomain.MD_SURFACE):
        m.set_editor_property("two_sided", True)
        unreal.MaterialEditingLibrary.recompile_material(m)
        assert eal.save_loaded_asset(m, False), "could not save " + path
        unreal.log("APPLY twosided " + path)
        changed += 1

# ---------------------------------------------------------------- read back from disk
assert unreal.EditorLoadingAndSavingUtils.load_map("/Engine/Maps/Entry")
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
level = actors.get_all_level_actors()
added = [a for a in level if a.actor_has_tag("KitDressing")]
missing = [a.get_actor_label() for a in added if not a.static_mesh_component.static_mesh]
unreal.log("APPLY done before=%d after=%d added=%d missing_mesh=%d materials=%d" % (
    before, len(level), len(added), len(missing), changed))
