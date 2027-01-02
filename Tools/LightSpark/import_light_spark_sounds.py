"""Imports the output of make_light_spark_sounds.py, environment variable LIGHT_SOUNDS = its folder. Run like create_light_spark_effects.py."""
import os
import unreal

E = unreal.EditorAssetLibrary
SND = "/Game/BORANAGA/Sound/Light"
near = SND + "/SA_LightSpark"
if not E.does_asset_exist(near):
    assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", near)
    asset = E.load_asset(near)
    a = asset.get_editor_property("attenuation")
    a.set_editor_property("attenuation_shape_extents", unreal.Vector(100.0, 0.0, 0.0))
    a.set_editor_property("falloff_distance", 1400.0)
    asset.set_editor_property("attenuation", a)
    E.save_loaded_asset(asset, False)
for i in (1, 2, 3):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(os.environ["LIGHT_SOUNDS"], "SW_Light_Spark%d.wav" % i)
    task.destination_path, task.destination_name = SND, "SW_Light_Spark%d" % i
    task.automated = task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = E.load_asset("%s/SW_Light_Spark%d" % (SND, i))
    wave.set_editor_property("attenuation_settings", E.load_asset(near))
    wave.set_editor_property("sound_class_object", E.load_asset("/Game/BORANAGA/Sound/Settings/SC_SFX"))
    E.save_loaded_asset(wave, False)
unreal.log_warning("SPARKSND done")
