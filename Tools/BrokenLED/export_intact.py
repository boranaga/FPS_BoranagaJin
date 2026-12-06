# Step 1: export the intact meshes of BP_DestructibleLED_Boranaga1/2/3 to FBX.
import unreal, os
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools", "BrokenLED", "src")
os.makedirs(OUT, exist_ok=True)
MESHES = [
    "/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Main",
    "/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Sec_B",
    "/Game/StarterBundle/ModularSci_Int/Meshes/SM_Win_Ceiling_B",
]
for p in MESHES:
    sm = unreal.load_asset(p)
    name = p.split("/")[-1]
    t = unreal.AssetExportTask()
    t.object = sm
    t.filename = os.path.join(OUT, name + ".fbx")
    t.automated = True
    t.prompt = False
    t.replace_identical = True
    t.exporter = unreal.StaticMeshExporterFBX()
    opt = unreal.FbxExportOption()
    opt.collision = False
    opt.level_of_detail = False
    t.options = opt
    ok = unreal.Exporter.run_asset_export_task(t)
    mats = [str(m.material_slot_name) + "=" + (m.material_interface.get_path_name() if m.material_interface else "None") for m in sm.static_materials]
    unreal.log("BROKENLED export %s ok=%s bounds=%s mats=%s" % (name, ok, sm.get_bounding_box(), mats))
unreal.log("BROKENLED export done -> " + OUT)
