"""Material, placeholder mesh, input, Blueprints and spawn list of the night vision goggles. Run headless with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin,GeometryScripting
    -unattended -RenderOffscreen -AllowCommandletRendering
Safe to run again: it only rebuilds the assets it makes itself. The textures and sounds come from make_nightvision_files.py
and were imported by a temporary C++ test.
"""
import os
import sys
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
from nightvision_shapes import build  # noqa: E402

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty
T = unreal.AssetToolsHelpers.get_asset_tools()
ROOT = "/Game/BORANAGA/Items/NightVision"
ITEM = "/Game/BORANAGA/Items/BP_NightVisionItem"
PICKUP = "/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_NightVision"
ACTION = "/Game/BORANAGA/Input/IA_NightVision"


def log(text):
    unreal.log_warning("NVG " + str(text))


def cls(path):
    c = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    assert c, path
    return c


def new_material(name, **settings):
    path = ROOT + "/" + name
    m = E.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    for key, value in settings.items():
        m.set_editor_property(key, value)
    return m


# --- the picture
view = new_material("M_NightVision", material_domain=unreal.MaterialDomain.MD_POST_PROCESS,
                    blendable_location=unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
custom = M.create_material_expression(view, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property("code", open(os.path.join(HERE, "nightvision.hlsl")).read())
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property("description", "NightVision")
scene = M.create_material_expression(view, unreal.MaterialExpressionSceneTexture, -900, 0)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
uv = M.create_material_expression(view, unreal.MaterialExpressionScreenPosition, -900, 200)
time = M.create_material_expression(view, unreal.MaterialExpressionTime, -900, 300)
mask = M.create_material_expression(view, unreal.MaterialExpressionTextureSampleParameter2D, -900, 400)
mask.set_editor_property("parameter_name", "CustomMask")
mask.set_editor_property("texture", E.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
assert M.connect_material_expressions(uv, "ViewportUV", mask, "UVs")
links = [("Scene", scene, "Color"), ("UV", uv, "ViewportUV"), ("Time", time, ""), ("Mask", mask, "R")]
for i, (name, value) in enumerate((("Power", 0.0), ("BlackFade", 0.0), ("Signal", 1.0), ("NoiseAmount", 0.16), ("ShapeMode", 0.0), ("LensCount", 3.0),
                                   ("LensRadius", 0.46), ("LensSpacing", 0.72), ("LensHalfWidth", 0.84), ("LensHalfHeight", 0.45), ("LensSoftness", 0.02))):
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
assert M.connect_material_property(custom, "", P.MP_EMISSIVE_COLOR)
M.recompile_material(view)
E.save_loaded_asset(view, False)
stats = M.get_statistics(view)
log("M_NightVision pixel instructions %s samplers %s" % (stats.num_pixel_shader_instructions, stats.num_samplers))

# --- placeholder mesh
slots = []
for name, rgb, metallic, roughness, glow in (("Body", (0.045, 0.05, 0.04), 0.2, 0.6, 0.0), ("Rubber", (0.012, 0.012, 0.013), 0.0, 0.85, 0.0),
                                             ("Lens", (0.01, 0.06, 0.02), 0.6, 0.12, 0.05)):
    m = new_material("M_NightVision_" + name)
    c = M.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, 0)
    c.set_editor_property("constant", unreal.LinearColor(*rgb, 1))
    assert M.connect_material_property(c, "", P.MP_BASE_COLOR)
    for value, prop, y in ((metallic, P.MP_METALLIC, 200), (roughness, P.MP_ROUGHNESS, 300)):
        n = M.create_material_expression(m, unreal.MaterialExpressionConstant, -400, y)
        n.set_editor_property("r", value)
        assert M.connect_material_property(n, "", prop)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    slots.append((name, m))

mesh = unreal.DynamicMesh()
for points, triangles, slot in build():
    b = unreal.GeometryScriptSimpleMeshBuffers()
    b.set_editor_property("vertices", [unreal.Vector(*p) for p in points])
    b.set_editor_property("uv0", [unreal.Vector2D(p[0] * 0.1 + p[1] * 0.1, p[2] * 0.1) for p in points])
    b.set_editor_property("triangles", [unreal.IntVector(*t) for t in triangles])
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, slot)
if unreal.GeometryScript_MeshQueries.get_mesh_volume_area(mesh)[1] < 0:
    unreal.GeometryScript_Normals.flip_normals(mesh)
split = unreal.GeometryScriptSplitNormalsOptions()
split.set_editor_property("opening_angle_deg", 35.0)
unreal.GeometryScript_Normals.compute_split_normals(mesh, split, unreal.GeometryScriptCalculateNormalsOptions())
MESH = ROOT + "/SM_NightVision"
if not E.does_asset_exist(MESH):
    asset = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, MESH, unreal.GeometryScriptCreateNewStaticMeshAssetOptions())[0]
    asset.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=m, material_slot_name=n) for n, m in slots])
    options = unreal.GeometryScriptCollisionFromMeshOptions()
    options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
    options.set_editor_property("max_shape_count", 1)
    unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(mesh, asset, options)
    E.save_loaded_asset(asset, False)
