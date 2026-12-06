# Step 2: build "broken" versions of the intact LED ceiling meshes in Blender.
#   blender -b --factory-startup -P make_broken.py -- <src_dir> <out_dir> [preview_dir]
# Each mesh is cut by jagged cracks into fragments; fragments hinge/sag downward,
# a few faces along the cracks are knocked out, and panels get dents. The object
# origin is untouched so the broken mesh lines up with the intact one in Unreal.
import bpy, bmesh, os, sys, math, random
from mathutils import Vector, Matrix

args = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = args[0], args[1]
PREVIEW = args[2] if len(args) > 2 else None
os.makedirs(OUT, exist_ok=True)

# per-mesh tuning: seed, crack count, max hinge angle (deg), max drop (cm)
CFG = {
    "SM_Hall_Ceiling_Main":  dict(seed=11, cracks=3, angle=18, drop=22),
    "SM_Hall_Ceiling_Sec_B": dict(seed=23, cracks=2, angle=16, drop=16),
    "SM_Win_Ceiling_B":      dict(seed=37, cracks=4, angle=14, drop=26),
}


def bounds(bm):
    xs = [v.co for v in bm.verts]
    lo = Vector((min(c.x for c in xs), min(c.y for c in xs), min(c.z for c in xs)))
    hi = Vector((max(c.x for c in xs), max(c.y for c in xs), max(c.z for c in xs)))
    return lo, hi


def make_cracks(rng, lo, hi, n):
    """Planes (point, normal) mostly across the long horizontal axis, some diagonal."""
    size = hi - lo
    long_ax = 0 if size.x >= size.y else 1
    planes = []
    for i in range(n):
        t = (i + 1) / (n + 1) + rng.uniform(-0.08, 0.08)
        p = lo + size * 0.5
        p[long_ax] = lo[long_ax] + size[long_ax] * t
        if i % 2 == 0:
            ang = rng.uniform(-35, 35)           # roughly across the panel
        else:
            ang = rng.uniform(50, 75) * rng.choice((-1, 1))  # diagonal / lengthwise
        a = math.radians(ang)
        nrm = Vector((1, 0, 0)) if long_ax == 0 else Vector((0, 1, 0))
        nrm = Matrix.Rotation(a, 3, 'Z') @ nrm
        nrm.z = rng.uniform(-0.15, 0.15)
        nrm.normalize()
        planes.append((p, nrm))
    return planes


