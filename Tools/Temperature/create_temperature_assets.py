"""Everything of the temperature system that is not C++: frost on the screen, visible breath, sounds and the regulator Blueprint.
Run headless with the editor closed, environment variable TEMPERATURE_CLIPS = output folder of make_temperature_sounds.py:
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin,GeometryScripting
    -unattended -RenderOffscreen -AllowCommandletRendering
Safe to run again. Values of the Blueprint are only set when it is created."""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
CLIPS = os.environ["TEMPERATURE_CLIPS"]
E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
T = unreal.AssetToolsHelpers.get_asset_tools()
FX = "/Game/BORANAGA/Effect/Temperature"
SND = "/Game/BORANAGA/Sound/Temperature"
BREATH = "/Game/BORANAGA/Sound/Character/PlayerBreath"
OBJ = "/Game/BORANAGA/Objects/TemperatureRegulator"


def load(path):
    asset = E.load_asset(path)
    assert asset, path
    return asset


def get(path, kind, factory):
    folder, name = path.rsplit("/", 1)
    return load(path) if E.does_asset_exist(path) else T.create_asset(name, folder, kind, factory)


# --- frost on the screen
frost = get(FX + "/M_FrostScreen", unreal.Material, unreal.MaterialFactoryNew())
M.delete_all_material_expressions(frost)
frost.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
frost.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
# After the burning screen (-5), under the frame of the gas mask (-3) and the night vision (0).
frost.set_editor_property("blendable_priority", -4)
custom = M.create_material_expression(frost, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property("code", open(os.path.join(HERE, "frost_screen.hlsl")).read())
custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
custom.set_editor_property("description", "FrostScreen")
scene = M.create_material_expression(frost, unreal.MaterialExpressionSceneTexture, -900, 0)
scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
links = [("Scene", scene, "Color"), ("UV", M.create_material_expression(frost, unreal.MaterialExpressionScreenPosition, -900, 250), "ViewportUV")]
for i, name in enumerate(("Amount", "ScreenFade")):
    node = M.create_material_expression(frost, unreal.MaterialExpressionScalarParameter, -900, 400 + 100 * i)
    node.set_editor_property("parameter_name", name)
    links.append((name, node, ""))
pins = []
for name, _, _ in links:
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", name)
    pins.append(pin)
custom.set_editor_property("inputs", pins)
for name, node, output in links:
    assert M.connect_material_expressions(node, output, custom, name), name
assert M.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
M.recompile_material(frost)
E.save_loaded_asset(frost, False)
unreal.log_warning("TMP M_FrostScreen: %d pixel instructions" % M.get_statistics(frost).num_pixel_shader_instructions)

# --- visible breath: a small soft cloud. The game stops the emission after half a second.
look = get(FX + "/MI_BreathVapor", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
# The material of the smoke grenade is lit, so the breath does not glow in a dark room.
M.set_material_instance_parent(look, load("/Game/BORANAGA/Effect/Throwable/M_SmokeGrenade"))
M.set_material_instance_scalar_parameter_value(look, "OpacityMultiplier", 1.0)
M.set_material_instance_scalar_parameter_value(look, "DepthFadeDistance", 10.0)
M.set_material_instance_vector_parameter_value(look, "GasTint", unreal.LinearColor(0.8, 0.86, 0.92, 1))
M.update_material_instance(look)
E.save_loaded_asset(look, False)
SPAWN = """
/* Breath: +X is where the player looks. 1 of 5 sprites lives, the others are gone at once. */
float Keep = step(R0, 0.2);
float Phi = 6.28318530718 * R1;
float Side = 0.28 * sqrt(saturate(R2));
float Speed = lerp(28.0, 60.0, R3);
SpawnPosition = float3(0.0, 1.5 * cos(Phi) * R2, 1.0 * sin(Phi) * R2);
SpawnVelocity = Speed * float3(1.0, Side * cos(Phi), Side * sin(Phi) - 0.10);
Lifetime = lerp(0.001, lerp(0.8, 1.5, R2), Keep) + 0.0 * (JetSpeed + JetLength + JetHalfAngle + HoleRadius);
"""
UPDATE = """
/* Grows and thins out. */
float t = saturate(NormalizedAge);
float in01 = saturate(t / 0.15);
float size = lerp(4.0, 21.0, sqrt(t)) + 0.0 * (HoleRadius + JetLength + JetHalfAngle);
SpriteSize = float2(size, size);
GasColor = float4(1.0, 1.0, 1.0, 0.045 * in01 * (1.0 - t) * (1.0 - t));
"""
NS = FX + "/NS_BreathVapor"
if not E.does_asset_exist(NS):
    assert E.duplicate_asset("/Game/BORANAGA/Effect/Gas/NS_GasJet_Base", NS)
base = NS + ".NS_BreathVapor"
for module, code in (("GasJetSpawn", SPAWN), ("GasJetUpdate", UPDATE)):
    node = unreal.find_object(None, "%s:%s.NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0" % (load(NS) and base, module))
    assert node, module
    unreal.SystemLibrary.execute_console_command(None, "set %s CustomHlsl %s" % (node.get_path_name(), " ".join(code.split())))
unreal.find_object(None, base + ":GasJetEmitter_0.NiagaraSpriteRendererProperties_0").set_editor_property("material", look)
E.save_asset(NS, False)

# --- sounds
waves = {}
for file in sorted(os.listdir(CLIPS)):
    name, ext = os.path.splitext(file)
    if ext != ".wav":
        continue
    task = unreal.AssetImportTask()
    task.filename = os.path.join(CLIPS, file)
    task.destination_path = SND if "Regulator" in name else BREATH + "/Clips"
    task.destination_name = name
    task.automated = task.replace_existing = True
    task.save = False
    T.import_asset_tasks([task])
    waves[name] = load(task.destination_path + "/" + name)
SA = SND + "/SA_Regulator"
if not E.does_asset_exist(SA):
    assert E.duplicate_asset("/Game/BORANAGA/Sound/Door/SA_Door", SA)
    near = load(SA)
    a = near.get_editor_property("attenuation")
    a.set_editor_property("attenuation_shape_extents", unreal.Vector(150.0, 0.0, 0.0))
    a.set_editor_property("falloff_distance", 1200.0)
    near.set_editor_property("attenuation", a)
    E.save_loaded_asset(near, False)
sfx = load("/Game/BORANAGA/Sound/Settings/SC_SFX")
for name, wave in waves.items():
    if "Regulator" in name:
        wave.set_editor_property("attenuation_settings", load(SA))
        wave.set_editor_property("sound_class_object", sfx)
        wave.set_editor_property("looping", name.endswith("Loop"))
    else:
        wave.set_editor_property("sound_class_object", load(BREATH + "/Clips/" + name.replace("_Cold_", "_Light_")).get_editor_property("sound_class_object"))
    E.save_loaded_asset(wave, False)

# The calm breath cues with the shivering clips.
data = load("/Game/BORANAGA/Sound/GameSoundDataAsset")
sounds = data.get_editor_property("sound_data_map")
for part, key, like in (("In", unreal.SoundID.PLAYER_BREATH_COLD_IN, unreal.SoundID.PLAYER_BREATH_LIGHT_IN),
                        ("Out", unreal.SoundID.PLAYER_BREATH_COLD_OUT, unreal.SoundID.PLAYER_BREATH_LIGHT_OUT)):
    path = BREATH + "/Cues/PlayerBreath_Cold_%s_Cue" % part
    if not E.does_asset_exist(path):
        assert E.duplicate_asset(BREATH + "/Cues/PlayerBreath_Light_%s_Cue" % part, path)
    cue = load(path)
    players = [n for n in cue.get_editor_property("first_node").get_editor_property("child_nodes") if isinstance(n, unreal.SoundNodeWavePlayer)]
    clips = [w for n, w in waves.items() if "_Cold_%s_" % part in n]
    assert len(players) == len(clips), (part, len(players), len(clips))
    for node, wave in zip(players, clips):
        node.set_editor_property("sound_wave_asset_ptr", wave)
    E.save_loaded_asset(cue, False)
    if key not in sounds:
        row = sounds[like].copy()
        row.set_editor_property("sound", cue)
        sounds[key] = row
data.set_editor_property("sound_data_map", sounds)
E.save_loaded_asset(data, False)

# --- regulator: the ventilation fan of the space props
MESH = OBJ + "/SM_TemperatureRegulator"
if not E.does_asset_exist(MESH):
    # A copy, because the original has no collision and is also used as decoration.
    assert E.duplicate_asset("/Game/Fab/SpaceProps/SM_SP_VentFan", MESH)
    size = load(MESH).get_bounding_box()
    solid = unreal.DynamicMesh()
    unreal.GeometryScript_Primitives.append_box(solid, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), size.max.x - size.min.x,
                                                size.max.y - size.min.y, size.max.z - size.min.z)
    options = unreal.GeometryScriptCollisionFromMeshOptions()
    options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
    unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(solid, load(MESH), options)
    load(MESH).get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    E.save_asset(MESH, False)
body = load(MESH)


def glow(name, rgb):
    path = OBJ + "/" + name
    m = get(path, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    n = M.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0)
    n.set_editor_property("parameter_name", "Color")
    n.set_editor_property("default_value", unreal.LinearColor(*rgb, 1))
    assert M.connect_material_property(n, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    return m


lamp_on, lamp_off = glow("M_RegulatorLamp_On", (0.25, 2.0, 0.6)), glow("M_RegulatorLamp_Off", (0.0015, 0.0003, 0.0002))

# Where the green panel of the fan is: the lamp covers it.
slots = [str(s.material_slot_name) for s in body.static_materials]
unreal.log_warning("TMP slots %s" % slots)
mesh = unreal.DynamicMesh()
unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(body, mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
panel = [i for i, s in enumerate(slots) if "glow" in s.lower() or "emis" in s.lower() or "green" in s.lower()]
assert len(panel) == 1, panel
lo, hi = [1e9] * 3, [-1e9] * 3
for triangle in range(unreal.GeometryScript_MeshQueries.get_num_triangle_i_ds(mesh)):
    if unreal.GeometryScript_Materials.get_triangle_material_id(mesh, triangle)[0] != panel[0]:
        continue
    for v in unreal.GeometryScript_MeshQueries.get_triangle_positions(mesh, triangle)[1:4]:
        for axis, value in enumerate((v.x, v.y, v.z)):
            lo[axis], hi[axis] = min(lo[axis], value), max(hi[axis], value)
unreal.log_warning("TMP panel %s %s" % (lo, hi))

BP = OBJ + "/BP_TemperatureRegulator"
if not E.does_asset_exist(BP):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.TemperatureRegulator)
    T.create_asset("BP_TemperatureRegulator", OBJ, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(unreal.load_class(None, BP + ".BP_TemperatureRegulator_C"))
    cdo.set_editor_property("max_health", 60.0)
    cdo.set_editor_property("hide_broken_mesh_after_delay", False)
    cdo.set_editor_property("destroy_actor_after_break", False)
    cdo.set_editor_property("break_impulse", 0.0)  # Heavy: the wreck stays where it is.
    for key, value in (("lamp_on_material", lamp_on), ("lamp_off_material", lamp_off), ("running_loop_sound", waves["SW_Regulator_Loop"]),
                       ("start_sound", waves["SW_Regulator_Start"]), ("stop_sound", waves["SW_Regulator_Stop"]),
                       ("break_sound", load("/Game/BORANAGA/Sound/Door/Clips/SW_Door_Break"))):
        cdo.set_editor_property(key, value)
    parts = {c.get_name(): c for c in cdo.get_components_by_class(unreal.StaticMeshComponent)}
    parts["IntactMesh"].set_static_mesh(body)
    parts["BrokenMesh"].set_static_mesh(body)
    for slot in panel:
        parts["BrokenMesh"].set_material(slot, lamp_off)
    lamp = parts["StatusLamp"]
    lamp.set_static_mesh(load("/Engine/BasicShapes/Cube"))
    lamp.set_editor_property("relative_location", unreal.Vector(*[(a + b) / 2 for a, b in zip(lo, hi)]))
    lamp.set_editor_property("relative_scale3d", unreal.Vector(*[(b - a + 1.0) / 100 for a, b in zip(lo, hi)]))
    lamp.set_material(0, lamp_on)
    E.save_asset(BP, False)
shape = body.get_editor_property("body_setup").get_editor_property("agg_geom")
unreal.log_warning("TMP done, collision %s" % shape.export_text()[:200])
