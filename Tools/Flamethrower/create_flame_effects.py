"""Look of the flamethrower (AFlamethrower): the stream, the flames that roll up at its end, and the pilot flame at the nozzle.
Edit the HLSL below and run again with the editor closed:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
    -unattended -RenderOffscreen -AllowCommandletRendering
Each system is a copy of NS_GasJet_Base with other HLSL and M_Flame, so the names of its parameters are those of the gas jet:
User.JetLength, User.JetHalfAngle, User.HoleRadius. It spawns 240 particles per second; the ones that are not wanted get no lifetime.
Particle color: r = heat (1 fresh, 0 burnt out), g = brightness, b = smoke, a = opacity.
"""
import unreal

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
FX = "/Game/BORANAGA/Weapons/Flamethrower/Effect"
BASE = "/Game/BORANAGA/Effect/Gas/NS_GasJet_Base"

# --- particles. The HLSL runs on the CPU VM: arithmetic only, no branches, no smoothstep.
# Stream: +X. JetLength = length up to the front or the first wall, HoleRadius = radius at the nozzle.
STREAM_SPAWN = """
float Phi = 6.28318530718 * R1;
float Side = tan(radians(clamp(JetHalfAngle, 0.0, 45.0))) * sqrt(saturate(R0)) * 1.1;
float Keep = step(frac(R0 * 7.31 + R3 * 3.17), 0.6);
float Speed = lerp(1500.0, 1900.0, R2);
SpawnPosition = float3(8.0 * R3, 0.15 * HoleRadius * cos(Phi), 0.15 * HoleRadius * sin(Phi));
SpawnVelocity = Speed * float3(1.0, Side * cos(Phi), Side * sin(Phi) + 0.03 * R3);
Lifetime = lerp(0.001, max(0.02, max(1.0, JetLength) / Speed), Keep) + 0.0 * JetSpeed;
"""
STREAM_UPDATE = """
/* Thin and white hot at the nozzle, wide at the end. A stream that is cut short by a wall spreads there. */
float t = saturate(NormalizedAge);
float d = t * max(1.0, JetLength);
float cut = saturate(1.0 - JetLength / 760.0);
float size = 2.1 * (0.35 * HoleRadius + 2.2 * d * tan(radians(clamp(JetHalfAngle, 0.0, 45.0)))) + 6.0 + 70.0 * cut * saturate((t - 0.8) * 5.0);
SpriteSize = float2(size, size);
float fade = saturate(t * 25.0) * saturate((1.0 - t) * 4.0);
GasColor = float4(lerp(1.0, 0.72, t), lerp(1.2, 0.22, saturate(t * 2.5)), 0.0, fade);
"""
ROLL_SPAWN = """
/* Slow flames over the last part of the stream: they roll outward and up, and live on when the stream ends. */
float L = max(1.0, JetLength);
float Phi = 6.28318530718 * R1;
float Along = L * lerp(0.35, 1.0, sqrt(saturate(R0)));
float Reach = Along * tan(radians(clamp(JetHalfAngle, 0.0, 45.0)));
float Keep = step(frac(R0 * 7.31 + R3 * 3.17), 0.34);
SpawnPosition = float3(Along, Reach * cos(Phi) * R2, Reach * sin(Phi) * R2);
SpawnVelocity = float3(lerp(60.0, 320.0, R3), 110.0 * cos(Phi) * R2, 110.0 * sin(Phi) * R2 + lerp(40.0, 190.0, frac(R3 * 5.0)));
Lifetime = lerp(0.001, lerp(0.4, 1.15, frac(R2 * 9.0) * frac(R2 * 9.0)), Keep) + 0.0 * (JetSpeed + HoleRadius);
"""
ROLL_UPDATE = """
float t = saturate(NormalizedAge);
float size = lerp(45.0, 115.0, saturate(JetLength / 800.0)) * lerp(0.6, 1.7, sqrt(t)) + 0.0 * (HoleRadius + JetHalfAngle);
SpriteSize = float2(size, size);
GasColor = float4(1.0 - t, lerp(0.5, 1.0, t), saturate((t - 0.35) * 1.6), saturate(t * 8.0) * saturate((1.0 - t) * 3.0));
"""
# Pilot flame: +Z is up, or where the draft bends it. JetLength = strength around 1.
PILOT_SPAWN = """
float Phi = 6.28318530718 * R1;
float Keep = step(frac(R0 * 7.31 + R3 * 3.17), 0.30);
float Lick = step(frac(R2 * 13.0), 0.16);
SpawnPosition = float3(1.5 * R3, 1.2 * R0 * cos(Phi), 1.2 * R0 * sin(Phi));
SpawnVelocity = float3(lerp(-6.0, 10.0, R2), 7.0 * cos(Phi), lerp(38.0, 62.0, R3) + 14.0 * Lick);
Lifetime = lerp(0.001, clamp(JetLength, 0.3, 1.7) * (lerp(0.10, 0.24, R0) + 0.16 * Lick), Keep) + 0.0 * (JetSpeed + JetHalfAngle + HoleRadius);
"""
PILOT_UPDATE = """
float t = saturate(NormalizedAge);
float w = lerp(5.5, 3.6, t) * lerp(0.8, 1.15, saturate(JetLength * 0.6)) + 0.0 * (HoleRadius + JetHalfAngle);
SpriteSize = float2(w, w * lerp(1.3, 2.0, t));
GasColor = float4(1.0 - 0.75 * t, lerp(1.5, 0.8, t), 0.0, saturate(t * 10.0) * saturate((1.0 - t) * 3.0));
"""

