"""Everything of the melee weapons that is not C++: sounds, data, Blueprints, input keys, random spawn and widgets. Run headless with the editor closed:
set MELEE_SOUNDS=<folder of make_melee_sounds.py>
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
import_melee_icons.py has to run first. Safe to run again; rows of DT_MeleeWeapon that exist are kept."""
import json
import os
import unreal

E = unreal.EditorAssetLibrary
D = unreal.DataTableFunctionLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
W = "/Game/BORANAGA/Weapons"
ROOT, SOUND, DATA, INPUT, UI = W + "/Melee", "/Game/BORANAGA/Sound/Melee", "/Game/BORANAGA/DataTables", "/Game/BORANAGA/Input", "/Game/BORANAGA/UI"
OLD_INPUT = "/Game/Inputs/InputActions/Weapon/"
NAMES = {"Crowbar": "ITEM_NAME_CROWBAR", "PipeWrench": "ITEM_NAME_PIPE_WRENCH"}


def say(text):
    unreal.log_warning("MELEEX " + text)


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


def cls(path):
    c = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    assert c, path
    return c


def ref(path):
    asset = load(path)
    return "%s'%s'" % (asset.get_class().get_path_name(), asset.get_path_name())


# --- sounds
if not E.does_asset_exist(SOUND + "/SA_Melee"):
    assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", SOUND + "/SA_Melee")
SA = load(SOUND + "/SA_Melee")
a = SA.get_editor_property("attenuation")
a.set_editor_property("attenuation_shape_extents", unreal.Vector(150.0, 0.0, 0.0))
a.set_editor_property("falloff_distance", 2500.0)
SA.set_editor_property("attenuation", a)
E.save_loaded_asset(SA, False)
like = load("/Game/BORANAGA/Sound/Door/Clips/SW_Door_Open")
for name in ("Equip", "Swing_Crowbar", "Swing_PipeWrench", "Flesh", "Hard", "Immune", "Block", "GuardBreak"):
    name = "SW_Melee_" + name
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(os.environ["MELEE_SOUNDS"], name + ".wav")), ("destination_path", SOUND), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    T.import_asset_tasks([task])
    wave = load(SOUND + "/" + name)
    wave.set_editor_property("attenuation_settings", SA)
    wave.set_editor_property("sound_class_object", like.get_editor_property("sound_class_object"))
    E.save_loaded_asset(wave, False)

# --- DT_MeleeWeapon
TABLE = DATA + "/DT_MeleeWeapon"
if not E.does_asset_exist(TABLE):
    factory = unreal.DataTableFactory()
    factory.set_editor_property("struct", unreal.MeleeWeaponData.static_struct())
    T.create_asset("DT_MeleeWeapon", DATA, unreal.DataTable, factory)
table = load(TABLE)
rows = json.loads(D.export_data_table_to_json_string(table))
VALUES = {
    "Crowbar": {"GripPoint": {"X": -17.0, "Y": 0.0, "Z": 1.8}},
    "PipeWrench": {"GripPoint": {"X": -15.0, "Y": 0.0, "Z": 2.0}, "WindUpTime": 0.3, "HitTime": 0.12, "RecoveryTime": 0.58, "Reach": 155.0, "EnemyDamage": 25.0,
                   "ObjectDamage": 60.0, "StaggerPower": 2.0, "PushSpeed": 400.0, "StaminaCost": 150.0, "BlockDamageReduction": 0.85, "BlockStaminaCost": 100.0,
                   "GuardMoveSpeed": 0.5, "HitPause": 0.07, "HitCameraShakeScale": 1.0},
}
for name, values in VALUES.items():
    if any(r["Name"] == name for r in rows):
        continue
    row = {"Name": name, "Mesh": ref("/Game/Fab/SpaceProps/SM_SP_" + name), "EquipSound": ref(SOUND + "/SW_Melee_Equip"),
           "SwingSound": ref(SOUND + "/SW_Melee_Swing_" + name), "FleshHitSound": ref(SOUND + "/SW_Melee_Flesh"), "HardHitSound": ref(SOUND + "/SW_Melee_Hard"),
           "ImmuneHitSound": ref(SOUND + "/SW_Melee_Immune"), "BlockSound": ref(SOUND + "/SW_Melee_Block"), "GuardBreakSound": ref(SOUND + "/SW_Melee_GuardBreak"),
           "SparkEffect": ref("/Game/BORANAGA/Effect/Light/NS_LightSpark"), "HitCameraShakeScale": 0.6,
           "HitCameraShake": "/Script/Engine.BlueprintGeneratedClass'/Game/BORANAGA/CamShake/BP_WeaponCamShake_Pistol.BP_WeaponCamShake_Pistol_C'"}
    row.update(values)
    rows.append(row)