def break_mesh(obj, cfg):
    rng = random.Random(cfg["seed"])
    me = obj.data
    bm = bmesh.new()
    bm.from_mesh(me)
    lo, hi = bounds(bm)
    size = hi - lo
    planes = make_cracks(rng, lo, hi, cfg["cracks"])

    # 1) cut along each crack, then roughen the new cut edges -> jagged crack line
    for p, n in planes:
        geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
        res = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=p, plane_no=n, dist=0.01)
        cut_verts = [g for g in res["geom_cut"] if isinstance(g, bmesh.types.BMVert)]
        amp = max(size.x, size.y) * 0.012
        for v in cut_verts:
            v.co += n * rng.uniform(-amp, amp)

    # 2) region id per face = which side of each crack its centre lies on
    def region(co):
        k = 0
        for i, (p, n) in enumerate(planes):
            if (co - p).dot(n) > 0:
                k |= 1 << i
        return k

    # 3) knock out faces hugging the cracks (holes / missing chunks)
    near = max(size.x, size.y) * 0.035
    kill = []
    for f in bm.faces:
        c = f.calc_center_median()
        d = min(abs((c - p).dot(n)) for p, n in planes)
        if d < near and rng.random() < 0.35:
            kill.append(f)
    bmesh.ops.delete(bm, geom=kill, context='FACES')

    face_reg = {f: region(f.calc_center_median()) for f in bm.faces}

    # 4) split edges between regions so fragments separate
    seam = [e for e in bm.edges if len(e.link_faces) == 2 and
            face_reg.get(e.link_faces[0]) != face_reg.get(e.link_faces[1])]
    bmesh.ops.split_edges(bm, edges=seam)

    # 5) gather fragments (connected islands) and move each one
    bm.verts.ensure_lookup_table()
    seen, islands = set(), []
    for f in bm.faces:
        if f in seen:
            continue
        stack, isl = [f], []
        seen.add(f)
        while stack:
            cur = stack.pop()
            isl.append(cur)
            for e in cur.edges:
                for nf in e.link_faces:
                    if nf not in seen:
                        seen.add(nf)
                        stack.append(nf)
        islands.append(isl)

    # group islands by region so a whole fragment moves together
    groups = {}
    for isl in islands:
        cen = sum((f.calc_center_median() for f in isl), Vector()) / len(isl)
        groups.setdefault(region(cen), []).extend(isl)

    centre = lo + size * 0.5
    reg_ids = sorted(groups)
    for idx, rid in enumerate(reg_ids):
        faces = groups[rid]
        verts = {v for f in faces for v in f.verts}
        if not verts:
            continue
        cen = sum((v.co for v in verts), Vector()) / len(verts)
        # one fragment stays almost in place (still bolted), the rest sag
        anchored = idx == 0
        # hinge: the crack plane nearest to this fragment
        p, n = min(planes, key=lambda pn: abs((cen - pn[0]).dot(pn[1])))
        side = 1 if (cen - p).dot(n) > 0 else -1
        hinge_axis = n.cross(Vector((0, 0, 1)))
        if hinge_axis.length < 1e-4:
            hinge_axis = Vector((1, 0, 0))
        hinge_axis.normalize()
        # pivot on the crack line at the fragment's top
        pivot = cen - n * (cen - p).dot(n)
        pivot.z = hi.z
        ang = math.radians(rng.uniform(0.25, 1.0) * cfg["angle"]) * (0.15 if anchored else 1.0)
        # rotate so the free edge swings down (-Z)
        test = Matrix.Rotation(ang * side, 4, hinge_axis)
        probe = test @ (n * side * 10)
        sgn = 1 if probe.z < 0 else -1
        R = Matrix.Translation(pivot) @ Matrix.Rotation(ang * side * sgn, 4, hinge_axis) @ Matrix.Translation(-pivot)
        # small twist + drop
        twist = Matrix.Rotation(math.radians(rng.uniform(-4, 4)) * (0.2 if anchored else 1), 4, 'Z')
        T = Matrix.Translation(cen) @ twist @ Matrix.Translation(-cen)
        drop = Vector((rng.uniform(-2, 2), rng.uniform(-2, 2),
                       -rng.uniform(0.3, 1.0) * cfg["drop"] * (0.1 if anchored else 1.0)))
        for v in verts:
            v.co = (R @ (T @ v.co)) + drop

    # 6) dents: low-frequency push on all verts, stronger towards fragment edges
    for v in bm.verts:
        w = 0.5 + 0.5 * math.sin(v.co.x * 0.031 + 1.7) * math.cos(v.co.y * 0.027 + 0.4)
        v.co.z -= w * rng.uniform(0.0, 1.2)
        v.co.x += rng.uniform(-0.25, 0.25)
        v.co.y += rng.uniform(-0.25, 0.25)

    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.001)
    bm.to_mesh(me)
    bm.free()
    if me.has_custom_normals:
        me.free_normals_split() if hasattr(me, "free_normals_split") else None
        bpy.context.view_layer.objects.active = obj
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    me.update()
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(30))
    return len(reg_ids)


def render_preview(name, intact, broken, path):
    scn = bpy.context.scene
    scn.render.engine = 'BLENDER_WORKBENCH'
    scn.display.shading.light = 'STUDIO'
    scn.display.shading.color_type = 'MATERIAL'
    scn.display.shading.show_cavity = True
    scn.render.resolution_x, scn.render.resolution_y = 1400, 900
    scn.render.film_transparent = False
    dim = max(intact.dimensions.x, intact.dimensions.y)
    broken.location = intact.location + Vector((0, dim * 1.25, 0))
    cam_data = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", cam_data)
    scn.collection.objects.link(cam)
    scn.camera = cam
    mid = (intact.location + broken.location) / 2
    # view from below (ceiling is seen from the floor), angled
    cam.location = mid + Vector((dim * 1.1, -dim * 0.2, -dim * 0.9))
    d = (mid - cam.location)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    cam_data.lens = 28
    scn.render.filepath = path
    bpy.ops.render.render(write_still=True)


for f in sorted(os.listdir(SRC)):
    if not f.lower().endswith(".fbx"):
        continue
    name = os.path.splitext(f)[0]
    cfg = CFG.get(name, dict(seed=hash(name) & 0xffff, cracks=3, angle=15, drop=20))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=os.path.join(SRC, f))
    obj = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
    intact = obj.copy(); intact.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(intact)
    intact.hide_render = True
    for o in bpy.context.scene.objects:
        o.select_set(False)
    obj.name = "SM_Broken_" + name.replace("SM_", "")
    n = break_mesh(obj, cfg)
    out = os.path.join(OUT, obj.name + ".fbx")
    for o in bpy.context.scene.objects:
        o.select_set(False)
    obj.select_set(True)
    bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={'MESH'},
                             mesh_smooth_type='FACE', use_mesh_modifiers=True,
                             add_leaf_bones=False, bake_anim=False)
    print("BROKENLED made", out, "fragments=", n, "verts=", len(obj.data.vertices))
    if PREVIEW:
        os.makedirs(PREVIEW, exist_ok=True)
        intact.hide_render = False
        render_preview(name, intact, obj, os.path.join(PREVIEW, obj.name + ".png"))
