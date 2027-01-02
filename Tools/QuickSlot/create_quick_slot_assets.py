"""Imports the quick slot icons, makes the silhouette material and fills in WBP_QuickSlot.
Icons: run make_quick_slot_icons.py first. Give its output folder in the environment variable QUICKSLOT_ICONS.
UnrealEditor-Cmd <project> -run=pythonscript -script=<this file>
"""
import os
import unreal

FOLDER = "/Game/BORANAGA/UI/QuickSlot"
WIDGET = "/Game/BORANAGA/UI/WBP_QuickSlot"
ICONS = {
    "Rifle": "RIFLE", "ShotGun": "SHOT_GUN", "RocketLauncher": "ROCKET_LAUNCHER", "SniperRifle": "SNIPER_RIFLE",
    "Flamethrower": "FLAMETHROWER", "Pistol": "PISTOL", "FlareGun": "FLARE_GUN", "Grenade": "GRENADE",
    "SmokeGrenade": "SMOKE_GRENADE", "Flashbang": "FLASHBANG", "Molotov": "MOLOTOV", "Flare": "FLARE",
    "ChemLight": "CHEM_LIGHT", "FlashLight": "FLASH_LIGHT", "Crowbar": "CROWBAR", "PipeWrench": "PIPE_WRENCH",
}
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary


def save(asset):
    unreal.log("QUICKSLOT saved %s %s" % (asset.get_path_name(), assets.save_loaded_asset(asset, False)))


# The Interchange importer needs the editor window, which a commandlet does not have.
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.PNG 0")
textures = {}
for name in ICONS:
    task = unreal.AssetImportTask()
    task.filename = os.path.join(os.environ["QUICKSLOT_ICONS"], "T_QuickSlot_%s.png" % name)
    task.destination_path = FOLDER
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = unreal.load_asset("%s/T_QuickSlot_%s" % (FOLDER, name))
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN0)
    texture.set_editor_property("power_of_two_mode", unreal.TexturePowerOfTwoSetting.NONE)
    texture.set_editor_property("srgb", True)
    save(texture)
    textures[name] = texture

path = FOLDER + "/M_QuickSlotSilhouette"
# The widget class holds the material, so an existing one cannot be rebuilt here. Delete the asset first to do that.
if assets.does_asset_exist(path):
    material = unreal.load_asset(path)
else:
    material = tools.create_asset("M_QuickSlotSilhouette", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    icon = edit.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D, -600, 100)
    icon.set_editor_property("parameter_name", "Icon")
    icon.set_editor_property("texture", textures["Rifle"])
    white = edit.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -600, -100)
    white.set_editor_property("constant", unreal.LinearColor(1, 1, 1, 1))
    edit.connect_material_property(white, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.connect_material_property(icon, "A", unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(material)
    save(material)

blueprint = unreal.load_asset(WIDGET)
# The old slot row is not drawn any more. It stays in the widget, hidden.
row = unreal.find_object(None, WIDGET + ".WBP_QuickSlot:WidgetTree.SizeBox_251")
if row:
    row.set_visibility(unreal.SlateVisibility.COLLAPSED)
defaults = unreal.get_default_object(unreal.load_class(None, WIDGET + ".WBP_QuickSlot_C"))
# unreal.ItemName is the actor AItemName, so take the enum from an item.
ItemName = type(unreal.get_default_object(unreal.load_class(None, "/Game/BORANAGA/Items/BP_BandageItem.BP_BandageItem_C")).get_editor_property("item_name"))
defaults.set_editor_property("item_icons", {getattr(ItemName, "ITEM_NAME_" + key): textures[name] for name, key in ICONS.items()})
defaults.set_editor_property("silhouette_material", material)
unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
defaults = unreal.get_default_object(unreal.load_class(None, WIDGET + ".WBP_QuickSlot_C"))
unreal.log("QUICKSLOT icons %d material %s style %s" % (len(defaults.get_editor_property("item_icons")),
    defaults.get_editor_property("silhouette_material").get_name(), defaults.get_editor_property("style")))
save(blueprint)
