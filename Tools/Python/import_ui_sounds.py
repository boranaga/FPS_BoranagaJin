"""Unreal Editor Python: create UI assets and fill unused UI map entries.

Run only after compiling the current editor target for optional IDs.
Does not overwrite existing sound assets or populated registry entries.
"""
import unreal
from pathlib import Path

ROOT = "/Game/BORANAGA/Sound"
WAVES = Path(__file__).resolve().parent.parent / "UISound" / "Waves"
LIB = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

def require(obj, name):
    if obj is None:
        raise RuntimeError(f"Missing {name}")
    return obj

def load_or_create_concurrency(name, count, rule, retrigger):
    directory = ROOT + "/UI/Concurrency"
    path = f"{directory}/{name}"
    existing = LIB.load_asset(path) if LIB.does_asset_exist(path) else None
    if existing:
        return existing
    asset = require(TOOLS.create_asset(name, directory, unreal.SoundConcurrency,
                                     unreal.SoundConcurrencyFactory()), path)
    settings = asset.get_editor_property("concurrency")
    settings.set_editor_property("max_count", count)
    settings.set_editor_property("limit_to_owner", False)
    settings.set_editor_property("resolution_rule", rule)
    settings.set_editor_property("retrigger_time", retrigger)
    asset.set_editor_property("concurrency", settings)
    LIB.save_loaded_asset(asset, only_if_is_dirty=False)
    return asset

def load_or_import_wave(name, sound_class):
    directory = ROOT + "/UI/Waves"
    path = f"{directory}/{name}"
    if LIB.does_asset_exist(path):
        return require(LIB.load_asset(path), path)
    source = WAVES / (name + ".wav")
    if not source.is_file():
        raise RuntimeError(f"Missing source: {source}")
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", directory)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", False)
    TOOLS.import_asset_tasks([task])
    asset = require(LIB.load_asset(path), path)
    asset.set_editor_property("sound_class_object", sound_class)
    asset.set_editor_property("looping", False)
    LIB.save_loaded_asset(asset, only_if_is_dirty=False)
    return asset

def main():
    sound_class = require(LIB.load_asset(ROOT + "/Settings/SC_UI"), "SC_UI")
    registry = require(LIB.load_asset(ROOT + "/GameSoundDataAsset"), "GameSoundDataAsset")
    mapping = registry.get_editor_property("sound_data_map")
    rules = unreal.MaxConcurrentResolutionRule
    hover = load_or_create_concurrency("SCon_UI_Hover", 1, rules.PREVENT_NEW, 0.08)
    click = load_or_create_concurrency("SCon_UI_Click", 2, rules.STOP_OLDEST, 0.0)
    panel = load_or_create_concurrency("SCon_UI_Panel", 1, rules.STOP_OLDEST, 0.0)
    specs = [
        ("Hover", "UI_HOVER", 0.30, 0.02, 0.03, hover),
        ("Click", "UI_CLICK", 0.55, 0.03, 0.03, click),
        ("Open", "UI_OPEN", 0.65, 0.0, 0.0, panel),
        ("Close", "UI_CLOSE", 0.55, 0.0, 0.0, panel),
        ("Confirm", "UI_CONFIRM", 0.60, 0.0, 0.0, click),
        ("Error", "UI_ERROR", 0.50, 0.0, 0.0, click),
        ("DragStart", "UI_DRAG_START", 0.40, 0.0, 0.02, click),
        ("DropSuccess", "UI_DROP_SUCCESS", 0.55, 0.0, 0.0, click),
        ("TabChange", "UI_TAB_CHANGE", 0.45, 0.0, 0.0, click),
    ]
    # Python's generated enum spelling can vary with acronym conversion.
    def enum_key(name):
        normalized = name.replace("_", "").upper()
        for candidate in dir(unreal.SoundID):
            if candidate.replace("_", "").upper() == normalized:
                return getattr(unreal.SoundID, candidate)
        raise RuntimeError(f"Missing {name}; build and restart the editor before import")

    keys = {key_name: enum_key(key_name) for _, key_name, *_ in specs}
    changed = False
    for name, key_name, volume, rand_volume, rand_pitch, concurrency in specs:
        key = keys[key_name]
        if key in mapping and mapping[key].get_editor_property("sound"):
            existing = mapping[key]
            if existing.get_editor_property("sound").get_editor_property("sound_class_object") != sound_class:
                unreal.log_warning(f"{key_name} has a populated non-SC_UI sound: verify manually")
            if not existing.get_editor_property("concurrency"):
                unreal.log_warning(f"{key_name} has no concurrency asset: verify manually")
            unreal.log(f"Keeping existing populated entry: {key_name}")
            continue
        sound = load_or_import_wave("SW_UI_" + name, sound_class)
        entry = unreal.GameSoundData()
        for prop, value in dict(sound=sound, volume_multiplier=volume, pitch_multiplier=1.0,
                                random_volume_range=rand_volume, random_pitch_range=rand_pitch,
                                attenuation=None, concurrency=concurrency).items():
            entry.set_editor_property(prop, value)
        mapping[key] = entry
        changed = True
        unreal.log(f"Registered {key_name}")
    if changed:
        registry.set_editor_property("sound_data_map", mapping)
        if not LIB.save_loaded_asset(registry, only_if_is_dirty=False):
            raise RuntimeError("Cannot save GameSoundDataAsset")
    unreal.log("UI_SOUND_IMPORT_COMPLETE")

main()
