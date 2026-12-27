# Lay out, in AssetTset, every SpaceProps mesh that is not in the level yet, with name labels.
# Adds actors only (and a second floor tile); nothing existing is moved or removed.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal

MAP = "/Game/LevelS/Jin/AssetTset"
DIR = "/Game/Fab/SpaceProps"
ROWS = [  # (folder, y, names)
    ("Furniture", 4600, ["CrewChair", "CommandChair", "CrewDesk", "MessTable", "LoungeSofa", "Footlocker", "Stool",
                         "Gurney", "IVStand", "OpsConsole", "UpgradeBench"]),
    ("Facility", 5200, ["DeconShower", "SpecimenTank", "PowerCellDock"]),
    ("WallMounted", 5750, ["FireStation", "CameraDome", "ValveWheel", "BreakerLever", "WallTerminal",
                           "EmergencyCabinet", "SaveBeacon", "VentGrate"]),
    ("SmallItems", 6250, ["MedKit", "SampleCase", "HealthInjector", "AudioLog", "HackingTool", "MotionScanner",
                          "RepairKit", "RationPack", "CrewMug", "PipeWrench", "Crowbar"]),
]
X0, STEP, STAND = -600, 340, 90  # first column, column spacing, pedestal height for small items

assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level = actors.get_all_level_actors()
assert not [a for a in level if a.get_actor_label().startswith("SP_Show_")], "already placed"
present = set()
for a in level:
    if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh:
        present.add(a.static_mesh_component.static_mesh.get_name())


def spawn(cls, label, folder, x, y, z, yaw=0):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    a.set_actor_label(label)
    a.set_folder_path("SpaceProps_Display/" + folder)
    return a


def mesh(sm, label, folder, x, y, z, yaw=0):
    a = spawn(unreal.StaticMeshActor, label, folder, x, y, z, yaw)
    a.static_mesh_component.set_static_mesh(sm)
    return a


floor = next(a for a in level if a.get_actor_label() == "Floor")
origin, extent = floor.get_actor_bounds(False)
# duplicate_actor() crashes in a commandlet, so build the second tile by hand
src = floor.static_mesh_component
ext = actors.spawn_actor_from_class(unreal.StaticMeshActor, floor.get_actor_location() + unreal.Vector(0, extent.y * 2, 0),
                                    floor.get_actor_rotation())
ext.static_mesh_component.set_static_mesh(src.static_mesh)
for i in range(src.get_num_materials()):
    ext.static_mesh_component.set_material(i, src.get_material(i))
ext.set_actor_scale3d(floor.get_actor_scale3d())
ext.set_actor_label("SP_Show_FloorExt")
ext.set_folder_path("SpaceProps_Display")

cube = unreal.load_asset("/Engine/BasicShapes/Cube")
placed = 0
for folder, y, names in ROWS:
    for i, name in enumerate(names):
        asset = "SM_SP_" + name
        if asset in present:
            unreal.log("PLACE skip, already in level: " + asset)
            continue
        x, z = X0 + i * STEP, 0
        if folder == "SmallItems":
            z = STAND
            mesh(cube, "SP_Show_Stand_" + name, folder, x, y, STAND / 2).set_actor_scale3d(unreal.Vector(0.9, 0.5, STAND / 100))
        # fronts were modelled toward +Y, so turn them to face the walkway on the -Y side
        mesh(unreal.load_asset("%s/%s" % (DIR, asset)), "SP_Show_" + name, folder, x, y, z, 180)
        text = spawn(unreal.TextRenderActor, "SP_Show_Label_" + name, folder + "/Labels", x, y - 150, 30, -90)
        c = text.text_render
        c.set_text(name)
        c.set_world_size(34)
        c.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
        c.set_text_render_color(unreal.Color(r=255, g=210, b=60, a=255))
        placed += 1

assert unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("PLACE done placed=%d" % placed)
