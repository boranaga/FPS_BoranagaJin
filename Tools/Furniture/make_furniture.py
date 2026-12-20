# Blender script: 5 industrial steel furniture pieces (item placement props).
# Usage: blender -b --python make_furniture.py
# Writes out/*.fbx (with UCX_ collision), tex/*.png and preview/*.png next to this file.
import bpy, bmesh, math, os
import numpy as np
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
OUT, TEX, PRE = (os.path.join(HERE, d) for d in ("out", "tex", "preview"))
for d in (OUT, TEX, PRE):
    os.makedirs(d, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ---------------------------------------------------------------- textures
N = 1024
rng = np.random.default_rng(7)


def noise(beta, sx=1.0, sy=1.0):
    """Tileable fractal noise in 0..1 (FFT filtered). sx/sy stretch for brushed streaks."""
    f = np.fft.fft2(rng.standard_normal((N, N)))
    fx = np.fft.fftfreq(N) * N
    r = np.sqrt((fx[None, :] * sx) ** 2 + (fx[:, None] * sy) ** 2)
    r[0, 0] = 1
    a = np.real(np.fft.ifft2(f / r ** beta))
    lo, hi = np.percentile(a, (0.5, 99.5))
    return np.clip((a - lo) / (hi - lo), 0, 1)


def step(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (np.asarray(b) - a) * t[..., None]


def save(name, rgb, data):
    im = bpy.data.images.new(name, N, N, alpha=True)
    if data:
        im.colorspace_settings.name = "Non-Color"
    px = np.ones((N, N, 4), np.float32)
    px[..., :3] = np.clip(rgb, 0, 1)
    im.pixels.foreach_set(px.ravel())
    im.filepath_raw = os.path.join(TEX, name + ".png")
    im.file_format = "PNG"
    im.save()
    return im


def texture_set(name, color, rough, metal, height, bump):
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * bump
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * bump
    n = np.dstack((-dx, -dy, np.ones_like(dx)))
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    orm = np.dstack((np.ones((N, N)), rough, metal))
    return (save("T_Furn_%s_BC" % name, color, False),
            save("T_Furn_%s_ORM" % name, orm, True),
            save("T_Furn_%s_N" % name, n * 0.5 + 0.5, True))  # OpenGL (flip green in UE)


def painted(name, base, chip_at, rust_at, holes=False):
    big, mid, fine = noise(1.8), noise(1.4), noise(0.7)
    color = np.ones((N, N, 3)) * base
    color *= (0.82 + 0.36 * big)[..., None]
    chips = step(mid * 0.7 + fine * 0.3, chip_at, chip_at + 0.015)
    rust = step(big * 0.55 + noise(1.2) * 0.45, rust_at, rust_at + 0.09)
    color = mix(color, (0.42, 0.42, 0.41), chips)
    rcol = mix(np.ones((N, N, 3)) * (0.23, 0.10, 0.045), (0.42, 0.21, 0.08), step(fine, 0.45, 0.7))
    color = color + (rcol - color) * (rust * 0.92)[..., None]
    rough = 0.45 + 0.15 * fine + 0.35 * rust - 0.1 * chips
    metal = np.clip(0.55 + 0.4 * chips - 0.6 * rust, 0, 1)
    height = -chips * 0.4 + rust * fine * 0.8 + fine * 0.08
    if holes:  # pegboard: 20 holes per metre
        g = (np.arange(N) / N * 20) % 1 - 0.5
        hole = 1 - step(np.hypot(g[None, :], g[:, None]), 0.11, 0.14)
        color = mix(color, (0.012, 0.012, 0.012), hole)
        rough = rough + hole * 0.4
        metal = metal * (1 - hole)
        height = height - hole * 2
    return texture_set(name, color, rough, metal, height, 1.6)


def bare():
    streak, fine, big = noise(1.0, 14, 1), noise(0.6), noise(1.7)
    color = np.ones((N, N, 3)) * (0.40, 0.40, 0.39)
    color *= (0.75 + 0.3 * big + 0.2 * streak)[..., None]
    rust = step(noise(1.3), 0.72, 0.86)
    color = color + (np.array((0.27, 0.14, 0.06)) - color) * (rust * 0.75)[..., None]
    return texture_set("BareSteel", color, 0.3 + 0.2 * streak + 0.35 * rust, 0.95 - 0.5 * rust,
                       fine * 0.15 + streak * 0.1, 1.2)


def rubber():
    fine = noise(0.6)
    color = np.ones((N, N, 3)) * 0.035 * (0.8 + 0.4 * noise(1.6))[..., None]
    return texture_set("Rubber", color, 0.75 + 0.15 * fine, np.zeros((N, N)), fine * 0.5, 1.0)


def material(name, maps):
    m = bpy.data.materials.new("M_Furn_" + name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]

    def tex(img):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = img
        return t.outputs["Color"]

    bc, orm, nrm = maps
    nt.links.new(tex(bc), bsdf.inputs["Base Color"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex(orm), sep.inputs[0])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tex(nrm), nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


PAINT = material("PaintedSteel", painted("PaintedSteel", (0.17, 0.19, 0.19), 0.76, 0.75))
LOCK = material("LockerPaint", painted("LockerPaint", (0.21, 0.27, 0.25), 0.77, 0.76))
PEG = material("Pegboard", painted("Pegboard", (0.15, 0.16, 0.17), 0.79, 0.78, holes=True))
STEEL = material("BareSteel", bare())
RUBBER = material("Rubber", rubber())


# ---------------------------------------------------------------- geometry
class Builder:
    """Collects beveled primitives (metres, Z up, front = -Y) into one mesh."""

    def __init__(self, name):
        self.name, self.parts, self.cols = name, [], []

    def _finish(self, bm, mat, bevel):
        if bevel:
            bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=1,
                            affect="EDGES", clamp_overlap=True)
        bm.normal_update()
        me = bpy.data.meshes.new("p")
        bm.to_mesh(me)
        bm.free()
        uv = me.uv_layers.new(name="UVMap")
        for p in me.polygons:  # box projection, 1 UV = 1 m
            ax = max(range(3), key=lambda i: abs(p.normal[i]))
            u, v = [(1, 2), (0, 2), (0, 1)][ax]
            for li in p.loop_indices:
                co = me.vertices[me.loops[li].vertex_index].co
                uv.data[li].uv = (co[u], co[v])
        me.materials.append(mat)
        o = bpy.data.objects.new("p", me)
        scene.collection.objects.link(o)
        self.parts.append(o)

    def box(self, c, s, mat=PAINT, rot=None, bevel=0.003):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        bmesh.ops.scale(bm, vec=s, verts=bm.verts)
        m = Matrix.Translation(c)
        if rot is not None:
            m = m @ rot
        bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
        self._finish(bm, mat, min(bevel, min(s) * 0.3))

    def rod(self, a, b, r, mat=STEEL, seg=12):
        a, b = Vector(a), Vector(b)
        d = b - a
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=d.length)
        m = Matrix.Translation((a + b) / 2) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4()
        bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
        self._finish(bm, mat, 0)

    def collide(self, c, s, rot=None):
        self.cols.append((c, s, rot))

    def solid(self, c, s, mat=PAINT, **kw):
        self.box(c, s, mat, **kw)
        self.collide(c, s)

    def build(self):
        bpy.ops.object.select_all(action="DESELECT")
        for o in self.parts:
            o.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0]
        bpy.ops.object.join()
        obj = bpy.context.view_layer.objects.active
        obj.name = obj.data.name = self.name
        cols = []
        for i, (c, s, rot) in enumerate(self.cols):
            bm = bmesh.new()
            bmesh.ops.create_cube(bm, size=1)
            bmesh.ops.scale(bm, vec=s, verts=bm.verts)
            m = Matrix.Translation(c) @ (rot if rot is not None else Matrix())
            bmesh.ops.transform(bm, matrix=m, verts=bm.verts)
            me = bpy.data.meshes.new("c")
            bm.to_mesh(me)
            bm.free()
            o = bpy.data.objects.new("UCX_%s_%02d" % (self.name, i), me)
            scene.collection.objects.link(o)
            o.hide_render = True
            cols.append(o)
        bpy.ops.object.select_all(action="DESELECT")
        for o in [obj] + cols:
            o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, self.name + ".fbx"), use_selection=True,
                                 object_types={"MESH"}, mesh_smooth_type="FACE",
                                 apply_scale_options="FBX_SCALE_NONE", bake_space_transform=False)
        tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
        print("FURN %s size=%s tris=%d collision=%d" % (
            self.name, [round(v * 100) for v in obj.dimensions], tris, len(cols)))
        for o in cols:
            bpy.data.objects.remove(o)
        return obj


