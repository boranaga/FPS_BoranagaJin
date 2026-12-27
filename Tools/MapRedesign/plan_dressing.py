# Choose prop spots from the map's real triangles (geo.json) and render previews. Runs in Blender:
# blender -b --factory-startup -P plan_dressing.py
# Writes plan.json (Unreal coordinates, cm) for apply_dressing.py.
import bpy, json, math, os, random, collections
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
G = json.load(open(os.path.join(HERE, "geo.json")))
M = G["meshes"]
rng = random.Random(7)
FLOOR = (-58150, -58095)

# ---------------------------------------------------------------- collision soup, Unreal coordinates
verts, faces = [], []
for key, (o, ax, ay, az) in G["placements"]:
    m, base = M[key], len(verts)
    for x, y, z in m["v"]:
        verts.append((o[0] + ax[0] * x + ay[0] * y + az[0] * z,
                      o[1] + ax[1] * x + ay[1] * y + az[1] * z,
                      o[2] + ax[2] * x + ay[2] * y + az[2] * z))
    t = m["t"]
    faces += [(base + t[i], base + t[i + 1], base + t[i + 2]) for i in range(0, len(t), 3)]
tree = BVHTree.FromPolygons(verts, faces, all_triangles=True)


def trace(a, b):
    a, b = Vector(a), Vector(b)
    d = b - a
    length = d.length
    d.normalize()
    loc, normal, _, dist = tree.ray_cast(a, d, length)
    if loc is None:
        return None
    if normal.dot(d) > 0:
        normal = -normal
    return dist, loc, normal


def floor_at(x, y, top=-57900):
    h = trace((x, y, top), (x, y, -58250))
    return h[1].z if h and FLOOR[0] < h[1].z < FLOOR[1] else None


def free_of_keep(x, y, r):
    return all(math.hypot(x - kx, y - ky) > kr + r for kx, ky, kr in G["keep"])


def SP(n):
    return "/Game/Fab/SpaceProps/SM_SP_" + n


def QS(n):
    return "/Game/Fab/QuaterniusSciFi/Meshes/Props/SM_QS_" + n


THEMES = {  # (path, max per map)
    "storage": [(QS("Prop_Crate4"), 12), (QS("Prop_Crate3"), 12), (QS("Prop_Barrel_Large"), 14),
                (QS("Prop_Chest"), 8), (SP("Footlocker"), 6), (SP("PowerCellDock"), 3)],
    "tech": [(SP("ServerRack"), 8), (SP("OpsConsole"), 5), (QS("Prop_Computer"), 8),
             (SP("PowerCellDock"), 4), (SP("MaintDrone"), 3), (SP("UpgradeBench"), 2)],
    "medical": [(SP("Gurney"), 4), (SP("IVStand"), 5), (SP("SpecimenTank"), 6), (SP("DeconShower"), 2),
                (SP("MedScanBed"), 2), (SP("CryoPod"), 4)],
    "life": [(SP("OxygenRack"), 7), (SP("HydroponicsRack"), 6), (SP("EVAChargeStation"), 4),
             (QS("Prop_Barrel_Large"), 14), (SP("ReactorCore"), 1)],
    "crew": [(SP("LoungeSofa"), 3), (SP("CrewDesk"), 4), (SP("CrewChair"), 5), (SP("Footlocker"), 8),
             (SP("Stool"), 4), (SP("MessTable"), 2), (SP("HoloTable"), 2)],
}
WALL_ITEMS = [SP(n) for n in ("FireStation", "EmergencyCabinet", "WallTerminal", "VentGrate", "BreakerLever", "ValveWheel")]
CABLES = [QS("Prop_Cable_1"), QS("Prop_Cable_3")]


def theme_of(x, y):
    if y < 2600:
        return "storage"
    if x < 9300:
        return "life"
    if x >= 13500 and y >= 6500:
        return "medical"
    if y >= 7500:
        return "crew"
    return "tech"


used = collections.Counter()
boxes, plan = [], []
DIRS = [(1, 0), (-1, 0), (0, 1), (0, -1)]


def size_of(path):
    m = M[path]
    lo, hi = m["min"], m["max"]
    return lo, hi, hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]


def to_wall(lo, hi, hit, n, gap):
    """Yaw and pivot so that the mesh's front (+Y) faces n and its back sits `gap` cm off the wall."""
    yaw = math.degrees(math.atan2(n[1], n[0])) - 90
    cx = (lo[0] + hi[0]) / 2
    a = math.radians(yaw)
    t = (math.cos(a), math.sin(a))
    off = gap - lo[1]
    return yaw, (hit[0] + n[0] * off - t[0] * cx, hit[1] + n[1] * off - t[1] * cx), t


def overlaps(box):
    return any(box[0] < o[1] and box[1] > o[0] and box[2] < o[3] and box[3] > o[2] for o in boxes)


def add(path, loc, yaw, collide, theme, box):
    plan.append({"mesh": path, "loc": [round(v, 1) for v in loc], "yaw": round(yaw, 1), "collide": collide,
                 "theme": theme, "box": box})
    used[path] += 1


