# Unreal commandlet: import two sample FBX files without saving, to check scale and slot names.
import unreal

SRC = "C:/Users/MS/Downloads/SciFi_Extracted/"
SAMPLES = [SRC + "Voxmill/Free_SciFi_Station_Sampler/Models/FBX/Walls_Doors/SM_OSK_Wall_Plain.fbx",
           SRC + "Quaternius/Modular SciFi MegaKit[Standard]/FBX/Props/Prop_Computer.fbx"]

for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)
for i, f in enumerate(SAMPLES):
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_materials = False
    ui.import_textures = False
    ui.import_as_skeletal = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    ui.static_mesh_import_data.combine_meshes = True
    task = unreal.AssetImportTask()
    task.filename = f
    task.destination_path = "/Game/_Probe"
    task.destination_name = "Probe%d" % i
    task.automated = True
    task.save = False
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sm = unreal.load_asset("/Game/_Probe/Probe%d" % i)
    b = sm.get_bounding_box()
    unreal.log("PROBE %s min=(%.1f,%.1f,%.1f) max=(%.1f,%.1f,%.1f) slots=%s" % (
        f.rsplit("/", 1)[1], b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z,
        [str(m.material_slot_name) for m in sm.static_materials]))