def shelf():
    b = Builder("SM_Furn_SteelShelf")
    W, D, H = 1.2, 0.5, 1.8
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (W / 2 - 0.003), sy * (D / 2 - 0.003)
            b.box((x, y - sy * 0.017, H / 2), (0.006, 0.04, H))  # L angle post
            b.box((x - sx * 0.017, y, H / 2), (0.04, 0.006, H))
            b.collide((x - sx * 0.015, y - sy * 0.015, H / 2), (0.036, 0.036, H))
            b.box((x - sx * 0.015, y - sy * 0.015, 0.006), (0.06, 0.06, 0.012), RUBBER)
    for z in (0.15, 0.65, 1.15, 1.65):  # top surface of each board is z
        b.box((0, 0, z - 0.006), (W - 0.014, D - 0.014, 0.012), STEEL)
        b.collide((0, 0, z - 0.02), (W - 0.014, D - 0.014, 0.04))
        for sy in (-1, 1):
            b.box((0, sy * (D / 2 - 0.009), z - 0.022), (W - 0.012, 0.012, 0.05))
        for sx in (-1, 1):
            b.box((sx * (W / 2 - 0.009), 0, z - 0.022), (0.012, D - 0.024, 0.05))
            for sy in (-1, 1):  # bolts
                x, y = sx * (W / 2 - 0.025), sy * (D / 2)
                b.rod((x, y - sy * 0.01, z - 0.022), (x, y + sy * 0.006, z - 0.022), 0.008, seg=6)
    y = D / 2 + 0.004
    for s in (1, -1):  # back X brace
        b.rod((-s * (W / 2 - 0.02), y, 0.2), (s * (W / 2 - 0.02), y, 1.55), 0.007)
    return b.build()


