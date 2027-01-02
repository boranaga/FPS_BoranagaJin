"""Imports RepairKitImg.png of cut_repair_icon.py. Run like make_repair_icon.py, with -ExecutePythonScript=<this file>. REPAIR_ICON is the folder."""
import os
import unreal

UI, NAME = "/Game/BORANAGA/UI", "RepairKitImg"
task = unreal.AssetImportTask()
for key, value in (("filename", os.path.join(os.environ["REPAIR_ICON"], NAME + ".png")), ("destination_path", UI), ("destination_name", NAME),
                   ("automated", True), ("replace_existing", True), ("replace_existing_settings", True), ("save", False)):
    task.set_editor_property(key, value)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
t = unreal.EditorAssetLibrary.load_asset(UI + "/" + NAME)
t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
t.set_editor_property("srgb", True)
unreal.EditorAssetLibrary.save_loaded_asset(t, False)
unreal.log_warning("DOORX icon %dx%d" % (t.blueprint_get_size_x(), t.blueprint_get_size_y()))
