"""Low and depleted battery icons of the weapon light: tinted copies of WeaponLightIMG, set in DT_Item and read by BP_WeaponLightAttachmentItem.

1. python <this file> <WeaponLightIMG.png exported from the editor> <folder>
2. set WEAPONLIGHT_FILES=<folder>
   UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
   (the texture import crashes in the pythonscript commandlet)
"""
import json
import os
import sys

NAMES = {"LowWeaponLightIMG": (1.9, 1.05, 0.25), "DepletedWeaponLightIMG": (1.9, 0.35, 0.3)}  # Same tints as the night vision goggles.
UI, ROW = "/Game/BORANAGA/UI", "WeaponLight"


def make(source, folder):
    import numpy as np
    from PIL import Image
    icon = np.asarray(Image.open(source).convert("RGBA")).astype(float)
    gray = icon[..., :3].mean(axis=2, keepdims=True)
    for name, tint in NAMES.items():
        x = icon.copy()
        x[..., :3] = np.clip((gray + 25) * tint, 0, 255)
        Image.fromarray(x.astype(np.uint8), "RGBA").save(os.path.join(folder, name + ".png"))


def install():
    import unreal
    E, D = unreal.EditorAssetLibrary, unreal.DataTableFunctionLibrary
    for name in NAMES:
        task = unreal.AssetImportTask()
        for key, value in (("filename", os.path.join(os.environ["WEAPONLIGHT_FILES"], name + ".png")), ("destination_path", UI),
                           ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        t = E.load_asset(UI + "/" + name)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        E.save_loaded_asset(t, False)

    table = E.load_asset("/Game/BORANAGA/DataTables/DT_Item")
    rows = json.loads(D.export_data_table_to_json_string(table))
    row = next(r for r in rows if r["Name"] == ROW)
    row["LowItemImage"], row["DepletedItemImage"] = ("/Script/Engine.Texture2D'%s/%s.%s'" % (UI, n, n) for n in NAMES)
    filled = D.fill_data_table_from_json_string(table, json.dumps(rows))
    after = json.loads(D.export_data_table_to_json_string(table))
    if not filled or after != rows:
        changed = [(a, b) for a, b in zip(rows, after) if a != b]
        unreal.log_error("SUP DT_Item not saved, other rows would change: %s" % changed)
        return
    E.save_loaded_asset(table, False)

    light = E.load_blueprint_class("/Game/BORANAGA/Items/BP_WeaponLightAttachmentItem")
    unreal.get_default_object(light).set_editor_property("item_data_table", table)
    E.save_asset("/Game/BORANAGA/Items/BP_WeaponLightAttachmentItem", False)
    unreal.log_warning("SUP weapon light icons installed")


if "WEAPONLIGHT_FILES" in os.environ:
    install()
else:
    make(sys.argv[1], sys.argv[2])
