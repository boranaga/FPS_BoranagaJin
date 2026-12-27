# New chase layout for TestWorld_2 (preview only, Blender). The two big halls and their side corridors stay;
# everything between them is rebuilt as a braided grid from four existing modules.
# blender -b --factory-startup -P design_maze.py  ->  maze.json + preview/maze/*.png
import bpy, json, math, os, random, collections
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
G = json.load(open(os.path.join(HERE, "geo.json")))
M = G["meshes"]
COLS = [8790 + 989 * i for i in range(7)]
ROWS = [3350 + 969 * j for j in range(8)]
KEEP_ABOVE, KEEP_BELOW = 2850, 10600   # halls and their corridors are outside this band
NC, NR = len(COLS), len(ROWS)
UP, DOWN, LEFT, RIGHT = (0, -1), (0, 1), (-1, 0), (1, 0)
ANGLE = {RIGHT: 0, DOWN: 90, LEFT: 180, UP: 270}   # Unreal yaw, +y drawn downward
ENTRIES = [((0, 0), UP), ((6, 0), UP), ((0, 7), DOWN), ((6, 7), DOWN)]


def add(a, d):
    return (a[0] + d[0], a[1] + d[1])


def edge(a, b):
    return frozenset((a, b))


def inside(c):
    return 0 <= c[0] < NC and 0 <= c[1] < NR


def design(seed):
    rng = random.Random(seed)
    cells = {(i, j) for i in range(NC) for j in range(NR)}
    edges = {edge(c, add(c, d)) for c in cells for d in (RIGHT, DOWN) if inside(add(c, d))}
    entry = {c: d for c, d in ENTRIES}

    def openings(c):
        out = [d for d in (RIGHT, DOWN, LEFT, UP) if edge(c, add(c, d)) in edges]
        if c in entry:
            out.append(entry[c])
        return out

    def connected():
        seen, todo = set(), [next(iter(cells))]
        while todo:
            c = todo.pop()
            if c in seen:
                continue
            seen.add(c)
            todo += [add(c, d) for d in openings(c) if add(c, d) in cells]
        return len(seen) == len(cells)

    def longest_run(c, d):
        """Cells in a straight open line through c along direction d."""
        n = 1
        for sign in (1, -1):
            step, p = (d[0] * sign, d[1] * sign), c
            while step in openings(p) and add(p, step) in cells:
                p = add(p, step)
                n += 1
        return n

    # a few solid blocks, so the grid does not read as a plain lattice
    interior = [(i, j) for i in range(1, NC - 1) for j in range(1, NR - 1)]
    rng.shuffle(interior)
    holes = 0
    for h in interior:
        if holes >= 4:
            break
        removed = {e for e in edges if h in e}
        cells.remove(h)
        edges.difference_update(removed)
        if connected() and all(len(openings(c)) >= 2 for c in cells):
            holes += 1
        else:
            cells.add(h)
            edges.update(removed)

    # first break every long straight, then thin out to leave about two thirds of the ways open
    def removable(e):
        a, b = tuple(e)
        edges.remove(e)
        ok = connected() and len(openings(a)) >= 2 and len(openings(b)) >= 2
        if not ok:
            edges.add(e)
        return ok

    for _ in range(400):
        long_ones = [(c, d) for c in cells for d in (RIGHT, DOWN) if longest_run(c, d) > 4]
        if not long_ones:
            break
        c, d = rng.choice(sorted(long_ones))
        line = [c]
        for sign in (1, -1):
            step, p = (d[0] * sign, d[1] * sign), c
            while step in openings(p) and add(p, step) in cells:
                p = add(p, step)
                line.append(p)
        line.sort()
        choices = [edge(a, b) for a, b in zip(line, line[1:]) if edge(a, b) in edges]
        rng.shuffle(choices)
        choices.sort(key=lambda e: abs(line.index(min(e)) - len(line) / 2))
        for e in choices:
            if removable(e):
                break
    order = sorted(edges, key=sorted)
    rng.shuffle(order)
    target = int(len(cells) * 1.33)   # ways minus cells = number of independent loops
    for e in order:
        if len(edges) <= target:
            break
        removable(e)
    long_left = sum(longest_run(c, d) > 4 for c in cells for d in (RIGHT, DOWN))
    kinds = collections.Counter()
    for c in cells:
        o = openings(c)
        kinds["cross" if len(o) == 4 else "tee" if len(o) == 3 else
              "straight" if o[0] == (-o[1][0], -o[1][1]) else "corner"] += 1
    loops = len(edges) - len(cells) + 1
    score = loops * 4 - long_left * 20 - kinds["corner"] * 2
    return score, long_left, loops, kinds, cells, edges, {c: openings(c) for c in cells}


