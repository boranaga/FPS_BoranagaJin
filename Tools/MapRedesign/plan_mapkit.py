# Place the map kit on TestWorld_2's real geometry and render before/after previews (Blender).
# blender -b --factory-startup -P plan_mapkit.py
# Reads geo.json (TestWorld_2 before dressing), plan.json (the props already applied) and kit.json.
# Writes mapkit_plan.json in Unreal coordinates.
import bpy, json, math, os, random, collections
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name):
    return json.load(open(os.path.join(HERE, name)))


G, PROPS, KIT = load("geo.json"), load("plan.json"), load("kit.json")
M = G["meshes"]
rng = random.Random(11)
FLOOR = (-58150, -58095)

verts, faces = [], []


def place_tris(pts, tris, o, ax, ay, az, vs, fs):
    base = len(vs)
    for x, y, z in pts:
        vs.append(tuple(o[i] + ax[i] * x + ay[i] * y + az[i] * z for i in range(3)))
    fs += [(base + a, base + b, base + c) for a, b, c in tris]


def yaw_axes(yaw, sx=1.0, sz=1.0):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (c * sx, s * sx, 0), (-s, c, 0), (0, 0, sz)


def triples(flat):
    return [tuple(flat[i:i + 3]) for i in range(0, len(flat), 3)]


for key, (o, ax, ay, az) in G["placements"]:
    place_tris(M[key]["v"], triples(M[key]["t"]), o, ax, ay, az, verts, faces)
for p in PROPS:
    place_tris(M[p["mesh"]]["v"], triples(M[p["mesh"]]["t"]), p["loc"], *yaw_axes(p["yaw"]), verts, faces)
tree = BVHTree.FromPolygons(verts, faces, all_triangles=True)


def trace(a, b):
    a, b = Vector(a), Vector(b)
    d = b - a
    length = d.length
    d.normalize()
    loc, normal, _, dist = tree.ray_cast(a, d, length)
    if loc is None:
        return None
    return dist, loc, (-normal if normal.dot(d) > 0 else normal)


def floor_at(x, y):
    h = trace((x, y, -57900), (x, y, -58250))
    return h[1].z if h and FLOOR[0] < h[1].z < FLOOR[1] else None


def ceiling_at(x, y, fz, top=900):
    h = trace((x, y, fz + 230), (x, y, fz + top))
    return h[1].z if h else None


def near_keep(x, y, r, slack=60):
    return any(math.hypot(x - kx, y - ky) < kr - slack + r for kx, ky, kr in G["keep"])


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


GLOW = {"storage": "amber", "tech": "cyan", "life": "green", "medical": "white", "crew": "red"}
plan, count = [], collections.Counter()


def add(piece, loc, yaw, theme, sx=1.0, sz=1.0, collide=True):
    plan.append({"piece": piece, "loc": [round(v, 1) for v in loc], "yaw": yaw, "sx": round(sx, 3),
                 "sz": round(sz, 3), "glow": GLOW[theme], "theme": theme, "collide": collide})
    count[piece] += 1


def span(x, y, fz, axis):
    """Walls on both sides along `axis` (0 = x, 1 = y): (distance minus, distance plus) or None."""
    out = []
    for sign in (-1, 1):
        ds = []
        for h in (70, 200):
            end = [x, y, fz + h]
            end[axis] += sign * 560
            hit = trace((x, y, fz + h), end)
            if not hit:
                return None
            ds.append(hit[0])
        if abs(ds[0] - ds[1]) > 45:
            return None
        out.append(min(ds))
    return out


# ---------------------------------------------------------------- corridor samples
samples = {}  # (run axis, centre, along) -> (width, floor, ceiling)
for gx in range(8000, 16301, 100):
    for gy in range(1000, 12601, 100):
        fz = floor_at(gx, gy)
        if fz is None:
            continue
        for across in (0, 1):
            s = span(gx, gy, fz, across)
            if not s:
                continue
            width = s[0] + s[1]
            if not 300 <= width <= 860:
                continue
            p = [gx, gy]
            p[across] += (s[1] - s[0]) / 2
            run = 1 - across
            ok = True
            for sign in (-1, 1):  # the corridor has to go on for a while both ways
                end = [p[0], p[1], fz + 130]
                end[run] += sign * 230
                ok &= trace((p[0], p[1], fz + 130), end) is None
            cz = ceiling_at(*p, fz)
            if ok and cz and 330 <= cz - fz <= 540:
                key = (run, int(round(p[across] / 100.0)), int(round(p[run] / 100.0)))
                samples.setdefault(key, (p, width, fz, cz))