assert D.fill_data_table_from_json_string(table, json.dumps(rows))
for r in json.loads(D.export_data_table_to_json_string(table)):
    say("row %s" % r)
    for key, value in VALUES[r["Name"]].items():
        assert r[key] == value or isinstance(value, dict) or abs(r[key] - value) < 1e-4, (key, r[key])
E.save_loaded_asset(table, False)

# --- DT_Item
table = load(DATA + "/DT_Item")
rows = json.loads(D.export_data_table_to_json_string(table))
before = json.dumps(rows)
for name in NAMES:
    if not any(r["Name"] == name for r in rows):
        rows.append({"Name": name, "ItemName": "ItemName_" + name, "ItemImage": ref("%s/%sImg" % (UI, name)), "DepletedItemImage": "None", "LowItemImage": "None", "SlotQuantity": 1})
if json.dumps(rows) != before:
    assert D.fill_data_table_from_json_string(table, json.dumps(rows))
    for want, got in zip(json.loads(before), json.loads(D.export_data_table_to_json_string(table))):
        for key in want:
            assert got.get(key) == want[key] or want[key] == "(INVALID)", (want["Name"], key, got.get(key), want[key])
    E.save_loaded_asset(table, False)

# --- input keys
def action(name):
    if not E.does_asset_exist(INPUT + "/" + name):
        assert E.save_loaded_asset(T.create_asset(name, INPUT, unreal.InputAction, unreal.InputAction_Factory()), False)
    return load(INPUT + "/" + name)


slot6, quick = action("IA_SwitchSlot_6"), action("IA_QuickMelee")
imc = load(INPUT + "/IMC_Weapons")
mappings = list(imc.get_editor_property("default_key_mappings").get_editor_property("mappings"))
for target, key_text, row in ((slot6, "Six", "Slot6"), (quick, "C", "QuickMelee")):
    if any(m.get_editor_property("action") == target for m in mappings):
        continue
    like = next(m for m in mappings if m.get_editor_property("action").get_name() == "IA_SwitchSlot_5").get_editor_property("player_mappable_key_settings")
    settings = unreal.new_object(like.get_class(), imc)
    settings.set_editor_property("name", row)
    settings.set_editor_property("display_name", row)
    key = unreal.Key()
    key.import_text(key_text)
    entry = unreal.EnhancedActionKeyMapping()
    entry.set_editor_property("action", target)
    entry.set_editor_property("key", key)
    entry.set_editor_property("setting_behavior", unreal.PlayerMappableKeySettingBehaviors.OVERRIDE_SETTINGS)
    entry.set_editor_property("player_mappable_key_settings", settings)
    mappings.append(entry)
data = imc.get_editor_property("default_key_mappings")
data.set_editor_property("mappings", mappings)
imc.set_editor_property("default_key_mappings", data)
E.save_loaded_asset(imc, False)
for m in list(imc.get_editor_property("default_key_mappings").get_editor_property("mappings"))[-2:]:
    say("key %s %s" % (m.get_editor_property("action").get_name(), m.get_editor_property("key").export_text()))

PLAYER = "/Game/BORANAGA/Character/BP_PlayerCharacter"
inventory = unreal.get_default_object(cls(PLAYER)).get_component_by_class(unreal.InventorySystemComponent)
inventory.set_editor_property("quick_slot6_action", slot6)
inventory.set_editor_property("quick_melee_action", quick)
E.save_asset(PLAYER, False)

# --- weapon and pickup Blueprints
for name, item_name in NAMES.items():
    WEAPON, PICKUP = "%s/BP_Melee_%s" % (ROOT, name), "%s/PickUp/BP_PickUp_%s" % (W, name)
    if not E.does_asset_exist(WEAPON):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.MeleeWeapon)
        T.create_asset("BP_Melee_" + name, ROOT, unreal.Blueprint, factory)
    if not E.does_asset_exist(PICKUP):
        assert E.duplicate_asset(W + "/PickUp/BP_PickUp_Flare", PICKUP)
    weapon, pickup = unreal.get_default_object(cls(WEAPON)), unreal.get_default_object(cls(PICKUP))
    flash = unreal.get_default_object(cls(W + "/ThrowableWeapon/BP_Flashbang"))
    for key, value in (("item_name", getattr(type(weapon.get_editor_property("item_name")), item_name)), ("item_id", name), ("item_pick_up_class", cls(PICKUP)),
                       ("item_data_table", flash.get_editor_property("item_data_table")), ("melee_data_table", load(TABLE)),
                       ("rarity", unreal.ItemRarity.UNCOMMON if name == "PipeWrench" else unreal.ItemRarity.COMMON), ("input_mapping_context", imc), ("attack_action", load(OLD_INPUT + "IA_LeftSingleShot")), ("guard_action", load(OLD_INPUT + "IA_RightSingleShot"))):
        weapon.set_editor_property(key, value)
    # Shown in the editor. The game takes it from the data table.
    next(c for c in weapon.get_components_by_class(unreal.StaticMeshComponent)).set_editor_property("static_mesh", load("/Game/Fab/SpaceProps/SM_SP_" + name))
    pickup.set_editor_property("item_class", cls(WEAPON))
    pickup.set_editor_property("item_name", getattr(type(pickup.get_editor_property("item_name")), item_name))
    pickup.set_editor_property("num_ammo", 1)
    for c in pickup.get_components_by_class(unreal.StaticMeshComponent):
        say("pickup mesh %s %s" % (c.get_name(), c.get_editor_property("static_mesh")))
    body = next(c for c in pickup.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "IntactMesh")
    body.set_editor_property("static_mesh", load("/Game/Fab/SpaceProps/SM_SP_" + name))
    body.set_editor_property("override_materials", [])
    body.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
    body.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
    for path in (WEAPON, PICKUP):
        unreal.BlueprintEditorLibrary.compile_blueprint(load(path))
        E.save_asset(path, False)

