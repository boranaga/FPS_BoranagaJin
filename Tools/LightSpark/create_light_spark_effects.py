"""Sparks and the puff of smoke of a broken ADestructibleLight.
Edit the HLSL below and run again with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
    -unattended -RenderOffscreen -AllowCommandletRendering
Both systems are copies of NS_GasJet_Base with other HLSL. NS_LightSpark also has the Niagara modules Gravity Force, Drag and
Collision: Python cannot add modules, so a deleted NS_LightSpark comes back without them (see Docs/DestructibleLight_Sparks.md).
240 particles per second are born; the ones that are not wanted get no lifetime. The game stops the emission after SparkTime.
"""
import unreal

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
FX = "/Game/BORANAGA/Effect/Light"

# +X is where the shower goes, down for a lamp on the ceiling.
SPARK_SPAWN = """
/* A shower of drops. Most of them just fall, some jump to the side first. */
float Phi = 6.28318530718 * R1;
float Jump = R3 * R3 * R3;
float Side = lerp(10.0, 190.0, Jump);
float Keep = step(frac(R0 * 7.31 + R3 * 3.17), 0.8);
SpawnPosition = float3(0.0, 3.0 * R2 * cos(Phi), 3.0 * R2 * sin(Phi));
SpawnVelocity = float3(lerp(90.0, -60.0, R2) + 60.0 * Jump, Side * cos(Phi), Side * sin(Phi));
Lifetime = lerp(0.001, lerp(0.75, 2.0, R0 * R0), Keep) + 0.0 * (JetSpeed + JetLength + JetHalfAngle + HoleRadius);
"""
SPARK_UPDATE = """
/* Molten drops: yellow, then orange, dark red at the end. Shorter and thicker than the sparks of the electric wire. */
float t = saturate(NormalizedAge);
float glow = 45.0 * (1.0 - t) * (1.0 - t) + 1.5 * (1.0 - t);
SpriteSize = float2(lerp(0.8, 0.45, t), lerp(9.0, 0.9, saturate(t * 1.3))) + 0.0 * (HoleRadius + JetLength + JetHalfAngle);
float3 hot = lerp(float3(1.0, 0.62, 0.22), float3(1.0, 0.28, 0.04), saturate(t * 3.0));
GasColor = float4(glow * lerp(hot, float3(0.9, 0.06, 0.01), saturate(t * 2.0 - 0.9)), 1.0 - t * t * t);
"""
SMOKE_SPAWN = """
float Phi = 6.28318530718 * R1;
float Keep = step(frac(R0 * 7.31 + R3 * 3.17), 0.12);
SpawnPosition = float3(2.0, 3.0 * R2 * cos(Phi), 3.0 * R2 * sin(Phi));
SpawnVelocity = float3(lerp(4.0, 16.0, R3), 9.0 * cos(Phi), 9.0 * sin(Phi));
Lifetime = lerp(0.001, lerp(1.2, 2.4, R2), Keep) + 0.0 * (JetSpeed + JetLength + JetHalfAngle + HoleRadius);
"""
SMOKE_UPDATE = """
float t = saturate(NormalizedAge);
float size = lerp(5.0, 34.0, sqrt(t)) + 0.0 * (HoleRadius + JetLength + JetHalfAngle);
SpriteSize = float2(size, size);
GasColor = float4(1.0, 1.0, 1.0, 0.10 * saturate(t * 8.0) * (1.0 - t) * (1.0 - t));
"""


def look(name, parent, fade, tint):
    path = FX + "/" + name
    i = E.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, FX, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(i, E.load_asset(parent))
    M.set_material_instance_scalar_parameter_value(i, "OpacityMultiplier", 1.0)
    M.set_material_instance_scalar_parameter_value(i, "DepthFadeDistance", fade)
    M.set_material_instance_vector_parameter_value(i, "GasTint", unreal.LinearColor(*tint, 1))
    M.update_material_instance(i)
    E.save_loaded_asset(i, False)
    return i


def system(name, spawn, update, material, aligned):
    path = FX + "/" + name
    if not E.does_asset_exist(path):
        assert E.duplicate_asset("/Game/BORANAGA/Effect/Gas/NS_GasJet_Base", path)
    asset = E.load_asset(path)
    root = "%s.%s:" % (path, name)
    for module, code in (("GasJetSpawn", spawn), ("GasJetUpdate", update)):
        node = unreal.find_object(None, root + module + ".NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0")
        assert node, module
        # The console command takes the rest of the line verbatim: one line, no // comments.
        unreal.SystemLibrary.execute_console_command(None, "set %s CustomHlsl %s" % (node.get_path_name(), " ".join(code.split())))
    sprites = unreal.find_object(None, root + "GasJetEmitter_0.NiagaraSpriteRendererProperties_0")
    sprites.set_editor_property("material", material)
    if aligned:
        sprites.set_editor_property("alignment", unreal.NiagaraSpriteAlignment.VELOCITY_ALIGNED)
    # Saving compiles the system.
    assert E.save_loaded_asset(asset, False)


system("NS_LightSpark", SPARK_SPAWN, SPARK_UPDATE, look("MI_LightSpark", "/Game/BORANAGA/Effect/Gas/M_GasSprite", 0.5, (1, 1, 1)), True)
system("NS_LightSparkSmoke", SMOKE_SPAWN, SMOKE_UPDATE, look("MI_LightSparkSmoke", "/Game/BORANAGA/Effect/Throwable/M_SmokeGrenade", 8.0, (0.5, 0.5, 0.52)), False)
unreal.log_warning("SPARKFX done")
