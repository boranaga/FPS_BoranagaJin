# Blender (bpy) script: turn an intact ceiling/LED mesh into a "broken" version.
# Usage: blender -b --python make_broken.py -- <in.fbx> <out.fbx> [seed]
import sys, math, random
import bpy, bmesh
from mathutils import Vector, Matrix, noise

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
src, dst = argv[0], argv[1]
seed = int(argv[2]) if len(argv) > 2 else 1
random.seed(seed)
STRENGTH = float(argv[3]) if len(argv) > 3 else 1.0

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
assert meshes, "no mesh in " + src
for o in bpy.context.scene.objects:
    o.select_set(o in meshes)
bpy.context.view_layer.objects.active = meshes[0]
if len(meshes) > 1:
    bpy.ops.object.join()
obj = bpy.context.view_layer.objects.active
mesh_name = obj.name
bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

def bbox(o):
    cs = [Vector(c) for c in o.bound_box]  # local space (matches v.co)
    mn = Vector((min(c.x for c in cs), min(c.y for c in cs), min(c.z for c in cs)))
    mx = Vector((max(c.x for c in cs), max(c.y for c in cs), max(c.z for c in cs)))
    return mn, mx

mn, mx = bbox(obj)
size = mx - mn
axes = sorted(range(3), key=lambda i: size[i])
thin, a1, a2 = axes[0], axes[2], axes[1]
L = max(size[a1], 1.0)
W = max(size[a2], 1.0)
print("BROKENLED", mesh_name, "size", tuple(round(v, 2) for v in size), "thin axis", thin)

def axis_vec(i, v):
    p = [0.0, 0.0, 0.0]; p[i] = v; return Vector(p)

def point_on_panel(u, v):
    p = ((mn + mx) / 2).copy()
    p[a1] = mn[a1] + u * size[a1]
    p[a2] = mn[a2] + v * size[a2]
    return p

# v2: no through-holes, no separated pieces -> nothing see-through.
bm = bmesh.new(); bm.from_mesh(obj.data)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.01)
target = min(L, W) / 25.0
for _ in range(7):
    big = [e for e in bm.edges if e.calc_length() > target]
    if not big:
        break
    bmesh.ops.subdivide_edges(bm, edges=big, cuts=1, use_grid_fill=True)
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
bm.to_mesh(obj.data); bm.free()
me = obj.data

def flat(co):
    return Vector([co[i] if i != thin else 0.0 for i in range(3)])

S = min(L, W)
DENT = min(size[thin] * 0.8, S * 0.06) * STRENGTH
impacts = [(point_on_panel(random.uniform(0.3, 0.7), random.uniform(0.3, 0.7)), S * 0.35, 1.0)]
for _ in range(2):
    impacts.append((point_on_panel(random.uniform(0.15, 0.85), random.uniform(0.15, 0.85)), S * random.uniform(0.12, 0.2), random.uniform(0.4, 0.7)))
cracks = []
c0 = flat(impacts[0][0])
for k in range(random.randint(3, 5)):
    ang = random.uniform(0, math.tau); pts = [c0]
    p = c0.copy()
    for step in range(6):
        ang += random.uniform(-0.6, 0.6)
        d = Vector((0, 0, 0)); d[a1] = math.cos(ang); d[a2] = math.sin(ang)
        p = p + d * S * random.uniform(0.06, 0.12)
        pts.append(p.copy())
    cracks.append(pts)

def seg_dist(p, a, b):
    ab = b - a; t = max(0.0, min(1.0, (p - a).dot(ab) / max(ab.length_squared, 1e-9)))
    return (a + ab * t - p).length

SOOT = [0.0] * len(me.vertices)
for v in me.vertices:
    p = flat(v.co)
    dz = 0.0
    crack_w = 0.0
    for c, r, w in impacts:
        d = (p - flat(c)).length
        f = max(0.0, 1.0 - d / r)
        if f > 0:
            n = noise.noise(v.co * (5.0 / S) + Vector((seed, 0, 0)))
            dz += (f ** 1.6) * DENT * w * (0.75 + 0.5 * n)
    for pts in cracks:
        d = min(seg_dist(p, pts[i], pts[i + 1]) for i in range(len(pts) - 1))
        band = S * 0.012
        if d < band:
            dz += (1.0 - d / band) * DENT * 0.35
        if d < band * 3:
            crack_w = max(crack_w, 1.0 - d / (band * 3))
    edge = min(v.co[a1] - mn[a1], mx[a1] - v.co[a1], v.co[a2] - mn[a2], mx[a2] - v.co[a2])
    dz *= max(0.0, min(1.0, edge / (S * 0.12)))   # pin border: no gaps to neighbour tiles
    co = v.co.copy()
    co[thin] -= dz                                 # only downward
    # soot mask (vertex colour R): dent depth + crack proximity, broken up by noise
    sn = noise.noise(flat(v.co) * (9.0 / S) + Vector((seed * 3.1, 7.0, 0)))
    sv = (dz / max(DENT, 1e-6)) * 0.9 + crack_w * 0.6 + sn * 0.25
    SOOT[v.index] = max(0.0, min(1.0, sv))
    v.co = co
me.update()
for ca in list(me.color_attributes):
    me.color_attributes.remove(ca)
ca = me.color_attributes.new("Col", 'BYTE_COLOR', 'CORNER')
for li, loop in enumerate(me.loops):
    sv = SOOT[loop.vertex_index]
    ca.data[li].color = (sv, 1.0, 1.0, 1.0)
me.color_attributes.active_color = ca

me = obj.data
me.update()
for o in bpy.context.scene.objects:
    o.select_set(o == obj)
bpy.ops.export_scene.fbx(filepath=dst, use_selection=True, apply_unit_scale=True,
                         bake_space_transform=False, mesh_smooth_type="FACE", colors_type="LINEAR",
                         add_leaf_bones=False, use_mesh_modifiers=True)
print("BROKENLED wrote", dst, "faces", len(me.polygons), "mats", [m.name if m else None for m in me.materials])