# --- random spawn
config = load("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default")
pool = list(config.get_editor_property("item_pool"))
for name in NAMES:
    if not any("BP_Melee_" + name in str(i.get_editor_property("item_class")) for i in pool):
        entry = next(i for i in pool if "BP_BandageItem" in str(i.get_editor_property("item_class"))).copy()
        entry.set_editor_property("item_class", cls("%s/BP_Melee_%s" % (ROOT, name)))
        pool.append(entry)
config.set_editor_property("item_pool", pool)
E.save_loaded_asset(config, False)

# --- widgets
L = unreal.EditorUtilityLibrary


def find(name, child):
    return unreal.find_object(None, "%s/%s.%s:WidgetTree.%s" % (UI, name, name, child))


def add(name, child, widget_class, parent):
    bp = load(UI + "/" + name)
    if not find(name, child):
        L.add_source_widget(bp, widget_class, child, parent)
    assert find(name, child), child
    return find(name, child)


def copy_slot(target, source, keys):
    for key in keys:
        target.get_editor_property("slot").set_editor_property(key, source.get_editor_property("slot").get_editor_property(key))


spacer = add("WBP_QuickSlot", "Spacer_3", unreal.Spacer, "HorizontalBox_43")
spacer.set_editor_property("size", find("WBP_QuickSlot", "Spacer_2").get_editor_property("size"))
copy_slot(spacer, find("WBP_QuickSlot", "Spacer_2"), ("padding", "size", "horizontal_alignment", "vertical_alignment"))
entry = add("WBP_QuickSlot", "QuickSlot6", cls(UI + "/WBP_QuickSlotEntry"), "HorizontalBox_43")
copy_slot(entry, find("WBP_QuickSlot", "QuickSlot5"), ("padding", "size", "horizontal_alignment", "vertical_alignment"))
box = find("WBP_QuickSlot", "SizeBox_251")
for key in ("width_override", "height_override", "override_width_override", "min_desired_width", "max_desired_width"):
    try:
        say("box %s %s" % (key, box.get_editor_property(key)))
    except Exception:
        pass
say("box slot %s" % box.get_editor_property("slot").get_editor_property("layout_data").export_text())
load(UI + "/WBP_PlayerDisplay")
# Only the first time: Tools/Inventory/fit_inventory_slots.py sets the sizes afterwards.
if not find("WBP_PlayerDisplay", "MeleeWeaponInventoryUIWidget"):
    head = find("WBP_PlayerDisplay", "HeadgearInventoryUIWidget")
    slots = add("WBP_PlayerDisplay", "MeleeWeaponInventoryUIWidget", cls(UI + "/WBP_InventoryUI"), "VerticalBox_115")
    copy_slot(slots, head, ("padding", "size", "horizontal_alignment", "vertical_alignment"))
    slots.set_editor_property("color_and_opacity", head.get_editor_property("color_and_opacity"))
for child in ("ItemInventoryUIWidget", "SecondaryWeaponInventoryUIWidget", "HeadgearInventoryUIWidget", "MeleeWeaponInventoryUIWidget"):
    widget = find("WBP_PlayerDisplay", child)
    say("slot %s in %s, %s" % (child, widget.get_parent().get_name(), widget.get_editor_property("slot").get_editor_property("padding").export_text()))
for name in ("WBP_QuickSlot", "WBP_PlayerDisplay"):
    unreal.BlueprintEditorLibrary.compile_blueprint(load(UI + "/" + name))
    say("%s saved %s" % (name, E.save_loaded_asset(load(UI + "/" + name), False)))
say("DONE")
