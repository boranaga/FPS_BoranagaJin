"""Everything of the electric wire that is not C++: meshes, materials, sparks, sounds and BP_DestructibleElectricWire.
Run headless with the editor closed, environment variable WIRE_SOUNDS = output folder of make_electric_wire_sounds.py:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin,GeometryScripting
    -unattended -RenderOffscreen -AllowCommandletRendering
Safe to run again. Values of the Blueprint are only set when it is created."""
import os
import unreal

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
OBJ = "/Game/BORANAGA/Objects/ElectricWire"
SND = "/Game/BORANAGA/Sound/ElectricWire"
FX = "/Game/BORANAGA/Effect/ElectricWire"
say = lambda text: unreal.log_warning("WIREX " + str(text))


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


def get(path, kind, factory):
    folder, name = path.rsplit("/", 1)
    return load(path) if E.does_asset_exist(path) else T.create_asset(name, folder, kind, factory)


# --- materials
def material(name, rgb, metallic, roughness):
    m = get(OBJ + "/" + name, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    m.set_editor_property("used_with_spline_meshes", True)
    color = M.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(*rgb, 1))
    assert M.connect_material_property(color, "", P.MP_BASE_COLOR)
    for i, (key, value, prop) in enumerate((("Metallic", metallic, P.MP_METALLIC), ("Roughness", roughness, P.MP_ROUGHNESS))):
        n = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 250 + 100 * i)
        n.set_editor_property("parameter_name", key)
        n.set_editor_property("default_value", value)
        assert M.connect_material_property(n, "", prop)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    return m


rubber, copper = material("M_ElectricWire", (0.018, 0.018, 0.02), 0.0, 0.55), material("M_ElectricWireCopper", (0.72, 0.3, 0.12), 1.0, 0.35)
G, O = unreal.GeometryScript_Primitives, unreal.GeometryScriptPrimitiveOptions


def tube(mesh, slot, transform, radius, height, sides, rings, top=None):
    options = O()
    options.set_editor_property("material_id", slot)
    if top is None:
        G.append_cylinder(mesh, options, transform, radius, height, sides, rings, True, unreal.GeometryScriptPrimitiveOriginMode.BASE)
    else:
        G.append_cone(mesh, options, transform, radius, top, height, sides, rings, True, unreal.GeometryScriptPrimitiveOriginMode.BASE)


def save_mesh(name, mesh, slots):
    path = OBJ + "/" + name
    if not E.does_asset_exist(path):
        options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
        options.set_editor_property("enable_collision", False)
        unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, options)
    asset = load(path)
    asset.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=s, material_slot_name=n) for n, s in slots])
    E.save_loaded_asset(asset, False)
    b = asset.get_bounding_box()
    say("%s %s %s" % (name, b.min, b.max))
    return asset


wire = unreal.DynamicMesh()
tube(wire, 0, unreal.Transform(rotation=unreal.Rotator(roll=0, pitch=-90, yaw=0)), 1.0, 10.0, 10, 5)
wire_mesh = save_mesh("SM_ElectricWire", wire, (("Rubber", rubber),))
# The bare end: a torn sleeve and seven spread strands.
end = unreal.DynamicMesh()
tube(end, 0, unreal.Transform(location=unreal.Vector(0, 0, -0.6)), 1.12, 1.0, 10, 0, 0.95)
for i in range(7):
    turn, lean = 51.4 * i, 0.0 if i == 6 else 14.0 + 9.0 * (i % 3)
    side = unreal.Vector(1, 0, 0).rotate_angle_axis(turn, unreal.Vector(0, 0, 1)) if hasattr(unreal.Vector, "rotate_angle_axis") else unreal.MathLibrary.rotate_angle_axis(unreal.Vector(1, 0, 0), turn, unreal.Vector(0, 0, 1))
    way = unreal.MathLibrary.rotate_angle_axis(unreal.Vector(0, 0, 1), lean, unreal.MathLibrary.cross_vector_vector(unreal.Vector(0, 0, 1), side))
    spot = unreal.Vector(0, 0, 0) if i == 6 else side.multiply_float(0.5)
    tube(end, 1, unreal.Transform(location=spot, rotation=unreal.MathLibrary.make_rot_from_z(way)), 0.2, 3.0 + 0.7 * (i % 3), 6, 0)
end_mesh = save_mesh("SM_ElectricWireEnd", end, (("Rubber", rubber), ("Copper", copper)))