# --- pixels. Returns premultiplied color and opacity: flames add up to white where many overlap, smoke covers.
PIXELS = """
float2 p = UV * 2.0 - 1.0;
float body = saturate(1.0 - dot(p, p));
float sn, cs;
sincos(Random * 6.2831853, sn, cs);
p = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);
float2 seed = float2(Random * 13.7, Random * 29.3);
float heat = Particle.r;
float age = 1.0 - heat;
// The shape folds while it grows.
float2 fold = Texture2DSample(Noise, NoiseSampler, p * 0.13 + seed + age * 0.10).br - 0.5;
float n = Texture2DSample(Noise, NoiseSampler, p * 0.22 + seed.yx + fold * 0.22 - age * 0.10).r;
float3 fire = Texture2DSample(Fire, FireSampler, p * 0.20 + seed + fold * 0.25 + age * 0.12).rgb;
float veins = saturate(dot(fire, float3(0.35, 0.55, 0.3)) * 1.7);
float cut = n * 0.6 + veins * 0.5;
// Burnt out flames break up into patches.
float d = saturate((body * 1.25 + cut - lerp(0.95, 1.42, age)) * 2.2);
float soft = d * saturate(body * 4.0);
// Temperature: hot inside, dark red at the edge and at the end.
float k = saturate(soft * lerp(0.35, 1.0, heat) * lerp(0.55, 1.25, veins));
float3 glow = float3(saturate(k * 2.0), k * k * 0.85, k * k * k * 0.38) * Particle.g;
// The smoke is still lit by the fire below it.
float s = saturate(body * 1.4 + n - 0.95) * Particle.b;
float3 smoke = float3(0.16, 0.055, 0.03) * lerp(0.2, 1.6, n) * heat * 1.1;
// Sparks: a few dots that fly apart as the sprite grows.
float2 cell = p * 7.0 + seed;
float2 id = floor(cell);
float pick = frac(sin(dot(id, float2(12.9898, 78.233))) * 43758.5453);
float2 at = frac(cell) - 0.5 - (frac(pick * float2(917.0, 353.0)) - 0.5) * 0.6;
float spark = saturate(1.0 - dot(at, at) * 260.0) * step(0.90, pick) * step(0.02, Particle.b) * saturate(body * 3.0);
glow += float3(3.0, 0.75, 0.12) * spark * saturate(heat * 2.0);
float a = saturate(0.55 * soft + 0.5 * s);
return float4(glow + smoke * s, a) * Particle.a;
"""


