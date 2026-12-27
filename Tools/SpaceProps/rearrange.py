# Re-lay the assets that were already in AssetTset into labelled rows beside the command center.
# Moves only (no delete, no rotate, no rescale). The command center, lights, floor, player starts,
# mesh-less actors and the SP_Show_* display are left where they are.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal

MAP = "/Game/LevelS/Jin/AssetTset"
X0, X1, Y0, Y_MIN, GAP, STAND = 450, 3900, 4100, -3950, 110, 90

assert unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level = actors.get_all_level_actors()
assert not [a for a in level if a.get_actor_label().startswith("SP_Show_Zone_")], "already rearranged"


def mesh_path(a):
    c = a.get_components_by_class(unreal.StaticMeshComponent)
    return c[0].static_mesh.get_path_name() if c and c[0].static_mesh else ""


def tree(a):
    out = [a]
    for child in a.get_attached_actors():
        out += tree(child)
    return out


def bounds(group):
    lo, hi = [1e9] * 3, [-1e9] * 3
    for root in group:
        for a in tree(root):
            if not mesh_path(a):
                continue
            o, e = a.get_actor_bounds(False, True)
            for i, (c, x) in enumerate(((o.x, e.x), (o.y, e.y), (o.z, e.z))):
                lo[i], hi[i] = min(lo[i], c - x), max(hi[i], c + x)
    return (lo, hi) if hi[0] >= lo[0] else None


ZONES = ["SpaceProps", "ScifiProps", "SciFiLite", "AmmoItems", "Electronics", "Structures"]
units = {z: [] for z in ZONES}
kitbash, letters = [], []
skip_names = ("SM_CommandCenter", "Floor", "SM_SkySphere")
for a in level:
    label, path = a.get_actor_label(), mesh_path(a)
    if a.get_attach_parent_actor() or label.startswith("SP_Show_") or label in skip_names:
        continue
    if label == "RootNode":
        sub = " ".join(mesh_path(x) for x in tree(a))
        units["ScifiProps" if "ScifiProps" in sub else "AmmoItems"].append([a])
        continue
    if not isinstance(a, unreal.StaticMeshActor):
        continue  # lights, fog, player starts, blueprints, group actor
    if not path:
        unreal.log("MOVE left, no mesh: " + label)
    elif "/Fab/SpaceProps/" in path:
        units["SpaceProps"].append([a])
    elif "/Fab/ScifiProps/" in path:
        units["ScifiProps"].append([a])
    elif "/SciFI_Lite_Assets/" in path:
        units["SciFiLite"].append([a])
    elif "Куб" in path or "Цилиндр" in path:
        kitbash.append(a)
    elif "FREEAlphabetPack" in path:
        letters.append(a)
    elif "/LevelS/Jin/MapAsset/" in path:
        units["Structures"].append([a])
    elif any(k in path for k in ("ammo", "Ammo", "Case", "grenade", "smoke", "SHOTGUN")):
        units["AmmoItems"].append([a])
    else:
        units["Electronics"].append([a])
for group, zone in ((kitbash, "Structures"), (letters, "Electronics")):
    if group:
        units[zone].append(group)  # assembled objects keep their relative positions

cube = unreal.load_asset("/Engine/BasicShapes/Cube")


def spawn(cls, label, loc, yaw=0):
    a = actors.spawn_actor_from_class(cls, loc, unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    a.set_actor_label(label)
    a.set_folder_path("SpaceProps_Display/Rearranged")
    return a


placed, moved = [], 0
top = Y0
for zone in ZONES:
    items = []
    for group in units[zone]:
        b = bounds(group)
        if b:
            items.append((b, group))
        else:
            unreal.log("MOVE left, nothing visible: " + group[0].get_actor_label())
    items.sort(key=lambda it: -(it[0][1][1] - it[0][0][1]))  # deepest first packs rows tighter
    if not items:
        continue
    text = spawn(unreal.TextRenderActor, "SP_Show_Zone_" + zone, unreal.Vector(X0 - 80, top - 60, 120), 180)
    c = text.text_render
    c.set_text(zone)
    c.set_world_size(70)
    c.set_text_render_color(unreal.Color(r=80, g=220, b=255, a=255))
    x, depth = X0, 0
    for (lo, hi), group in items:
        sx, sy, sz = (hi[i] - lo[i] for i in range(3))
        small = max(sx, sy, sz) < 80 and sz > 1.5 and group is not letters
        w, d = (max(sx, 90), max(sy, 60)) if small else (sx, sy)
        if x + w > X1 and x > X0:
            top, x, depth = top - depth - GAP, X0, 0
        cx, cy, floor_z = x + w / 2, top - d / 2, STAND if small else 0
        if small:
            s = spawn(unreal.StaticMeshActor, "SP_Show_Stand_old_%d" % moved, unreal.Vector(cx, cy, STAND / 2))
            s.static_mesh_component.set_static_mesh(cube)
            s.set_actor_scale3d(unreal.Vector(w / 100, d / 100, STAND / 100))
        delta = unreal.Vector(cx - (lo[0] + hi[0]) / 2, cy - (lo[1] + hi[1]) / 2, floor_z - lo[2])
        for a in group:
            a.set_actor_location(a.get_actor_location() + delta, False, False)
        nb = bounds(group)
        assert abs((nb[0][0] + nb[1][0]) / 2 - cx) < 5 and abs(nb[0][2] - floor_z) < 5, \
            "did not move: " + group[0].get_actor_label()
        placed.append((group[0].get_actor_label(), x, x + w, top - d, top))
        x, depth, moved = x + w + GAP, max(depth, d), moved + 1
    top -= depth + GAP * 2

assert top > Y_MIN, "ran out of floor: %d" % top
clash = [(p[0], q[0]) for i, p in enumerate(placed) for q in placed[i + 1:]
         if p[1] < q[2] and q[1] < p[2] and p[3] < q[4] and q[3] < p[4]]
assert not clash, "overlap: %s" % clash[:5]
assert unreal.EditorLoadingAndSavingUtils.save_current_level()
unreal.log("MOVE done units=%d lowest_y=%d zones=%s" % (moved, top, {z: len(units[z]) for z in ZONES}))
