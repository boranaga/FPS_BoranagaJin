# Unreal editor script: import the furniture FBX/textures made by make_furniture.py.
# Creates only new assets under DEST; then reports size / collision / materials.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Fab/Furniture"
MESHES = ["SM_Furn_SteelShelf", "SM_Furn_SteelLocker_Closed", "SM_Furn_SteelLocker_Open",
          "SM_Furn_SteelWorkbench", "SM_Furn_SteelCart", "SM_Furn_WallGunRack"]
SETS = ["PaintedSteel", "LockerPaint", "Pegboard", "BareSteel", "Rubber"]

# the Interchange import path (FBX and PNG) needs Slate and crashes in a commandlet
for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0", "Interchange.FeatureFlags.Import.PNG 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def run_task(filename, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    if options:
        task.options = options
    tools.import_asset_tasks([task])
    asset = unreal.load_asset(folder + "/" + name)
    assert asset, "import failed: " + filename
    return asset


def texture(name, kind):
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


PARTS_ONLY = "-LockerParts" in unreal.SystemLibrary.get_command_line()
if PARTS_ONLY:
    def texture(name, kind):
        return unreal.load_asset(DEST + "/Textures/" + name)

textures = {s: {k: texture("T_Furn_%s_%s" % (s, k), k) for k in ("BC", "ORM", "N")} for s in SETS}

# master material + one instance per texture set
MASTER = DEST + "/Materials/M_Furn_Master"
master = unreal.load_asset(MASTER) if eal.does_asset_exist(MASTER) else None
if not master:
    master = tools.create_asset("M_Furn_Master", DEST + "/Materials", unreal.Material,
                                unreal.MaterialFactoryNew())

    def sample(param, tex, sampler, y):
        n = mel.create_material_expression(master, unreal.MaterialExpressionTextureSampleParameter2D, -450, y)
        n.set_editor_property("parameter_name", param)
        n.set_editor_property("texture", tex)
        n.set_editor_property("sampler_type", sampler)
        return n

    d = textures["PaintedSteel"]
    bc = sample("BaseColor", d["BC"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -300)
    orm = sample("ORM", d["ORM"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, 0)
    nrm = sample("Normal", d["N"], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 300)
    mp = unreal.MaterialProperty
    mel.connect_material_property(bc, "RGB", mp.MP_BASE_COLOR)
    mel.connect_material_property(orm, "R", mp.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(orm, "G", mp.MP_ROUGHNESS)
    mel.connect_material_property(orm, "B", mp.MP_METALLIC)
    mel.connect_material_property(nrm, "RGB", mp.MP_NORMAL)
    mel.recompile_material(master)
    eal.save_loaded_asset(master, False)

instances = {}
for s in SETS:
    name = "MI_Furn_" + s
    path = DEST + "/Materials/" + name
    if PARTS_ONLY:
        instances["M_Furn_" + s] = unreal.load_asset(path)
        continue
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        name, DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for param, k in (("BaseColor", "BC"), ("ORM", "ORM"), ("Normal", "N")):
        mel.set_material_instance_texture_parameter_value(mi, param, textures[s][k])
    eal.save_loaded_asset(mi, False)
    instances["M_Furn_" + s] = mi

# "-LockerParts" on the command line: import only the split locker, leave the rest untouched
if PARTS_ONLY:
    MESHES = ["SM_Furn_SteelLocker_" + p for p in ("Body", "DoorL", "DoorR")]

for name in MESHES:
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
    sm = run_task(os.path.join(HERE, "out", name + ".fbx"), DEST, name, ui)
    slots = []
    for i, m in enumerate(sm.static_materials):
        slot = str(m.material_slot_name)
        key = next((k for k in instances if slot.startswith(k)), None)
        assert key, "%s: unknown material slot %s" % (name, slot)
        assert instances[key], "missing material instance " + key
        sm.set_material(i, instances[key])
        slots.append(key[len("M_Furn_"):])
    eal.save_loaded_asset(sm, False)
    b = sm.get_bounding_box()
    geom = sm.get_editor_property("body_setup").get_editor_property("agg_geom")
    n = {k: len(geom.get_editor_property(k + "_elems")) for k in ("box", "convex", "sphere", "sphyl")}
    unreal.log("FURN %s min=(%d,%d,%d) max=(%d,%d,%d) collision=%s slots=%s" % (
        name, round(b.min.x), round(b.min.y), round(b.min.z), round(b.max.x), round(b.max.y), round(b.max.z),
        n, ",".join(slots)))
unreal.log("FURN done")