def try_floor_prop(path, px, py, d, theme, why):
    lo, hi, w, depth, h = size_of(path)
    fz = floor_at(px, py)
    if fz is None:
        why["floor"] += 1
        return False
    hit = trace((px, py, fz + 45), (px + d[0] * 220, py + d[1] * 220, fz + 45))
    n = (-d[0], -d[1])
    if not hit or hit[2].x * n[0] + hit[2].y * n[1] < 0.9:
        why["wall"] += 1
        return False
    wall = hit[1]
    yaw, (x, y), t = to_wall(lo, hi, wall, n, 6)
    mid = (wall.x + n[0] * (6 + depth / 2), wall.y + n[1] * (6 + depth / 2))
    half_t, half_n = w / 2, depth / 2
    ex = abs(t[0]) * half_t + abs(n[0]) * half_n
    ey = abs(t[1]) * half_t + abs(n[1]) * half_n
    box = (mid[0] - ex, mid[0] + ex, mid[1] - ey, mid[1] + ey)
    if overlaps((box[0] - 15, box[1] + 15, box[2] - 15, box[3] + 15)) or not free_of_keep(*mid, max(half_t, half_n)):
        why["keep"] += 1
        return False

    def at(s, f, z):  # s along the wall, f out from the wall surface
        return (wall.x + t[0] * s + n[0] * f, wall.y + t[1] * s + n[1] * f, z)

    top = fz + min(h, 270) + 8
    for s in (-half_t, -half_t / 2, 0, half_t / 2, half_t):
        for f in (14, 6 + half_n, 6 + depth):  # nothing inside the footprint
            p = at(s, f, top)
            down = trace(p, (p[0], p[1], fz - 20))
            if not down or abs(down[1].z - fz) > 9:
                why["footprint"] += 1
                return False
    for s in (-half_t * 0.8, half_t * 0.8, 0):
        back = trace(at(s, 40, fz + 45), at(s, -40, fz + 45))  # the wall really is behind it
        if not back or not 15 < back[0] < 65:
            why["back"] += 1
            return False
        for z in (fz + 40, fz + 120):  # and there is room to walk past in front
            if trace(at(s, depth + 8, z), at(s, depth + 158, z)):
                why["passage"] += 1
                return False
    for side in (-1, 1):
        for z in (fz + 30, fz + min(h, 180) * 0.7):
            if trace(at(0, 6 + half_n, z), at(side * (half_t + 4), 6 + half_n, z)):
                why["side"] += 1
                return False
    boxes.append(box)
    add(path, (x, y, fz - lo[2]), yaw, True, theme, box)
    return True


def try_wall_item(path, px, py, d, theme):
    lo, hi, w, depth, h = size_of(path)
    fz = floor_at(px, py)
    if fz is None or depth > 90:
        return False
    mount = fz + 150
    hit = trace((px, py, mount), (px + d[0] * 280, py + d[1] * 280, mount))
    n = (-d[0], -d[1])
    if not hit or hit[2].x * n[0] + hit[2].y * n[1] < 0.97:
        return False
    wall = hit[1]
    yaw, (x, y), t = to_wall(lo, hi, wall, n, 0.5)
    ex = abs(t[0]) * w / 2 + abs(n[0]) * depth
    ey = abs(t[1]) * w / 2 + abs(n[1]) * depth
    box = (wall.x - ex, wall.x + ex, wall.y - ey, wall.y + ey)
    if overlaps((box[0] - 40, box[1] + 40, box[2] - 40, box[3] + 40)) or not free_of_keep(wall.x, wall.y, w / 2 - 60):
        return False
    for s in (-w * 0.45, 0, w * 0.45):
        for dz in (-h * 0.45, 0, h * 0.45):  # the wall has to be flat over the whole item
            p = (wall.x + t[0] * s + n[0] * 60, wall.y + t[1] * s + n[1] * 60, mount + dz)
            back = trace(p, (p[0] - n[0] * 90, p[1] - n[1] * 90, p[2]))
            if not back or abs(back[0] - 60) > 6:
                return False
    boxes.append(box)
    add(path, (x, y, mount - (lo[2] + hi[2]) / 2), yaw, True, theme, box)
    return True


def try_cable(path, px, py, yaw, theme):
    """The whole length of the cable has to lie on open floor, not run through a wall."""
    fz = floor_at(px, py)
    if fz is None or not free_of_keep(px, py, 80):
        return False
    c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    pts = [(px + c * x - sn * y, py + sn * x + c * y) for x, y, _ in M[path]["v"][::12]]
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    box = (min(xs), max(xs), min(ys), max(ys))
    if overlaps(box):
        return False
    for x, y in pts:
        f = floor_at(x, y)
        if f is None or abs(f - fz) > 4 or trace((px, py, fz + 25), (x, y, fz + 25)):
            return False
    add(path, (px, py, fz - M[path]["min"][2] + 0.5), yaw, False, theme, box)
    return True


