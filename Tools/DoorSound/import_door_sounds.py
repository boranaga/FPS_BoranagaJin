# Unreal editor script: import the clips of make_door_sounds.py and set them on the door Blueprints.
# The folder with the clips is in the environment variable DOOR_SOUND_CLIPS.
import os
import unreal

CLIPS = os.environ["DOOR_SOUND_CLIPS"]
ROOT = "/Game/BORANAGA/Sound/Door"
lib = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def copy_asset(source, target, change):
    if not lib.does_asset_exist(target):
        assert lib.duplicate_asset(source, target)
        asset = lib.load_asset(target)
        change(asset)
        lib.save_loaded_asset(asset, False)
    return lib.load_asset(target)


def set_attenuation(asset):
    a = asset.get_editor_property("attenuation")
    a.set_editor_property("attenuation_shape_extents", unreal.Vector(300.0, 0.0, 0.0))
    a.set_editor_property("falloff_distance", 3000.0)
    a.set_editor_property("occlusion_low_pass_filter_frequency", 1500.0)
    asset.set_editor_property("attenuation", a)


def set_concurrency(asset):
    c = asset.get_editor_property("concurrency")
    c.set_editor_property("max_count", 8)
    c.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
    asset.set_editor_property("concurrency", c)


SA = copy_asset("/Game/BORANAGA/Sound/Enemy/SA_EnemyFootstep", ROOT + "/SA_Door", set_attenuation)
SC = copy_asset("/Game/BORANAGA/Sound/Enemy/SCon_EnemyFootstep", ROOT + "/SCon_Door", set_concurrency)

for file in sorted(os.listdir(CLIPS)):
    name, ext = os.path.splitext(file)
    if ext != ".wav":
        continue
    task = unreal.AssetImportTask()
    task.filename = os.path.join(CLIPS, file)
    task.destination_path = ROOT + "/Clips"
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    wave = lib.load_asset(ROOT + "/Clips/" + name)
    # Also on the clip itself: the break sound of an object is played without any other setting.
    wave.set_editor_property("attenuation_settings", SA)
    lib.save_loaded_asset(wave, False)

clip = lambda name: lib.load_asset(ROOT + "/Clips/SW_Door_" + name)
furniture = lambda name: lib.load_asset("/Game/Fab/Furniture/Sounds/S_Furn_" + name)

DOOR = {
    "open_sound": clip("Open"), "close_sound": clip("Close"),
    "open_stop_sound": clip("OpenStop"), "close_stop_sound": clip("CloseStop"),
    "break_sound": clip("Break"), "door_sound_attenuation": SA, "door_sound_concurrency": SC,
}
# Heavier: lower and louder.
EXIT = dict(DOOR, door_sound_pitch=0.85, door_sound_volume=1.2)
# The player hides in it, so it is quiet, also for Enemies.
CABINET = {
    # The clip hits 0.2 s after its start, so it starts that much before the door is shut.
    "open_sound": furniture("LockerOpen_v3"), "close_stop_sound": furniture("LockerClose_v3"), "stop_sound_progress": 0.85,
    "door_sound_volume": 0.7, "door_sound_attenuation": SA, "door_sound_concurrency": SC,
    "open_noise_loudness": 1.0, "close_noise_loudness": 1.2, "door_noise_range": 400.0,
}
BLUEPRINTS = {"/Game/BORANAGA/Objects/Cabinet/BP_DestructibleCabinet": CABINET}
for n in ("Slide", "Upside", "Rotate"):
    BLUEPRINTS["/Game/BORANAGA/Objects/Door/BP_DestructibleDoor_" + n] = DOOR
BLUEPRINTS["/Game/BORANAGA/Objects/Door/BP_DestructibleDoor_Rotate_Exit"] = EXIT
for n in range(1, 5):
    BLUEPRINTS["/Game/BORANAGA/Objects/ExitDoor/BP_ExitDoor_%d" % n] = EXIT

for path, values in BLUEPRINTS.items():
    cls = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    defaults = unreal.get_default_object(cls)
    for key, value in values.items():
        assert value is not None, (path, key)
        defaults.set_editor_property(key, value)
    lib.save_loaded_asset(lib.load_asset(path), False)
    unreal.log_warning("DOORSND saved " + path)
