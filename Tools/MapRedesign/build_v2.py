# Replace the building of TestWorld_2 with station_v2 and move the gameplay actors into it.
# Imports the new pieces; does not change any existing mesh asset. Only TestWorld_2 is opened and saved.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, sys, os, collections

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import station_v2 as L

MAP = "/Game/LevelS/Jin/TestWorld_2"
SP, QS = "/Game/Fab/SpaceProps", "/Game/Fab/QuaterniusSciFi/Meshes"
OX, OY, FZ = L.ORIGIN[0], L.ORIGIN[1], L.FLOOR
EXIT_CELL = (17, 27)
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

# ================================================================ assets
for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)
for name, rgb, metal, rough, emit in (("Flesh", (0.16, 0.012, 0.03), 0.0, 0.25, 0.0),
                                      ("Pod", (0.9, 0.08, 0.35), 0.0, 0.35, 2.2),
                                      ("Alarm", (1.0, 0.03, 0.01), 0.0, 0.3, 6.0)):
    if not eal.does_asset_exist("%s/Materials/MI_SP_%s" % (SP, name)):
        mi = tools.create_asset("MI_SP_" + name, SP + "/Materials", unreal.MaterialInstanceConstant,
                                unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, unreal.load_asset(SP + "/Materials/M_SP_Metal"))
        mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1))
        for p, v in (("Metallic", metal), ("Roughness", rough), ("Emissive", emit), ("Wear", 0.3)):
            mel.set_material_instance_scalar_parameter_value(mi, p, v)
        assert eal.save_loaded_asset(mi, False)
for name in ("ReactorTower", "DebrisBarricade", "BioGrowth", "HydroPlanter", "AlarmLamp"):
    path = "%s/SM_SP_%s" % (SP, name)
    if eal.does_asset_exist(path):
        continue
    ui = unreal.FbxImportUI()
    ui.import_mesh, ui.import_materials, ui.import_textures = True, False, False
    ui.import_animations, ui.import_as_skeletal, ui.automated_import_should_detect_type = False, False, False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.import_uniform_scale, d.combine_meshes = 100.0, True
    d.auto_generate_collision, d.generate_lightmap_u_vs = False, True
    task = unreal.AssetImportTask()
    task.filename = os.path.join(HERE, "..", "SpaceProps", "fbx", "horror", "SM_SP_%s.fbx" % name)
    task.destination_path, task.destination_name = SP, "SM_SP_" + name
    task.automated, task.save, task.options = True, False, ui
    tools.import_asset_tasks([task])
    sm = unreal.load_asset(path)
    assert sm, "import failed: " + name
    for i, m in enumerate(sm.static_materials):
        mi = unreal.load_asset("%s/Materials/MI_SP_%s" % (SP, str(m.material_slot_name)[5:].capitalize()))
        assert mi, "%s: no material for %s" % (name, m.material_slot_name)
        sm.set_material(i, mi)
    sm.get_editor_property("body_setup").set_editor_property(
        "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert eal.save_loaded_asset(sm, False)

qs = {p.rsplit(".", 1)[1][len("SM_QS_"):]: p for p in eal.list_assets(QS, True)}


def mesh_path(name):
    return "%s/SM_SP_%s" % (SP, name[3:]) if name.startswith("SP:") else qs.get(name, "")


missing = sorted({m for _, m, *_ in L.items if not (mesh_path(m) and eal.does_asset_exist(mesh_path(m)))})
assert not missing, "meshes not in the project: %s" % missing

# ================================================================ the level
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level = actors.get_all_level_actors()
assert not [a for a in level if a.actor_has_tag("StationV2")], "already rebuilt"


def cls_of(a):
    return a.get_class().get_name()


BUILDING = ("StaticMeshActor", "BP_GasPipe", "BP_Destructible_LED", "BP_DestructibleLED", "BP_DestructibleLight",
            "BP_DestructibleLongLED", "BP_TransParentLight", "PointLight", "GroupActor")
doomed = [a for a in level if cls_of(a).startswith(BUILDING) and not cls_of(a).startswith("BP_DestructibleDoor")]
counts = collections.Counter(cls_of(a).split("_C")[0] for a in doomed)
keep = [a for a in level if a not in doomed]
by_class = collections.defaultdict(list)
for a in keep:
    by_class[cls_of(a)].append(a)
for a in by_class.values():
    a.sort(key=lambda x: x.get_actor_label())
unreal.log("V2B removing %d building actors %s" % (len(doomed), dict(counts.most_common(8))))
unreal.log("V2B keeping %s" % {k: len(v) for k, v in by_class.items()})
actors.destroy_actors(doomed)


def vec(x, y, z):
    return unreal.Vector(x, y, z)


def yaw_rot(yaw, roll=0):
    return unreal.Rotator(roll=roll, pitch=0, yaw=yaw)


def cell(col, row, dx=0.0, dy=0.0, dz=0.0):
    """Unreal position of a plan cell; dx east, dy south, in cm."""
    assert (col, -row) in L.cells, "cell %d,%d is not in the plan" % (col, row)
    return vec(OX + 400 * col + dx, OY + 400 * row + dy, FZ + dz)


def spawn(cls, label, folder, loc, yaw=0, roll=0):
    a = actors.spawn_actor_from_class(cls, loc, yaw_rot(yaw, roll))
    a.set_actor_label(label)
    a.set_folder_path("StationV2/" + folder)
    a.set_editor_property("tags", list(a.get_editor_property("tags")) + [unreal.Name("StationV2")])
    return a


def static(name, folder, loc, yaw=0, roll=0, scale=1.0, collide=True):
    counter[name] += 1
    a = spawn(unreal.StaticMeshActor, "%s_%03d" % (name.replace("SP:", ""), counter[name]), folder, loc, yaw, roll)
    a.static_mesh_component.set_static_mesh(unreal.load_asset(mesh_path(name)))
    if scale != 1.0:
        a.set_actor_scale3d(vec(scale, scale, scale))
    if not collide:
        a.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return a


counter = collections.Counter()

# ---- which openings get a sliding door instead of a plain frame
slide = []
for region in ("reactor", "security", "generator"):
    c, d = next((c, d) for c, d in L.doors if d == "S" and region in (L.cells[c], L.cells[L.step(c, d)]))
    slide.append((c[0] * L.CELL, c[1] * L.CELL - 2.0))
exit_xy = (EXIT_CELL[0] * L.CELL, -EXIT_CELL[1] * L.CELL)

for folder, name, x, y, z, yaw, roll, scale in L.items:
    if folder == "Doors" and any(abs(x - a) < 0.1 and abs(y - b) < 0.1 for a, b in slide):
        continue
    if folder.endswith("/Hiding") and abs(x - exit_xy[0]) < 2 and abs(y - exit_xy[1]) < 2:
        continue  # the exit door goes there
    static(name, folder, vec(OX + 100 * x, OY - 100 * y, FZ + 100 * z), -yaw, roll, scale,
           collide=name != "SP:BioGrowth")

for i, (region, x, y, z, color, power, radius) in enumerate(L.lights):
    a = spawn(unreal.PointLight, "Light_%s_%03d" % (region, i), region + "/Lights",
              vec(OX + 100 * x, OY - 100 * y, FZ + 100 * z))
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    c.set_intensity(40.0 * power)
    c.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1))
    c.set_attenuation_radius(radius * 100)
    c.set_editor_property("source_radius", 15.0)
    c.set_cast_shadows(power >= 1.0)