print("KIT samples", len(samples))


def point(p, run, along, side):
    q = list(p)
    q[run] += along
    q[1 - run] += side
    return q


# ---------------------------------------------------------------- arch ribs: two pilasters and a beam
ribs = []
keys = sorted(samples)
rng.shuffle(keys)
for key in keys:
    run = key[0]
    p, width, fz, cz = samples[key]
    if any(math.hypot(p[0] - a, p[1] - b) < 520 for a, b in ribs) or near_keep(p[0], p[1], 150):
        continue
    theme = theme_of(*p)
    sides = []
    for sign in (-1, 1):
        ds = []
        for along in (-25, 0, 25):
            for h in (20, 110, 220, 330):
                a = point(p, run, along, 0)
                b = point(p, run, along, sign * 600)
                hit = trace((*a, fz + h), (*b, fz + h))
                ds.append(hit[0] if hit else 9999)
        if max(ds) - min(ds) > 34 or min(ds) < 130:
            break
        sides.append((sign, min(ds)))
    if len(sides) != 2:
        continue
    total = sides[0][1] + sides[1][1]
    for sign, d in sides:
        x, y = point(p, run, 0, sign * (d - 1))
        inward = [0, 0]
        inward[1 - run] = -sign
        yaw = round(math.degrees(math.atan2(inward[1], inward[0])) - 90) % 360  # local +Y points into the corridor
        add("KitPilaster", (x, y, fz), yaw, theme, sz=min(cz - fz, 450) / 400)
    mid = point(p, run, 0, (sides[1][1] - sides[0][1]) / 2)
    add("KitBeam", (*mid, cz - 28), 0 if run == 1 else 90, theme, sx=total / 100)
    ribs.append((p[0], p[1]))

# ---------------------------------------------------------------- floor guide lines
lines = set()
for key, (p, width, fz, cz) in sorted(samples.items()):
    run = key[0]
    for sign in (-1, 1):
        x, y = point(p, run, 0, sign * (width / 2 - 75))
        tag = (run, sign, int(round(x / 100)), int(round(y / 100)))
        if tag in lines:
            continue
        zs = [floor_at(*point((x, y), run, along, side)) for along in (-48, 0, 48) for side in (-5, 5)]
        if any(z is None for z in zs) or max(zs) - min(zs) > 1.0:
            continue
        lines.add(tag)
        add("KitFloorLine", (x, y, max(zs) + 0.1), 0 if run == 0 else 90, theme_of(x, y), collide=False)

# ---------------------------------------------------------------- cable trays under the ceiling
trays = []
for key, (p, width, fz, cz) in sorted(samples.items()):
    run = key[0]
    theme = theme_of(*p)
    if theme not in ("tech", "life", "storage"):
        continue
    x, y = point(p, run, 0, width / 2 - 70)
    if any(math.hypot(x - a, y - b) < 205 for a, b in trays):
        continue
    zs = [ceiling_at(*point((x, y), run, along, side), fz) for along in (-95, -50, 0, 50, 95) for side in (-22, 22)]
    if any(z is None for z in zs) or max(zs) - min(zs) > 6:
        continue
    trays.append((x, y))
    add("KitCableTray", (x, y, min(zs)), 0 if run == 0 else 90, theme)

# ---------------------------------------------------------------- hanging zone signs
signs = collections.defaultdict(list)
for key in keys:
    run = key[0]
    p, width, fz, cz = samples[key]
    theme = theme_of(*p)
    if len(signs[theme]) >= 4 or near_keep(p[0], p[1], 100):
        continue
    if any(math.hypot(p[0] - a, p[1] - b) < 160 for a, b in ribs):
        continue
    if any(math.hypot(p[0] - a, p[1] - b) < 900 for v in signs.values() for a, b in v):
        continue
    signs[theme].append((p[0], p[1]))
    add("KitZoneSign", (p[0], p[1], cz), 0 if run == 1 else 90, theme)

