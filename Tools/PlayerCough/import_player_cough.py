"""Imports the coughs, makes a random cue and registers it as Player_Cough. Safe to run again.
Run headless with the editor closed, environment variable COUGH_CLIPS = output folder of make_player_cough.py:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended"""
import glob
import os
import unreal

E = unreal.EditorAssetLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
BREATH = "/Game/BORANAGA/Sound/Character/PlayerBreath"
CUE = BREATH + "/Cues/PlayerCough_Cue"


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


hurt = load(BREATH + "/Cues/PlayerHurt_Cue")
sfx = load("/Game/BORANAGA/Sound/Settings/SC_SFX")
waves = []
for file in sorted(glob.glob(os.path.join(os.environ["COUGH_CLIPS"], "SW_PlayerCough_*.wav"))):
    name = os.path.splitext(os.path.basename(file))[0]
    task = unreal.AssetImportTask()
    task.filename = file
    task.destination_path = BREATH + "/Clips"
    task.destination_name = name
    task.automated = task.replace_existing = True
    task.save = False
    T.import_asset_tasks([task])
    wave = load(BREATH + "/Clips/" + name)
    wave.set_editor_property("sound_class_object", sfx)
    E.save_loaded_asset(wave, False)
    waves.append(wave)

# A cue that already picks one of four clips.
if not E.does_asset_exist(CUE):
    assert E.duplicate_asset(BREATH + "/Cues/PlayerBreath_Light_Out_Cue", CUE)
cue = load(CUE)
players = [n for n in cue.get_editor_property("first_node").get_editor_property("child_nodes") if isinstance(n, unreal.SoundNodeWavePlayer)]
assert len(players) == len(waves) == 4, (len(players), len(waves))
for node, wave in zip(players, waves):
    node.set_editor_property("sound_wave_asset_ptr", wave)
cue.set_editor_property("sound_class_object", sfx)
cue.set_editor_property("volume_multiplier", hurt.get_editor_property("volume_multiplier"))
E.save_loaded_asset(cue, False)

data = load("/Game/BORANAGA/Sound/GameSoundDataAsset")
sounds = data.get_editor_property("sound_data_map")
if unreal.SoundID.PLAYER_COUGH not in sounds:
    row = sounds[unreal.SoundID.PLAYER_HURT].copy()
    row.set_editor_property("sound", cue)
    sounds[unreal.SoundID.PLAYER_COUGH] = row
    data.set_editor_property("sound_data_map", sounds)
    E.save_loaded_asset(data, False)
unreal.log_warning("COUGH done, %d sounds registered, hurt row %s" % (len(sounds), sounds[unreal.SoundID.PLAYER_COUGH].export_text()))