pp = spawn(unreal.PostProcessVolume, "Exposure", "Env", vec(OX, OY, FZ))
pp.set_editor_property("unbound", True)
settings = pp.get_editor_property("settings")
for key in ("auto_exposure_min_brightness", "auto_exposure_max_brightness"):
    settings.set_editor_property("override_" + key, True)
    settings.set_editor_property(key, 1.0)
pp.set_editor_property("settings", settings)

# ================================================================ rooms: cover every cell with volumes
rects = []
for region in sorted(set(L.cells.values())):
    left = {(c[0], -c[1]) for c, r in L.cells.items() if r == region}
    while left:
        best = None
        for col, row in sorted(left):
            width = 0
            while (col + width, row) in left:
                width += 1
                height = 1
                while all((col + i, row + height) in left for i in range(width)):
                    height += 1
                if not best or width * height > best[0]:
                    best = (width * height, col, row, width, height)
        _, col, row, width, height = best
        left -= {(col + i, row + j) for i in range(width) for j in range(height)}
        rects.append((region, col, row, width, height))

room_class = by_class["BP_Room_C"][0].get_class()
pool = list(by_class["BP_Room_C"])
for n, (region, col, row, width, height) in enumerate(rects):
    centre = vec(OX + 400 * col + 200 * (width - 1), OY + 400 * row + 200 * (height - 1), FZ + 250)
    if pool:
        a = pool.pop(0)
        a.set_actor_location(centre, False, False)
        a.set_actor_rotation(yaw_rot(0), False)
    else:
        a = spawn(room_class, "BP_Room_v2_%02d" % n, "Rooms", centre)
    a.set_actor_scale3d(vec(200 * width / 250.0, 200 * height / 250.0, 1.75))  # RoomBounds is 250 x 250 x 150
    a.set_folder_path("StationV2/Rooms")
if pool:
    actors.destroy_actors(pool)
unreal.log("V2B rooms=%d (reused %d)" % (len(rects), min(len(rects), len(by_class["BP_Room_C"]))))


