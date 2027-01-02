"""Imports the icons that only the throwable weapon wheel uses (Docs/ThrowableWeaponWheel.md).
python make_flashbang_icon.py <folder>/GrenadeWheelImg.png Grenade
python make_flashbang_icon.py <folder>/SmokeGrenadeWheelImg.png SmokeGrenade
set WHEEL_ICONS=<folder>
UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
"""
import os
import unreal

UI = "/Game/BORANAGA/UI"
for name in ("GrenadeWheelImg", "SmokeGrenadeWheelImg"):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(os.environ["WHEEL_ICONS"], name + ".png")), ("destination_path", UI), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = unreal.EditorAssetLibrary.load_asset(UI + "/" + name)
    t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    t.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_loaded_asset(t, False)
    unreal.log_warning("WHEEL icon %s %dx%d" % (name, t.blueprint_get_size_x(), t.blueprint_get_size_y()))
unreal.SystemLibrary.quit_editor()
