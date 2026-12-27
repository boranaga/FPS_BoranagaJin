# Import the 8 map-kit pieces and place them in TestWorld_2 as in mapkit_plan.json.
# Creates new assets only and adds actors only (folder MapKit, tag MapKit). No other map is opened.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os, json, math

HERE = os.path.dirname(os.path.abspath(__file__))
FBX = os.path.join(HERE, "..", "SpaceProps", "fbx", "mapkit")
MAP = "/Game/LevelS/Jin/TestWorld_2"
DEST = "/Game/Fab/SpaceProps"
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def load(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as fh:
        return json.load(fh)


plan, kit = load("mapkit_plan.json"), load("kit.json")
for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)


def instance(name):
    m = unreal.load_asset("%s/Materials/MI_SP_%s" % (DEST, name))
    assert m, "missing material " + name
    return m


# glow colours the set did not have yet
for name, rgb, emit in (("Redlight", (1.0, 0.08, 0.04), 3.5), ("Whitelight", (0.85, 0.92, 1.0), 2.5)):
    if not eal.does_asset_exist("%s/Materials/MI_SP_%s" % (DEST, name)):
        mi = tools.create_asset("MI_SP_" + name, DEST + "/Materials", unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, unreal.load_asset(DEST + "/Materials/M_SP_Metal"))
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1))
        for p, v in (("Metallic", 0.0), ("Roughness", 0.4), ("Emissive", emit), ("Wear", 0.0)):
            mel.set_material_instance_scalar_parameter_value(mi, p, v)
        assert eal.save_loaded_asset(mi, False)
GLOW = {"amber": "Amber", "cyan": "Cyan", "green": "Green", "white": "Whitelight", "red": "Redlight"}

meshes, glow_slot = {}, {}
for name in sorted(kit):
    path = "%s/SM_SP_%s" % (DEST, name)
    if not eal.does_asset_exist(path):
        ui = unreal.FbxImportUI()
        ui.import_mesh = True
        ui.import_materials = False
        ui.import_textures = False
        ui.import_animations = False
        ui.import_as_skeletal = False
        ui.automated_import_should_detect_type = False
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        d = ui.static_mesh_import_data
        d.import_uniform_scale = 100.0  # the FBX arrives in metres
        d.combine_meshes = True
        d.auto_generate_collision = False
        d.generate_lightmap_u_vs = True
        task = unreal.AssetImportTask()
        task.filename = os.path.join(FBX, "SM_SP_%s.fbx" % name)
        task.destination_path = DEST
        task.destination_name = "SM_SP_" + name
        task.automated = True
        task.save = False
        task.options = ui
        tools.import_asset_tasks([task])
        sm = unreal.load_asset(path)
        assert sm, "import failed: " + name
        for i, m in enumerate(sm.static_materials):
            sm.set_material(i, instance(str(m.material_slot_name)[5:].capitalize()))
        sm.get_editor_property("body_setup").set_editor_property(
            "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        assert eal.save_loaded_asset(sm, False)
    sm = meshes[name] = unreal.load_asset(path)
    glow_slot[name] = [i for i, m in enumerate(sm.static_materials) if str(m.material_slot_name) == "M_SP_cyan"]
    b = sm.get_bounding_box()
    unreal.log("MAPKIT %s min=(%d,%d,%d) max=(%d,%d,%d) glow=%s" % (
        name, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z, glow_slot[name]))


def expected(p):
    """World bounds the Blender preview had for this placement."""
    c, s = math.cos(math.radians(p["yaw"])), math.sin(math.radians(p["yaw"]))
    pts = []
    for x, y, z in kit[p["piece"]]["v"]:
        x *= p["sx"]
        pts.append((p["loc"][0] + c * x - s * y, p["loc"][1] + s * x + c * y, p["loc"][2] + z * p["sz"]))
    return [min(q[i] for q in pts) for i in range(3)], [max(q[i] for q in pts) for i in range(3)]


assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level = actors.get_all_level_actors()
assert not [a for a in level if a.actor_has_tag("MapKit")], "already placed"
before, labels = len(level), []

for i, p in enumerate(plan):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*p["loc"]),
                                      unreal.Rotator(roll=0, pitch=0, yaw=p["yaw"]))
    c = a.static_mesh_component
    c.set_static_mesh(meshes[p["piece"]])
    for slot in glow_slot[p["piece"]]:
        c.set_material(slot, instance(GLOW[p["glow"]]))
    a.set_actor_scale3d(unreal.Vector(p["sx"], 1, p["sz"]))
    a.set_actor_label("MK_%03d_%s" % (i, p["piece"][3:]))
    a.set_folder_path("MapKit/%s/%s" % (p["theme"], p["piece"][3:]))
    a.set_editor_property("tags", [unreal.Name("MapKit")])
    if not p["collide"]:
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_cast_shadow(False)
    labels.append(a.get_actor_label())
assert unreal.EditorLoadingAndSavingUtils.save_current_level()

# ---- read back from disk and compare with the preview
assert unreal.EditorLoadingAndSavingUtils.load_map("/Engine/Maps/Entry")
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
level = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
bad = 0
for label, p in zip(labels, plan):
    origin, ext = level[label].get_actor_bounds(False)
    lo, hi = expected(p)
    got = [origin.x - ext.x, origin.y - ext.y, origin.z - ext.z, origin.x + ext.x, origin.y + ext.y, origin.z + ext.z]
    diff = max(abs(a - b) for a, b in zip(lo + hi, got))
    if diff > 6:
        bad += 1
        if bad <= 8:
            unreal.log("MAPKIT mismatch %s diff=%d" % (label, diff))
unreal.log("MAPKIT done before=%d after=%d placed=%d mismatched=%d" % (before, len(level), len(labels), bad))