def locker(opened, part=None):
    """part: None = whole locker, "Body" = no doors, "DoorL"/"DoorR" = one door, origin on its hinge."""
    b = Builder("SM_Furn_SteelLocker_" + (part or ("Open" if opened else "Closed")))
    W, D, H, F, T = 0.8, 0.5, 1.9, 0.1, 0.015
    mid = (H + F) / 2
    if part in (None, "Body"):
        for sx in (-1, 1):
            b.solid((sx * (W / 2 - T / 2), 0, mid), (T, D, H - F), LOCK)
            for sy in (-1, 1):
                b.solid((sx * (W / 2 - 0.03), sy * (D / 2 - 0.03), F / 2), (0.045, 0.045, F), PAINT)
        b.solid((0, 0, mid), (T, D - 0.02, H - F), LOCK)  # divider
        b.solid((0, D / 2 - T / 2, mid), (W - 2 * T, T, H - F), LOCK)
        b.solid((0, 0, H - T / 2), (W - 2 * T, D, T), LOCK)
        b.solid((0, 0, F + T / 2), (W - 2 * T, D, T), LOCK)
        for sx in (-1, 1):
            for z in (0.95, 1.5):  # inner shelves
                b.solid((sx * W / 4, 0.01, z), (W / 2 - 1.5 * T, D - 0.05, 0.018), STEEL)
    dw, dh = W / 2 - 0.012, H - F - 0.02
    for sx in {None: (-1, 1), "Body": (), "DoorL": (-1,), "DoorR": (1,)}[part]:
        hinge = Vector((0, 0, 0)) if part else Vector((sx * (W / 2 - 0.004), -D / 2 - 0.009, mid))
        ang = math.radians(sx * (105 if sx < 0 else 80)) if opened else 0
        rot = Matrix.Rotation(ang, 4, "Z")

        def at(lx, ly, lz):  # lx: distance from hinge towards the centre
            return hinge + rot @ Vector((-sx * lx, ly, lz))

        b.box(at(dw / 2, 0, 0), (dw, 0.018, dh), LOCK, rot=rot)
        for zc in (0.68, -0.68):  # vent slits
            for k in range(5):
                b.box(at(dw / 2, -0.012, zc + (k - 2) * 0.03), (dw * 0.55, 0.008, 0.01), RUBBER, rot=rot)
        b.box(at(dw - 0.055, -0.014, 0.02), (0.045, 0.012, 0.16), PAINT, rot=rot)
        b.rod(at(dw - 0.055, -0.034, -0.035), at(dw - 0.055, -0.034, 0.075), 0.009)
        for z in (-0.035, 0.075):
            b.rod(at(dw - 0.055, -0.012, z), at(dw - 0.055, -0.038, z), 0.007)
        b.box(at(dw / 2, -0.012, 0.5), (0.11, 0.006, 0.05), STEEL, rot=rot)  # name plate
        for z in (-0.65, 0, 0.65):
            b.rod(at(0, 0, z - 0.05), at(0, 0, z + 0.05), 0.011)
        b.collide(at(dw / 2, 0, 0), (dw, 0.018, dh), rot)
    return b.build()