asset = E.load_asset(MESH)
log("mesh %s" % asset.get_bounding_box())

# --- input: B in IMC_Weapons, with a name for the key settings menu
if not E.does_asset_exist(ACTION):
    folder, name = ACTION.rsplit("/", 1)
    E.save_loaded_asset(T.create_asset(name, folder, unreal.InputAction, unreal.InputAction_Factory()), False)
action = E.load_asset(ACTION)
imc = E.load_asset("/Game/BORANAGA/Input/IMC_Weapons")
data = imc.get_editor_property("default_key_mappings")
mappings = list(data.get_editor_property("mappings"))
if not any(m.get_editor_property("action") == action for m in mappings):
    like = next(m for m in mappings if m.get_editor_property("action").get_name() == "IA_PlayerF").get_editor_property("player_mappable_key_settings")
    settings = unreal.new_object(like.get_class(), imc)
    settings.set_editor_property("name", "NightVision")
    settings.set_editor_property("display_name", "NightVision")
    key = unreal.Key()
    key.import_text("B")
    entry = unreal.EnhancedActionKeyMapping()
    entry.set_editor_property("action", action)
    entry.set_editor_property("key", key)
    entry.set_editor_property("setting_behavior", unreal.PlayerMappableKeySettingBehaviors.OVERRIDE_SETTINGS)
    entry.set_editor_property("player_mappable_key_settings", settings)
    mappings.append(entry)
    data.set_editor_property("mappings", mappings)
    imc.set_editor_property("default_key_mappings", data)
    E.save_loaded_asset(imc, False)
last = imc.get_editor_property("default_key_mappings").get_editor_property("mappings")[-1]
log("mapping count %d last %s" % (len(mappings), last.export_text()))

PLAYER = "/Game/BORANAGA/Character/BP_PlayerCharacter"
inventory = unreal.get_default_object(cls(PLAYER)).get_components_by_class(unreal.InventorySystemComponent)[0]
if inventory.get_editor_property("night_vision_action") != action:
    inventory.set_editor_property("night_vision_action", action)
    E.save_asset(PLAYER, False)

# --- item and pickup
if not E.does_asset_exist(ITEM):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.NightVisionItem)
    folder, name = ITEM.rsplit("/", 1)
    E.save_loaded_asset(T.create_asset(name, folder, unreal.Blueprint, factory), False)
if not E.does_asset_exist(PICKUP):
    assert E.duplicate_asset("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask", PICKUP)
item, pickup = unreal.get_default_object(cls(ITEM)), unreal.get_default_object(cls(PICKUP))
item.set_editor_property("item_data_table", E.load_asset("/Game/BORANAGA/DataTables/DT_Item"))
item.set_editor_property("item_pick_up_class", cls(PICKUP))
look = item.get_editor_property("view_settings")
look.set_editor_property("material", view)
item.set_editor_property("view_settings", look)
pickup.set_editor_property("item_class", cls(ITEM))
pickup.set_editor_property("item_name", item.get_editor_property("item_name"))
body = next(c for c in pickup.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "IntactMesh")
body.set_editor_property("static_mesh", asset)
body.set_editor_property("override_materials", [])
body.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
E.save_asset(ITEM, False)
E.save_asset(PICKUP, False)
log("item %s id %s rarity %s shapes %s" % (item.get_editor_property("item_name"), item.get_editor_property("item_id"), item.get_editor_property("rarity"),
                                          item.get_editor_property("view_settings").export_text()))

config = E.load_asset("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default")
pool = list(config.get_editor_property("item_pool"))
if not any("BP_NightVisionItem" in str(i.get_editor_property("item_class")) for i in pool):
    entry = pool[-1].copy()
    entry.set_editor_property("item_class", cls(ITEM))
    pool.append(entry)
    config.set_editor_property("item_pool", pool)
    E.save_loaded_asset(config, False)
log("pool %d" % len(config.get_editor_property("item_pool")))
log("done")