# ---------------------------------------------------------------- junction rings
for label, rx, ry in sorted(G["rooms"]):
    fz = floor_at(rx, ry)
    if fz is None:
        continue
    sx, sy = span(rx, ry, fz, 0), span(rx, ry, fz, 1)
    wide = [s is None or sum(s) > 640 for s in (sx, sy)]
    if not all(wide):
        continue
    x = rx + ((sx[1] - sx[0]) / 2 if sx else 0)
    y = ry + ((sy[1] - sy[0]) / 2 if sy else 0)
    zs = [ceiling_at(x + dx, y + dy, fz) for dx, dy in ((0, 0), (135, 0), (-135, 0), (0, 135), (0, -135))]
    if any(z is None for z in zs) or max(zs) - min(zs) > 45 or min(zs) - fz < 330:
        continue
    add("KitCeilingRing", (x, y, min(zs)), 0, theme_of(x, y))

# ---------------------------------------------------------------- the two big halls
halls = []
for key, (o, ax, ay, az) in G["placements"]:
    if key.endswith("SM_Ceiling_Ring_A1"):
        m = M[key]
        c = [(m["min"][i] + m["max"][i]) / 2 for i in range(3)]
        halls.append([o[i] + ax[i] * c[0] + ay[i] * c[1] + az[i] * c[2] for i in (0, 1)])
for x, y in halls:
    zs = []
    for r, n in ((0, 1), (150, 8), (300, 8)):
        for i in range(n):
            px, py = x + r * math.cos(i * math.pi / 4), y + r * math.sin(i * math.pi / 4)
            h = trace((px, py, -57800), (px, py, -56500))
            if h:
                zs.append(h[1].z)
    if zs:
        add("KitChandelier", (x, y, min(zs)), 0, theme_of(x, y))
        print("KIT hall", round(x), round(y), "ceiling above floor", round(min(zs) + 58125))

# ---------------------------------------------------------------- wall panels in rooms
taken = [(p["loc"][0], p["loc"][1]) for p in PROPS]
for label, rx, ry in sorted(G["rooms"]):
    spots = [(rx + i, ry + j, d) for i in range(-450, 451, 50) for j in range(-450, 451, 50)
             for d in ((1, 0), (-1, 0), (0, 1), (0, -1))]
    rng.shuffle(spots)
    got = 0
    for px, py, d in spots:
        if got >= 1:
            break
        fz = floor_at(px, py)
        if fz is None:
            continue
        hit = trace((px, py, fz + 170), (px + d[0] * 280, py + d[1] * 280, fz + 170))
        n = (-d[0], -d[1])
        if not hit or hit[2].x * n[0] + hit[2].y * n[1] < 0.97:
            continue
        wx, wy = hit[1].x, hit[1].y
        if near_keep(wx, wy, 20) or any(math.hypot(wx - a, wy - b) < 190 for a, b in taken):
            continue
        t = (-n[1], n[0])
        flat = True
        for s in (-80, -40, 0, 40, 80):
            for dz in (-55, 0, 55):
                q = (wx + t[0] * s + n[0] * 60, wy + t[1] * s + n[1] * 60, fz + 170 + dz)
                back = trace(q, (q[0] - n[0] * 100, q[1] - n[1] * 100, q[2]))
                flat &= bool(back) and abs(back[0] - 60) <= 7
        if not flat:
            continue
        yaw = round(math.degrees(math.atan2(n[1], n[0])) - 90) % 360
        add("KitWallPanel", (wx + n[0] * 1, wy + n[1] * 1, fz + 170), yaw, theme_of(wx, wy))
        taken.append((wx, wy))
        got += 1

json.dump(plan, open(os.path.join(HERE, "mapkit_plan.json"), "w"), indent=1)
print("KIT plan", len(plan), dict(count))

