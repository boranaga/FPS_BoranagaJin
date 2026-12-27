# Build the station from station_layout.py into a new Unreal level, then check it against the Blender preview bounds.
# Creates one new map; never opens or changes an existing one.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, sys, os, json

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import station_layout as L

MAP = "/Game/LevelS/Jin/StationLayout_Kits"
EV100 = 1.5  # fixed exposure (the project uses the extended luminance range)

eal = unreal.EditorAssetLibrary
assert not eal.does_asset_exist(MAP), "level already exists, not overwriting"
paths = {p.rsplit(".", 1)[1][len("SM_QS_"):]: p for p in eal.list_assets("/Game/Fab/QuaterniusSciFi/Meshes", True)}
missing = sorted({m for _, m, *_ in L.items if m not in paths})
assert not missing, "unknown meshes: %s" % missing

folder, name = MAP.rsplit("/", 1)
assert unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.World, unreal.WorldFactory())
assert eal.save_asset(MAP, False)
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn(cls, label, where, x, y, z, yaw=0, roll=0):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=roll, pitch=0, yaw=yaw))
    a.set_actor_label(label)
    a.set_folder_path("Station/" + where)
    return a


counts, placed = {}, []
for where, mesh, x, y, z, yaw, roll, scale in L.items:
    counts[mesh] = counts.get(mesh, 0) + 1
    a = spawn(unreal.StaticMeshActor, "%s_%02d" % (mesh, counts[mesh]), where, x * 100, -y * 100, z * 100, -yaw, roll)
    a.static_mesh_component.set_static_mesh(unreal.load_asset(paths[mesh]))
    if scale != 1.0:
        a.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    placed.append(a.get_actor_label())

for i, (region, x, y, z, color, power, radius) in enumerate(L.lights):
    a = spawn(unreal.PointLight, "Light_%s_%02d" % (region, i), region + "/Lights", x * 100, -y * 100, z * 100)
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    c.set_intensity(40.0 * power)
    c.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1))
    c.set_attenuation_radius(radius * 100)
    c.set_editor_property("source_radius", 15.0)
    c.set_cast_shadows(power >= 1.0)  # the small console glows do not need shadows

pp = spawn(unreal.PostProcessVolume, "Exposure", "Env", 0, 0, 0)
pp.set_editor_property("unbound", True)
s = pp.get_editor_property("settings")
for key, value in (("auto_exposure_min_brightness", EV100), ("auto_exposure_max_brightness", EV100)):
    s.set_editor_property("override_" + key, True)
    s.set_editor_property(key, value)
pp.set_editor_property("settings", s)
spawn(unreal.PlayerStart, "PlayerStart", "Env", 100, 100, 100, -90)  # in the airlock, facing north

assert unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("STATION saved meshes=%d lights=%d" % (len(L.items), len(L.lights)))

# ---- read back from disk and compare each mesh with where the preview put it
assert unreal.EditorLoadingAndSavingUtils.load_map("/Engine/Maps/Entry")
assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
level = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
want = json.load(open(os.path.join(HERE, "preview", "bounds.json")))
bad = 0
for label, (mn, mx) in zip(placed, want):
    origin, ext = level[label].get_actor_bounds(False)
    lo = (mn[0] * 100, -mx[1] * 100, mn[2] * 100)
    hi = (mx[0] * 100, -mn[1] * 100, mx[2] * 100)
    got_lo = (origin.x - ext.x, origin.y - ext.y, origin.z - ext.z)
    got_hi = (origin.x + ext.x, origin.y + ext.y, origin.z + ext.z)
    diff = max(abs(a - b) for a, b in zip(lo + hi, got_lo + got_hi))
    if diff > 8:
        bad += 1
        unreal.log("STATION mismatch %s diff=%d want=%s got=%s" % (
            label, diff, [round(v) for v in lo + hi], [round(v) for v in got_lo + got_hi]))
unreal.log("STATION check actors=%d mismatched=%d" % (len(level), bad))
