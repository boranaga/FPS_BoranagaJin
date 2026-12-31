"""Makes M_CCTVNightVision, the screen material of the CCTV night vision modes. Run headless with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -unattended -AllowCommandletRendering
Run it again after a change of cctv_nightvision.hlsl or SCALARS. An existing material keeps its nodes and only gets the new
code and values: ACCTVMonitor's constructor loads it at startup, and the engine cannot delete nodes of such an asset.
For new inputs, delete the asset first.
"""
import os
import unreal

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
FOLDER, NAME = "/Game/BORANAGA/Objects/CCTV", "M_CCTVNightVision"
SCALARS = {"Brightness": 1.0, "Mono": 0.0, "Gain": 1.0, "NoiseAmount": 0.12}
path = FOLDER + "/" + NAME
code = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "cctv_nightvision.hlsl")).read()

if E.does_asset_exist(path):
    m = E.load_asset(path)
    nodes = [n for n in unreal.ObjectIterator(unreal.MaterialExpression) if n.get_outer() == m]
    customs = [n for n in nodes if isinstance(n, unreal.MaterialExpressionCustom)]
    scalars = [n for n in nodes if isinstance(n, unreal.MaterialExpressionScalarParameter)]
    assert len(customs) == 1 and len(scalars) == len(SCALARS), (len(customs), len(scalars))
    customs[0].set_editor_property("code", code)
    for n in scalars:
        n.set_editor_property("default_value", SCALARS[str(n.get_editor_property("parameter_name"))])
else:
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    custom = M.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", code)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "CCTVNightVision")
    picture = M.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
    picture.set_editor_property("parameter_name", "SlateUI")
    picture.set_editor_property("texture", E.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    links = [("Picture", picture, "RGB"), ("UV", M.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, 250), ""),
             ("Time", M.create_material_expression(m, unreal.MaterialExpressionTime, -900, 350), "")]
    for i, (name, value) in enumerate(SCALARS.items()):
        n = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 250 + i * 90)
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

M.recompile_material(m)
E.save_loaded_asset(m, False)
unreal.log_warning("CCTVMAT gain %s instructions %s" % (M.get_material_default_scalar_parameter_value(m, "Gain"),
                                                       M.get_statistics(m).num_pixel_shader_instructions))
