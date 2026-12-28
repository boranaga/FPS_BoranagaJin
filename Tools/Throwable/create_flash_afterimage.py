"""M_FlashAfterimage (flash_afterimage.hlsl) and its entry in the Flashbang row. Run headless with the editor closed, like
create_throwable_assets.py. Safe to run again; values already tuned in the data table are kept."""
import json
import os
import re
import unreal

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
D = unreal.DataTableFunctionLibrary
FX, NAME = "/Game/BORANAGA/Effect/Throwable", "M_FlashAfterimage"
PATH = FX + "/" + NAME
HERE = os.path.dirname(os.path.abspath(__file__))

m = E.load_asset(PATH) if E.does_asset_exist(PATH) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    NAME, FX, unreal.Material, unreal.MaterialFactoryNew())
M.delete_all_material_expressions(m)
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
m.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
# Before the night vision (0), which then turns the afterimage green like everything else.
m.set_editor_property("blendable_priority", -10)

custom = M.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property("code", open(os.path.join(HERE, "flash_afterimage.hlsl")).read())
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property("description", "FlashAfterimage")
scene = M.create_material_expression(m, unreal.MaterialExpressionSceneTexture, -900, 0)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
uv = M.create_material_expression(m, unreal.MaterialExpressionScreenPosition, -900, 200)
picture = M.create_material_expression(m, unreal.MaterialExpressionTextureObjectParameter, -900, 300)
picture.set_editor_property("parameter_name", "Picture")
picture.set_editor_property("texture", E.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
links = [("Scene", scene, "Color"), ("UV", uv, "ViewportUV"), ("Picture", picture, "")]
for i, name in enumerate(("FlashUV", "FadeColor")):
    n = M.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -600, 200 + i * 200)
    n.set_editor_property("parameter_name", name)
    links.append((name, n, ""))
for i, name in enumerate(("Opacity", "Fade", "FadeAmount", "BlurRadius", "SpotRadius")):
    n = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 600 + i * 80)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", 0.0)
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
unreal.log_warning("THROW %s: %d pixel instructions" % (NAME, M.get_statistics(m).num_pixel_shader_instructions))

table = E.load_asset("/Game/BORANAGA/DataTables/DT_ThrowableWeaponProjectile")
assert table, "table"
rows = json.loads(D.export_data_table_to_json_string(table))
flash = next(r for r in rows if r["Name"] == "Flashbang")
# A nested struct is exported as one text: (Material=...,MaxViewAngle=...)
flash["FlashAfterimage"] = re.sub(r"Material=[^,)]*", lambda _: "Material=\"/Script/Engine.Material'%s.%s'\"" % (PATH, NAME), flash["FlashAfterimage"], count=1)
assert D.fill_data_table_from_json_string(table, json.dumps(rows))
after = json.loads(D.export_data_table_to_json_string(table))
for want, got in zip(rows, after):
    if want != got:
        unreal.log_error("THROW %s changed: %s" % (want["Name"], {k: (v, got.get(k)) for k, v in want.items() if got.get(k) != v}))
E.save_loaded_asset(table, False)
unreal.log_warning("THROW row %s" % next(r for r in after if r["Name"] == "Flashbang")["FlashAfterimage"])