best = max((design(s) for s in range(300)), key=lambda r: r[0])
score, long_left, loops, kinds, cells, edges, opened = best
print("MAZE cells=%d loops=%d long_straights=%d" % (len(cells), loops, long_left), dict(kinds))

# ---------------------------------------------------------------- tiles cut out of the existing map
centres = []
for key, (o, ax, ay, az) in G["placements"]:
    c = [(M[key]["min"][i] + M[key]["max"][i]) / 2 for i in range(3)]
    centres.append([o[i] + ax[i] * c[0] + ay[i] * c[1] + az[i] * c[2] for i in range(3)])


def cut(cx, cy, test):
    return [(k, cx, cy) for k, c in enumerate(centres) if test(c[0] - cx, c[1] - cy)]


def module(cx, cy):
    return cut(cx, cy, lambda dx, dy: abs(dx) <= 455 and abs(dy) <= 455)


TILES = {  # parts, directions that are open in the source
    "cross": (module(10755, 9100), [RIGHT, DOWN, LEFT, UP]),
    "tee": (module(8810, 9115), [RIGHT, DOWN, UP]),
    "straight": (module(9765, 9115), [RIGHT, LEFT]),
}
CAP = cut(8810, 9115, lambda dx, dy: -455 <= dx < -300 and abs(dy) <= 455)          # the tee's closed west wall
JOINT = cut(10260, 9110, lambda dx, dy: abs(dx) <= 45 and abs(dy) <= 460)          # frame between modules
print("MAZE parts", {k: len(v[0]) for k, v in TILES.items()}, "cap", len(CAP), "joint", len(JOINT))


def turn(v, quarter):
    for _ in range(quarter % 4):
        v = (-v[1], v[0])
    return v


stamps = []   # (source placement index, source centre, quarter turns, target centre)


def stamp(parts, quarter, tx, ty):
    stamps.extend((k, sx, sy, quarter % 4, tx, ty) for k, sx, sy in parts)


