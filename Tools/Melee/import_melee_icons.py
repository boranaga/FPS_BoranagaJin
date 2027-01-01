"""Imports the icons of cut_melee_icons.py. MELEE_ICONS is the folder. Needs the full editor:
UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen"""
import os
import unreal

UI = "/Game/BORANAGA/UI"
for name in ("CrowbarImg", "PipeWrenchImg"):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(os.environ["MELEE_ICONS"], name + ".png")), ("destination_path", UI), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("replace_existing_settings", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = unreal.EditorAssetLibrary.load_asset(UI + "/" + name)
    t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    t.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_loaded_asset(t, False)
    unreal.log_warning("MELEEX icon %s %dx%d" % (name, t.blueprint_get_size_x(), t.blueprint_get_size_y()))
unreal.SystemLibrary.quit_editor()
