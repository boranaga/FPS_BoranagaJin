# Blender (bpy) script: "broken" version WITHOUT see-through holes.
# The panel stays one closed surface: it is crumpled around an impact point and one
# corner is bent down along a jagged crease, so nothing above the ceiling shows.
# Usage: blender -b --python make_broken_closed.py -- <in.fbx> <out.fbx> [seed]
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
bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)

cs = [obj.matrix_world @ Vector(c) for c in obj.bound_box]
mn = Vector((min(c.x for c in cs), min(c.y for c in cs), min(c.z for c in cs)))
mx = Vector((max(c.x for c in cs), max(c.y for c in cs), max(c.z for c in cs)))
size = mx - mn
axes = sorted(range(3), key=lambda i: size[i])
thin, a1, a2 = axes[0], axes[2], axes[1]
L, W = max(size[a1], 1.0), max(size[a2], 1.0)
S = min(L, W)
print("BROKENLED", obj.name, "size", tuple(round(v, 2) for v in size))

def uv_of(co):
    return ((co[a1] - mn[a1]) / size[a1], (co[a2] - mn[a2]) / size[a2])

def flat(co):
    p = co.copy(); p[thin] = 0.0; return p

# 1) subdivide long edges so the panel can bend smoothly (no cuts, no deletes)
bm = bmesh.new(); bm.from_mesh(obj.data)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.01)
for _ in range(2):
    big = [e for e in bm.edges if e.calc_length() > S / 12.0]
    if big:
        bmesh.ops.subdivide_edges(bm, edges=big, cuts=1, use_grid_fill=True)
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
bm.to_mesh(obj.data); bm.free()
me = obj.data

# 2) crumple around an impact point (displacement depends only on the panel's
#    surface position, so top and bottom move together and the shell stays closed)
iu, iv = random.uniform(0.35, 0.65), random.uniform(0.35, 0.65)
impact = mn.copy(); impact[a1] += iu * size[a1]; impact[a2] += iv * size[a2]
rad = S * 0.5
off = Vector((seed * 1.7, seed * 2.3, 0))
for v in me.vertices:
    d = (flat(v.co) - flat(impact)).length
    f = max(0.0, 1.0 - d / rad)
    q = flat(v.co) * (5.0 / S) + off
    n1 = noise.noise(q)
    n2 = noise.noise(q * 2.7 + Vector((3, 1, 0)))
    co = v.co.copy()
    # big dent + small crumples everywhere in the impact zone
    co[thin] -= (f ** 1.6) * (size[thin] * 0.9 + S * 0.035) * (0.75 + 0.5 * n1)
    co[thin] -= f * S * 0.008 * n2
    # mild warping over the whole panel
    co[thin] += noise.noise(flat(v.co) * (1.5 / S) + off) * S * 0.006
    v.co = co

# 3) one corner bent down along a jagged crease (bend, not a cut)
cu, cv = random.choice([0.0, 1.0]), random.choice([0.0, 1.0])
t = random.uniform(0.3, 0.42)
pa = mn.copy(); pa[a1] += abs(cu - t) * size[a1]; pa[a2] += cv * size[a2]
pb = mn.copy(); pb[a1] += cu * size[a1]; pb[a2] += abs(cv - t) * size[a2]
hinge = (pb - pa); hinge[thin] = 0; hinge.normalize()
corner = mn.copy(); corner[a1] += cu * size[a1]; corner[a2] += cv * size[a2]
out = flat(corner) - flat(pa); out -= hinge * out.dot(hinge); out.normalize()
ang = math.radians(random.uniform(14, 22))
pivot = pa.copy(); pivot[thin] = mx[thin]
for sgn in (1, -1):
    R = Matrix.Rotation(sgn * ang, 3, hinge)
    if (pivot + R @ (out * S * 0.3))[thin] < pivot[thin]:
        break
for v in me.vertices:
    p = flat(v.co)
    s = (p - flat(pa)).dot(out) + noise.noise(p * (8.0 / S) + off) * S * 0.02  # jagged crease
    if s <= 0:
        continue
    w = min(1.0, s / (S * 0.05))  # short smooth transition = sharp crease, still closed
    Rw = Matrix.Rotation(sgn * ang * w, 3, hinge)
    v.co = pivot + Rw @ (v.co - pivot)

me.update()
for p in me.polygons:
    p.use_smooth = False
for o in bpy.context.scene.objects:
    o.select_set(o == obj)
bpy.ops.export_scene.fbx(filepath=dst, use_selection=True, apply_unit_scale=True,
                         bake_space_transform=False, mesh_smooth_type="FACE",
                         add_leaf_bones=False, use_mesh_modifiers=True)
print("BROKENLED wrote", dst, "faces", len(me.polygons), "mats", [m.name if m else None for m in me.materials])
