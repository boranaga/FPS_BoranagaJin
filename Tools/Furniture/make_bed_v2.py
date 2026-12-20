# Blender script: space-station sleep pod (bed v2), worn metal to match make_furniture.py.
# Usage: blender -b --factory-startup --python make_bed_v2.py
# Writes out/SM_Furn_SteelBed_v2.fbx, tex/*.png and preview/SteelBed_v2*.png.
import os

_src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "make_furniture.py")
with open(_src, encoding="utf-8") as f:
    # reuse textures / materials / Builder only; stop before the furniture is built
    exec(compile(f.read().split("\ndef shelf():")[0], _src, "exec"))


def flat(name, base, rough):
    fine, big = noise(0.6), noise(1.7)
    color = np.ones((N, N, 3)) * base * (0.85 + 0.25 * big)[..., None]
    return texture_set(name, color, rough + 0.1 * fine, np.zeros((N, N)), fine * 0.3, 1.0)


SHELL = material("PodShell", painted("PodShell", (0.52, 0.54, 0.55), 0.80, 0.83))
PAD = material("PodPad", flat("PodPad", (0.055, 0.075, 0.11), 0.8))
STRAP = material("PodStrap", flat("PodStrap", (0.55, 0.19, 0.025), 0.7))
GLOW = material("PodGlow", flat("PodGlow", (0.55, 0.85, 1.0), 0.4))
SCREEN = material("PodScreen", flat("PodScreen", (0.03, 0.45, 0.35), 0.2))
for m, strength in ((GLOW, 4.0), (SCREEN, 1.2)):  # preview only, set again in Unreal
    p = m.node_tree.nodes["Principled BSDF"]
    src = p.inputs["Base Color"].links[0].from_socket
    m.node_tree.links.new(src, p.inputs["Emission Color"])
    p.inputs["Emission Strength"].default_value = strength


def prism(b, pts, x0, x1, mat, bevel=0.008):
    """Extrude a (y, z) outline along X."""
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((x0, y, z)) for y, z in pts])
    ext = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=(x1 - x0, 0, 0),
                        verts=[v for v in ext["geom"] if isinstance(v, bmesh.types.BMVert)])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    b._finish(bm, mat, bevel)


