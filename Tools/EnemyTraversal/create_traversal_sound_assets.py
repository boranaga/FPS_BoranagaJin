"""Waves, attenuation and GameSoundDataAsset rows of the special movement (Docs/EnemyTraversal_Design.md 19).
Run headless with the editor closed, environment variable ENEMY_TRAVERSAL_CLIPS = output folder of make_traversal_sounds.py:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -nullrhi -unattended
Safe to run again: waves are replaced, attenuation and rows are only set when they are created."""
import os
import unreal

CLIPS = os.environ["ENEMY_TRAVERSAL_CLIPS"]
E = unreal.EditorAssetLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
SND = "/Game/BORANAGA/Sound/Enemy"
# sound ID: (waves, volume, full volume up to, silent this much further). The footsteps play at the highest volume there is (4).
ROWS = {
    "Climb": (4, 2.0, 250.0, 1700.0),
    "VentCrawl": (4, 2.0, 300.0, 2500.0),
    "VentCover": (2, 2.5, 400.0, 3500.0),
    "CeilingDrop": (2, 3.0, 500.0, 1500.0),
}


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


sound_class = load("/Game/BORANAGA/Sound/Settings/SC_Enemy")
data = load("/Game/BORANAGA/Sound/GameSoundDataAsset")
sounds = data.get_editor_property("sound_data_map")
for name, (count, volume, near, far) in ROWS.items():
    waves = []
    for i in range(1, count + 1):
        task = unreal.AssetImportTask()
        task.filename = os.path.join(CLIPS, "SW_Enemy_%s%d.wav" % (name, i))
        task.destination_path = SND + "/Traversal"
        task.destination_name = "SW_Enemy_%s%d" % (name, i)
        task.automated = task.replace_existing = True
        task.save = False
        T.import_asset_tasks([task])
        wave = load(task.destination_path + "/" + task.destination_name)
        wave.set_editor_property("sound_class_object", sound_class)
        E.save_loaded_asset(wave, False)
        waves.append(wave)
    path = SND + "/Traversal/SA_Enemy" + name
    if not E.does_asset_exist(path):
        assert E.duplicate_asset(SND + "/SA_EnemyFootstep", path), path
        a = load(path).get_editor_property("attenuation")
        a.set_editor_property("attenuation_shape_extents", unreal.Vector(near, 0.0, 0.0))
        a.set_editor_property("falloff_distance", far)
        load(path).set_editor_property("attenuation", a)
        E.save_loaded_asset(load(path), False)
    cue_path = SND + "/Traversal/Enemy%s_Cue" % name
    if not E.does_asset_exist(cue_path):
        assert E.duplicate_asset(SND + "/EnemyFootstep_Cue", cue_path), cue_path
    cue = load(cue_path)
    top = cue.get_editor_property("first_node")
    players = [n for n in top.get_editor_property("child_nodes") if isinstance(n, unreal.SoundNodeWavePlayer)]
    assert len(players) == 4, (cue_path, type(top), len(players))
    for i, node in enumerate(players):
        node.set_editor_property("sound_wave_asset_ptr", waves[i % count])
    cue.set_editor_property("sound_class_object", sound_class)
    E.save_loaded_asset(cue, False)
    key = getattr(unreal.SoundID, {"Climb": "ENEMY_CLIMB", "VentCrawl": "ENEMY_VENT_CRAWL", "VentCover": "ENEMY_VENT_COVER", "CeilingDrop": "ENEMY_CEILING_DROP"}[name])
    if key not in sounds:
        row = unreal.GameSoundData()
        for prop, value in (("sound", cue), ("volume_multiplier", volume), ("random_volume_range", 0.1), ("random_pitch_range", 0.06), ("attenuation", load(path))):
            row.set_editor_property(prop, value)
        sounds[key] = row
data.set_editor_property("sound_data_map", sounds)
E.save_loaded_asset(data, False)
unreal.log("ENEMY TRAVERSAL SOUNDS DONE: %d rows" % len(sounds))
