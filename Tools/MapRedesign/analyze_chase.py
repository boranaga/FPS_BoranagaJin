# Read-only analysis of TestWorld_2 for a chase game (Blender): what closes each dead end, and the longest sightlines.
# blender -b --factory-startup -P analyze_chase.py  ->  chase.json
import json, math, os, collections
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
G = json.load(open(os.path.join(HERE, "geo.json")))
M = G["meshes"]
verts, faces, owner = [], [], []
for key, (o, ax, ay, az) in G["placements"]:
    base = len(verts)
    for x, y, z in M[key]["v"]:
        verts.append(tuple(o[i] + ax[i] * x + ay[i] * y + az[i] * z for i in range(3)))
    t = M[key]["t"]
    faces += [(base + t[i], base + t[i + 1], base + t[i + 2]) for i in range(0, len(t), 3)]
    owner += [key.rsplit("/", 1)[1]] * (len(t) // 3)
tree = BVHTree.FromPolygons(verts, faces, all_triangles=True)


def cast(a, b):
    a, b = Vector(a), Vector(b)
    d = b - a
    n = d.length
    d.normalize()
    loc, _, idx, dist = tree.ray_cast(a, d, n)
    return None if loc is None else (dist, owner[idx])


def floor_at(x, y):
    h = cast((x, y, -57900), (x, y, -58250))
    if h is None:
        return None
    z = -57900 - h[0]
    return z if -58150 < z < -58095 else None


# ---- dead ends: what lies between the end of each branch and the space next to it
LINKS = {"A top-left spur -> start hall": ((10767, 3300), (10767, 2200)),
         "B top-right spur -> start hall": ((12779, 3800), (12779, 2200)),
         "C bottom-left spur -> far hall": ((10779, 10300), (10779, 11400)),
         "D bottom-right spur -> far hall": ((12756, 9200), (12756, 11400)),
         "E west room -> west corridor": ((9600, 6029), (9000, 6029)),
         "F room19 -> spur D": ((11950, 9143), (12550, 9143))}
links = {}
for name, (a, b) in LINKS.items():
    length = math.dist(a, b)
    d = ((b[0] - a[0]) / length, (b[1] - a[1]) / length)
    blockers, walk = [], []
    for side in (-120, 0, 120):
        pos, hits = 0.0, []
        while pos < length and len(hits) < 8:
            p = (a[0] + d[0] * pos - d[1] * side, a[1] + d[1] * pos + d[0] * side, -57980)
            q = (b[0] - d[1] * side, b[1] + d[0] * side, -57980)
            h = cast(p, q)
            if not h:
                break
            pos += h[0]
            hits.append((round(pos), h[1]))
            pos += 3
        blockers.append(hits)
    gap = [s for s in range(0, int(length), 50) if floor_at(a[0] + d[0] * s, a[1] + d[1] * s) is None]
    links[name] = {"a": a, "b": b, "no_floor": [gap[0], gap[-1]] if gap else None, "hits": blockers}
    print("LINK", name, "| no floor", links[name]["no_floor"], "| hits", blockers[1][:5])

# ---- longest straight views at eye height
views = []
for gx in range(8000, 16301, 100):
    for gy in range(1000, 12601, 100):
        fz = floor_at(gx, gy)
        if fz is None:
            continue
        for axis in (0, 1):
            ends = []
            for sign in (-1, 1):
                q = [gx, gy, fz + 165]
                q[axis] += sign * 12000
                h = cast((gx, gy, fz + 165), q)
                ends.append(h[0] if h else 12000)
            if max(ends) >= 12000:
                continue  # looks out of a window or past the map
            total = sum(ends)
            if total >= 2000:
                p = [gx, gy]
                lo = p[axis] - ends[0]
                views.append((total, axis, p[1 - axis], lo, lo + total))
views.sort(reverse=True)
lines = []
for total, axis, fixed, lo, hi in views:
    if any(a == axis and abs(f - fixed) < 500 and min(hi, h) - max(lo, l) > 0.5 * (h - l) for _, a, f, l, h in lines):
        continue
    lines.append((total, axis, fixed, lo, hi))
for total, axis, fixed, lo, hi in lines[:14]:
    print("VIEW %4.0f m  along %s at %s=%d from %d to %d" % (total / 100, "xy"[axis], "xy"[1 - axis], fixed, lo, hi))
json.dump({"links": links, "views": lines}, open(os.path.join(HERE, "chase.json"), "w"))
