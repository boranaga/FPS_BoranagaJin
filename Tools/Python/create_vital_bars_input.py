"""L key that shows and hides the health and stamina bars. Run headless with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
Safe to run again.
"""
import unreal

E = unreal.EditorAssetLibrary
ACTION = "/Game/BORANAGA/Input/IA_ToggleVitalBars"
CONTEXTS = ["/Game/BORANAGA/Input/IMC_Player", "/Game/BORANAGA/Input/IMC_Weapons", "/Game/BORANAGA/Input/IMC_UIManager"]
CONTROLLER = "/Game/BORANAGA/Character/BP_FPSPlayerController"


def log(text):
    unreal.log_warning("VITALBARS " + str(text))


def mappings_of(imc):
    return list(imc.get_editor_property("default_key_mappings").get_editor_property("mappings"))


def key_name(mapping):
    return str(mapping.get_editor_property("key").export_text())


# L must be free in every context the player uses.
for path in CONTEXTS:
    for m in mappings_of(E.load_asset(path)):
        a = m.get_editor_property("action")
        if a and a.get_name() != "IA_ToggleVitalBars":
            assert key_name(m) not in ("L", "(KeyName=\"L\")"), "%s: L is used by %s" % (path, a.get_name())
    log("%s keys %s" % (path, sorted({key_name(m) for m in mappings_of(E.load_asset(path))})))

if not E.does_asset_exist(ACTION):
    folder, name = ACTION.rsplit("/", 1)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    assert E.save_loaded_asset(tools.create_asset(name, folder, unreal.InputAction, unreal.InputAction_Factory()), False)
action = E.load_asset(ACTION)

imc = E.load_asset(CONTEXTS[0])
mappings = mappings_of(imc)
if not any(m.get_editor_property("action") == action for m in mappings):
    like = next(m for m in mappings if m.get_editor_property("action").get_name() == "IA_PlayerTab").get_editor_property("player_mappable_key_settings")
    settings = unreal.new_object(like.get_class(), imc)
    settings.set_editor_property("name", "VitalBars")
    settings.set_editor_property("display_name", "VitalBars")
    key = unreal.Key()
    key.import_text("L")
    entry = unreal.EnhancedActionKeyMapping()
    entry.set_editor_property("action", action)
    entry.set_editor_property("key", key)
    entry.set_editor_property("setting_behavior", unreal.PlayerMappableKeySettingBehaviors.OVERRIDE_SETTINGS)
    entry.set_editor_property("player_mappable_key_settings", settings)
    mappings.append(entry)
    data = imc.get_editor_property("default_key_mappings")
    data.set_editor_property("mappings", mappings)
    imc.set_editor_property("default_key_mappings", data)
    assert E.save_loaded_asset(imc, False)
log("last mapping %s" % mappings_of(imc)[-1].export_text())

controller = unreal.get_default_object(unreal.load_class(None, CONTROLLER + ".BP_FPSPlayerController_C"))
if controller.get_editor_property("ia_toggle_vital_bars") != action:
    controller.set_editor_property("ia_toggle_vital_bars", action)
    assert E.save_loaded_asset(E.load_asset(CONTROLLER), False)
log("controller action %s" % controller.get_editor_property("ia_toggle_vital_bars").get_name())
log("DONE")
