"""Imports the output of make_gas_sounds.py, environment variable GAS_SOUNDS = its folder. AGasPipe loads the two waves itself.
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -nullrhi
Distances and concurrency are only set when the asset is created, so tuning in the editor survives."""
import os
import unreal

E = unreal.EditorAssetLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
SND = "/Game/BORANAGA/Sound/Gas"
# name: full volume within, silent after that much more (cm), how it falls off, volume, loops at the same time.
# Most pipes hang 2 to 3 m from the ears, so the flow falls off evenly instead of fading away at the first step.
LINEAR, NATURAL = unreal.AttenuationDistanceModel.LINEAR, unreal.AttenuationDistanceModel.NATURAL_SOUND
SOUNDS = {"Flow": (80.0, 520.0, LINEAR, 0.45, 3), "Leak": (100.0, 1900.0, NATURAL, 1.2, 5)}
for name, (inner, falloff, model, volume, count) in SOUNDS.items():
    near = SND + "/SA_Gas" + name
    if not E.does_asset_exist(near):
        assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", near)
        asset = E.load_asset(near)
        a = asset.get_editor_property("attenuation")
        a.set_editor_property("attenuation_shape_extents", unreal.Vector(inner, 0.0, 0.0))
        a.set_editor_property("falloff_distance", falloff)
        a.set_editor_property("distance_algorithm", model)
        asset.set_editor_property("attenuation", a)
        E.save_loaded_asset(asset, False)
    many = SND + "/SCon_Gas" + name
    if not E.does_asset_exist(many):
        assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SCon_Door", many)
        asset = E.load_asset(many)
        c = asset.get_editor_property("concurrency")
        c.set_editor_property("max_count", count)
        c.set_editor_property("limit_to_owner", False)
        c.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
        c.set_editor_property("retrigger_time", 0.0)
        c.set_editor_property("volume_scale", 0.85)
        asset.set_editor_property("concurrency", c)
        E.save_loaded_asset(asset, False)
    task = unreal.AssetImportTask()
    task.filename = os.path.join(os.environ["GAS_SOUNDS"], "SW_Gas_%s.wav" % name)
    task.destination_path, task.destination_name = SND, "SW_Gas_" + name
    task.automated = task.replace_existing = True
    task.save = False
    T.import_asset_tasks([task])
    wave = E.load_asset(SND + "/SW_Gas_" + name)
    wave.set_editor_property("attenuation_settings", E.load_asset(near))
    wave.set_editor_property("concurrency_set", {E.load_asset(many)})
    wave.set_editor_property("sound_class_object", E.load_asset("/Game/BORANAGA/Sound/Settings/SC_SFX"))
    wave.set_editor_property("looping", True)
    wave.set_editor_property("volume", volume)
    E.save_loaded_asset(wave, False)
    a = E.load_asset(near).get_editor_property("attenuation")
    unreal.log_warning("GASSND %s: %.1f s, %s, falloff %.0f" % (name, wave.get_editor_property("duration"), a.get_editor_property("distance_algorithm"), a.get_editor_property("falloff_distance")))
unreal.log_warning("GASSND done")
