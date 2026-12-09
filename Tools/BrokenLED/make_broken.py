# Blender (bpy) script: turn an intact ceiling/LED mesh into a "broken" version.
# Usage: blender -b --python make_broken.py -- <in.fbx> <out.fbx> [seed]
import sys, math, random
import bpy, bmesh
from mathutils import Vector, Matrix, noise

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
src, dst = argv[0], argv[1]
seed = int(argv[2]) if len(argv) > 2 else 1
random.seed(seed)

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
    cs = [o.matrix_world @ Vector(c) for c in o.bound_box]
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

# 1) subdivide big edges so dents have vertices to move
bm = bmesh.new(); bm.from_mesh(obj.data)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.01)
target = min(L, W) / 10.0
big = [e for e in bm.edges if e.calc_length() > target]
if big:
    bmesh.ops.subdivide_edges(bm, edges=big, cuts=2, use_grid_fill=True)
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
bm.to_mesh(obj.data); bm.free()

# 2) jagged holes via boolean with noisy rocks
def make_rock(center, radius, stretch, name):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=1.0, location=(0, 0, 0))
    r = bpy.context.active_object; r.name = name
    for v in r.data.vertices:
        n = noise.noise(v.co * 2.3 + Vector((seed, seed * 2, seed * 3)))
        v.co *= 1.0 + 0.45 * n + random.uniform(-0.15, 0.15)
    sc = [radius] * 3
    sc[a1] *= stretch
    sc[thin] = max(size[thin] * 4.0, radius * 0.8)
    r.scale = sc
    r.rotation_euler = axis_vec(thin, random.uniform(0, math.tau))
    r.location = center
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return r

impact_u, impact_v = random.uniform(0.3, 0.7), random.uniform(0.3, 0.7)
impact = point_on_panel(impact_u, impact_v)
holes = [(impact, min(L, W) * 0.16, 1.4)]
for _ in range(random.randint(1, 2)):
    du, dv = random.uniform(-0.25, 0.25), random.uniform(-0.25, 0.25)
    holes.append((point_on_panel(min(max(impact_u + du, 0.12), 0.88), min(max(impact_v + dv, 0.12), 0.88)),
                  min(L, W) * random.uniform(0.06, 0.1), random.uniform(0.8, 1.6)))

for i, (c, rad, st) in enumerate(holes):
    rock = make_rock(c, rad, st, "Hole%d" % i)
    mod = obj.modifiers.new("hole%d" % i, "BOOLEAN")
    mod.operation = "DIFFERENCE"; mod.solver = "EXACT"; mod.object = rock
    mod.use_self = True; mod.use_hole_tolerant = True
    if hasattr(mod, "material_mode"):
        mod.material_mode = "TRANSFER"
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(rock, do_unlink=True)

# 3) crumple: push verts near the impact downward + noise
down = -1.0
me = obj.data
radius_fx = min(L, W) * 0.45
for v in me.vertices:
    d = (Vector([v.co[i] if i != thin else 0 for i in range(3)]) -
         Vector([impact[i] if i != thin else 0 for i in range(3)])).length
    f = max(0.0, 1.0 - d / radius_fx)
    if f <= 0:
        continue
    n = noise.noise(v.co * (6.0 / min(L, W)) + Vector((seed, 0, 0)))
    disp = (f ** 1.5) * (size[thin] * 1.2 + min(L, W) * 0.05) * (0.7 + 0.6 * n)
    co = v.co.copy()
    co[thin] += down * disp
    co[a1] += n * f * min(L, W) * 0.01
    co[a2] += noise.noise(v.co * 3.1) * f * min(L, W) * 0.01
    v.co = co

# 4) one corner snaps off along a jagged crack and sags
corner_u = random.choice([0.0, 1.0]); corner_v = random.choice([0.0, 1.0])
cut_t = random.uniform(0.28, 0.4)
pu = abs(corner_u - cut_t); pv = abs(corner_v - cut_t)
out_u = -0.2 if corner_u == 0.0 else 0.2
out_v = -0.2 if corner_v == 0.0 else 0.2
crack = []
N = 7
for i in range(N + 1):
    t = i / N
    u = pu + (corner_u - pu) * t
    v = corner_v + (pv - corner_v) * t
    if 0 < i < N:
        j = random.uniform(-0.05, 0.05)
        u += j; v += j
    crack.append((u, v))
poly2d = [(pu, corner_v + out_v)] + crack + [(corner_u + out_u, pv), (corner_u + out_u, corner_v + out_v)]
poly2d[1] = (pu, corner_v + out_v * 0.5)
poly2d[-3] = (corner_u + out_u * 0.5, pv)
lo = mn[thin] - size[thin] * 3 - 1.0
hi = mx[thin] + size[thin] * 3 + 1.0
bm = bmesh.new()
def P(u, v, h):
    p = point_on_panel(u, v); p[thin] = h; return p
bot = [bm.verts.new(P(u, v, lo)) for (u, v) in poly2d]
top = [bm.verts.new(P(u, v, hi)) for (u, v) in poly2d]
n = len(poly2d)
bm.faces.new(bot[::-1]); bm.faces.new(top)
for i in range(n):
    j = (i + 1) % n
    bm.faces.new([bot[i], bot[j], top[j], top[i]])
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
wme = bpy.data.meshes.new("Wedge"); bm.to_mesh(wme); bm.free()
wedge = bpy.data.objects.new("Wedge", wme); bpy.context.scene.collection.objects.link(wedge)

flap = obj.copy(); flap.data = obj.data.copy(); bpy.context.scene.collection.objects.link(flap)
for target, op in ((flap, "INTERSECT"), (obj, "DIFFERENCE")):
    m = target.modifiers.new("crack", "BOOLEAN")
    m.operation = op; m.solver = "EXACT"; m.object = wedge
    m.use_self = True; m.use_hole_tolerant = True
    if hasattr(m, "material_mode"):
        m.material_mode = "TRANSFER"
    bpy.context.view_layer.objects.active = target
    bpy.ops.object.modifier_apply(modifier=m.name)
bpy.data.objects.remove(wedge, do_unlink=True)

nflap = len(flap.data.polygons)
print("BROKENLED flap faces", nflap)
if nflap > 0:
    hinge_a = P(pu, corner_v, mx[thin]); hinge_b = P(corner_u, pv, mx[thin])
    axis = (hinge_b - hinge_a).normalized()
    ang = math.radians(random.uniform(20, 32))
    for sign in (1, -1):
        R = Matrix.Rotation(sign * ang, 3, axis)
        test = hinge_a + R @ (Vector(P(corner_u, corner_v, (mn[thin] + mx[thin]) / 2)) - hinge_a)
        if test[thin] < (mn[thin] + mx[thin]) / 2:
            break
    for v in flap.data.vertices:
        v.co = hinge_a + R @ (v.co - hinge_a)
    for v in flap.data.vertices:
        v.co[thin] -= size[thin] * 0.05
    bpy.ops.object.select_all(action="DESELECT")
    flap.select_set(True); obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.join()
    print("BROKENLED flap joined")
else:
    bpy.data.objects.remove(flap, do_unlink=True)

me = obj.data
me.update()
for o in bpy.context.scene.objects:
    o.select_set(o == obj)
bpy.ops.export_scene.fbx(filepath=dst, use_selection=True, apply_unit_scale=True,
                         bake_space_transform=False, mesh_smooth_type="FACE",
                         add_leaf_bones=False, use_mesh_modifiers=True)
print("BROKENLED wrote", dst, "faces", len(me.polygons), "mats", [m.name if m else None for m in me.materials])
