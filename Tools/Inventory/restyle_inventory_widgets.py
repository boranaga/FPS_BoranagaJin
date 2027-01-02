"""Gives the inventory widgets the look of the throwable weapon wheel and imports the item pictures without background.
set INVENTORY_ICONS=<output folder of cut_out_item_icons.py>   (optional, without it only the widgets change)
UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file> -unattended -nosplash -RenderOffscreen
"""
import os
import unreal

UI = "/Game/BORANAGA/UI/"


def Color(r, g, b, a):
    """The wheel draws its colors as screen values, but a brush takes linear ones."""
    linear = [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in (r, g, b)]
    return unreal.LinearColor(*linear, a)


CLEAR = Color(0, 0, 0, 0)
WHITE = Color(1, 1, 1, 1)
# Same values as RingColor, DividerColor and HighlightColor of UThrowableWeaponInventoryWidget.
RING = Color(0.035, 0.04, 0.048, 0.78)
DIVIDER = Color(0.6, 0.65, 0.7, 0.3)
HIGHLIGHT = Color(0.16, 0.42, 0.78, 0.55)
SECTION = Color(0, 0, 0, 0.25)
SLOT = Color(0.17, 0.19, 0.215, 0.8)
MOUNT = Color(0.05, 0.057, 0.067, 0.85)
POPUP = Color(0.035, 0.04, 0.048, 0.96)


def box(radius, line=DIVIDER, width=1.0, tint=WHITE):
    outline = unreal.SlateBrushOutlineSettings()
    outline.set_editor_property("corner_radii", unreal.Vector4(radius, radius, radius, radius))
    outline.set_editor_property("color", unreal.SlateColor(line))
    outline.set_editor_property("width", width)
    outline.set_editor_property("rounding_type", unreal.SlateBrushRoundingType.FIXED_RADIUS)
    brush = unreal.SlateBrush()
    brush.set_editor_property("draw_as", unreal.SlateBrushDrawType.ROUNDED_BOX)
    brush.set_editor_property("tint_color", unreal.SlateColor(tint))
    brush.set_editor_property("outline_settings", outline)
    return brush


def empty():
    brush = unreal.SlateBrush()
    brush.set_editor_property("draw_as", unreal.SlateBrushDrawType.NO_DRAW_TYPE)
    return brush


class Widget:
    def __init__(self, name):
        self.name = name
        self.asset = unreal.load_asset(UI + name)

    def find(self, child):
        found = unreal.find_object(None, "%s%s.%s:WidgetTree.%s" % (UI, self.name, self.name, child))
        if not found:
            raise RuntimeError("%s has no %s" % (self.name, child))
        return found

    def border(self, child, fill, radius=None, width=1.0):
        border = self.find(child)
        if radius is not None:
            border.set_editor_property("background", box(radius, width=width))
        border.set_editor_property("brush_color", fill)

    def count_text(self):
        text = self.find("TextItemQuantity")
        text.set_editor_property("color_and_opacity", unreal.SlateColor(WHITE))
        font = text.get_editor_property("font")
        font.set_editor_property("size", 15)
        text.set_editor_property("font", font)
        text.set_editor_property("shadow_offset", unreal.Vector2D(1, 1))
        text.set_editor_property("shadow_color_and_opacity", Color(0, 0, 0, 0.8))
        text.get_editor_property("slot").set_editor_property("padding", unreal.Margin(6, 0, 6, 3))

    def save(self):
        unreal.BlueprintEditorLibrary.compile_blueprint(self.asset)
        unreal.log("RESTYLE %s saved %s" % (self.name, unreal.EditorAssetLibrary.save_loaded_asset(self.asset, False)))


