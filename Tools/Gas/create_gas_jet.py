"""Look of the gas: the leak of AGasPipe (NS_GasJet), the haze of a whole ARoom (NS_RoomGas), their materials and the noise
texture they share. Edit the HLSL below and run again.
Run headless with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
    -unattended -RenderOffscreen -AllowCommandletRendering
Only the full editor can import the texture, and only the commandlet can write the HLSL. To replace T_SteamNoise, delete it
and run this first with -ExecutePythonScript=<this file> instead of -run=pythonscript -script=<this file>.

NS_GasJet has two emitters: GasJetEmitter (thin streaks out of the hole) and GasCloud (the steam that piles up where the
jet ends). Python cannot add emitters, so the asset itself is the source of that structure; this script only fills it.
User.CloudRate (15 by default) is the number of puffs per second of GasCloud. AGasPipe lowers it when holes share a cloud.
NS_RoomGas: C++ sets User.FogSpawnRate from the room volume (ARoom::UpdateVisuals) and User.GasConcentration. The particles
only carry the numbers; the material shapes the haze, thins it toward the ceiling and cuts it off at the walls of the room.
NS_GasJet_Base is the old single emitter effect. The other effect scripts in Tools copy that one, not NS_GasJet.
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
FX = "/Game/BORANAGA/Effect/Gas"
NS = FX + "/NS_GasJet"
ROOM = FX + "/NS_RoomGas"

# --- particles. The HLSL runs on the CPU VM: arithmetic only, no branches, no smoothstep.
# Local space: the hole is at the origin, +X is the jet. JetLength = distance to the end of the jet or to the wall it hits.
JET_SPAWN = """
/* One sprite spans the whole jet and hardly moves; the material lets the gas rush through it. */
float a = radians(clamp(JetHalfAngle, 1.0, 60.0)) * 0.45;
float off = a * sqrt(saturate(R0));
float phi = 6.28318530718 * R1;
float3 Dir = float3(cos(off), sin(off) * cos(phi), sin(off) * sin(phi));
SpawnPosition = Dir * max(10.0, JetLength) * 0.5;
SpawnVelocity = Dir * 3.0;
Lifetime = lerp(0.45, 0.9, R2) + 0.0 * (R3 + JetSpeed + HoleRadius);
"""
JET_UPDATE = """
/* GasColor.r = age, g = width at the hole / width at the end, b = length in units of 300 cm, a = opacity. */
float t = saturate(NormalizedAge);
float L = max(10.0, JetLength);
float End = HoleRadius + L * tan(clamp(JetHalfAngle, 1.0, 60.0) * 0.0174532925) * 0.85;
SpriteSize = float2(2.0 * End, L);
float fade = saturate(t * 4.0) * saturate((1.0 - t) * 2.5);
GasColor = float4(t, saturate(HoleRadius / End), L / 300.0, 0.4 * fade);
"""
CLOUD_SPAWN = """
/* Puffs start over the last part of the jet, most at its end, and roll outward from there. */
float L = max(10.0, JetLength);
float Along = L * lerp(0.5, 1.0, sqrt(saturate(R0)));
float phi = 6.28318530718 * R1;
float3 Side = float3(0.0, cos(phi), sin(phi));
float Reach = HoleRadius + Along * tan(clamp(JetHalfAngle, 1.0, 60.0) * 0.0174532925);
SpawnPosition = float3(Along, 0.0, 0.0) + Side * Reach * 0.7 * R2;
SpawnVelocity = Side * lerp(10.0, 48.0, R3) + float3(lerp(24.0, -42.0, frac(R2 * 5.0)), 0.0, 0.0);
Lifetime = lerp(2.2, 4.0, frac(R3 * 7.0)) + 0.0 * JetSpeed;
"""
CLOUD_UPDATE = """
/* GasColor.r = age, a = opacity. The input named JetHalfAngle carries User.CloudRate here, the puffs per second. */
/* Holes that share a cloud make fewer puffs (AGasPipe::GetCloudRate), each of them thicker. */
float t = saturate(NormalizedAge);
float Size = lerp(60.0, 105.0, saturate(JetLength / 250.0));
float s = Size * lerp(0.7, 2.6, sqrt(t)) + 0.0 * HoleRadius;
SpriteSize = float2(s, s);
float in01 = saturate(t * 6.0);
GasColor = float4(t, 0.0, 0.0, min(0.6, 0.17 * 15.0 / max(1.0, JetHalfAngle)) * in01 * (1.0 - t) * sqrt(1.0 - t));
"""
# Local space: the center of the room. RoomHalfExtent in cm.
ROOM_SPAWN = """
float3 e = max(RoomHalfExtent, float3(1.0, 1.0, 1.0));
SpawnPosition = (2.0 * saturate(float3(R0, R1, R2)) - 1.0) * e;
"""
ROOM_UPDATE = """
/* GasColor.rgb = half size of the room in units of 1000 cm, a = optical depth of one puff. */
float3 e = max(RoomHalfExtent, float3(1.0, 1.0, 1.0));
BoundedPosition = clamp(LocalPosition, -e, e);
float t = saturate(NormalizedAge);
float life = saturate(t * 4.0) * saturate((1.0 - t) * 4.0);
life = life * life * (3.0 - 2.0 * life);
float c = saturate(GasConcentration);
/* The number of puffs has limits (ARoom::UpdateVisuals); each one is thicker where there are too few. */
float Wanted = e.x * e.y * e.z * 0.00000096;
GasColor = float4(e * 0.001, 3.0 * c * life * Wanted / clamp(Wanted, 18.0, 170.0));
"""

# --- pixels. All return (opacity, brightness).
JET_PIXELS = """
// u: 0 at the hole, 1 at the end. x: -1..1 across the cone.
float u = 1.0 - UV.y;
float x = (UV.x * 2.0 - 1.0) / lerp(Particle.g, 1.0, u);
float cone = saturate(1.0 - abs(x));
cone = cone * cone * (3.0 - 2.0 * cone);
float seed = Random * 17.31;
float rush = Particle.r * 1.6;
// Noise pulled long in the direction of the jet gives streaks; the coarse layer breaks them up.
float a = Texture2DSample(Noise, NoiseSampler, float2(x * 0.30 + seed, u * 0.22 * Particle.b - rush + seed * 0.7)).g;
float b = Texture2DSample(Noise, NoiseSampler, float2(x * 0.16 - seed, u * 0.45 * Particle.b - rush * 0.8)).r;
float streak = saturate((a * 0.55 + b * 0.85 - 0.38) * 1.5);
float ends = saturate(u * 30.0) * pow(saturate(1.0 - u), 0.8);
return float2(cone * streak * ends * lerp(1.0, 0.55, u) * Particle.a, 1.0);
"""
CLOUD_PIXELS = """
float2 p = UV * 2.0 - 1.0;
float angle = Random * 6.2831853;
float sn, cs;
sincos(angle, sn, cs);
p = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
float body = saturate(1.0 - dot(p, p));
float2 seed = float2(Random * 13.7, Random * 29.3);
float age = Particle.r;
// The shape of the puff folds slowly while it grows.
float2 fold = Texture2DSample(Noise, NoiseSampler, p * 0.11 + seed + age * 0.05).br - 0.5;
float n = Texture2DSample(Noise, NoiseSampler, p * 0.17 + seed.yx + fold * 0.16 - age * 0.04).r;
float fine = Texture2DSample(Noise, NoiseSampler, p * 0.30 + seed + fold * 0.22).g;
float cut = n * 0.8 + fine * 0.2;
// Old puffs are eaten away from the edge inward.
float d = saturate(body * 1.5 + cut - lerp(0.85, 1.15, age));
// Darker folds keep the cloud from turning into a flat white patch.
return float2(d * d * (3.0 - 2.0 * d) * saturate(body * 3.0) * Particle.a, lerp(0.35, 1.1, saturate(cut * 1.6 - 0.3)));
"""
ROOM_PIXELS = """
float2 p = UV * 2.0 - 1.0;
float angle = Random * 6.2831853;
float sn, cs;
sincos(angle, sn, cs);
p = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
float body = saturate(1.0 - dot(p, p));
body = body * body * (3.0 - 2.0 * body);
float2 seed = float2(Random * 13.7, Random * 29.3);
// The same folding noise as the cloud of the leak, larger and slower.
float2 fold = Texture2DSample(Noise, NoiseSampler, p * 0.13 + seed + Time * 0.008).br - 0.5;
float n = Texture2DSample(Noise, NoiseSampler, p * 0.20 + seed.yx + fold * 0.18 - Time * 0.006).r;
float fine = Texture2DSample(Noise, NoiseSampler, p * 0.42 + seed + fold * 0.25).g;
float cut = n * 0.75 + fine * 0.25;
float d = body * saturate(cut * 1.9 - 0.3);
// Cut at the walls, floor and ceiling of the room, so that no haze shows in the next room.
float3 e = Particle.rgb * 1000.0;
float3 in3 = saturate((e - abs(Local)) / 35.0);
d *= in3.x * in3.y * in3.z;
// Thicker near the floor.
float h = saturate((Local.z + e.z) / max(1.0, 2.0 * e.z));
d *= lerp(1.7, 0.55, sqrt(h));
return float2(1.0 - exp(-Particle.a * d), lerp(0.55, 1.05, saturate(cut * 1.6 - 0.3)));
"""


def noise():
    if E.does_asset_exist(FX + "/T_SteamNoise"):
        return E.load_asset(FX + "/T_SteamNoise")
    task = unreal.AssetImportTask()
    task.filename = os.path.join(HERE, "steam_noise.png")
    task.destination_path, task.destination_name = FX, "T_SteamNoise"
    task.automated = task.replace_existing = True
    task.save = False
    T.import_asset_tasks([task])
    texture = E.load_asset(FX + "/T_SteamNoise")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    E.save_loaded_asset(texture, False)
    return texture


def material(name, texture, pixels, opacity, fade, near_start=15.0, near_length=70.0, room=False):
    """Lit by the volume lighting, like the smoke grenade: an unlit cloud would glow in a dark room."""
    path = FX + "/" + name
    m = E.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, FX, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    for key, value in (("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT), ("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT),
                       ("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL),
                       ("two_sided", True), ("used_with_niagara_sprites", True)):
        m.set_editor_property(key, value)

    def node(kind, x, y, **values):
        n = M.create_material_expression(m, getattr(unreal, "MaterialExpression" + kind), x, y)
        for key, value in values.items():
            n.set_editor_property(key, value)
        return n

    def link(a, out, b, pin):
        assert M.connect_material_expressions(a, out, b, pin), (name, pin)

    tint = node("VectorParameter", -900, -300, parameter_name="GasTint", default_value=unreal.LinearColor(0.80, 0.82, 0.76, 1.0))
    glow = node("ScalarParameter", -900, -100, parameter_name="SelfLight", default_value=0.0006)
    faint = node("Multiply", -600, -150)
    custom = node("Custom", -600, 100, code=pixels.strip(), output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT2, description=name)
    color = node("ParticleColor", -1200, 250)
    rgba = node("AppendVector", -900, 250)
    link(color, "", rgba, "A")
    link(color, "A", rgba, "B")
    sources = (("UV", node("TextureCoordinate", -900, 50)), ("Noise", node("TextureObject", -900, 450, texture=texture)),
               ("Particle", rgba), ("Random", node("ParticleRandom", -900, 700)))
    if room:
        local = node("TransformPosition", -900, 850, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                     transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
        link(node("WorldPosition", -1200, 850), "", local, "")
        sources += (("Local", local), ("Time", node("Time", -900, 1000)))
    pins = []
    for pin_name, _ in sources:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pin_name)
        pins.append(pin)
    custom.set_editor_property("inputs", pins)
    for pin_name, source in sources:
        link(source, "", custom, pin_name)
    opacity_part = node("ComponentMask", -450, 100, r=True, g=False, b=False, a=False)
    shade_part = node("ComponentMask", -450, -250, r=False, g=True, b=False, a=False)
    link(custom, "", opacity_part, "")
    link(custom, "", shade_part, "")
    shaded = node("Multiply", -300, -300)
    link(tint, "", shaded, "A")
    link(shade_part, "", shaded, "B")
    link(shaded, "", faint, "A")
    link(glow, "", faint, "B")
    strength = node("Multiply", -300, 100)
    link(opacity_part, "", strength, "A")
    link(node("ScalarParameter", -600, 400, parameter_name="OpacityMultiplier", default_value=opacity), "", strength, "B")
    # No hard cut where a sprite meets a wall, and no pop when the camera walks through one.
    soft = node("DepthFade", -100, 100)
    link(strength, "", soft, "Opacity")
    link(node("ScalarParameter", -300, 400, parameter_name="DepthFadeDistance", default_value=fade), "", soft, "FadeDistance")
    near = node("Custom", -300, 600, code="return saturate((Depth - %.1f) / %.1f);" % (near_start, near_length), output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                description="NearFade")
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", "Depth")
    near.set_editor_property("inputs", [pin])
    link(node("PixelDepth", -600, 600), "", near, "Depth")
    final = node("Multiply", 100, 100)
    link(soft, "", final, "A")
    link(near, "", final, "B")
    for source, prop in ((shaded, P.MP_BASE_COLOR), (faint, P.MP_EMISSIVE_COLOR), (final, P.MP_OPACITY)):
        assert M.connect_material_property(source, "", prop)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    unreal.log_warning("GAS %s: %d pixel instructions" % (name, M.get_statistics(m).num_pixel_shader_instructions))
    return m


def write_hlsl(system, module, code):
    node = unreal.find_object(None, "%s.%s:%s.NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0" % (system, system.split("/")[-1], module))
    assert node, module
    # The console command takes the rest of the line verbatim: one line, no // comments.
    unreal.SystemLibrary.execute_console_command(None, "set %s CustomHlsl %s" % (node.get_path_name(), " ".join(code.split())))


def jet(texture):
    looks = {"GasJetEmitter_0": material("M_GasSteamJet", texture, JET_PIXELS, 1.0, 12.0),
             "GasCloud_0": material("M_GasSteam", texture, CLOUD_PIXELS, 1.0, 45.0)}
    system = E.load_asset(NS)
    for module, code in (("GasJetSpawn", JET_SPAWN), ("GasJetUpdate", JET_UPDATE), ("GasJetSpawn_Cloud", CLOUD_SPAWN), ("GasJetUpdate_Cloud", CLOUD_UPDATE)):
        write_hlsl(NS, module, code)
    for emitter, look in looks.items():
        renderer = unreal.find_object(None, "%s.NS_GasJet:%s.NiagaraSpriteRendererProperties_0" % (NS, emitter))
        assert renderer, emitter
        renderer.set_editor_property("material", look)
        renderer.set_editor_property("alignment", unreal.NiagaraSpriteAlignment.VELOCITY_ALIGNED if emitter == "GasJetEmitter_0"
                                     else unreal.NiagaraSpriteAlignment.UNALIGNED)
    # Saving compiles the system.
    E.save_loaded_asset(system, False)


def room(texture):
    look = material("M_GasSteamRoom", texture, ROOM_PIXELS, 1.0, 60.0, 30.0, 220.0, True)
    # NS_RoomGas keeps its material instance; only the parent changes.
    instance = E.load_asset(FX + "/MI_RoomGas")
    instance.set_editor_property("base_property_overrides", unreal.MaterialInstanceBasePropertyOverrides())
    M.set_material_instance_parent(instance, look)
    M.clear_all_material_instance_parameters(instance)
    M.update_material_instance(instance)
    E.save_loaded_asset(instance, False)
    system = E.load_asset(ROOM)
    write_hlsl(ROOM, "GasRoomSpawn", ROOM_SPAWN)
    write_hlsl(ROOM, "GasRoomUpdate", ROOM_UPDATE)
    E.save_loaded_asset(system, False)


def main():
    """GAS_ONLY=room or GAS_ONLY=jet in the environment limits the run to that effect."""
    texture = noise()
    only = os.environ.get("GAS_ONLY", "")
    if only != "room":
        jet(texture)
    if only != "jet":
        room(texture)
    unreal.log_warning("GAS done")


main()
