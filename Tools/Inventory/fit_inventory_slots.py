"""Sizes the inventory panels so that every slot is visible without scrolling.

The one-slot panels and the secondary weapon panel take the height of their slots, the item panel takes the rest.
Three rows just fit. For every further row of 5 slots make FRAME_HEIGHT 104 larger.

UnrealEditor-Cmd <project> -run=pythonscript -script=<this file>
"""
import unreal

UI = "/Game/BORANAGA/UI/"
FRAME_HEIGHT = 920.0


def widget(blueprint, name):
    found = unreal.find_object(None, "%s%s.%s:WidgetTree.%s" % (UI, blueprint, blueprint, name))
    if not found:
        raise RuntimeError("%s has no %s" % (blueprint, name))
    return found


def set_rule(target, rule):
    size = unreal.SlateChildSize()
    size.set_editor_property("size_rule", rule)
    size.set_editor_property("value", 1.0)
    target.slot.set_editor_property("size", size)


def finish(blueprint):
    asset = unreal.load_asset(UI + blueprint)
    unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    unreal.log("FIT %s saved %s" % (blueprint, unreal.EditorAssetLibrary.save_loaded_asset(asset, False)))


for name in ("WBP_InventoryUI", "WBP_WeaponInventoryUI"):
    unreal.load_asset(UI + name)
    # Both boxes are empty and only held space above the slots.
    for box in ("BoxFilters", "BoxHotbar"):
        if widget(name, box).get_children_count() == 0:
            set_rule(widget(name, box), unreal.SlateSizeRule.AUTOMATIC)
    finish(name)

unreal.load_asset(UI + "WBP_PlayerDisplay")
set_rule(widget("WBP_PlayerDisplay", "ItemInventoryUIWidget"), unreal.SlateSizeRule.FILL)
for name in ("SecondaryWeaponInventoryUIWidget", "HeadgearInventoryUIWidget", "MeleeWeaponInventoryUIWidget"):
    set_rule(widget("WBP_PlayerDisplay", name), unreal.SlateSizeRule.AUTOMATIC)
frame = widget("WBP_PlayerDisplay", "BorderFrame").slot
frame.set_size(unreal.Vector2D(frame.get_size().x, FRAME_HEIGHT))
finish("WBP_PlayerDisplay")