# ---------------------------------------------------------------- previews
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
COLORS = {"steel": (0.42, 0.45, 0.48), "dark": (0.09, 0.10, 0.12), "chrome": (0.7, 0.72, 0.75),
          "copper": (0.6, 0.27, 0.12), "white": (0.65, 0.67, 0.68), "yellow": (0.8, 0.5, 0.03),
          "rubber": (0.02, 0.02, 0.02), "glass": (0.02, 0.1, 0.14), "map": (0.27, 0.29, 0.32),
          "g_amber": (1.0, 0.45, 0.02), "g_cyan": (0.05, 0.8, 1.0), "g_green": (0.1, 1.0, 0.25),
          "g_white": (1.0, 1.0, 1.0), "g_red": (1.0, 0.08, 0.04)}
mats = {}
for name, rgb in COLORS.items():
    mats[name] = bpy.data.materials.new(name)
    mats[name].diffuse_color = (*rgb, 1)


def bl(p):
    return Vector((p[0] / 100, -p[1] / 100, (p[2] + 58125) / 100))


def make(name, pts, tris, slots):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(bl(p)) for p in pts], [], tris)
    used = sorted(set(slots))
    for s in used:
        me.materials.append(mats[s])
    for poly, s in zip(me.polygons, slots):
        poly.material_index = used.index(s)
    o = bpy.data.objects.new(name, me)
    scene.collection.objects.link(o)
    return o


make("map", verts, faces, ["map"] * len(faces))
new = []
for i, p in enumerate(plan):
    k = KIT[p["piece"]]
    pts, tris = [], []
    place_tris(k["v"], [tuple(t) for t in k["t"]], p["loc"], *yaw_axes(p["yaw"], p["sx"], p["sz"]), pts, tris)
    new.append(make("kit%d" % i, pts, tris, ["g_" + p["glow"] if m == "cyan" else m for m in k["m"]]))

cam = bpy.data.cameras.new("cam")
cam_o = bpy.data.objects.new("cam", cam)
scene.collection.objects.link(cam_o)
scene.camera = cam_o
scene.render.engine = "BLENDER_WORKBENCH"
sh = scene.display.shading
sh.light, sh.color_type, sh.show_cavity, sh.show_shadows = "STUDIO", "MATERIAL", True, False
out = os.path.join(HERE, "preview", "mapkit")
os.makedirs(out, exist_ok=True)


def shot(name, pos, target, lens=17):
    cam.type, cam.lens, cam.sensor_fit = "PERSP", lens, "AUTO"
    cam.clip_start, cam.clip_end = 0.05, 300
    scene.render.resolution_x, scene.render.resolution_y = 1280, 720
    cam_o.location = bl(pos)
    cam_o.rotation_euler = (bl(target) - bl(pos)).to_track_quat("-Z", "Y").to_euler()
    for suffix, hidden in (("_before", True), ("_after", False)):
        for o in new:
            o.hide_render = hidden
        scene.render.filepath = os.path.join(out, name + suffix + ".png")
        bpy.ops.render.render(write_still=True)


# corridor views: stand a few metres back from a rib and look through it
done = set()
for p in plan:
    if p["piece"] != "KitBeam" or p["theme"] in done:
        continue
    along = (0, 1) if p["yaw"] == 0 else (1, 0)
    x, y, z = p["loc"]
    fz = floor_at(x, y)
    if fz is None:
        continue
    best = None
    for sign in (1, -1):
        hit = trace((x, y, fz + 165), (x + sign * along[0] * 700, y + sign * along[1] * 700, fz + 165))
        d = hit[0] - 30 if hit else 650
        if best is None or d > best[0]:
            best = (d, sign)
    d, sign = best
    if d < 420:
        continue
    done.add(p["theme"])
    shot("corridor_" + p["theme"], (x + sign * along[0] * d, y + sign * along[1] * d, fz + 170),
         (x - sign * along[0] * 300, y - sign * along[1] * 300, fz + 190))
for i, p in enumerate([p for p in plan if p["piece"] == "KitChandelier"][:1]):
    x, y, z = p["loc"]
    shot("hall", (x - 620, y + 420, -58125 + 190), (x, y, -58125 + 330), 15)
for p in [p for p in plan if p["piece"] == "KitCeilingRing"][:1]:
    x, y, z = p["loc"]
    shot("junction", (x - 330, y - 300, -58125 + 165), (x + 60, y + 60, -58125 + 310), 15)
print("KIT previews done", sorted(done))
