# Unreal editor script: import the 12 space props and their metal materials.
# Creates only new assets under DEST (existing ones are never replaced). No map is touched.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Fab/SpaceProps"
NAMES = ["OxygenRack", "CryoPod", "HydroponicsRack", "HoloTable", "ReactorCore", "MedScanBed",
         "CommDish", "EVAChargeStation", "VentFan", "MaintDrone", "AirlockHatch", "ServerRack"]
# color (linear), metallic, roughness, emissive strength, wear amount  (same values as make_props.py)
MATERIALS = {
    "steel": ((0.36, 0.38, 0.40), 1.0, 0.36, 0, 1),
    "dark": ((0.07, 0.078, 0.09), 1.0, 0.42, 0, 1),
    "chrome": ((0.62, 0.64, 0.66), 1.0, 0.16, 0, 0.5),
    "copper": ((0.55, 0.23, 0.10), 1.0, 0.30, 0, 1),
    "white": ((0.55, 0.57, 0.58), 0.7, 0.38, 0, 0.7),
    "yellow": ((0.75, 0.42, 0.02), 0.6, 0.42, 0, 0.8),
    "red": ((0.40, 0.025, 0.02), 0.7, 0.38, 0, 0.8),
    "rubber": ((0.012, 0.012, 0.013), 0.0, 0.7, 0, 0.3),
    "soil": ((0.035, 0.02, 0.01), 0.0, 0.95, 0, 0.6),
    "leaf": ((0.04, 0.22, 0.03), 0.0, 0.6, 0, 0.5),
    "glass": ((0.015, 0.07, 0.10), 0.9, 0.08, 0, 0.15),
    "cyan": ((0.02, 0.65, 0.90), 0.0, 0.4, 4.0, 0),
    "amber": ((1.0, 0.33, 0.02), 0.0, 0.4, 3.5, 0),
    "green": ((0.05, 0.9, 0.2), 0.0, 0.4, 3.0, 0),
}

for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0",
           "Interchange.FeatureFlags.Import.PNG 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def run_task(filename, folder, name, options=None):
    path = folder + "/" + name
    assert not eal.does_asset_exist(path), "already exists, not overwriting: " + path
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.save = False
    if options:
        task.options = options
    tools.import_asset_tasks([task])
    asset = unreal.load_asset(path)
    assert asset, "import failed: " + filename
    return asset


grunge = run_task(os.path.join(HERE, "tex", "T_SP_Grunge.png"), DEST + "/Textures", "T_SP_Grunge")
grunge.set_editor_property("srgb", False)
grunge.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
eal.save_loaded_asset(grunge, False)

# ---- master material: triplanar wear in object space, so UV scale does not matter
master = tools.create_asset("M_SP_Metal", DEST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y, **props):
    n = mel.create_material_expression(master, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, b, pin="", out=""):
    assert mel.connect_material_expressions(a, out, b, pin), "link failed: %s" % pin


def custom(code, inputs, out_type, x, y):
    n = node(unreal.MaterialExpressionCustom, x, y)
    pins = []
    for name, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    n.set_editor_property("inputs", pins)
    n.set_editor_property("output_type", out_type)
    n.set_editor_property("code", code)
    for name, src in inputs:
        link(src, n, name)
    return n


