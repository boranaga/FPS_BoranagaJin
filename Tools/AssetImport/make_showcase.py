# Create a new showcase level next to AssetTset and lay out the two imported kits by category.
# Creates one new map; never opens or changes an existing one.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal

MAP = "/Game/LevelS/Jin/AssetShowcase_Kits"
QS = "/Game/Fab/QuaterniusSciFi/Meshes/"
ZONES = [("Voxmill", "/Game/Fab/VoxmillStation/Meshes"), ("Walls", QS + "Walls"), ("Platforms", QS + "Platforms"),
         ("Columns", QS + "Columns"), ("Props", QS + "Props"), ("Decals", QS + "Decals"), ("Aliens", QS + "Aliens")]
ROW_WIDTH, MIN_COL, GAP, AISLE, ZONE_GAP = 7000, 320, 120, 280, 700

eal = unreal.EditorAssetLibrary
assert not eal.does_asset_exist(MAP), "level already exists, not overwriting"
tools = unreal.AssetToolsHelpers.get_asset_tools()
folder, name = MAP.rsplit("/", 1)
assert tools.create_asset(name, folder, unreal.World, unreal.WorldFactory()), "could not create the level"
assert eal.save_asset(MAP, False)
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn(cls, label, where, x, y, z, yaw=0, pitch=0):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
    a.set_actor_label(label)
    a.set_folder_path(where)
    return a


def text(label, value, where, x, y, z, size, color, center=True):
    c = spawn(unreal.TextRenderActor, label, where, x, y, z, -90).text_render
    c.set_text(value)
    c.set_world_size(size)
    if center:
        c.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    c.set_text_render_color(unreal.Color(r=color[0], g=color[1], b=color[2], a=255))


y, widest, placed = 0.0, 0.0, 0
for zone, path in ZONES:
    meshes = [unreal.load_asset(p) for p in sorted(eal.list_assets(path, False))]
    meshes = [m for m in meshes if isinstance(m, unreal.StaticMesh)]
    assert meshes, "no meshes in " + path
    rows, row, used = [], [], 0.0
    for sm in meshes:
        b = sm.get_bounding_box()
        width = max(b.max.x - b.min.x + GAP, MIN_COL)
        if row and used + width > ROW_WIDTH:
            rows.append(row)
            row, used = [], 0.0
        row.append((sm, b, width))
        used += width
    rows.append(row)
    text("Zone_" + zone, "%s (%d)" % (zone, len(meshes)), "Showcase/" + zone, -250, y, 260, 110, (60, 220, 255))
    for row in rows:
        depth = max(b.max.y - b.min.y for _, b, _ in row)
        cy, x = y + depth / 2, 300.0
        for sm, b, width in row:
            cx = x + width / 2
            short = sm.get_name()
            for prefix in ("SM_QS_", "SM_OSK_"):
                short = short.replace(prefix, "")
            # turned 180 so the front faces the aisle; the offset keeps the bounds centred on the slot
            a = spawn(unreal.StaticMeshActor, sm.get_name(), "Showcase/" + zone,
                      cx + (b.min.x + b.max.x) / 2, cy + (b.min.y + b.max.y) / 2, 1 - b.min.z, 180)
            a.static_mesh_component.set_static_mesh(sm)
            text("Label_" + short, short, "Showcase/%s/Labels" % zone, cx, y - 60, 25, 18, (255, 210, 60))
            x += width
            placed += 1
        widest = max(widest, x)
        y += depth + AISLE
    y += ZONE_GAP

# floor with its top at z=0
x0, x1, y0, y1 = -1200.0, widest + 600, -900.0, y + 300
floor = spawn(unreal.StaticMeshActor, "Floor", "Env", (x0 + x1) / 2, (y0 + y1) / 2, -10)
floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
floor.set_actor_scale3d(unreal.Vector((x1 - x0) / 100, (y1 - y0) / 100, 0.2))
floor.static_mesh_component.set_material(0, unreal.load_asset("/Game/Fab/VoxmillStation/Materials/MI_OSK_Floor_Grip"))

sun = spawn(unreal.DirectionalLight, "Sun", "Env", 0, 0, 1500, 60, -50)
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
spawn(unreal.SkyAtmosphere, "SkyAtmosphere", "Env", 0, 0, 0)
sky = spawn(unreal.SkyLight, "SkyLight", "Env", 0, 0, 600)
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_editor_property("real_time_capture", True)
spawn(unreal.PlayerStart, "PlayerStart", "Env", 0, -500, 100, 90)

assert unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("SHOW saved placed=%d floor=(%d..%d, %d..%d)" % (placed, x0, x1, y0, y1))

# read it back from disk
assert unreal.EditorLoadingAndSavingUtils.load_map("/Engine/Maps/Entry")
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
level = actors.get_all_level_actors()
used = [a.static_mesh_component.static_mesh.get_name() for a in level
        if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh]
unreal.log("SHOW check actors=%d meshes=%d unique=%d" % (len(level), len(used), len(set(used))))