why = collections.Counter()
per_room = {}
for label, rx, ry in sorted(G["rooms"]):
    theme = theme_of(rx, ry)
    spots = [(rx + i, ry + j, d) for i in range(-450, 451, 50) for j in range(-450, 451, 50) for d in DIRS]
    rng.shuffle(spots)
    options = [p for p, cap in THEMES[theme] if used[p] < cap]
    rng.shuffle(options)
    options.sort(key=lambda p: used[p])  # least used first, for variety
    got = 0
    for path in options:
        if got >= 3:
            break
        for px, py, d in spots:
            if try_floor_prop(path, px, py, d, theme, why):
                got += 1
                break
    item = min(WALL_ITEMS, key=lambda p: (used[p], rng.random()))
    for px, py, d in spots:
        if try_wall_item(item, px, py, d, theme):
            got += 1
            break
    if rng.random() < 0.45:  # a loose cable on the floor
        path = rng.choice(CABLES)
        for px, py, _ in spots[:600]:
            yaw = rng.uniform(0, 360)
            if try_cable(path, px, py, yaw, theme):
                break
    per_room[label] = got

json.dump(plan, open(os.path.join(HERE, "plan.json"), "w"), indent=1)
print("PLAN items=%d rooms=%d empty_rooms=%d" % (len(plan), len(per_room), sum(1 for v in per_room.values() if not v)))
print("PLAN themes", dict(collections.Counter(p["theme"] for p in plan)))
print("PLAN used", {k.rsplit("/", 1)[1]: v for k, v in used.items()})
print("PLAN rejects", dict(why))

# ---------------------------------------------------------------- previews
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


def material(name, rgb):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*rgb, 1)
    return m


grey, orange = material("map", (0.32, 0.34, 0.37)), material("new", (1.0, 0.35, 0.02))


def make(name, pts, tris, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata([(x / 100, -y / 100, (z + 58125) / 100) for x, y, z in pts], [], tris)
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)


make("map", verts, faces, grey)
for i, p in enumerate(plan):
    m = M[p["mesh"]]
    c, s = math.cos(math.radians(p["yaw"])), math.sin(math.radians(p["yaw"]))
    ox, oy, oz = p["loc"]
    make("new%d" % i, [(ox + c * x - s * y, oy + s * x + c * y, oz + z) for x, y, z in m["v"]],
         [tuple(m["t"][k:k + 3]) for k in range(0, len(m["t"]), 3)], orange)

cam = bpy.data.cameras.new("cam")
cam_o = bpy.data.objects.new("cam", cam)
scene.collection.objects.link(cam_o)
scene.camera = cam_o
scene.render.engine = "BLENDER_WORKBENCH"
sh = scene.display.shading
sh.light, sh.color_type, sh.show_cavity, sh.show_shadows = "STUDIO", "MATERIAL", True, False
out = os.path.join(HERE, "preview")
os.makedirs(out, exist_ok=True)

# top view, everything above 2.3 m cut away
cam.type, cam.ortho_scale = "ORTHO", 118
cam_o.location, cam_o.rotation_euler = (121.5, -66, 60), (0, 0, 0)
cam.clip_start, cam.clip_end = 60 - 2.3, 75
scene.render.resolution_x, scene.render.resolution_y = 1600, 2100
cam.sensor_fit = "VERTICAL"
cam.ortho_scale = 120
scene.render.filepath = os.path.join(out, "top.png")
bpy.ops.render.render(write_still=True)

# eye-level views in front of a few of the new props
cam.type, cam.lens, cam.sensor_fit = "PERSP", 18, "AUTO"
cam.clip_start, cam.clip_end = 0.05, 200
scene.render.resolution_x, scene.render.resolution_y = 1280, 720
shown = []
for theme in ("storage", "tech", "medical", "life", "crew"):
    for p in plan:
        if p["theme"] != theme or not p["collide"] or p["mesh"] in WALL_ITEMS:
            continue
        a = math.radians(p["yaw"] + 90)
        cx, cy = (p["box"][0] + p["box"][1]) / 2, (p["box"][2] + p["box"][3]) / 2
        fz = floor_at(cx + math.cos(a) * 120, cy + math.sin(a) * 120) or -58120
        eye = None
        for side in (0, 35, -35):
            b = a + math.radians(side)
            start = (cx, cy, fz + 165)
            h = trace((cx + math.cos(b) * 70, cy + math.sin(b) * 70, fz + 165),
                      (cx + math.cos(b) * 360, cy + math.sin(b) * 360, fz + 165))
            dist = 70 + (h[0] - 25 if h else 290)
            if eye is None or dist > eye[0]:
                eye = (dist, b)
        dist, b = eye
        pos = Vector(((cx + math.cos(b) * dist) / 100, -(cy + math.sin(b) * dist) / 100, (fz + 165 + 58125) / 100))
        target = Vector((cx / 100, -cy / 100, (fz + 70 + 58125) / 100))
        cam_o.location = pos
        cam_o.rotation_euler = (target - pos).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(out, theme + ".png")
        bpy.ops.render.render(write_still=True)
        break
print("PLAN previews done")
