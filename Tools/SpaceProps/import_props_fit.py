# Unreal editor script: import the later-batch props that suit the current map.
# Reuses the MI_SP_* materials made by import_props.py. Creates new assets only; touches no map.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Fab/SpaceProps"
PROPS = {"b2": ["DeconShower", "SpecimenTank", "PowerCellDock", "FireStation"],
         "b3": ["CameraDome"],
         "b5": ["MedKit", "SampleCase", "ValveWheel", "BreakerLever", "WallTerminal"]}

for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)
tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary

for batch, names in PROPS.items():
    for name in names:
        path = "%s/SM_SP_%s" % (DEST, name)
        if eal.does_asset_exist(path):
            unreal.log("SPROP skip existing " + path)
            continue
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
        task = unreal.AssetImportTask()
        task.filename = os.path.join(HERE, "fbx", batch, "SM_SP_%s.fbx" % name)
        task.destination_path = DEST
        task.destination_name = "SM_SP_" + name
        task.automated = True
        task.save = False
        task.options = ui
        tools.import_asset_tasks([task])
        sm = unreal.load_asset(path)
        assert sm, "import failed: " + name
        for i, m in enumerate(sm.static_materials):
            slot = str(m.material_slot_name)
            mi = unreal.load_asset("%s/Materials/MI_SP_%s" % (DEST, slot[5:].capitalize()))
            assert slot.startswith("M_SP_") and mi, "%s: unknown material slot %s" % (name, slot)
            sm.set_material(i, mi)
        sm.get_editor_property("body_setup").set_editor_property(
            "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        eal.save_loaded_asset(sm, False)
        b = sm.get_bounding_box()
        unreal.log("SPROP %s size=(%d,%d,%d) minz=%d slots=%d" % (
            name, round(b.max.x - b.min.x), round(b.max.y - b.min.y), round(b.max.z - b.min.z),
            round(b.min.z), len(sm.static_materials)))
unreal.log("SPROP done")