def workbench():
    b = Builder("SM_Furn_SteelWorkbench")
    W, D, H = 1.6, 0.7, 0.9
    b.solid((0, 0, H - 0.025), (W, D, 0.05), STEEL, bevel=0.006)
    b.box((0, -D / 2 + 0.008, H - 0.075), (W - 0.04, 0.016, 0.05))
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.solid((sx * (W / 2 - 0.05), sy * (D / 2 - 0.05), (H - 0.05) / 2), (0.06, 0.06, H - 0.05))
            b.box((sx * (W / 2 - 0.05), sy * (D / 2 - 0.05), 0.008), (0.09, 0.09, 0.016), RUBBER)
        b.box((sx * (W / 2 - 0.05), 0, 0.18), (0.04, D - 0.16, 0.04))
    b.solid((0, 0.03, 0.2), (W - 0.14, D - 0.18, 0.02), STEEL)  # lower shelf
    b.solid((0.48, -0.02, 0.62), (0.46, D - 0.12, 0.42))  # drawer unit
    for z in (0.76, 0.62, 0.48):
        y = -0.02 - (D - 0.12) / 2
        b.box((0.48, y - 0.006, z), (0.43, 0.012, 0.125))
        b.rod((0.39, y - 0.03, z + 0.025), (0.57, y - 0.03, z + 0.025), 0.008)
        for x in (0.39, 0.57):
            b.rod((x, y - 0.01, z + 0.025), (x, y - 0.034, z + 0.025), 0.006)
    yb = D / 2 - 0.03
    for sx in (-1, 1):
        b.solid((sx * (W / 2 - 0.03), yb, 1.34), (0.045, 0.045, 0.9))
    b.solid((0, yb, 1.43), (W - 0.1, 0.012, 0.62), PEG)
    for z in (1.11, 1.75):
        b.box((0, yb, z), (W - 0.06, 0.035, 0.035))
    b.solid((0, yb - 0.11, 1.8), (W - 0.02, 0.24, 0.018))  # top shelf
    for x in (-0.6, -0.45, -0.3, 0.15):  # hooks
        b.rod((x, yb, 1.55), (x, yb - 0.07, 1.55), 0.005)
        b.rod((x, yb - 0.07, 1.55), (x, yb - 0.075, 1.575), 0.005)
    return b.build()