def restyle():
    # The slots that other widgets contain come first.
    for kind in ("Light", "Muzzle", "Optic"):
        w = Widget("WBP_WeaponAttachmentSlot_" + kind)
        # Drawn at half size inside the weapon slots.
        w.border("Border_42", MOUNT, 8, 2.0)
        w.save()

    w = Widget("WBP_InventorySlot")
    w.border("Border_42", SLOT, 4)
    w.count_text()
    w.save()
    for kind in ("", "_Rifle", "_Pistol", "_Shotgun"):
        w = Widget("WBP_WeaponInventorySlot" + kind)
        w.border("Border_42", SLOT, 4)
        w.count_text()
        if kind:
            for child in ("WBP_WeaponAttachmentSlot", "WBP_WeaponAttachmentSlot_Light", "WBP_WeaponAttachmentSlot_Muzzle", "WBP_WeaponAttachmentSlot_Optic"):
                mount = unreal.find_object(None, "%s%s.%s:WidgetTree.%s" % (UI, w.name, w.name, child))
                if mount:
                    mount.set_editor_property("color_and_opacity", WHITE)
        w.save()

    for name in ("WBP_InventoryUI", "WBP_WeaponInventoryUI"):
        w = Widget(name)
        w.border("Border_154", SECTION, 6)
        scroll = w.find("ScrollBox_43")
        bar = scroll.get_editor_property("widget_bar_style")
        for key, tint in (("normal_thumb_image", DIVIDER), ("hovered_thumb_image", HIGHLIGHT), ("dragged_thumb_image", HIGHLIGHT)):
            bar.set_editor_property(key, box(3, CLEAR, 0.0, tint))
        scroll.set_editor_property("widget_bar_style", bar)
        w.save()

    w = Widget("WBP_PlayerDisplay")
    w.border("BorderFrame", RING, 10)
    w.border("BorderBackGround", CLEAR)
    for child in ("ItemInventoryUIWidget", "PrimaryWeaponInventoryUIWidget"):
        w.find(child).set_editor_property("color_and_opacity", WHITE)
    w.save()

    w = Widget("WBP_ItemAction")
    button = w.find("ButtonItemAction")
    style = button.get_editor_property("widget_style")
    style.set_editor_property("normal", empty())
    style.set_editor_property("disabled", empty())
    style.set_editor_property("hovered", box(4, CLEAR, 0.0, HIGHLIGHT))
    style.set_editor_property("pressed", box(4, CLEAR, 0.0, Color(0.16, 0.42, 0.78, 0.8)))
    button.set_editor_property("widget_style", style)
    button.set_editor_property("background_color", WHITE)
    w.save()

    w = Widget("WBP_ItemTool")
    w.border("Border_ItemTool", POPUP, 6)
    w.border("Border_139", CLEAR)
    w.border("Border_218", CLEAR)
    w.border("Border_213", DIVIDER)
    w.save()


def import_icons(folder):
    for path in ("/Game/BORANAGA/UI/rifleimg", "/Game/BORANAGA/UI/shotgunimg", "/Game/BORANAGA/UI/pistolimg", "/Game/BORANAGA/UI/rpgimg",
                 "/Game/BORANAGA/UI/flaregunimg", "/Game/BORANAGA/UI/grenadeimg", "/Game/BORANAGA/UI/HeadgearIMG", "/Game/BORANAGA/UI/WeaponLightIMG",
                 "/Game/BORANAGA/UI/bandageimg", "/Game/BORANAGA/Weapons/Sniper/T_Icon_SniperRifle", "/Game/BORANAGA/Weapons/Flamethrower/T_Icon_Flamethrower"):
        package, name = path.rsplit("/", 1)
        task = unreal.AssetImportTask()
        for key, value in (("filename", os.path.join(folder, name + ".png")), ("destination_path", package), ("destination_name", name),
                           ("automated", True), ("replace_existing", True), ("replace_existing_settings", False), ("save", False)):
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = unreal.load_asset(path)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        texture.set_editor_property("compression_no_alpha", False)
        texture.set_editor_property("srgb", True)
        unreal.log("RESTYLE %s %dx%d saved %s" % (name, texture.blueprint_get_size_x(), texture.blueprint_get_size_y(), unreal.EditorAssetLibrary.save_loaded_asset(texture, False)))


restyle()
if os.environ.get("INVENTORY_ICONS"):
    import_icons(os.environ["INVENTORY_ICONS"])
unreal.SystemLibrary.quit_editor()
