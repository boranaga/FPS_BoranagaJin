# Unreal editor script: give the v3 sounds a distance falloff and assign them to BP_SteelLocker.
import unreal

ROOT = "/Game/Fab/Furniture"
eal = unreal.EditorAssetLibrary
att = unreal.load_asset("/Game/Sounds/SA_SoundAttenuation/SA_Hit_1")
open_s = unreal.load_asset(ROOT + "/Sounds/S_Furn_LockerOpen_v3")
close_s = unreal.load_asset(ROOT + "/Sounds/S_Furn_LockerClose_v3")
assert att and open_s and close_s, "missing asset"
for s in (open_s, close_s):
    s.set_editor_property("attenuation_settings", att)
    unreal.log("LOCKERCON sound saved=%s" % eal.save_loaded_asset(s, False))

bp = unreal.load_asset(ROOT + "/BP_SteelLocker")
cdo = unreal.get_default_object(unreal.load_class(None, ROOT + "/BP_SteelLocker.BP_SteelLocker_C"))
cdo.set_editor_property("open_sound", open_s)
cdo.set_editor_property("close_sound", close_s)
cdo.set_editor_property("open_duration", 0.7)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
unreal.log("LOCKERCON bp saved=%s" % eal.save_loaded_asset(bp, False))
