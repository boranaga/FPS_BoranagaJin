"""Step 1: meshes, materials, smoke effect and the flashbang Blueprints. Run headless with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin,GeometryScripting
    -unattended -RenderOffscreen -AllowCommandletRendering
Existing assets are kept, except the ones this script makes itself.
"""
import os
import sys
import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from throwable_shapes import build  # noqa: E402

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
ROOT = "/Game/BORANAGA/Weapons/ThrowableWeapon"
FX = "/Game/BORANAGA/Effect/Throwable"


def fresh(path):
    if E.does_asset_exist(path):
        E.delete_asset(path)
    return path.rsplit("/", 1)


def material(path, **settings):
    folder, name = fresh(path)
    m = T.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    for key, value in settings.items():
        m.set_editor_property(key, value)
    return m


def scalar(m, name, value, prop, y):
    n = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    assert M.connect_material_property(n, "", prop)


def color(m, name, value, prop, y):
    n = M.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", value)
    assert M.connect_material_property(n, "", prop)


def finish(m):
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    return m


P = unreal.MaterialProperty
# --- body materials
body = material(ROOT + "/Materials/M_Throwable")
color(body, "Color", unreal.LinearColor(0.1, 0.1, 0.1, 1), P.MP_BASE_COLOR, 0)
scalar(body, "Metallic", 0.0, P.MP_METALLIC, 250)
scalar(body, "Roughness", 0.6, P.MP_ROUGHNESS, 350)
finish(body)


def instance(path, parent, scalars=(), vectors=()):
    folder, name = fresh(path)
    i = T.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(i, parent)
    for k, v in scalars:
        M.set_material_instance_scalar_parameter_value(i, k, v)
    for k, v in vectors:
        M.set_material_instance_vector_parameter_value(i, k, unreal.LinearColor(*v))
    M.update_material_instance(i)
    E.save_loaded_asset(i, False)
    return i


def look(name, rgb, metallic, roughness):
    return instance(ROOT + "/Materials/MI_Throwable_" + name, body, (("Metallic", metallic), ("Roughness", roughness)), (("Color", (*rgb, 1)),))


metal = look("Metal", (0.10, 0.105, 0.10), 0.9, 0.45)
LOOKS = {
    "Grenade": [look("Olive", (0.05, 0.065, 0.025), 0.1, 0.65), metal, look("Yellow", (0.6, 0.35, 0.02), 0.0, 0.5)],
    "SmokeGrenade": [look("Khaki", (0.11, 0.105, 0.04), 0.1, 0.6), metal, look("White", (0.7, 0.7, 0.66), 0.0, 0.5)],
    "Flashbang": [look("Steel", (0.32, 0.34, 0.36), 0.8, 0.4), metal, look("Blue", (0.03, 0.17, 0.55), 0.0, 0.5)],
}

# --- trajectory preview
arc = material(ROOT + "/Materials/M_ThrowableTrajectory", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT,
               shading_model=unreal.MaterialShadingModel.MSM_UNLIT, used_with_spline_meshes=True)
color(arc, "TintColor", unreal.LinearColor(1, 0.03, 0.03, 1), P.MP_EMISSIVE_COLOR, 0)
scalar(arc, "Opacity", 0.5, P.MP_OPACITY, 250)
finish(arc)
cdo = unreal.get_default_object(unreal.load_class(None, ROOT + "/BP_ThrowableTrajectoryIndicator.BP_ThrowableTrajectoryIndicator_C"))
cdo.set_editor_property("arc_material", arc)
cdo.set_editor_property("impact_material", arc)
E.save_asset(ROOT + "/BP_ThrowableTrajectoryIndicator", False)