world_pos = node(unreal.MaterialExpressionWorldPosition, -1500, -100)
local_pos = node(unreal.MaterialExpressionTransformPosition, -1300, -100,
                 transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                 transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
link(world_pos, local_pos)
world_n = node(unreal.MaterialExpressionVertexNormalWS, -1500, 100)
local_n = node(unreal.MaterialExpressionTransform, -1300, 100,
               transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
               transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
link(world_n, local_n)
tex = node(unreal.MaterialExpressionTextureObjectParameter, -1300, 300, parameter_name="Grunge",
           texture=grunge, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
tiling = node(unreal.MaterialExpressionScalarParameter, -1300, 500, parameter_name="TileSizeCm", default_value=90)
wear = custom(
    "float3 w = pow(abs(N), 4); w /= (w.x + w.y + w.z + 1e-5); float3 p = P / Size;\n"
    "return Texture2DSample(Tex, TexSampler, p.yz).rgb * w.x\n"
    "     + Texture2DSample(Tex, TexSampler, p.xz).rgb * w.y\n"
    "     + Texture2DSample(Tex, TexSampler, p.xy).rgb * w.z;",
    [("P", local_pos), ("N", local_n), ("Tex", tex), ("Size", tiling)],
    unreal.CustomMaterialOutputType.CMOT_FLOAT3, -950, 100)

color = node(unreal.MaterialExpressionVectorParameter, -950, -300, parameter_name="Color",
             default_value=unreal.LinearColor(0.36, 0.38, 0.40, 1))
scalars = {name: node(unreal.MaterialExpressionScalarParameter, -950, y, parameter_name=name, default_value=v)
           for name, v, y in (("Metallic", 1.0, 320), ("Roughness", 0.36, 420),
                              ("Emissive", 0.0, 520), ("Wear", 1.0, 620))}

one = unreal.CustomMaterialOutputType.CMOT_FLOAT1
three = unreal.CustomMaterialOutputType.CMOT_FLOAT3
base = custom("return C * lerp(1, lerp(0.6, 1.2, G.r), W) + G.g * W * 0.12 * C;",
              [("C", color), ("G", wear), ("W", scalars["Wear"])], three, -500, -250)
rough = custom("return saturate(R * lerp(1, lerp(0.65, 1.6, 1 - G.r), W) - G.g * W * 0.15);",
               [("R", scalars["Roughness"]), ("G", wear), ("W", scalars["Wear"])], one, -500, 100)
glow = custom("return C * E;", [("C", color), ("E", scalars["Emissive"])], three, -500, 350)
mp = unreal.MaterialProperty
for src, prop in ((base, mp.MP_BASE_COLOR), (rough, mp.MP_ROUGHNESS), (glow, mp.MP_EMISSIVE_COLOR),
                  (scalars["Metallic"], mp.MP_METALLIC)):
    assert mel.connect_material_property(src, "", prop)
mel.recompile_material(master)
eal.save_loaded_asset(master, False)

instances = {}
for key, (rgb, metal, roughness, emit, wear_amount) in MATERIALS.items():
    mi = tools.create_asset("MI_SP_" + key.capitalize(), DEST + "/Materials", unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1))
    for name, v in (("Metallic", metal), ("Roughness", roughness), ("Emissive", emit), ("Wear", wear_amount)):
        mel.set_material_instance_scalar_parameter_value(mi, name, v)
    eal.save_loaded_asset(mi, False)
    instances["M_SP_" + key] = mi

for name in NAMES:
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.import_as_skeletal = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.import_uniform_scale = 100.0  # the FBX arrives in metres
    d.combine_meshes = True
    d.auto_generate_collision = False
    d.generate_lightmap_u_vs = True
    sm = run_task(os.path.join(HERE, "fbx", "SM_SP_%s.fbx" % name), DEST, "SM_SP_" + name, ui)
    slots = []
    for i, m in enumerate(sm.static_materials):
        slot = str(m.material_slot_name)
        assert slot in instances, "%s: unknown material slot %s" % (name, slot)
        sm.set_material(i, instances[slot])
        slots.append(slot[5:])
    # thin parts and openings: collide against the mesh itself
    sm.get_editor_property("body_setup").set_editor_property(
        "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    eal.save_loaded_asset(sm, False)
    b = sm.get_bounding_box()
    unreal.log("SPROP %s size=(%d,%d,%d) minz=%d slots=%s" % (
        name, round(b.max.x - b.min.x), round(b.max.y - b.min.y), round(b.max.z - b.min.z),
        round(b.min.z), ",".join(slots)))
unreal.log("SPROP done")
