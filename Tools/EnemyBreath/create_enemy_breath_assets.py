"""Waves, cues, attenuation and GameSoundDataAsset rows of the Enemy breath (Docs/EnemyBreathing_System.md).
Run headless with the editor closed, environment variable ENEMY_BREATH_CLIPS = output folder of make_enemy_breath.py:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -nullrhi -unattended
Safe to run again: waves are replaced, but attenuation, concurrency and rows are only set when they are created."""
import os
import unreal

CLIPS = os.environ["ENEMY_BREATH_CLIPS"]
E = unreal.EditorAssetLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
SND = "/Game/BORANAGA/Sound/Enemy"
PLAYER_CUES = "/Game/BORANAGA/Sound/Character/PlayerBreath/Cues"


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


def copy(source, target):
    """True when it was made now."""
    if E.does_asset_exist(target):
        return False
    assert E.duplicate_asset(source, target), target
    return True


sound_class = load("/Game/BORANAGA/Sound/Settings/SC_Enemy")
waves = {}
for file in sorted(os.listdir(CLIPS)):
    name, ext = os.path.splitext(file)
    if ext != ".wav":
        continue
    task = unreal.AssetImportTask()
    task.filename = os.path.join(CLIPS, file)
    task.destination_path = SND + "/Breath"
    task.destination_name = name
    task.automated = task.replace_existing = True
    task.save = False
    T.import_asset_tasks([task])
    waves[name] = load(task.destination_path + "/" + name)
    waves[name].set_editor_property("sound_class_object", sound_class)
    E.save_loaded_asset(waves[name], False)

SA, SCON = SND + "/SA_EnemyBreath", SND + "/SCon_EnemyBreath"
if copy(SND + "/SA_EnemyFootstep", SA):
    a = load(SA).get_editor_property("attenuation")
    a.set_editor_property("attenuation_shape_extents", unreal.Vector(150.0, 0.0, 0.0))
    a.set_editor_property("falloff_distance", 1350.0)
    load(SA).set_editor_property("attenuation", a)
    E.save_loaded_asset(load(SA), False)
if copy(SND + "/SCon_EnemyFootstep", SCON):
    c = load(SCON).get_editor_property("concurrency")
    c.set_editor_property("max_count", 6)
    load(SCON).set_editor_property("concurrency", c)
    E.save_loaded_asset(load(SCON), False)

data = load("/Game/BORANAGA/Sound/GameSoundDataAsset")
sounds = data.get_editor_property("sound_data_map")
for tier in ("Light", "Medium", "Heavy", "Injured"):
    for half in ("In", "Out"):
        path = SND + "/Breath/EnemyBreath_%s_%s_Cue" % (tier, half)
        copy(PLAYER_CUES + "/PlayerBreath_%s_%s_Cue" % (tier, half), path)
        cue = load(path)
        players = [n for n in cue.get_editor_property("first_node").get_editor_property("child_nodes") if isinstance(n, unreal.SoundNodeWavePlayer)]
        clips = [w for n, w in waves.items() if "_%s_%s_" % (tier, half) in n]
        assert len(players) == len(clips), (path, len(players), len(clips))
        for node, wave in zip(players, clips):
            node.set_editor_property("sound_wave_asset_ptr", wave)
        cue.set_editor_property("sound_class_object", sound_class)
        E.save_loaded_asset(cue, False)
        key = getattr(unreal.SoundID, ("ENEMY_BREATH_%s_%s" % (tier, half)).upper())
        if key not in sounds:
            row = unreal.GameSoundData()
            for name, value in (("sound", cue), ("volume_multiplier", 2.0), ("random_volume_range", 0.15), ("random_pitch_range", 0.05),
                                ("attenuation", load(SA)), ("concurrency", load(SCON))):
                row.set_editor_property(name, value)
            sounds[key] = row
data.set_editor_property("sound_data_map", sounds)
E.save_loaded_asset(data, False)
unreal.log("ENEMY BREATH DONE: %d waves, %d rows" % (len(waves), len(sounds)))