# --- meshes
for name, slots in LOOKS.items():
    mesh = unreal.DynamicMesh()
    for points, triangles, slot in build(name):
        b = unreal.GeometryScriptSimpleMeshBuffers()
        b.set_editor_property("vertices", [unreal.Vector(*p) for p in points])
        b.set_editor_property("uv0", [unreal.Vector2D(p[0] * 0.1 + p[1] * 0.1, p[2] * 0.1) for p in points])
        b.set_editor_property("triangles", [unreal.IntVector(*t) for t in triangles])
        unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, slot)
    volume = unreal.GeometryScript_MeshQueries.get_mesh_volume_area(mesh)
    if volume[1] < 0:
        unreal.GeometryScript_Normals.flip_normals(mesh)
    split = unreal.GeometryScriptSplitNormalsOptions()
    split.set_editor_property("opening_angle_deg", 35.0)
    unreal.GeometryScript_Normals.compute_split_normals(mesh, split, unreal.GeometryScriptCalculateNormalsOptions())
    path = "%s/Meshes/SM_%s" % (ROOT, name)
    fresh(path)
    asset = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, unreal.GeometryScriptCreateNewStaticMeshAssetOptions())[0]
    asset.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=s, material_slot_name=n)
                                                   for s, n in zip(slots, ("Body", "Metal", "Marking"))])
    options = unreal.GeometryScriptCollisionFromMeshOptions()
    options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.CAPSULES)
    options.set_editor_property("max_shape_count", 1)
    options.set_editor_property("auto_detect_spheres", False)
    options.set_editor_property("auto_detect_boxes", False)
    solid = unreal.DynamicMesh()
    unreal.GeometryScript_Primitives.append_cylinder(solid, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), 4.0, 11.0, 12, 0, True, unreal.GeometryScriptPrimitiveOriginMode.CENTER)
    unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(solid, asset, options)
    E.save_loaded_asset(asset, False)
    unreal.log_warning("THROW mesh %s volume %s bounds %s" % (name, volume, asset.get_bounding_box()))

# --- smoke: lit, because an unlit cloud would glow in a dark room
folder, _ = fresh(FX + "/M_SmokeGrenade")
E.duplicate_asset("/Game/BORANAGA/Effect/Gas/M_GasSprite", FX + "/M_SmokeGrenade")
smoke = E.load_asset(FX + "/M_SmokeGrenade")
smoke.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
smoke.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
tint = M.get_material_property_input_node(smoke, P.MP_EMISSIVE_COLOR)
assert M.connect_material_property(tint, "", P.MP_BASE_COLOR)
# A trace of own light keeps the cloud visible in a black room.
faint = M.create_material_expression(smoke, unreal.MaterialExpressionMultiply, -300, 700)
faint.set_editor_property("const_b", 0.004)
assert M.connect_material_expressions(tint, "", faint, "A") and M.connect_material_property(faint, "", P.MP_EMISSIVE_COLOR)
finish(smoke)
smoke_look = instance(FX + "/MI_SmokeGrenade", smoke, (("OpacityMultiplier", 1.0), ("DepthFadeDistance", 60.0)), (("GasTint", (0.62, 0.63, 0.65, 1)),))

SPAWN = """
/* Smoke grenade spawn. JetLength = radius of the smoke. Only 1 of 6 sprites lives; the others are gone at once. */
float Keep = step(R0, 0.166);
float Phi = 6.28318530718 * R1;
float Up = saturate(R2);
float Flat = sqrt(max(0.0, 1.0 - Up * Up));
float Dist = max(1.0, JetLength) * 0.8 * pow(max(0.0001, R3), 0.4);
float3 Goal = Dist * float3(Flat * cos(Phi), Flat * sin(Phi), 0.65 * Up);
float Life = 5.0;
SpawnPosition = 0.45 * Goal + float3(0.0, 0.0, 20.0);
SpawnVelocity = 0.55 * Goal / Life;
Lifetime = lerp(0.001, Life, Keep) + 0.0 * (JetSpeed + JetHalfAngle + HoleRadius);
"""
UPDATE = """
/* Smoke grenade look: fades in while it spreads, thins out at the end of its life. */
float t = saturate(NormalizedAge);
float i = saturate(t / 0.18);
float o = saturate((t - 0.55) / 0.45);
float fade = i * i * (3.0 - 2.0 * i) * (1.0 - o * o * (3.0 - 2.0 * o));
float size = max(1.0, JetLength) * lerp(0.45, 0.85, t) + 0.0 * (HoleRadius + JetHalfAngle);
SpriteSize = float2(size, size);
GasColor = float4(1.0, 1.0, 1.0, 0.55 * fade);
"""