# --- sparks: the gas jet with other HLSL. The game stops the emission after a tenth of a second.
look = get(FX + "/MI_ElectricSpark", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
M.set_material_instance_parent(look, load("/Game/BORANAGA/Effect/Gas/M_GasSprite"))
M.set_material_instance_scalar_parameter_value(look, "OpacityMultiplier", 1.0)
M.set_material_instance_scalar_parameter_value(look, "DepthFadeDistance", 1.0)
M.set_material_instance_vector_parameter_value(look, "GasTint", unreal.LinearColor(1, 1, 1, 1))
M.update_material_instance(look)
E.save_loaded_asset(look, False)
SPAWN = """
/* Sparks: fly off to all sides, most of them out of the end (+X). */
float Phi = 6.28318530718 * R1;
float Ahead = lerp(-0.5, 1.0, R2);
float Side = sqrt(max(0.0, 1.0 - Ahead * Ahead));
SpawnPosition = float3(0.0, 0.0, 0.0);
SpawnVelocity = lerp(60.0, 420.0, R3 * R3) * float3(Ahead, Side * cos(Phi), Side * sin(Phi));
Lifetime = lerp(0.08, 0.42, R0 * R0) + 0.0 * (JetSpeed + JetLength + JetHalfAngle + HoleRadius);
"""
UPDATE = """
/* Thin streaks that cool down from white blue to orange. */
float t = saturate(NormalizedAge);
float glow = 60.0 * (1.0 - t) * (1.0 - t);
SpriteSize = float2(0.2, lerp(7.0, 2.0, t)) + 0.0 * (HoleRadius + JetLength + JetHalfAngle);
GasColor = float4(glow * lerp(float3(0.7, 0.85, 1.0), float3(1.0, 0.45, 0.1), saturate(t * 2.0)), 1.0 - t * t);
"""
NS = FX + "/NS_ElectricSpark"
if not E.does_asset_exist(NS):
    assert E.duplicate_asset("/Game/BORANAGA/Effect/Gas/NS_GasJet_Base", NS)
load(NS)
base = NS + ".NS_ElectricSpark"
for module, code in (("GasJetSpawn", SPAWN), ("GasJetUpdate", UPDATE)):
    node = unreal.find_object(None, "%s:%s.NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0" % (base, module))
    assert node, module
    unreal.SystemLibrary.execute_console_command(None, "set %s CustomHlsl %s" % (node.get_path_name(), " ".join(code.split())))
sprites = unreal.find_object(None, base + ":GasJetEmitter_0.NiagaraSpriteRendererProperties_0")
sprites.set_editor_property("material", look)
sprites.set_editor_property("alignment", unreal.NiagaraSpriteAlignment.VELOCITY_ALIGNED)
E.save_asset(NS, False)

# --- sounds
for name, inner, falloff in (("SA_Wire", 100.0, 1500.0), ("SA_WireHum", 30.0, 450.0)):
    if not E.does_asset_exist(SND + "/" + name):
        assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", SND + "/" + name)
        near = load(SND + "/" + name)
        a = near.get_editor_property("attenuation")
        a.set_editor_property("attenuation_shape_extents", unreal.Vector(inner, 0.0, 0.0))
        a.set_editor_property("falloff_distance", falloff)
        near.set_editor_property("attenuation", a)
        E.save_loaded_asset(near, False)
waves = {}
for name in ("Spark1", "Spark2", "Spark3", "Shock", "Snap", "Hum"):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(os.environ["WIRE_SOUNDS"], "SW_Wire_%s.wav" % name)
    task.destination_path, task.destination_name = SND, "SW_Wire_" + name
    task.automated = task.replace_existing = True
    task.save = False
    T.import_asset_tasks([task])
    wave = waves[name] = load(SND + "/SW_Wire_" + name)
    wave.set_editor_property("attenuation_settings", load(SND + ("/SA_WireHum" if name == "Hum" else "/SA_Wire")))
    wave.set_editor_property("sound_class_object", load("/Game/BORANAGA/Sound/Settings/SC_SFX"))
    wave.set_editor_property("looping", name == "Hum")
    E.save_loaded_asset(wave, False)

# --- Blueprint
BP = OBJ + "/BP_DestructibleElectricWire"
if not E.does_asset_exist(BP):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.load_class(None, "/Script/FPS_BoranagaJin.DestructibleElectricWire"))
    T.create_asset("BP_DestructibleElectricWire", OBJ, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(unreal.load_class(None, BP + ".BP_DestructibleElectricWire_C"))
    for key, value in (("wire_mesh", wire_mesh), ("cut_end_mesh", end_mesh), ("spark_effect", load(NS)), ("spark_sounds", [waves["Spark1"], waves["Spark2"], waves["Spark3"]]),
                       ("shock_sound", waves["Shock"]), ("hum_loop_sound", waves["Hum"]), ("break_sound", waves["Snap"])):
        cdo.set_editor_property(key, value)
    say("BP saved %s" % E.save_asset(BP, False))
say("done")
