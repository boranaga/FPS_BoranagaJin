"""Assets of the repair system: sounds, ghost material, repair kit item, pickup and data. Run headless with the editor closed:
set REPAIR_SOUNDS=<folder of make_repair_sounds.py>
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
Safe to run again.
make_repair_icon.py has to run first."""
import json
import os
import unreal

E = unreal.EditorAssetLibrary
D = unreal.DataTableFunctionLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
ITEMS = "/Game/BORANAGA/Items"
SOUND = "/Game/BORANAGA/Sound/Repair"
ICON = "/Game/BORANAGA/UI/RepairKitImg"  # of make_repair_icon.py
say = lambda text: unreal.log_warning("DOORX " + text)


def cls(path):
    c = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    assert c, path
    return c


# --- sounds
if not E.does_asset_exist(SOUND + "/SA_Repair"):
    assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", SOUND + "/SA_Repair")
SA = E.load_asset(SOUND + "/SA_Repair")
a = SA.get_editor_property("attenuation")
a.set_editor_property("attenuation_shape_extents", unreal.Vector(150.0, 0.0, 0.0))
a.set_editor_property("falloff_distance", 1500.0)
SA.set_editor_property("attenuation", a)
E.save_loaded_asset(SA, False)
like = E.load_asset("/Game/BORANAGA/Sound/Door/Clips/SW_Door_Open")
for name in ("SW_Repair_Work", "SW_Repair_Done"):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(os.environ["REPAIR_SOUNDS"], name + ".wav")), ("destination_path", SOUND),
                       ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    T.import_asset_tasks([task])
    wave = E.load_asset(SOUND + "/" + name)
    wave.set_editor_property("attenuation_settings", SA)
    wave.set_editor_property("sound_class_object", like.get_editor_property("sound_class_object"))
    E.save_loaded_asset(wave, False)
    say("sound %s %.2f s class %s" % (name, wave.get_editor_property("duration"), wave.get_editor_property("sound_class_object")))

# --- the shape of what is missing
GHOST = "/Game/BORANAGA/Objects/Repair/M_RepairGhost"
if not E.does_asset_exist(GHOST):
    m = T.create_asset("M_RepairGhost", GHOST.rsplit("/", 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    P = unreal.MaterialProperty
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    color = M.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -600, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(0.9, 0.5, 0.1, 1))
    # As bright as the picture around it, whatever the exposure is.
    glow = M.create_material_expression(m, unreal.MaterialExpressionEyeAdaptationInverse, -300, 0)
    assert M.connect_material_expressions(color, "", glow, "")
    edge = M.create_material_expression(m, unreal.MaterialExpressionFresnel, -600, 250)
    edge.set_editor_property("exponent", 3.0)
    edge.set_editor_property("base_reflect_fraction", 0.0)
    place = M.create_material_expression(m, unreal.MaterialExpressionWorldPosition, -600, 520)
    strength = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 420)
    strength.set_editor_property("parameter_name", "Opacity")
    strength.set_editor_property("default_value", 0.5)
    # Thin lines every 8 cm keep the room behind it visible.
    both = M.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 300)
    both.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    pins = []
    for pin_name in ("Edge", "Strength", "Place"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pin_name)
        pins.append(pin)
    both.set_editor_property("inputs", pins)
    both.set_editor_property("code", "float Line = smoothstep(0.84, 0.92, abs(frac(Place.z / 8.0) * 2.0 - 1.0)); return saturate(Strength * (0.08 + 0.4 * Line + 0.6 * Edge));")
    assert M.connect_material_expressions(edge, "", both, "Edge") and M.connect_material_expressions(strength, "", both, "Strength") and M.connect_material_expressions(place, "", both, "Place")
    assert M.connect_material_property(glow, "", P.MP_EMISSIVE_COLOR) and M.connect_material_property(both, "", P.MP_OPACITY)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)

# --- item and pickup, from the battery
ITEM, PICKUP = ITEMS + "/BP_RepairKitItem", ITEMS + "/ItemPickUp/BP_PickUp_RepairKit"
for source, target in ((ITEMS + "/BP_BatteryItem", ITEM), (ITEMS + "/ItemPickUp/BP_PickUp_Battery", PICKUP)):
    if not E.does_asset_exist(target):
        assert E.duplicate_asset(source, target)
bp = E.load_asset(ITEM)
unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.load_class(None, "/Script/FPS_BoranagaJin.RepairKitItem"))
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
item, pickup = unreal.get_default_object(cls(ITEM)), unreal.get_default_object(cls(PICKUP))
name = type(item.get_editor_property("item_name")).ITEM_NAME_REPAIR_KIT
item.set_editor_property("item_name", name)
item.set_editor_property("item_id", "RepairKit")
item.set_editor_property("item_pick_up_class", cls(PICKUP))
pickup.set_editor_property("item_class", cls(ITEM))
pickup.set_editor_property("item_name", name)
mesh = E.load_asset("/Game/Fab/SpaceProps/SM_SP_RepairKit")
body = next(c for c in pickup.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "IntactMesh")
body.set_editor_property("static_mesh", mesh)
body.set_editor_property("override_materials", [])
body.set_editor_property("relative_scale3d", unreal.Vector(0.8, 0.8, 0.8))
pickup.set_editor_property("repairable", False)
for path in (ITEM, PICKUP):
    E.save_asset(path, False)

# --- data table row and random spawn
table = E.load_asset("/Game/BORANAGA/DataTables/DT_Item")
rows = json.loads(D.export_data_table_to_json_string(table))
if not any(r["Name"] == "RepairKit" for r in rows):
    before = json.dumps(rows)
    rows.append(dict(next(r for r in rows if r["Name"] == "Battery"), Name="RepairKit", ItemName="ItemName_RepairKit",
                     ItemImage="/Script/Engine.Texture2D'%s.RepairKitImg'" % ICON if E.does_asset_exist(ICON) else "None"))
    assert D.fill_data_table_from_json_string(table, json.dumps(rows))
    after = json.loads(D.export_data_table_to_json_string(table))
    for want, got in zip(json.loads(before), after):
        for key in want:
            # Dummy2 has an item name that no longer exists. The import turns it into the base item.
            assert got.get(key) == want[key] or want[key] == "(INVALID)", (want["Name"], key, got.get(key), want[key])
    E.save_loaded_asset(table, False)
config = E.load_asset(ITEMS + "/Spawn/DA_ItemSpawnConfig_Default")
pool = list(config.get_editor_property("item_pool"))
if not any("BP_RepairKitItem" in str(i.get_editor_property("item_class")) for i in pool):
    entry = next(i for i in pool if "BP_BandageItem" in str(i.get_editor_property("item_class"))).copy()
    entry.set_editor_property("item_class", cls(ITEM))
    pool.append(entry)
    config.set_editor_property("item_pool", pool)
    E.save_loaded_asset(config, False)
say("done")
