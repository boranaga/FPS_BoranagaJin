"""M_GasMaskView (the view through the gas mask) and its assignment in BP_GasMaskItem. Run headless with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
    -AllowCommandletRendering
Safe to run again: it rebuilds the material and only sets the material of the item, so tuned values stay.
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
FOLDER, NAME = "/Game/BORANAGA/Items/GasMask", "M_GasMaskView"
ITEM = "/Game/BORANAGA/Items/BP_GasMaskItem"

path = FOLDER + "/" + NAME
view = E.load_asset(path) if E.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
M.delete_all_material_expressions(view)
view.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
view.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
# After the flash afterimage (-10) and the burning screen (-5), which would otherwise cover the frame.
view.set_editor_property("blendable_priority", -3)

custom = M.create_material_expression(view, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property("code", open(os.path.join(HERE, "gasmask_view.hlsl")).read())
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property("description", "GasMaskView")
scene = M.create_material_expression(view, unreal.MaterialExpressionSceneTexture, -900, 0)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
uv = M.create_material_expression(view, unreal.MaterialExpressionScreenPosition, -900, 200)
links = [("Scene", scene, "Color"), ("UV", uv, "ViewportUV")]
for i, (name, value) in enumerate((("Power", 0.0), ("ScreenFade", 0.0), ("LensCount", 1.0), ("HalfWidth", 0.86), ("HalfHeight", 0.47),
                                   ("CornerRadius", 0.27), ("Spacing", 0.0), ("NoseHeight", 0.08), ("Blend", 0.12), ("FogReach", 0.0),
                                   ("FogOpacity", 0.0), ("ClearRadius", 0.2), ("GlassAmount", 1.0),
                                   ("MoveX", 0.0), ("MoveY", 0.0), ("Tilt", 0.0))):
    n = M.create_material_expression(view, unreal.MaterialExpressionScalarParameter, -600, 200 + i * 80)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    links.append((name, n, ""))
pins = []
for name, _, _ in links:
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", name)
    pins.append(pin)
custom.set_editor_property("inputs", pins)
for name, node, output in links:
    assert M.connect_material_expressions(node, output, custom, name), name
assert M.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
M.recompile_material(view)
E.save_loaded_asset(view, False)
unreal.log_warning("GM %s: %d pixel instructions" % (NAME, M.get_statistics(view).num_pixel_shader_instructions))

item = unreal.get_default_object(unreal.load_class(None, "%s.BP_GasMaskItem_C" % ITEM))
look = item.get_editor_property("view_settings")
look.set_editor_property("material", view)
item.set_editor_property("view_settings", look)
E.save_asset(ITEM, False)
unreal.log_warning("GM item %s" % item.get_editor_property("view_settings").export_text())
