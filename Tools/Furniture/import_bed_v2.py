# Unreal editor script: import the sleep pod made by make_bed_v2.py. Creates new assets only.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Fab/Furniture"
NAME = "SM_Furn_SteelBed_v2"
SHARED = ["PaintedSteel", "BareSteel", "Rubber"]  # instances that already exist
NEW = ["PodShell", "PodPad", "PodStrap", "PodGlow", "PodScreen"]
GLOW = {"PodGlow": 8.0, "PodScreen": 1.5}  # emissive strength

# the Interchange import path (FBX and PNG) needs Slate and crashes in a commandlet
for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0",
           "Interchange.FeatureFlags.Import.PNG 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def run_task(filename, folder, name, options=None):
    assert not eal.does_asset_exist(folder + "/" + name), "already exists: " + name
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = False
    task.save = False
    if options:
        task.options = options
    tools.import_asset_tasks([task])
    asset = unreal.load_asset(folder + "/" + name)
    assert asset, "import failed: " + filename
    return asset


def texture(name, kind):
    if eal.does_asset_exist(DEST + "/Textures/" + name):
        return unreal.load_asset(DEST + "/Textures/" + name)
    t = run_task(os.path.join(HERE, "tex", name + ".png"), DEST + "/Textures", name)
    if kind == "ORM":
        t.set_editor_property("srgb", False)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    elif kind == "N":
        t.set_editor_property("srgb", False)
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("flip_green_channel", True)  # baked as OpenGL
    else:
        t.set_editor_property("srgb", True)
    eal.save_loaded_asset(t, False)
    return t


textures = {s: {k: texture("T_Furn_%s_%s" % (s, k), k) for k in ("BC", "ORM", "N")} for s in NEW}
master = unreal.load_asset(DEST + "/Materials/M_Furn_Master")
assert master

GLOW_MASTER = DEST + "/Materials/M_Furn_Glow"
if eal.does_asset_exist(GLOW_MASTER):
    glow = unreal.load_asset(GLOW_MASTER)
else:
    glow = tools.create_asset("M_Furn_Glow", DEST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    bc = mel.create_material_expression(glow, unreal.MaterialExpressionTextureSampleParameter2D, -600, -100)
    bc.set_editor_property("parameter_name", "BaseColor")
    bc.set_editor_property("texture", textures["PodGlow"]["BC"])
    st = mel.create_material_expression(glow, unreal.MaterialExpressionScalarParameter, -600, 200)
    st.set_editor_property("parameter_name", "Strength")
    st.set_editor_property("default_value", 4.0)
    mul = mel.create_material_expression(glow, unreal.MaterialExpressionMultiply, -250, 100)
    mel.connect_material_expressions(bc, "RGB", mul, "A")
    mel.connect_material_expressions(st, "", mul, "B")
    mel.connect_material_property(bc, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(glow)
    eal.save_loaded_asset(glow, False)

instances = {}
for s in SHARED:
    instances["M_Furn_" + s] = unreal.load_asset(DEST + "/Materials/MI_Furn_" + s)
for s in NEW:
    name = "MI_Furn_" + s
    path = DEST + "/Materials/" + name
    if eal.does_asset_exist(path):
        instances["M_Furn_" + s] = unreal.load_asset(path)
        continue
    mi = tools.create_asset(name, DEST + "/Materials", unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    if s in GLOW:
        mel.set_material_instance_parent(mi, glow)
        mel.set_material_instance_texture_parameter_value(mi, "BaseColor", textures[s]["BC"])
        mel.set_material_instance_scalar_parameter_value(mi, "Strength", GLOW[s])
    else:
        mel.set_material_instance_parent(mi, master)
        for param, k in (("BaseColor", "BC"), ("ORM", "ORM"), ("Normal", "N")):
            mel.set_material_instance_texture_parameter_value(mi, param, textures[s][k])
    eal.save_loaded_asset(mi, False)
    instances["M_Furn_" + s] = mi

ui = unreal.FbxImportUI()
ui.import_mesh = True
ui.import_materials = False
ui.import_textures = False
ui.import_animations = False
ui.import_as_skeletal = False
ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
d = ui.static_mesh_import_data
d.combine_meshes = True
d.auto_generate_collision = False  # use the UCX_ boxes from the FBX
d.one_convex_hull_per_ucx = True
d.generate_lightmap_u_vs = True
sm = run_task(os.path.join(HERE, "out", NAME + ".fbx"), DEST, NAME, ui)
slots = []
for i, m in enumerate(sm.static_materials):
    slot = str(m.material_slot_name)
    key = next((k for k in instances if slot.startswith(k)), None)
    assert key and instances[key], "no material for slot " + slot
    sm.set_material(i, instances[key])
    slots.append(sm.get_material(i).get_name())
eal.save_loaded_asset(sm, False)
b = sm.get_bounding_box()
geom = sm.get_editor_property("body_setup").get_editor_property("agg_geom")
unreal.log("BED %s min=(%d,%d,%d) max=(%d,%d,%d) convex=%d slots=%s" % (
    NAME, round(b.min.x), round(b.min.y), round(b.min.z), round(b.max.x), round(b.max.y), round(b.max.z),
    len(geom.get_editor_property("convex_elems")), ",".join(slots)))
unreal.log("BED done")
