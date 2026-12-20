# Blender script: industrial steel bed, same style as make_furniture.py.
# Usage: blender -b --factory-startup --python make_bed.py
# Writes out/SM_Furn_SteelBed.fbx, tex/*.png and preview/SteelBed*.png.
import os

_src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "make_furniture.py")
with open(_src, encoding="utf-8") as f:
    # reuse textures / materials / Builder only; stop before the furniture is built
    exec(compile(f.read().split("\ndef shelf():")[0], _src, "exec"))


def fabric(name, base, stain_at, stripes=False):
    big, fine = noise(1.8), noise(0.6)
    weave = noise(0.3)
    color = np.ones((N, N, 3)) * base
    color *= (0.8 + 0.35 * big + 0.1 * weave)[..., None]
    if stripes:  # ticking stripes, 8 per metre
        g = (np.arange(N) / N * 8) % 1
        line = ((g > 0.40) & (g < 0.47)) | ((g > 0.53) & (g < 0.60))
        color = mix(color, (0.09, 0.11, 0.15), np.tile(line * 0.75, (N, 1)))
    stain = step(noise(1.6) * 0.75 + fine * 0.25, stain_at, stain_at + 0.12)
    color = mix(color, (0.17, 0.12, 0.065), stain * 0.65)
    return texture_set(name, color, 0.85 + 0.1 * fine, np.zeros((N, N)), weave * 0.5 + big * 0.4, 1.0)


TICK = material("Mattress", fabric("Mattress", (0.46, 0.43, 0.35), 0.66, stripes=True))
PILLOW = material("Pillow", fabric("Pillow", (0.52, 0.50, 0.44), 0.70))
BLANKET = material("Blanket", fabric("Blanket", (0.13, 0.15, 0.09), 0.76))


def bed():
    """Long axis = X (head at -X), front long side = -Y, origin on the floor centre."""
    b = Builder("SM_Furn_SteelBed")
    L, W, DECK = 2.0, 0.9, 0.36
    px, py = L / 2 - 0.022, W / 2 - 0.022
    for sx, top in ((-1, 1.02), (1, 0.72)):  # headboard / footboard
        x = sx * px
        for sy in (-1, 1):
            b.rod((x, sy * py, 0), (x, sy * py, top), 0.022, PAINT)
            b.rod((x, sy * py, 0), (x, sy * py, 0.02), 0.03, RUBBER)
            b.rod((x, sy * py, top), (x, sy * py, top + 0.025), 0.026)
        for z in (top - 0.04, 0.50):
            b.rod((x, -py, z), (x, py, z), 0.018, PAINT)
        for i in range(1, 7):
            y = -py + i * 2 * py / 7
            b.rod((x, y, 0.50), (x, y, top - 0.04), 0.009)
        b.collide((x, 0, top / 2), (0.05, W, top))
    for sy in (-1, 1):  # side rails
        b.box((0, sy * py, DECK - 0.035), (L - 0.06, 0.035, 0.07), PAINT)
        for sx in (-1, 1):
            b.rod((sx * (px - 0.03), sy * (py - 0.015), DECK - 0.035),
                  (sx * (px - 0.03), sy * (py + 0.022), DECK - 0.035), 0.01, seg=6)
    for i in range(13):  # slats
        b.box((-0.9 + i * 0.15, 0, DECK - 0.012), (0.06, W - 0.06, 0.012), STEEL)
    b.box((-0.005, 0, DECK + 0.065), (L - 0.09, W - 0.05, 0.13), TICK, bevel=0.035)
    top = DECK + 0.13
    b.collide((0, 0, (DECK - 0.07 + top) / 2), (L - 0.06, W - 0.02, top - DECK + 0.07))
    b.box((-0.7, 0.01, top + 0.045), (0.36, 0.6, 0.095), PILLOW,
          rot=Matrix.Rotation(math.radians(4), 4, "Z"), bevel=0.028)
    # folded blanket near the foot
    b.box((0.62, 0, top + 0.022), (0.46, W - 0.02, 0.044), BLANKET, bevel=0.016)
    b.box((0.635, 0, top + 0.062), (0.41, W - 0.04, 0.038), BLANKET, bevel=0.014)
    return b.build()


obj = bed()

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


def plain(name, color):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Roughness"].default_value = 0.85
    return m


bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, -0.001))
bpy.context.object.data.materials.append(plain("bg", (0.19, 0.18, 0.17)))


def light(energy, loc, size):
    ld = bpy.data.lights.new("l", "AREA")
    ld.energy, ld.size = energy, size
    o = bpy.data.objects.new("l", ld)
    scene.collection.objects.link(o)
    o.location = loc
    o.rotation_euler = (-Vector(loc) + Vector((0, 0, 0.5))).to_track_quat("-Z", "Y").to_euler()


light(140, (-2.5, -3.0, 3.2), 2.0)
light(60, (3.2, -2.0, 1.8), 1.5)
light(90, (1.0, 1.5, 3.5), 1.0)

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


shoot("SteelBed", (0, 0, 0.42), (-0.7, -1, 0.65), 4.0, 60, 1200, 800)
# front view with a 180 cm figure for scale
fig = plain("fig", (0.45, 0.22, 0.05))
bpy.ops.mesh.primitive_cylinder_add(radius=0.17, depth=1.52, location=(-1.45, 0, 0.76))
bpy.context.object.data.materials.append(fig)
bpy.ops.mesh.primitive_uv_sphere_add(radius=0.13, location=(-1.45, 0, 1.67))
bpy.context.object.data.materials.append(fig)
shoot("SteelBed_Scale", (-0.25, 0, 0.85), (0.0, -1, 0.22), 5.0, 55, 1200, 800)
print("BED done")
