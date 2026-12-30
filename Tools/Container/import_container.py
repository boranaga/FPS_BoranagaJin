# Imports the meshes of make_container.py and makes BP_DestructibleContainer.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin
# Existing assets are left alone.
import unreal, os

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/BORANAGA/Objects/Container"
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)


def mesh(name):
    path = "%s/SM_%s" % (DEST, name)
    if not eal.does_asset_exist(path):
        ui = unreal.FbxImportUI()
        for k in ("import_materials", "import_textures", "import_animations", "import_as_skeletal"):
            ui.set_editor_property(k, False)
        ui.import_mesh = True
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        d = ui.static_mesh_import_data
        d.import_uniform_scale = 100.0  # the FBX arrives in metres
        d.combine_meshes = True
        d.auto_generate_collision = False
        d.generate_lightmap_u_vs = True
        task = unreal.AssetImportTask()
        task.filename = os.path.join(HERE, "fbx", "SM_SP_%s.fbx" % name)
        task.destination_path, task.destination_name = DEST, "SM_" + name
        task.automated, task.save, task.options = True, False, ui
        tools.import_asset_tasks([task])
        sm = unreal.load_asset(path)
        for i, m in enumerate(sm.static_materials):
            mi = unreal.load_asset("/Game/Fab/SpaceProps/Materials/MI_SP_" + str(m.material_slot_name)[5:].capitalize())
            assert mi, str(m.material_slot_name)
            sm.set_material(i, mi)
        # Hollow: a simple shape would close it.
        sm.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        eal.save_loaded_asset(sm, False)
    sm = unreal.load_asset(path)
    b = sm.get_bounding_box()
    unreal.log_warning("DOORX %s (%.1f %.1f %.1f) (%.1f %.1f %.1f)" % (name, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z))
    return sm


body, lid, broken = mesh("ContainerBody"), mesh("ContainerLid"), mesh("ContainerBroken")
BP = DEST + "/BP_DestructibleContainer"
if not eal.does_asset_exist(BP):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.load_class(None, "/Script/FPS_BoranagaJin.DestructibleContainer"))
    bp = tools.create_asset("BP_DestructibleContainer", DEST, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.get_editor_property("intact_mesh").set_static_mesh(body)
    cdo.get_editor_property("lid_mesh").set_static_mesh(lid)
    cdo.get_editor_property("broken_mesh").set_static_mesh(broken)
    for k, v in (("simulate_broken_mesh", False), ("can_burn", False), ("max_health", 100.0),
                 ("open_sound", unreal.load_asset("/Game/Fab/Furniture/Sounds/S_Furn_LockerOpen_v3")),
                 ("close_sound", unreal.load_asset("/Game/Fab/Furniture/Sounds/S_Furn_LockerClose_v3")),
                 ("break_sound", unreal.load_asset("/Game/BORANAGA/Sound/Door/Clips/SW_Door_Break")),
                 ("open_interaction_text", "열기"), ("close_interaction_text", "닫기")):
        cdo.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.log_warning("DOORX BP saved=%s" % eal.save_loaded_asset(bp, False))
