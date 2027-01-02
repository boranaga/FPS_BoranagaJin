# Makes BP_AutomaticDoor_* from the existing door Blueprints: same meshes, movement and sounds, parent class AAutomaticDoor.
# Run in the editor: UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
# Existing BP_AutomaticDoor_* are left alone.
import unreal

DIR = "/Game/BORANAGA/Objects/Door/"
assets = unreal.EditorAssetLibrary
parent = unreal.load_class(None, "/Script/FPS_BoranagaJin.AutomaticDoor")

for kind in ("Slide", "Upside"):
    path = DIR + "BP_AutomaticDoor_" + kind
    if assets.does_asset_exist(path):
        unreal.log_warning("DOORX exists: " + path)
        continue
    blueprint = assets.duplicate_asset(DIR + "BP_DestructibleDoor_" + kind, path)
    unreal.BlueprintEditorLibrary.reparent_blueprint(blueprint, parent)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = assets.save_asset(path, only_if_is_dirty=False)
    cdo = unreal.get_default_object(blueprint.generated_class())
    unreal.log_warning("DOORX %s saved=%s parent=%s" % (path, saved, isinstance(cdo, unreal.AutomaticDoor)))
    for name in ("door_open_type", "slide_offset", "open_interp_speed", "close_interp_speed", "open_sound", "close_sound",
                 "open_stop_sound", "close_stop_sound", "auto_close_delay", "sensor_distance", "door_sound_attenuation", "allow_enemy_breach", "max_health"):
        try:
            unreal.log_warning("DOORX   %s = %s" % (name, cdo.get_editor_property(name)))
        except Exception as error:
            unreal.log_warning("DOORX   %s: %s" % (name, error))