def cart():
    b = Builder("SM_Furn_SteelCart")
    W, D = 0.9, 0.5
    px, py = W / 2 - 0.02, D / 2 - 0.02
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * px, sy * py
            b.rod((x, y, 0.14), (x, y, 0.9), 0.016)
            b.collide((x, y, 0.52), (0.032, 0.032, 0.76))
            b.box((x, y, 0.132), (0.055, 0.055, 0.018), PAINT)
            for k in (-1, 1):
                b.box((x + k * 0.024, y, 0.09), (0.008, 0.03, 0.085), PAINT)
            b.rod((x - 0.017, y, 0.062), (x + 0.017, y, 0.062), 0.062, RUBBER, seg=20)
            b.rod((x - 0.03, y, 0.062), (x + 0.03, y, 0.062), 0.012)
    for z in (0.24, 0.55, 0.86):  # tray floor top = z
        b.box((0, 0, z - 0.008), (W - 0.02, D - 0.02, 0.016), PAINT)
        b.collide((0, 0, z - 0.02), (W - 0.02, D - 0.02, 0.04))
        for sy in (-1, 1):
            b.solid((0, sy * (D / 2 - 0.005), z + 0.012), (W, 0.01, 0.056))
        for sx in (-1, 1):
            b.solid((sx * (W / 2 - 0.005), 0, z + 0.012), (0.01, D - 0.02, 0.056))
    hx = -W / 2 - 0.07
    for sy in (-1, 1):
        b.rod((-px, sy * py, 0.83), (hx, sy * py, 0.93), 0.012)
    b.rod((hx, -py - 0.012, 0.93), (hx, py + 0.012, 0.93), 0.014)
    b.rod((hx, -0.11, 0.93), (hx, 0.11, 0.93), 0.019, RUBBER)
    return b.build()


def gunrack():
    """Wall mounted: origin = centre of the back face, sticks out towards -Y."""
    b = Builder("SM_Furn_WallGunRack")
    W, H = 1.4, 1.0
    for sx in (-1, 1):
        b.box((sx * (W / 2 - 0.025), -0.02, 0), (0.05, 0.04, H))
    for sz in (-1, 1):
        b.box((0, -0.02, sz * (H / 2 - 0.025)), (W - 0.1, 0.04, 0.05))
    for i in range(1, 12):  # grid
        x = -W / 2 + i * W / 12
        b.rod((x, -0.014, -H / 2 + 0.04), (x, -0.014, H / 2 - 0.04), 0.005)
    for i in range(1, 8):
        z = -H / 2 + i * H / 8
        b.rod((-W / 2 + 0.04, -0.024, z), (W / 2 - 0.04, -0.024, z), 0.005)
    b.collide((0, -0.02, 0), (W, 0.04, H))
    for z in (0.27, 0.0, -0.27):  # three long-gun cradles
        for x in (-0.3, 0.28):
            b.box((x, -0.044, z - 0.02), (0.07, 0.012, 0.11))
            b.solid((x, -0.1, z - 0.045), (0.035, 0.11, 0.016))
            b.box((x, -0.092, z - 0.033), (0.04, 0.085, 0.012), RUBBER)
            b.solid((x, -0.152, z - 0.018), (0.035, 0.014, 0.065))
            for dz in (0.015, -0.05):
                b.rod((x, -0.045, z + dz), (x, -0.056, z + dz), 0.009, seg=6)
    for sx in (-1, 1):
        for sz in (-1, 1):
            x, z = sx * (W / 2 - 0.025), sz * (H / 2 - 0.025)
            b.rod((x, -0.038, z), (x, -0.05, z), 0.012, seg=6)
    return b.build()


objs = [shelf(), locker(False), locker(True), workbench(), cart(), gunrack()]

