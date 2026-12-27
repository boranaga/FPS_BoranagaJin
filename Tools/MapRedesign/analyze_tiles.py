# Read-only: which sides of each room module are open, and what a single-cell tile contains (Blender).
import json, math, os, collections
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
G = json.load(open(os.path.join(HERE, "geo.json")))
R = json.load(open(os.path.join(HERE, "rooms.json")))
M = G["meshes"]
verts, faces, centres = [], [], []
for key, (o, ax, ay, az) in G["placements"]:
    base = len(verts)
    for x, y, z in M[key]["v"]:
        verts.append(tuple(o[i] + ax[i] * x + ay[i] * y + az[i] * z for i in range(3)))
    t = M[key]["t"]
    faces += [(base + t[i], base + t[i + 1], base + t[i + 2]) for i in range(0, len(t), 3)]
    c = [(M[key]["min"][i] + M[key]["max"][i]) / 2 for i in range(3)]
    centres.append((key.rsplit("/", 1)[1], [o[i] + ax[i] * c[0] + ay[i] * c[1] + az[i] * c[2] for i in range(3)]))
tree = BVHTree.FromPolygons(verts, faces, all_triangles=True)

DIRS = {"E": (1, 0), "S": (0, 1), "W": (-1, 0), "N": (0, -1)}  # Unreal: +y drawn downward
for r in R["rooms"]:
    name, (cx, cy) = r["label"], r["loc"][:2]
    hx, hy = next(b[2][:2] for b in r["boxes"] if b[0] == "RoomBounds")
    if hx > 540 or hy > 560:
        continue
    opened = ""
    for d, (dx, dy) in DIRS.items():
        clear = 0
        for side in (-110, 0, 110):
            start = Vector((cx - dy * side, cy + dx * side, -57995))
            loc, *_ = tree.ray_cast(start, Vector((dx, dy, 0)), 640)
            clear += loc is None
        if clear >= 2:
            opened += d
    inside = collections.Counter(n for n, p in centres if abs(p[0] - cx) <= 500 and abs(p[1] - cy) <= 500)
    print("TILE %-10s at %5d %5d half %3d %3d open=%-4s parts=%3d floor=%s" % (
        name, cx, cy, hx, hy, opened or "-", sum(inside.values()),
        ",".join(sorted(k for k in inside if "Floor" in k and ("Main" in k or "Center" in k or "Panel" in k))[:3])))
