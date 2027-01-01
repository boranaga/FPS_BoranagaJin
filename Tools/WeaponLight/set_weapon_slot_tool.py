"""Gives the weapon slots of the inventory the item menu, which UWeaponInventorySlotWidget opens only to swap the battery of a mounted light.
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended
"""
import unreal

E, UI = unreal.EditorAssetLibrary, "/Game/BORANAGA/UI/"
tool = E.load_blueprint_class(UI + "WBP_ItemTool")
for path in E.list_assets("/Game/BORANAGA/UI", True):
    name = path.rsplit(".", 1)[1]
    if not name.startswith("WBP_WeaponInventorySlot") or name.endswith("_C"):
        continue
    slot = unreal.get_default_object(E.load_blueprint_class(path.rsplit(".", 1)[0]))
    if slot.get_editor_property("item_tool_widget_class") != tool:
        slot.set_editor_property("item_tool_widget_class", tool)
        E.save_asset(path.rsplit(".", 1)[0], False)
    unreal.log("SUP %s %s %s" % (name, slot.get_class().get_name(), slot.get_editor_property("item_tool_widget_class").get_name()))