# ================================================================ gameplay actors
def move(a, loc, yaw=None):
    a.set_actor_location(loc, False, False)
    if yaw is not None:
        a.set_actor_rotation(yaw_rot(yaw), False)


move(by_class["PlayerStart"][0], cell(1, 0, dz=110), 0)

# items lie on a chest each, one story beat per room
PLACES = {
    "BP_PickUp_FlashLight_C": [(2, 0, 60, -110)], "BP_PickUp_Rifle_C": [(3, 1, -60, 100)],
    "BP_PickUp_GasMask_C": [(14, 1, 80, 0)], "BP_PickUp_KeyCard_C": [(16, 19, 0, -100)],
    "BP_PickUp_Fuse_C": [(9, 23, 80, 0)], "BP_PickUp_Chip_C": [(9, 7, 90, 0)],
    "BP_PickUp_Battery_C": [(19, 8, 60, 90)], "BP_PickUp_RocketLauncher_C": [(14, 14, 80, 80)],
    "BP_PickUp_ShotGun_C": [(2, 10, 0, 100), (12, 2, -80, 60), (6, 7, -80, 0), (15, 7, -90, -60),
                            (5, 18, 90, 0), (15, 20, -80, 80), (10, 24, 80, 80), (14, 27, 0, 110)],
}
for cls, spots in PLACES.items():
    for a, (col, row, dx, dy) in zip(by_class.get(cls, []), spots):
        static("Prop_Chest", L.cells[(col, -row)] + "/ItemStands", cell(col, row, dx, dy))
        move(a, cell(col, row, dx, dy, 100))
        # drop it onto the lid: lowest point of its visible mesh to the top of the chest
        low = []
        for comp in a.get_components_by_class(unreal.MeshComponent):
            origin, extent, _ = unreal.SystemLibrary.get_component_bounds(comp)
            if 0 < extent.x < 200 and 0 < extent.z < 200:
                low.append(origin.z - extent.z)
        if low:
            a.set_actor_location(a.get_actor_location() + vec(0, 0, FZ + 75 - min(low)), False, False)
    assert len(by_class.get(cls, [])) <= len(spots), "no spot for every " + cls

exit_door = by_class["BP_ExitDoor_1_C"][0]
move(exit_door, cell(*EXIT_CELL, dx=125, dz=210), 180)  # on the east wall, facing into the room

for door, (x, y) in zip(by_class["BP_DestructibleDoor_Slide_C"], slide):
    move(door, vec(OX + 100 * x, OY - 100 * y, FZ + 136), 0)
    door.set_actor_scale3d(vec(0.6, 1.0, 0.8))  # 6.8 m leaf, narrowed to the 4 m openings

for locker, (col, row) in zip(by_class.get("BP_SteelLocker_C", []), [(0, 1)]):
    move(locker, cell(col, row, dx=-160, dz=10), -90)

# monsters stand on the floor now; their patrol points keep their tags, so the data table still finds them
for monster, spot in zip(by_class["BP_EnemyMonster_B_C"], [(9, 14), (3, 18)]):
    half = monster.get_component_by_class(unreal.CapsuleComponent).get_scaled_capsule_half_height()
    move(monster, cell(*spot, dz=half + 5), 0)

ROUTE_A = [(10, 12), (12, 8), (12, 2), (17, 4), (17, 8), (17, 13), (17, 19), (16, 23), (15, 27), (8, 23),
           (9, 21), (11, 16), (8, 12), (7, 7), (2, 10)]
ROUTE_B = [(3, 19), (5, 25), (10, 23)]
points = by_class["BP_EnemyPatrolPoint_C"]
second = [p for p in points if "Enemy2" in p.get_actor_label()]
first = [p for p in points if p not in second]
first.sort(key=lambda p: int("".join(ch for ch in p.get_actor_label() if ch.isdigit()) or 1))
assert len(first) <= len(ROUTE_A) and len(second) <= len(ROUTE_B), (len(first), len(second))
for p, spot in list(zip(first, ROUTE_A)) + list(zip(second, ROUTE_B)):
    move(p, cell(*spot, dz=10))

assert unreal.EditorLoadingAndSavingUtils.save_current_level()

# ================================================================ read back from disk
assert unreal.EditorLoadingAndSavingUtils.load_map("/Engine/Maps/Entry")
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
level = actors.get_all_level_actors()
now = collections.Counter(cls_of(a) for a in level)
unreal.log("V2B saved actors=%d %s" % (len(level), dict(now)))
for a in level:
    cls = cls_of(a)
    if "PickUp" in cls or "Monster" in cls or "Exit" in cls or "Door" in cls or cls == "PlayerStart":
        p = a.get_actor_location()
        unreal.log("V2B at %s (%d,%d,%d)" % (a.get_actor_label(), p.x, p.y, p.z - FZ))
unreal.log("V2B done")