def material():
    path = FX + "/M_Flame"
    m = E.load_asset(path) if E.does_asset_exist(path) else T.create_asset("M_Flame", FX, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    for key, value in (("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE), ("shading_model", unreal.MaterialShadingModel.MSM_UNLIT),
                       ("two_sided", True), ("used_with_niagara_sprites", True)):
        m.set_editor_property(key, value)

    def node(kind, x, y, **values):
        n = M.create_material_expression(m, getattr(unreal, "MaterialExpression" + kind), x, y)
        for key, value in values.items():
            n.set_editor_property(key, value)
        return n

    def link(a, out, b, pin):
        assert M.connect_material_expressions(a, out, b, pin), pin

    def custom(code, kind, x, y, sources):
        c = node("Custom", x, y, code=code.strip(), output_type=kind)
        pins = []
        for name, _ in sources:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        c.set_editor_property("inputs", pins)
        for name, source in sources:
            link(source, "", c, name)
        return c

    color = node("ParticleColor", -1200, 250)
    rgba = node("AppendVector", -900, 250)
    link(color, "", rgba, "A")
    link(color, "A", rgba, "B")
    flame = custom(PIXELS, unreal.CustomMaterialOutputType.CMOT_FLOAT4, -600, 100, (
        ("UV", node("TextureCoordinate", -900, 50)), ("Particle", rgba), ("Random", node("ParticleRandom", -900, 700)),
        ("Noise", node("TextureObject", -900, 450, texture=E.load_asset("/Game/BORANAGA/Effect/Gas/T_SteamNoise"))),
        ("Fire", node("TextureObject", -900, 900, texture=E.load_asset("/Game/RPG-FlameAttackVFX/Essentials/Textures/T_TiledFire")))))
    # No hard cut where a sprite meets a wall.
    soft = node("DepthFade", -600, 500)
    soft.set_editor_property("opacity_default", 1.0)
    link(node("ScalarParameter", -900, 1100, parameter_name="DepthFadeDistance", default_value=FADE), "", soft, "FadeDistance")
    strength = node("Multiply", -300, 400)
    link(soft, "", strength, "A")
    link(node("ScalarParameter", -600, 700, parameter_name="Strength", default_value=1.0), "", strength, "B")
    final = node("Multiply", -150, 150)
    link(flame, "", final, "A")
    link(strength, "", final, "B")
    rgb = node("ComponentMask", 50, 50, r=True, g=True, b=True, a=False)
    alpha = node("ComponentMask", 50, 250, r=False, g=False, b=False, a=True)
    link(final, "", rgb, "")
    link(final, "", alpha, "")
    assert M.connect_material_property(rgb, "", P.MP_EMISSIVE_COLOR) and M.connect_material_property(alpha, "", P.MP_OPACITY)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    unreal.log_warning("FLAME: %d pixel instructions" % M.get_statistics(m).num_pixel_shader_instructions)
    return m


def instance(parent, name, **scalars):
    path = FX + "/" + name
    i = E.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, FX, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(i, parent)
    for key, value in scalars.items():
        M.set_material_instance_scalar_parameter_value(i, key, value)
    M.update_material_instance(i)
    E.save_loaded_asset(i, False)
    return i


def system(name, spawn, update, look):
    path = FX + "/" + name
    if not E.does_asset_exist(path):
        assert E.duplicate_asset(BASE, path)
    asset = E.load_asset(path)
    root = "%s.%s:" % (path, name)
    for module, code in (("GasJetSpawn", spawn), ("GasJetUpdate", update)):
        n = unreal.find_object(None, root + module + ".NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0")
        assert n, module
        # The console command takes the rest of the line verbatim: one line, no // comments.
        unreal.SystemLibrary.execute_console_command(None, "set %s CustomHlsl %s" % (n.get_path_name(), " ".join(code.split())))
    renderer = unreal.find_object(None, root + "GasJetEmitter_0.NiagaraSpriteRendererProperties_0")
    assert renderer, name
    renderer.set_editor_property("material", look)
    # Saving compiles the system.
    E.save_loaded_asset(asset, False)
    return asset


FADE = 25.0
flame = material()
stream = system("NS_FlameStream", STREAM_SPAWN, STREAM_UPDATE, flame)
roll = system("NS_FlameRoll", ROLL_SPAWN, ROLL_UPDATE, flame)
# Small sprites right at the metal of the nozzle: the usual fade would eat them.
pilot = system("NS_FlamePilot", PILOT_SPAWN, PILOT_UPDATE, instance(flame, "MI_Flame_Pilot", DepthFadeDistance=1.5))
weapon = unreal.get_default_object(unreal.load_class(None, "/Game/BORANAGA/Weapons/BP_Weapon_Flamethrower.BP_Weapon_Flamethrower_C"))
settings = weapon.get_editor_property("Flame")
for key, value in (("StreamEffect", stream), ("RollEffect", roll), ("PilotEffect", pilot)):
    settings.set_editor_property(key, value)
weapon.set_editor_property("Flame", settings)
E.save_asset("/Game/BORANAGA/Weapons/BP_Weapon_Flamethrower", False)
unreal.log_warning("FLAME: done")
