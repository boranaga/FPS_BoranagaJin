"""Everything of the flare that is not C++: stick, Blueprints and data. Run headless with the editor closed,
same command line as create_throwable_assets.py. Safe to run again; values already tuned in the data tables are kept.
Needs the icon FlareImg (make_flashbang_icon.py <png> Flare), the sounds (make_throwable_sounds.py) and NS_Flare."""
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
NAME, SOURCE = "Flare", "Grenade"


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


# --- stick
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
    unreal.GeometryScript_Primitives.append_cylinder(solid, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), 1.6, 22.0, 12, 0, True, unreal.GeometryScriptPrimitiveOriginMode.CENTER)
    unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(solid, asset, options)
    # The burning end, in the hand and on the floor.
    socket = unreal.new_object(unreal.StaticMeshSocket, asset)
    socket.set_editor_property("socket_name", "FlareTip")
    socket.set_editor_property("relative_location", unreal.Vector(0, 0, 11))
    asset.add_socket(socket)
stick = load(MESH)
slots = (look("FlareRed", (0.42, 0.012, 0.008), 0.0, 0.6), look("FlareCap", (0.03, 0.03, 0.03), 0.0, 0.5), look("FlareLabel", (0.7, 0.66, 0.54), 0.0, 0.75))
stick.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=s, material_slot_name=n) for s, n in zip(slots, ("Body", "Cap", "Label"))])
E.save_loaded_asset(stick, False)
unreal.log_warning("THROW stick %s socket %s" % (stick.get_bounding_box(), stick.find_socket("FlareTip")))

# --- Blueprints, from the flashbang
PROJECTILE, WEAPON, PICKUP, PDA = (W + "/ThrowableWeaponProjectile/BP_%sProjectile", ROOT + "/BP_%s", W + "/PickUp/BP_PickUp_%s", "/Game/GameAttributes/DataAssets/PDA_%s")
for pattern in (PROJECTILE, WEAPON, PICKUP, PDA):
    if not E.does_asset_exist(pattern % NAME):
        assert E.duplicate_asset(pattern % "Flashbang", pattern % NAME)
bp = load(WEAPON % NAME)
unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.load_class(None, "/Script/FPS_BoranagaJin.Flare"))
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


def with_sounds(text):
    """The nested struct is exported as text."""
    for name, value in (("IgniteSound", ref("Engine.SoundCue", SND + "SCue_Flare_Ignite")), ("LoopSound", ref("Engine.SoundWave", SND + "Clips/SW_Flare_Loop")),
                        ("EndSound", ref("Engine.SoundWave", SND + "Clips/SW_Flare_End"))):
        assert name + "=None" in text, text
        text = text.replace(name + "=None", '%s="%s"' % (name, value))
    return text


icon = ref("Engine.Texture2D", "/Game/BORANAGA/UI/FlareImg")
update("DT_ThrowableWeaponProjectile", lambda r: r.update(
    ProjectileType="Flare", bIsExplosive=False, ExplosionEffect="None", DetonationSound="None", FlashEffect="None", SmokeEffect="None",
    TrailEffect=ref("Niagara.NiagaraSystem", FX + "/NS_Flare"), TrailOffsetDist=0,
    Flare=with_sounds(r["Flare"])))
update("DT_ThrowableWeapon", lambda r: r.update(
    WeaponName="ThrowableWeaponName_Flare", ThrowableWeaponPDA="ThrowableWeapon:PDA_Flare", MaxAmmo=5, WeaponImage_HUD=icon, WeaponImage_Inventory=icon))


# --- Blueprint defaults
def enum(owner, prop, name):
    return getattr(type(owner.get_editor_property(prop)), name)


def show(owner, component, transform=None):
    c = next(c for c in owner.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == component)
    c.set_editor_property("static_mesh", stick)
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
show(p, "IntactMesh", (unreal.Vector(0, 0, 2), unreal.Rotator(0, 90, 0)))
w.set_editor_property("weapon_row_name", NAME)
w.set_editor_property("throwable_weapon_name", enum(w, "throwable_weapon_name", "THROWABLE_WEAPON_NAME_FLARE"))
w.set_editor_property("item_name", enum(w, "item_name", "ITEM_NAME_FLARE"))
w.set_editor_property("item_id", NAME)
w.set_editor_property("item_pick_up_class", cls(PICKUP % NAME))
p.set_editor_property("item_class", cls(WEAPON % NAME))
p.set_editor_property("item_name", enum(p, "item_name", "ITEM_NAME_FLARE"))
for pattern in (PROJECTILE, WEAPON, PICKUP, PDA):
    E.save_asset(pattern % NAME, False)

config = load("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default")
pool = list(config.get_editor_property("item_pool"))
if not any("BP_Flare" in str(i.get_editor_property("item_class")) for i in pool):
    flash = next(i for i in pool if "BP_Flashbang" in str(i.get_editor_property("item_class")))
    entry = flash.copy()
    entry.set_editor_property("item_class", cls(WEAPON % NAME))
    pool.append(entry)
    config.set_editor_property("item_pool", pool)
    E.save_loaded_asset(config, False)

unreal.log_warning("THROW Flare done")