for c in sorted(cells):
    want = set(opened[c])
    tx, ty = COLS[c[0]], ROWS[c[1]]
    kind = ("cross" if len(want) == 4 else
            "straight" if len(want) == 2 and tuple(-v for v in next(iter(want))) in want else "tee")
    parts, src = TILES[kind]
    quarter = next(q for q in range(4) if want <= {turn(d, q) for d in src})
    stamp(parts, quarter, tx, ty)
    for d in {turn(d, quarter) for d in src} - want:   # corner: close the spare arm of the tee
        stamp(CAP, ANGLE[d] // 90 - 2, tx, ty)
for e in edges:
    a, b = sorted(e)
    stamp(JOINT, 0 if a[1] == b[1] else 1, (COLS[a[0]] + COLS[b[0]]) / 2, (ROWS[a[1]] + ROWS[b[1]]) / 2)

for c, d in ENTRIES:  # frames to the two side corridors of each hall
    stamp(JOINT, 1, COLS[c[0]], 2885 if d == UP else 10592)

kept = [k for k, c in enumerate(centres) if c[1] < KEEP_ABOVE or c[1] > KEEP_BELOW]
print("MAZE kept=%d stamped=%d removed=%d" % (len(kept), len(stamps), len(centres) - len(kept)))
json.dump({"cells": sorted(cells), "edges": [sorted(e) for e in edges], "kept": kept, "stamps": stamps,
           "cols": COLS, "rows": ROWS}, open(os.path.join(HERE, "maze.json"), "w"))

# ---------------------------------------------------------------- previews
verts, faces = [], []


def place(key, affine):
    o, ax, ay, az = affine
    base = len(verts)
    for x, y, z in M[key]["v"]:
        wx, wy, wz = (o[i] + ax[i] * x + ay[i] * y + az[i] * z for i in range(3))
        verts.append((wx / 100, -wy / 100, (wz + 58125) / 100))
    t = M[key]["t"]
    faces.extend((base + t[i], base + t[i + 1], base + t[i + 2]) for i in range(0, len(t), 3))


for k in kept:
    place(*G["placements"][k])
for k, sx, sy, q, tx, ty in stamps:
    key, (o, ax, ay, az) = G["placements"][k]
    rx, ry = turn((o[0] - sx, o[1] - sy), q)
    place(key, [[tx + rx, ty + ry, o[2]]] + [[*turn((v[0], v[1]), q), v[2]] for v in (ax, ay, az)])

# ---------------------------------------------------------------- every way has to match the design
from mathutils.bvhtree import BVHTree
tree = BVHTree.FromPolygons(verts, faces, all_triangles=True)


def walkable(a, b):
    """True when a player can go straight from point a to b (Unreal cm)."""
    d = Vector((b[0] - a[0], -(b[1] - a[1]), 0))
    n = Vector((-d.y, d.x, 0)).normalized()
    for side in (-0.6, 0.0, 0.6):
        for z in (0.6, 1.6):
            start = Vector((a[0] / 100, -a[1] / 100, z)) + n * side
            if tree.ray_cast(start, d.normalized(), d.length / 100)[0] is not None:
                return False
    return True


wrong = []
pos = lambda c: (COLS[c[0]], ROWS[c[1]])
for c in sorted(cells):
    for d in (RIGHT, DOWN):
        n = add(c, d)
        if n in cells and walkable(pos(c), pos(n)) != (edge(c, n) in edges):
            wrong.append((c, n, "blocked" if edge(c, n) in edges else "open"))
    for d in (RIGHT, DOWN, LEFT, UP):  # nothing may open into empty space
        if d not in opened[c]:
            x, y = pos(c)
            if walkable((x, y), (x + d[0] * 600, y + d[1] * 600)):
                wrong.append((c, d, "leak"))
for c, d in ENTRIES:
    if not walkable(pos(c), (COLS[c[0]], 2500 if d == UP else 10900)):
        wrong.append((c, d, "entry blocked"))
print("MAZE wrong", len(wrong), wrong[:12])

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
mat = bpy.data.materials.new("map")
mat.diffuse_color = (0.33, 0.36, 0.40, 1)
me = bpy.data.meshes.new("map")
me.from_pydata(verts, [], faces)
me.materials.append(mat)
scene.collection.objects.link(bpy.data.objects.new("map", me))
cam = bpy.data.cameras.new("cam")
cam_o = bpy.data.objects.new("cam", cam)
scene.collection.objects.link(cam_o)
scene.camera = cam_o
scene.render.engine = "BLENDER_WORKBENCH"
sh = scene.display.shading
sh.light, sh.color_type, sh.show_cavity = "STUDIO", "MATERIAL", True
out = os.path.join(HERE, "preview", "maze")
os.makedirs(out, exist_ok=True)

cam.type, cam.sensor_fit, cam.ortho_scale = "ORTHO", "VERTICAL", 120
cam_o.location, cam_o.rotation_euler = (121.5, -66, 60), (0, 0, 0)
cam.clip_start, cam.clip_end = 60 - 2.3, 75
scene.render.resolution_x, scene.render.resolution_y = 1600, 2100
scene.render.filepath = os.path.join(out, "top.png")
bpy.ops.render.render(write_still=True)

# eye-level checks of the joins
cam.type, cam.lens, cam.sensor_fit = "PERSP", 16, "AUTO"
cam.clip_start, cam.clip_end = 0.05, 300
scene.render.resolution_x, scene.render.resolution_y = 1280, 720


def shot(name, a, b):
    pa = Vector((COLS[a[0]] / 100, -ROWS[a[1]] / 100, 1.7))
    pb = Vector((COLS[b[0]] / 100, -ROWS[b[1]] / 100, 1.7))
    cam_o.location = pa - (pb - pa).normalized() * 3.2
    cam_o.rotation_euler = (pb - pa).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = os.path.join(out, name + ".png")
    bpy.ops.render.render(write_still=True)


def pick(n):
    c = next(c for c in sorted(cells) if len(opened[c]) == n and any(add(c, d) in cells for d in opened[c]))
    return c, add(c, next(d for d in opened[c] if add(c, d) in cells))


shot("eye_tee", *pick(3))
shot("eye_two", *pick(2))
print("MAZE previews done")
