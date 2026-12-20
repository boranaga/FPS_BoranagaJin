# Unreal editor script: import the creak wavs made by make_locker_sounds.py.
import unreal, os

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Fab/Furniture/Sounds"
for wavfile in sorted(os.listdir(os.path.join(HERE, "audio"))):
    name, ext = os.path.splitext(wavfile)
    if ext != ".wav" or unreal.EditorAssetLibrary.does_asset_exist(DEST + "/" + name):
        continue  # existing assets are never overwritten
    task = unreal.AssetImportTask()
    task.filename = os.path.join(HERE, "audio", name + ".wav")
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = False
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wav = unreal.load_asset(DEST + "/" + name)
    assert wav, "import failed: " + name
    unreal.EditorAssetLibrary.save_loaded_asset(wav, False)
    unreal.log("LOCKERSND %s %.2fs" % (wav.get_path_name(), wav.get_editor_property("duration")))
