# Walkability on the geometry actually saved in TestWorld_2 (geo_v2.json). Runs in Blender.
import json, math, os, re, sys
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import station_v2 as L

G = json.load(open(os.path.join(HERE, "geo_v2.json")))
M = G["meshes"]
verts, faces, floor_v, floor_f = [], [], [], []
for key, (o, ax, ay, az) in G["placements"]:
    name = key.rsplit("/", 1)[1]
    if name in ("SM_SP_BioGrowth", "SM_Door_L"):   # walk-through growth, doors that open
        continue
    pts = [[o[i] + ax[i] * x + ay[i] * y + az[i] * z for i in range(3)] for x, y, z in M[key]["v"]]
    flat = max(p[2] for p in pts) - min(p[2] for p in pts) < 5 and name.startswith("SM_QS_Platform")
    V, F = (floor_v, floor_f) if flat else (verts, faces)
    base, t = len(V), M[key]["t"]
    V += pts
    F += [(base + t[i], base + t[i + 1], base + t[i + 2]) for i in range(0, len(t), 3)]
walls, floors = BVHTree.FromPolygons(verts, faces, all_triangles=True), BVHTree.FromPolygons(floor_v, floor_f, all_triangles=True)
STEP, RADIUS, FZ = 25, 40, L.FLOOR
OX, OY = L.ORIGIN
free = {}


def is_free(i, j):
    if (i, j) not in free:
        x, y = OX + i * STEP, OY + j * STEP
        free[(i, j)] = (-300 <= x - OX <= 7900 and -300 <= y - OY <= 11500
                        and floors.ray_cast(Vector((x, y, FZ + 60)), Vector((0, 0, -1)), 120)[0] is not None
                        and all(walls.find_nearest(Vector((x, y, FZ + z)), RADIUS)[0] is None for z in (55, 110, 160)))
    return free[(i, j)]


start = (round(400 / STEP), 0)
assert is_free(*start), "player start is blocked"
seen, todo = {start}, [start]
while todo:
    i, j = todo.pop()
    for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
        if n not in seen and is_free(*n):
            seen.add(n)
            todo.append(n)
pts = [(OX + i * STEP, OY + j * STEP) for i, j in seen]


def near(x, y):
    return min(math.hypot(x - a, y - b) for a, b in pts)


cells = {(math.floor((x - OX) / 400 + 0.5), -math.floor((y - OY) / 400 + 0.5)) for x, y in pts}
print("WALK cells reached %d/%d missing %s" % (len(cells & set(L.cells)), len(L.cells),
      sorted((c[0], -c[1]) for c in L.cells if c not in cells)))
log = open(os.path.join(HERE, "build_v2.log"), encoding="utf-8", errors="replace").read()
for name, x, y in set(re.findall(r"V2B at (\S+) \((-?\d+),(-?\d+),", log)):
    d = near(int(x), int(y))
    if d > 160:
        print("WALK unreachable", name, int(d))
src = open(os.path.join(HERE, "build_v2.py"), encoding="utf-8").read()
routes = src[src.index("ROUTE_A = ["):src.index("points = by_class")]
for col, row in re.findall(r"\((\d+), (\d+)\)", routes):
    d = near(OX + 400 * int(col), OY + 400 * int(row))
    if d > 60:
        print("WALK patrol point blocked at cell", col, row, int(d))
print("WALK done")
fix = []
for col, row in re.findall(r"\((\d+), (\d+)\)", routes):
    x, y = OX + 400 * int(col), OY + 400 * int(row)
    if near(x, y) > 60:
        # nearest free point that keeps a little extra room around it
        a, b = min((p for p in pts if walls.find_nearest(Vector((p[0], p[1], FZ + 110)), 55)[0] is None),
                   key=lambda p: math.hypot(x - p[0], y - p[1]))
        fix.append([x, y, a, b])
json.dump(fix, open(os.path.join(HERE, "patrol_fix.json"), "w"))
print("WALK fix", fix)