# separate body and doors for the openable locker actor (export only, not rendered)
for part in ("Body", "DoorL", "DoorR"):
    bpy.data.objects.remove(locker(False, part))

# ---------------------------------------------------------------- previews
try:
    scene.render.engine = "BLENDER_EEVEE_NEXT"
except TypeError:
    scene.render.engine = "BLENDER_EEVEE"
scene.view_settings.view_transform = "AgX"
world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
bg = world.node_tree.nodes["Background"]
bg.inputs[0].default_value = (0.22, 0.23, 0.25, 1)
bg.inputs[1].default_value = 1.0


def plain(name, color, rough=0.85):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Roughness"].default_value = rough
    return m


def plane(size, loc, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_plane_add(size=size, location=loc, rotation=rot)
    o = bpy.context.object
    o.data.materials.append(plain("bg", (0.19, 0.18, 0.17)))
    return o


plane(40, (0, 0, -0.001))


def light(kind, energy, loc, size=1.0):
    ld = bpy.data.lights.new("l", kind)
    ld.energy = energy
    if kind == "AREA":
        ld.size = size
    o = bpy.data.objects.new("l", ld)
    scene.collection.objects.link(o)
    o.location = loc
    o.rotation_euler = (-Vector(loc) + Vector((0, 0, 0.9))).to_track_quat("-Z", "Y").to_euler()
    return o


light("AREA", 140, (-2.5, -3.0, 3.2), 2.0)
light("AREA", 60, (3.2, -2.0, 1.8), 1.5)
light("AREA", 90, (1.0, 1.5, 3.5), 1.0)

cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
scene.collection.objects.link(cam)
scene.camera = cam


def shoot(name, target, direction, dist, lens, w, h):
    t = Vector(target)
    cam.data.lens = lens
    cam.location = t + Vector(direction).normalized() * dist
    cam.rotation_euler = (t - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.resolution_x, scene.render.resolution_y = w, h
    scene.render.filepath = os.path.join(PRE, name + ".png")
    bpy.ops.render.render(write_still=True)


wall_z = 1.35
for o in objs:
    for other in objs:
        other.hide_render = other is not o
    rack = o.name.endswith("GunRack")
    o.location = (0, 0, wall_z if rack else 0)
    bpy.context.view_layer.update()
    dim = o.dimensions
    cz = wall_z if rack else dim.z / 2
    size = max(dim.x, dim.z)
    wall = plane(8, (0, 0.001, 4), (math.pi / 2, 0, 0)) if rack else None
    shoot(o.name, (0, 0, cz), (0.75, -1, 0.42), size * 2.3 + 0.6, 60, 900, 900)
    if wall:
        bpy.data.objects.remove(wall)

# lineup with a 180 cm figure for scale
xs = {"SteelShelf": -3.0, "Locker_Closed": -1.75, "Locker_Open": -0.55, "Workbench": 1.05,
      "Cart": 2.65, "GunRack": 4.25}
for o in objs:
    o.hide_render = False
    x = next(v for k, v in xs.items() if k in o.name)
    o.location = (x, 0, wall_z if "GunRack" in o.name else 0)
fig = plain("fig", (0.45, 0.22, 0.05))
bpy.ops.mesh.primitive_cylinder_add(radius=0.17, depth=1.52, location=(-4.1, 0, 0.76))
bpy.context.object.data.materials.append(fig)
bpy.ops.mesh.primitive_uv_sphere_add(radius=0.13, location=(-4.1, 0, 1.67))
bpy.context.object.data.materials.append(fig)
plane(12, (0, 0.45, 0), (math.pi / 2, 0, 0))
objs[-1].location.y = 0.449
for e, x in ((220, -3.0), (220, 3.0)):
    light("AREA", e, (x, -3.5, 3.0), 2.5)
shoot("Lineup", (0.45, 0, 0.95), (0.12, -1, 0.2), 13.6, 50, 1920, 680)
print("FURN done")
