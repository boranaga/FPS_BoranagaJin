# Import broken FBX meshes and assign them to each LED Blueprint's BrokenMesh.
import unreal, os

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJ, "Tools", "BrokenLED", "broken")
DEST = "/Game/BORANAGA/Objects/BrokenMeshes"

JOBS = [
    ("/Game/BORANAGA/Objects/Light/BP_DestructibleLED_Boranaga1",
     "/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Main", "SM_Broken_Hall_Ceiling_Main"),
    ("/Game/BORANAGA/Objects/Light/BP_DestructibleLED_Boranaga2",
     "/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Sec_B", "SM_Broken_Hall_Ceiling_Sec_B"),
    ("/Game/BORANAGA/Objects/Light/BP_DestructibleLED_Boranaga3",
     "/Game/StarterBundle/ModularSci_Int/Meshes/SM_Win_Ceiling_B", "SM_Broken_Win_Ceiling_B"),
]

def extents(sm):
    b = sm.get_bounding_box()
    return [b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z], b

def import_fbx(fbx, name, scale, yaw):
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.import_as_skeletal = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.combine_meshes = True
    d.auto_generate_collision = True
    d.generate_lightmap_u_vs = True
    d.import_uniform_scale = scale
    d.import_rotation = unreal.Rotator(0, 0, yaw)
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return unreal.load_asset(DEST + "/" + name)

def score(a, b):
    return sum(abs(x - y) / max(y, 1.0) for x, y in zip(a, b))

def find_component_template(bp, comp_name):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object_for_blueprint(data, bp)
        if obj and obj.get_name().startswith(comp_name):
            return obj
    cdo = unreal.get_default_object(bp.generated_class())
    return cdo.get_editor_property(comp_name)

for bp_path, intact_path, broken_name in JOBS:
    bp = unreal.load_asset(bp_path)
    intact = unreal.load_asset(intact_path)
    fbx = os.path.join(SRC, broken_name + ".fbx")
    if not bp or not intact or not os.path.exists(fbx):
        unreal.log_error("BROKENLED missing input for %s (bp=%s intact=%s fbx=%s)" % (broken_name, bp, intact, os.path.exists(fbx)))
        continue
    want, wb = extents(intact)
    best = None
    for scale in (1.0, 100.0, 0.01):
        for yaw in (0.0, 90.0, 180.0, -90.0):
            sm = import_fbx(fbx, broken_name, scale, yaw)
            got, gb = extents(sm)
            s = score(sorted(got)[1:], sorted(want)[1:]) + score([got[0], got[1]], [want[0], want[1]])
            c = abs(gb.min.x - wb.min.x) + abs(gb.min.y - wb.min.y)
            if best is None or (s, c) < (best[0], best[1]):
                best = (s, c, scale, yaw)
    _, _, scale, yaw = best
    sm = import_fbx(fbx, broken_name, scale, yaw)
    got, gb = extents(sm)
    unreal.log("BROKENLED %s scale=%s yaw=%s intact=%s broken=%s intactmin=%s brokenmin=%s" % (broken_name, scale, yaw, [round(v, 1) for v in want], [round(v, 1) for v in got], wb.min, gb.min))

    mats = intact.static_materials
    new_mats = sm.static_materials
    for i in range(len(new_mats)):
        src = mats[min(i, len(mats) - 1)]
        m = new_mats[i]
        m.material_interface = src.material_interface
        new_mats[i] = m
    sm.set_editor_property("static_materials", new_mats)
    unreal.EditorAssetLibrary.save_loaded_asset(sm)

    broken_comp = find_component_template(bp, "BrokenMesh")
    intact_comp = find_component_template(bp, "IntactMesh")
    broken_comp.set_static_mesh(sm)
    if intact_comp:
        broken_comp.set_editor_property("relative_location", intact_comp.get_editor_property("relative_location"))
        broken_comp.set_editor_property("relative_rotation", intact_comp.get_editor_property("relative_rotation"))
        broken_comp.set_editor_property("relative_scale3d", intact_comp.get_editor_property("relative_scale3d"))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False)
    unreal.log("BROKENLED wired %s -> %s saved=%s" % (bp_path, sm.get_path_name(), ok))
unreal.log("BROKENLED import done")
