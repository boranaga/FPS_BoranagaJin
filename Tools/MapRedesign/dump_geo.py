# Read-only: dump the triangles and world transforms of everything visible in TestWorld_2,
# plus the props we may place, so the placement can be computed offline. Saves nothing in the project.
import unreal, json, os

HERE = os.path.dirname(os.path.abspath(__file__))
assert unreal.EditorLoadingAndSavingUtils.load_map("/Game/LevelS/Jin/TestWorld_2")
meshes, placements, keep, rooms = {}, [], [], []


def geometry(sm):
    key = sm.get_path_name().split(".")[0]
    if key not in meshes:
        verts, tris = [], []
        for s in range(sm.get_num_sections(0)):
            v, t, *_ = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(sm, 0, s)
            base = len(verts)
            verts += [[round(p.x, 1), round(p.y, 1), round(p.z, 1)] for p in v]
            tris += [base + i for i in t]
        b = sm.get_bounding_box()
        meshes[key] = {"v": verts, "t": tris, "min": [b.min.x, b.min.y, b.min.z], "max": [b.max.x, b.max.y, b.max.z]}
    return key


def affine(t):
    """[origin, x axis, y axis, z axis] of a world transform, scale included."""
    out = []
    for p in ((0, 0, 0), (100, 0, 0), (0, 100, 0), (0, 0, 100)):
        q = unreal.MathLibrary.transform_location(t, unreal.Vector(*p))
        out.append([q.x, q.y, q.z])
    o = out[0]
    return [o] + [[(a[i] - o[i]) / 100 for i in range(3)] for a in out[1:]]


for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    cls, loc = a.get_class().get_name(), a.get_actor_location()
    if cls == "BP_Room_C":
        rooms.append([a.get_actor_label(), loc.x, loc.y])
    elif "PickUp" in cls:
        keep.append([loc.x, loc.y, 160])
    elif "PatrolPoint" in cls or "EnemyMonster" in cls:
        keep.append([loc.x, loc.y, 180])
    elif cls == "PlayerStart":
        keep.append([loc.x, loc.y, 350])
    elif "Door" in cls and "GasPipe" not in cls:
        keep.append([loc.x, loc.y, 300])
    elif cls == "BP_SteelLocker_C":
        keep.append([loc.x, loc.y, 130])
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        sm = c.static_mesh
        if not sm or not c.is_visible():
            continue
        path = sm.get_path_name()
        if path.startswith("/Engine/EditorMeshes") or "Transp" in path:
            continue
        key = geometry(sm)
        if isinstance(c, unreal.InstancedStaticMeshComponent):
            ts = [c.get_instance_transform(i, True) for i in range(c.get_instance_count())]
        else:
            ts = [c.get_world_transform()]
        for t in ts:
            placements.append([key, affine(t)])
        if "Doorway" in sm.get_name() or "Stairs" in sm.get_name():
            w = c.get_world_location()
            keep.append([w.x, w.y, 260])

sp = ["ServerRack", "OpsConsole", "PowerCellDock", "MaintDrone", "UpgradeBench", "Footlocker", "Gurney", "IVStand",
      "SpecimenTank", "DeconShower", "MedScanBed", "CryoPod", "OxygenRack", "HydroponicsRack", "EVAChargeStation",
      "ReactorCore", "LoungeSofa", "CrewDesk", "CrewChair", "Stool", "MessTable", "HoloTable", "FireStation",
      "EmergencyCabinet", "WallTerminal", "VentGrate", "BreakerLever", "ValveWheel"]
qs = ["Prop_Crate3", "Prop_Crate4", "Prop_Barrel_Large", "Prop_Chest", "Prop_Computer", "Prop_Cable_1", "Prop_Cable_3"]
props = [geometry(unreal.load_asset("/Game/Fab/SpaceProps/SM_SP_" + n)) for n in sp]
props += [geometry(unreal.load_asset("/Game/Fab/QuaterniusSciFi/Meshes/Props/SM_QS_" + n)) for n in qs]
json.dump({"meshes": meshes, "placements": placements, "keep": keep, "rooms": rooms},
          open(os.path.join(HERE, "geo.json"), "w"))
unreal.log("GEO meshes=%d placements=%d tris=%d empty=%d" % (
    len(meshes), len(placements), sum(len(m["t"]) // 3 for m in meshes.values()),
    sum(1 for m in meshes.values() if not m["t"])))