def effect(name, look, spawn, update):
    """NS_GasJet with other HLSL. Saving compiles it."""
    fresh(FX + "/" + name)
    E.duplicate_asset("/Game/BORANAGA/Effect/Gas/NS_GasJet_Base", FX + "/" + name)
    base = "%s/%s.%s" % (FX, name, name)
    for module, code in (("GasJetSpawn", spawn), ("GasJetUpdate", update)):
        node = unreal.find_object(None, "%s:%s.NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0" % (base, module))
        assert node, module
        unreal.SystemLibrary.execute_console_command(None, "set %s CustomHlsl %s" % (node.get_path_name(), " ".join(code.split())))
    unreal.find_object(None, base + ":GasJetEmitter_0.NiagaraSpriteRendererProperties_0").set_editor_property("material", look)
    E.save_asset(FX + "/" + name, False)


effect("NS_SmokeGrenade", smoke_look, SPAWN, UPDATE)
# The puff of a flashbang glows for a moment and leaves thin smoke. The game stops the emission after 0.1 s.
effect("NS_Flashbang", instance(FX + "/MI_Flashbang", E.load_asset("/Game/BORANAGA/Effect/Gas/M_GasSprite"),
                                (("OpacityMultiplier", 1.0), ("DepthFadeDistance", 20.0)), (("GasTint", (1, 1, 1, 1)),)), """
float Phi = 6.28318530718 * R1;
float Up = saturate(R2);
float Flat = sqrt(max(0.0, 1.0 - Up * Up));
SpawnPosition = float3(0.0, 0.0, 10.0);
SpawnVelocity = lerp(20.0, 130.0, R3) * float3(Flat * cos(Phi), Flat * sin(Phi), Up);
Lifetime = lerp(0.8, 1.6, R0) + 0.0 * (JetSpeed + JetLength + JetHalfAngle + HoleRadius);
""", """
float t = saturate(NormalizedAge);
float hot = saturate(1.0 - t * 9.0);
float size = lerp(35.0, 130.0, sqrt(t)) + 45.0 * hot + 0.0 * (HoleRadius + JetLength + JetHalfAngle);
SpriteSize = float2(size, size);
float glow = 0.05 + 25.0 * hot * hot;
GasColor = float4(glow, glow, glow, lerp(0.28 * (1.0 - t) * (1.0 - t), 0.9, hot));
""")

# --- Blueprints of the flashbang, from the smoke grenade
W = "/Game/BORANAGA/Weapons"
for source, target in ((W + "/ThrowableWeaponProjectile/BP_SmokeGrenadeProjectile", W + "/ThrowableWeaponProjectile/BP_FlashbangProjectile"),
                       (W + "/ThrowableWeapon/BP_SmokeGrenade", W + "/ThrowableWeapon/BP_Flashbang"),
                       (W + "/PickUp/BP_PickUp_SmokeGrenade", W + "/PickUp/BP_PickUp_Flashbang"),
                       ("/Game/GameAttributes/DataAssets/PDA_SmokeGrenade", "/Game/GameAttributes/DataAssets/PDA_Flashbang")):
    if not E.does_asset_exist(target):
        assert E.duplicate_asset(source, target)
        E.save_asset(target, False)
bp = E.load_asset(W + "/ThrowableWeapon/BP_Flashbang")
unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.load_class(None, "/Script/FPS_BoranagaJin.Flashbang"))
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
E.save_loaded_asset(bp, False)

# --- sounds fade with the distance like the doors; the blast is heard further
SND = "/Game/BORANAGA/Sound/Throwable"
for name, falloff in (("SA_Throwable", 3000.0), ("SA_Throwable_Blast", 7000.0)):
    if not E.does_asset_exist(SND + "/" + name):
        E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", SND + "/" + name)
        sa = E.load_asset(SND + "/" + name)
        a = sa.get_editor_property("attenuation")
        a.set_editor_property("falloff_distance", falloff)
        sa.set_editor_property("attenuation", a)
        E.save_loaded_asset(sa, False)
unreal.log_warning("THROW step 1 done")