def pod():
    """Wall side = +Y, open front = -Y, head at -X, origin on the floor centre."""
    b = Builder("SM_Furn_SteelBed_v2")
    L, D, H = 2.3, 1.0, 1.65
    T = 0.09  # end wall thickness
    hx, fy, by = L / 2, -D / 2, D / 2
    inner = L - 2 * T

    # end walls, chamfered on the front corners
    outline = [(fy + 0.14, 0), (by, 0), (by, H), (fy + 0.28, H), (fy, H - 0.3), (fy, 0.14)]
    for sx in (-1, 1):
        x0, x1 = sorted((sx * hx, sx * (hx - T)))
        prism(b, outline, x0, x1, SHELL, 0.016)
        b.collide((sx * (hx - T / 2), 0.02, H / 2), (T, D - 0.04, H))
        xo = sx * (hx + 0.006)
        b.box((xo, 0.06, 0.92), (0.014, 0.5, 0.9), PAINT)  # recessed side panel
        for k in range(5):
            b.box((xo + sx * 0.006, 0.06, 0.62 + k * 0.05), (0.008, 0.34, 0.016), RUBBER)

    # back wall, padded panels and seams
    b.solid((0, by - 0.025, H / 2), (inner, 0.05, H), SHELL)
    for i in range(3):
        b.box((-inner / 3 + i * inner / 3, by - 0.064, 0.9), (inner / 3 - 0.035, 0.03, 0.46), PAD,
              bevel=0.012)

    # canopy with light strip
    prism(b, [(fy + 0.28, H), (by, H), (by, H - 0.14), (fy + 0.36, H - 0.14), (fy + 0.24, H - 0.05)],
          -hx + T, hx - T, SHELL)
    b.collide((0, 0.1, H - 0.07), (inner, D - 0.24, 0.14))
    b.box((0, -0.02, H - 0.145), (inner - 0.3, 0.07, 0.014), GLOW)
    b.box((0, -0.02, H - 0.141), (inner - 0.26, 0.11, 0.012), PAINT)
    b.box((0, fy + 0.27, H - 0.012), (inner, 0.05, 0.045), PAINT)  # curtain rail

    # base: storage with two closed lockers and an open bay in the middle
    b.solid((0, 0.06, 0.04), (inner, D - 0.18, 0.08), PAINT)
    b.solid((0, 0.04, 0.095), (inner, D - 0.1, 0.03), SHELL)  # bay floor
    b.solid((0, by - 0.07, 0.27), (inner, 0.04, 0.32), PAINT)
    cw = 0.6
    for sx in (-1, 1):
        x = sx * (inner / 2 - cw / 2)
        b.solid((x, 0.0, 0.27), (cw, D - 0.1, 0.32), SHELL)
        b.box((x, fy + 0.042, 0.27), (cw - 0.07, 0.016, 0.25), PAINT, bevel=0.006)
        b.box((x, fy + 0.03, 0.34), (0.2, 0.016, 0.035), STEEL)
        for dx in (-1, 1):
            b.rod((x + dx * 0.23, fy + 0.04, 0.19), (x + dx * 0.23, fy + 0.024, 0.19), 0.012, seg=6)
    b.box((0, fy + 0.11, 0.425), (inner - 2 * cw, 0.02, 0.012), GLOW)

    # deck, lip and sleeping pad
    b.solid((0, 0.0, 0.46), (inner, D - 0.04, 0.06), SHELL, bevel=0.008)
    b.box((0, fy + 0.035, 0.515), (inner, 0.035, 0.07), PAINT, bevel=0.008)
    b.box((0, 0.015, 0.545), (inner - 0.04, D - 0.19, 0.11), PAD, bevel=0.04)
    b.collide((0, 0.0, 0.54), (inner, D - 0.06, 0.12))
    b.box((-inner / 2 + 0.24, 0.05, 0.63), (0.34, 0.56, 0.08), PAD, bevel=0.035)  # headrest
    for x in (-0.25, 0.3):  # restraint straps with buckles
        b.box((x, 0.015, 0.604), (0.07, D - 0.17, 0.012), STRAP)
        b.box((x, -0.08, 0.616), (0.095, 0.075, 0.022), STEEL, bevel=0.006)

    # head-side control panel
    x = -inner / 2 + 0.022
    b.box((x, 0.08, 1.04), (0.045, 0.34, 0.25), PAINT, bevel=0.01)
    b.box((x + 0.025, 0.05, 1.07), (0.008, 0.22, 0.13), SCREEN, bevel=0)
    for k in range(3):
        y = -0.02 + k * 0.07
        b.rod((x + 0.02, y, 0.955), (x + 0.038, y, 0.955), 0.014, STRAP if k == 0 else STEEL)
    # grab handles on the front edges
    for sx in (-1, 1):
        x = sx * (hx - T / 2)
        b.rod((x, fy - 0.045, 0.75), (x, fy - 0.045, 1.15), 0.016)
        for z in (0.77, 1.13):
            b.rod((x, fy + 0.01, z), (x, fy - 0.05, z), 0.012)
    return b.build()


obj = pod()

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
bg.inputs[0].default_value = (0.18, 0.19, 0.22, 1)


def plain(name, color):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Roughness"].default_value = 0.85
    return m


bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, -0.001))
bpy.context.object.data.materials.append(plain("bg", (0.13, 0.13, 0.14)))


def light(energy, loc, size):
    ld = bpy.data.lights.new("l", "AREA")
    ld.energy, ld.size = energy, size
    o = bpy.data.objects.new("l", ld)
    scene.collection.objects.link(o)
    o.location = loc
    o.rotation_euler = (-Vector(loc) + Vector((0, 0, 0.8))).to_track_quat("-Z", "Y").to_euler()


light(120, (-2.5, -3.0, 3.2), 2.0)
light(60, (3.2, -2.5, 1.5), 1.5)
light(60, (0.5, 0.5, 3.8), 1.0)
light(6, (0.0, -0.35, 1.35), 0.5)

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


shoot("SteelBed_v2", (0, 0, 0.8), (0.55, -1, 0.3), 5.0, 60, 1200, 850)
fig = plain("fig", (0.45, 0.22, 0.05))
bpy.ops.mesh.primitive_cylinder_add(radius=0.17, depth=1.52, location=(-1.6, 0, 0.76))
bpy.context.object.data.materials.append(fig)
bpy.ops.mesh.primitive_uv_sphere_add(radius=0.13, location=(-1.6, 0, 1.67))
bpy.context.object.data.materials.append(fig)
shoot("SteelBed_v2_Scale", (-0.2, 0, 0.9), (0.0, -1, 0.16), 5.4, 55, 1200, 850)
print("BED done")
