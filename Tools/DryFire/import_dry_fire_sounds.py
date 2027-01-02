"""Imports the sounds of make_dry_fire_sounds.py. Run headless with the editor closed:
set DRY_FIRE_SOUNDS=<folder of make_dry_fire_sounds.py>
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended
AWeapon and AThrowableWeapon load them by path. Safe to run again."""
import os
import unreal

E = unreal.EditorAssetLibrary
SFX = E.load_asset("/Game/BORANAGA/Sound/Settings/SC_SFX")
assert SFX
for folder, name in (("Weapon", "SW_Weapon_DryFire"), ("Throwable/Clips", "SW_Throwable_Empty")):
    path = "/Game/BORANAGA/Sound/" + folder
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(os.environ["DRY_FIRE_SOUNDS"], name + ".wav")), ("destination_path", path), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = E.load_asset(path + "/" + name)
    assert wave, name
    # The volume settings of the game follow the sound class. No attenuation: only the player who holds the weapon hears it.
    wave.set_editor_property("sound_class_object", SFX)
    assert E.save_loaded_asset(wave, False)
    unreal.log_warning("DRYX %s %.2f s %s" % (wave.get_path_name(), wave.get_editor_property("duration"), wave.get_editor_property("sound_class_object")))
