"""Everything of the Molotov that is not C++: bottle, Blueprints, data and the burning screen. Run headless with the editor closed,
same command line as create_throwable_assets.py. Safe to run again; values already tuned in the data tables are kept.
Needs the icon MolotovImg (make_flashbang_icon.py <png> Molotov), the sounds (make_throwable_sounds.py) and NS_MolotovWick."""
import json
import os
import sys
import unreal

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from throwable_shapes import build  # noqa: E402

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
D = unreal.DataTableFunctionLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
W = "/Game/BORANAGA/Weapons"
ROOT = W + "/ThrowableWeapon"
FX = "/Game/BORANAGA/Effect/Throwable"
SND = "/Game/BORANAGA/Sound/Throwable/"
DATA = "/Game/BORANAGA/DataTables/"
NAME, SOURCE = "Molotov", "Grenade"


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


def ref(kind, path):
    load(path)
    return "/Script/%s'%s.%s'" % (kind, path, path.rsplit("/", 1)[1])


def cls(path):
    c = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    assert c, path
    return c


def look(name, rgb, metallic, roughness):
    path = ROOT + "/Materials/MI_Throwable_" + name
    i = load(path) if E.does_asset_exist(path) else T.create_asset(path.rsplit("/", 1)[1], ROOT + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(i, load(ROOT + "/Materials/M_Throwable"))
    M.set_material_instance_scalar_parameter_value(i, "Metallic", metallic)
    M.set_material_instance_scalar_parameter_value(i, "Roughness", roughness)
    M.set_material_instance_vector_parameter_value(i, "Color", unreal.LinearColor(*rgb, 1))
    M.update_material_instance(i)
    E.save_loaded_asset(i, False)
    return i


# --- bottle
mesh = unreal.DynamicMesh()
for points, triangles, slot in build(NAME):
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
MESH = ROOT + "/Meshes/SM_" + NAME
if not E.does_asset_exist(MESH):
    asset = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, MESH, unreal.GeometryScriptCreateNewStaticMeshAssetOptions())[0]
    options = unreal.GeometryScriptCollisionFromMeshOptions()
    options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.CAPSULES)
    options.set_editor_property("max_shape_count", 1)
    options.set_editor_property("auto_detect_spheres", False)
    options.set_editor_property("auto_detect_boxes", False)
    solid = unreal.DynamicMesh()
    unreal.GeometryScript_Primitives.append_cylinder(solid, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), 3.5, 21.0, 12, 0, True, unreal.GeometryScriptPrimitiveOriginMode.CENTER)
    unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(solid, asset, options)
    # The burning end of the rag. The projectile attaches its trail effect here.
    socket = unreal.new_object(unreal.StaticMeshSocket, asset)
    socket.set_editor_property("socket_name", "TrailStart")
    socket.set_editor_property("relative_location", unreal.Vector(0.4, 0, 12))
    asset.add_socket(socket)
bottle = load(MESH)
slots = (look("BrownGlass", (0.10, 0.035, 0.008), 0.0, 0.12), look("Rag", (0.55, 0.5, 0.4), 0.0, 0.95), look("Label", (0.42, 0.36, 0.24), 0.0, 0.8))
bottle.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=s, material_slot_name=n) for s, n in zip(slots, ("Glass", "Rag", "Label"))])
E.save_loaded_asset(bottle, False)
unreal.log_warning("THROW bottle %s socket %s" % (bottle.get_bounding_box(), bottle.find_socket("TrailStart")))

# --- burning screen
path = FX + "/M_BurnScreen"
m = load(path) if E.does_asset_exist(path) else T.create_asset("M_BurnScreen", FX, unreal.Material, unreal.MaterialFactoryNew())
M.delete_all_material_expressions(m)
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
m.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
# Before the night vision (0), which then turns it green like everything else.
m.set_editor_property("blendable_priority", -5)
custom = M.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property("code", open(os.path.join(HERE, "burn_screen.hlsl")).read())
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property("description", "BurnScreen")
scene = M.create_material_expression(m, unreal.MaterialExpressionSceneTexture, -900, 0)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
amount = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -900, 500)
amount.set_editor_property("parameter_name", "Amount")
amount.set_editor_property("default_value", 0.0)
links = [("Scene", scene, "Color"), ("UV", M.create_material_expression(m, unreal.MaterialExpressionScreenPosition, -900, 250), "ViewportUV"),
         ("Time", M.create_material_expression(m, unreal.MaterialExpressionTime, -900, 400), ""), ("Amount", amount, "")]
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
unreal.log_warning("THROW M_BurnScreen: %d pixel instructions" % M.get_statistics(m).num_pixel_shader_instructions)

# --- Blueprints, from the flashbang
PROJECTILE, WEAPON, PICKUP, PDA = (W + "/ThrowableWeaponProjectile/BP_%sProjectile", ROOT + "/BP_%s", W + "/PickUp/BP_PickUp_%s", "/Game/GameAttributes/DataAssets/PDA_%s")
for pattern in (PROJECTILE, WEAPON, PICKUP, PDA):
    if not E.does_asset_exist(pattern % NAME):
        assert E.duplicate_asset(pattern % "Flashbang", pattern % NAME)
bp = load(WEAPON % NAME)
unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.load_class(None, "/Script/FPS_BoranagaJin.Molotov"))
unreal.BlueprintEditorLibrary.compile_blueprint(bp)


# --- data tables
def update(name, change):
    table = load(DATA + name)
    rows = json.loads(D.export_data_table_to_json_string(table))
    if any(r["Name"] == NAME for r in rows):
        return
    source = next(r for r in rows if r["Name"] == SOURCE)
    rows.append(dict(source, Name=NAME))
    change(rows[-1])
    assert D.fill_data_table_from_json_string(table, json.dumps(rows))
    after = json.loads(D.export_data_table_to_json_string(table))
    for want, got in zip(rows, after):
        for key, value in want.items():
            if got.get(key) != value:
                unreal.log_error("THROW %s.%s is %s, not %s" % (want["Name"], key, got.get(key), value))
    E.save_loaded_asset(table, False)
    unreal.log_warning("THROW row %s" % after[-1])


icon = ref("Engine.Texture2D", "/Game/BORANAGA/UI/MolotovImg")
update("DT_ThrowableWeaponProjectile", lambda r: r.update(
    ProjectileType="Molotov", FuseTime=10, bDetonateOnImpact=True, bIsExplosive=False, ExplosionEffect="None", DetonationSound="None", FlashEffect="None",
    SmokeEffect="None", TrailEffect=ref("Niagara.NiagaraSystem", FX + "/NS_MolotovWick"), TrailOffsetDist=0, OwnerDamageScale=1,
    BreakSound=ref("Engine.SoundCue", SND + "SCue_Molotov_Break"), FireLoopSound=ref("Engine.SoundWave", SND + "Clips/SW_Fire_Loop")))
update("DT_ThrowableWeapon", lambda r: r.update(
    WeaponName="ThrowableWeaponName_Molotov", ThrowableWeaponPDA="ThrowableWeapon:PDA_Molotov", WeaponImage_HUD=icon, WeaponImage_Inventory=icon))


# --- Blueprint defaults
def enum(owner, prop, name):
    return getattr(type(owner.get_editor_property(prop)), name)


def show(owner, component, transform=None):
    c = next(c for c in owner.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == component)
    c.set_editor_property("static_mesh", bottle)
    c.set_editor_property("override_materials", [])
    if transform:
        c.set_editor_property("relative_location", transform[0])
        c.set_editor_property("relative_rotation", transform[1])


o = unreal.get_default_object(cls(PROJECTILE % NAME))
row = o.get_editor_property("projectile_data_table_handle")
row.set_editor_property("row_name", NAME)
o.set_editor_property("projectile_data_table_handle", row)
show(o, "ProjectileMesh")
pda = load(PDA % NAME)
pda.set_editor_property("projectile_class", cls(PROJECTILE % NAME))
p, w = unreal.get_default_object(cls(PICKUP % NAME)), unreal.get_default_object(cls(WEAPON % NAME))
show(p, "IntactMesh", (unreal.Vector(0, 0, 4), unreal.Rotator(0, 90, 0)))
w.set_editor_property("weapon_row_name", NAME)
w.set_editor_property("throwable_weapon_name", enum(w, "throwable_weapon_name", "THROWABLE_WEAPON_NAME_MOLOTOV"))
w.set_editor_property("item_name", enum(w, "item_name", "ITEM_NAME_MOLOTOV"))
w.set_editor_property("item_id", NAME)
w.set_editor_property("item_pick_up_class", cls(PICKUP % NAME))
p.set_editor_property("item_class", cls(WEAPON % NAME))
p.set_editor_property("item_name", enum(p, "item_name", "ITEM_NAME_MOLOTOV"))
for pattern in (PROJECTILE, WEAPON, PICKUP, PDA):
    E.save_asset(pattern % NAME, False)

config = load("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default")
pool = list(config.get_editor_property("item_pool"))
if not any("BP_Molotov" in str(i.get_editor_property("item_class")) for i in pool):
    flash = next(i for i in pool if "BP_Flashbang" in str(i.get_editor_property("item_class")))
    entry = flash.copy()
    entry.set_editor_property("item_class", cls(WEAPON % NAME))
    pool.append(entry)
    config.set_editor_property("item_pool", pool)
    E.save_loaded_asset(config, False)

# --- the exit door must survive a fire. AExitDoor and the lifts are set in C++, this Blueprint is an ordinary door.
EXIT = "/Game/BORANAGA/Objects/Door/BP_DestructibleDoor_Rotate_Exit"
door = unreal.get_default_object(cls(EXIT))
if door.get_editor_property("can_burn"):
    door.set_editor_property("can_burn", False)
    E.save_asset(EXIT, False)
unreal.log_warning("THROW Molotov done")
