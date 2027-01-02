"""Meshes of the six crafting materials as FBX, with an inventory icon each. Uses the helpers and materials of Tools/SpaceProps.
blender -b --factory-startup -P make_material_meshes.py -- <output folder>"""
import math
import os
import sys
import bpy
import numpy as np
from mathutils import Vector

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[sys.argv.index("--") + 1]
sys.argv = sys.argv[:sys.argv.index("--")]
sys.path.insert(0, os.path.join(HERE, "..", "SpaceProps"))
from batch_common import lib


def finish(o, m, bevel, smooth=False):
    """As in the library, which needs a newer Blender than the installed 4.1 to smooth."""
    o.data.materials.clear()
    o.data.materials.append(lib["mat"](m))
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        mod = o.modifiers.new("bevel", "BEVEL")
        mod.width, mod.segments, mod.limit_method = bevel, 2, "ANGLE"
    if smooth:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(35))
    return o


lib["finish"] = finish
box, cyl, sph, ring, tube, hose = (lib[n] for n in ("box", "cyl", "sph", "ring", "tube", "hose"))
PI = math.pi
FRONT = (PI / 2, 0, 0)
SIDE = (0, PI / 2, 0)

# Not metal. The same values are in create_material_assets.py, which makes the Unreal materials.
PLASTIC = {"plasticwhite": ((0.62, 0.63, 0.62), 0.45), "plasticblue": ((0.03, 0.16, 0.42), 0.4), "plasticyellow": ((0.75, 0.38, 0.02), 0.42),
           "plasticblack": ((0.02, 0.021, 0.024), 0.45), "plasticred": ((0.5, 0.03, 0.02), 0.42), "paper": ((0.72, 0.70, 0.64), 0.75), "board": ((0.01, 0.13, 0.05), 0.45)}


def add_materials():
    for name, (color, rough) in PLASTIC.items():
        m = bpy.data.materials.new("M_SP_" + name)
        m.use_nodes = True
        shader = m.node_tree.nodes["Principled BSDF"]
        shader.inputs["Base Color"].default_value = (*color, 1)
        shader.inputs["Roughness"].default_value = rough
        lib["MATS"][name] = m


def prop(build):
    """The library empties the scene and its materials before each prop."""
    def run():
        add_materials()
        build()
    run.__name__ = build.__name__
    return run


def loft(rings, m, caps=True):
    """Skin over rings of equally many points, listed from bottom to top and counterclockwise seen from above."""
    n = len(rings[0])
    faces = [(r * n + i, r * n + (i + 1) % n, (r + 1) * n + (i + 1) % n, (r + 1) * n + i) for r in range(len(rings) - 1) for i in range(n)]
    if caps:
        faces += [tuple(reversed(range(n))), tuple((len(rings) - 1) * n + i for i in range(n))]
    mesh = bpy.data.meshes.new("loft")
    mesh.from_pydata([p for r in rings for p in r], [], faces)
    o = bpy.data.objects.new("loft", mesh)
    bpy.context.collection.objects.link(o)
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    return finish(o, m, 0, True)


def rounded(w, d, z, corner, x=0.0, y=0.0, steps=7):
    """Ring of a rounded rectangle at height z."""
    corner = min(corner, w / 2 - 1e-4, d / 2 - 1e-4)
    return [(x + sx * (w / 2 - corner) + corner * math.cos(start + k * PI / 2 / steps), y + sy * (d / 2 - corner) + corner * math.sin(start + k * PI / 2 / steps), z)
            for sx, sy, start in ((1, 1, 0), (-1, 1, PI / 2), (-1, -1, PI), (1, -1, 1.5 * PI)) for k in range(steps + 1)]


def text(words, x, y, z, size, m, rot=FRONT):
    bpy.ops.object.text_add(location=(x, y, z), rotation=rot)
    o = bpy.context.object
    o.data.body, o.data.size, o.data.extrude, o.data.resolution_u = words, size, 0.0006, 3
    o.data.align_x = o.data.align_y = "CENTER"
    bpy.ops.object.convert(target="MESH")
    return finish(bpy.context.object, m, 0)


def Sensor():
    box(0, 0, 0.004, 0.105, 0.072, 0.008, "board", 0.0015)
    for x in (-0.045, 0.045):
        for y in (-0.029, 0.029):
            cyl(x, y, 0.009, 0.0045, 0.004, "chrome", 0.0008, v=6)
    cyl(-0.012, 0, 0.016, 0.027, 0.018, "dark", 0.003)
    ring(-0.012, 0, 0.026, 0.0225, 0.0035, "steel")
    sph(-0.012, 0, 0.023, 0.0215, "glass", (1, 1, 0.85))
    for y in (-0.017, 0.0, 0.017):
        box(0.03, y, 0.0105, 0.016, 0.011, 0.006, "plasticblack", 0.001)
        for s in (-1, 1):
            for k in range(3):
                box(0.03 + (k - 1) * 0.0045, y + s * 0.0068, 0.009, 0.0018, 0.004, 0.0015, "chrome", 0)
    sph(0.046, 0.012, 0.0095, 0.003, "amber")
    # Plug and cut cable
    box(0.055, -0.006, 0.0125, 0.014, 0.026, 0.011, "plasticwhite", 0.002)
    for i, m in enumerate(("plasticred", "plasticblack", "plasticyellow")):
        y = -0.014 + i * 0.008
        hose([(0.06, y, 0.0125), (0.074, y * 1.2, 0.012), (0.086, y * 1.7, 0.006), (0.1, y * 2.0 + 0.002, 0.0035)], 0.0024, m)
        tube((0.1, y * 2.0 + 0.002, 0.0035), (0.107, y * 2.1 + 0.002, 0.0035), 0.0012, "copper")


def Adhesive():
    # Squeeze tube lying on its side: round at the nozzle, flat at the crimped end.
    def section(x, w, h):
        return [(x, w * math.cos(a), 0.021 + h * math.sin(a)) for a in (2 * PI * k / 40 for k in range(40))]
    body = [section(-0.085, 0.0275, 0.0015), section(-0.07, 0.0275, 0.003), section(-0.04, 0.0262, 0.0105), section(-0.005, 0.024, 0.0165),
            section(0.03, 0.0215, 0.0195), section(0.05, 0.0208, 0.0205), section(0.056, 0.018, 0.018), section(0.06, 0.010, 0.010)]
    loft(body, "plasticyellow")
    box(-0.092, 0, 0.021, 0.016, 0.057, 0.0045, "steel", 0.0012)
    for k in range(3):
        box(-0.096 + k * 0.004, 0, 0.0236, 0.0012, 0.054, 0.001, "chrome", 0)
    loft([section(0.0, 0.02395, 0.01725), section(0.02, 0.0226, 0.0191), section(0.034, 0.0217, 0.01995)], "plasticblack")
    cyl(0.0645, 0, 0.021, 0.0085, 0.012, "plasticwhite", 0.001, rot=SIDE)
    cyl(0.088, 0, 0.021, 0.0105, 0.038, "plasticred", 0.0015, rot=SIDE, r2=0.0045)
    for k in range(12):
        a = 2 * PI * k / 12
        box(0.0745, 0.0098 * math.cos(a), 0.021 + 0.0098 * math.sin(a), 0.012, 0.0018, 0.0018, "plasticred", 0, (a, 0, 0))
    words = text("GLUE", -0.033, 0, 0, 0.019, "plasticblack", (0, 0, 0))
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    shape = [(-0.07, 0.0275, 0.003), (-0.04, 0.0262, 0.0105), (-0.005, 0.024, 0.0165), (0.03, 0.0215, 0.0195)]
    for v in words.data.vertices:  # Onto the tube
        (x0, w0, h0), (x1, w1, h1) = next(pair for pair in zip(shape, shape[1:]) if v.co.x <= pair[1][0])
        t = (v.co.x - x0) / (x1 - x0)
        v.co.z += 0.0212 + (h0 + t * (h1 - h0)) * math.sqrt(1 - (v.co.y / (w0 + t * (w1 - w0))) ** 2)


def Ethanol():
    cyl(0, 0, 0.0625, 0.036, 0.125, "plasticwhite", 0.005, v=56)
    cyl(0, 0, 0.1365, 0.0345, 0.025, "plasticwhite", 0, r2=0.0155, v=56)
    cyl(0, 0, 0.152, 0.0145, 0.012, "plasticwhite", 0.001)
    cyl(0, 0, 0.1665, 0.0195, 0.025, "plasticblue", 0.002)
    for k in range(24):
        a = 2 * PI * k / 24
        box(0.0195 * math.cos(a), 0.0195 * math.sin(a), 0.1655, 0.002, 0.002, 0.019, "plasticblue", 0, (0, 0, a))
    cyl(0, 0, 0.066, 0.0366, 0.072, "paper", 0, v=56)
    cyl(0, 0, 0.096, 0.0369, 0.012, "plasticblue", 0, v=56)

    def wrap(o, radius):
        """Bends a flat front (facing -Y) around the bottle."""
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        for v in o.data.vertices:
            a, r = v.co.x / radius, radius - v.co.y
            v.co.x, v.co.y = r * math.sin(a), -r * math.cos(a)
    wrap(text("ETHANOL", 0, 0, 0.082, 0.0135, "plasticblack"), 0.0366)
    wrap(text("99.5%", 0, 0, 0.041, 0.0125, "plasticblack"), 0.0366)
    diamond = box(0, 0, 0.061, 0.017, 0.0012, 0.017, "plasticred", 0, (0, PI / 4, 0))
    wrap(diamond, 0.0366)
    wrap(box(0, -0.0008, 0.061, 0.012, 0.0008, 0.012, "paper", 0, (0, PI / 4, 0)), 0.0366)
    wrap(box(0, -0.0014, 0.0605, 0.0032, 0.0006, 0.008, "plasticred", 0), 0.0366)


def Metal():
    # Two plates, an angle profile and a cut pipe
    for z, turn, size, m in ((0.005, 0.0, (0.17, 0.11), "steel"), (0.0135, 0.16, (0.155, 0.1), "dark")):
        box(0, 0, z, *size, 0.008, m, 0.0015, (0, 0, turn))
        for sx in (-1, 1):
            for sy in (-1, 1):
                x, y = sx * (size[0] / 2 - 0.014), sy * (size[1] / 2 - 0.014)
                cyl(x * math.cos(turn) - y * math.sin(turn), x * math.sin(turn) + y * math.cos(turn), z + 0.0043, 0.0052, 0.0012, "plasticblack", 0, v=20)
    turn = -0.35
    box(-0.005, 0.02, 0.0205, 0.15, 0.03, 0.005, "steel", 0.001, (0, 0, turn))
    box(-0.005 - 0.0125 * math.sin(turn), 0.02 + 0.0125 * math.cos(turn), 0.0335, 0.15, 0.005, 0.031, "steel", 0.001, (0, 0, turn))
    c, s = math.cos(0.3), math.sin(0.3)
    cyl(0.01, -0.03, 0.0315, 0.014, 0.12, "chrome", 0.0015, rot=(0, PI / 2, 0.3))
    for side in (-1, 1):
        cyl(0.01 + side * c * 0.0598, -0.03 + side * s * 0.0598, 0.0315, 0.0105, 0.0012, "plasticblack", 0, rot=(0, PI / 2, 0.3))
    for x, y in ((-0.055, -0.03), (-0.045, -0.012)):
        cyl(x, y, 0.0205, 0.008, 0.006, "chrome", 0.0008, v=6)
        cyl(x, y, 0.0243, 0.0045, 0.0018, "copper", 0.0004)


def Plastic():
    # Strapped pack of sheets with round corners
    z = 0.0
    for i, (m, dx, dy) in enumerate((("plasticblue", 0, 0), ("plasticwhite", 0.003, -0.002), ("plasticblue", -0.002, 0.002), ("plasticwhite", 0.002, 0.001), ("plasticblue", 0, -0.001))):
        loft([rounded(0.17, 0.115, z, 0.014, dx, dy), rounded(0.172, 0.117, z + 0.0015, 0.015, dx, dy), rounded(0.172, 0.117, z + 0.0055, 0.015, dx, dy),
              rounded(0.17, 0.115, z + 0.007, 0.014, dx, dy)], m)
        z += 0.0076
    for k in range(7):
        box(-0.063 + k * 0.021, 0, z + 0.0008, 0.008, 0.09, 0.003, "plasticblue", 0.0012)
    for x in (-0.042, 0.042):
        box(x, 0, z + 0.0029, 0.011, 0.122, 0.0014, "plasticblack", 0)
        for side in (-1, 1):
            box(x, side * 0.0605, z / 2 + 0.0015, 0.011, 0.0014, z + 0.003, "plasticblack", 0)
    box(0, 0, z + 0.003, 0.05, 0.05, 0.0016, "paper", 0.0004)
    text("PVC", 0, 0, z + 0.0042, 0.02, "plasticblack", (0, 0, 0))


def Oil():
    w, d = 0.105, 0.056
    loft([rounded(w - 0.008, d - 0.008, 0, 0.012), rounded(w, d, 0.004, 0.015), rounded(w, d, 0.13, 0.015), rounded(w - 0.004, d - 0.003, 0.142, 0.015),
          rounded(0.07, 0.046, 0.163, 0.014, -0.016), rounded(0.038, 0.036, 0.176, 0.0179, -0.03), rounded(0.032, 0.032, 0.182, 0.0159, -0.03)], "plasticblack")
    cyl(-0.03, 0, 0.196, 0.019, 0.026, "plasticred", 0.002)
    for k in range(22):
        a = 2 * PI * k / 22
        box(-0.03 + 0.019 * math.cos(a), 0.019 * math.sin(a), 0.195, 0.002, 0.002, 0.02, "plasticred", 0, (0, 0, a))
    hose([(-0.014, 0, 0.17), (0.012, 0, 0.182), (0.038, 0, 0.172), (0.0445, 0, 0.145), (0.043, 0, 0.13)], 0.0075, "plasticblack")
    for side in (-1, 1):
        box(0, side * (d / 2 + 0.0002), 0.068, 0.078, 0.0014, 0.096, "plasticyellow", 0.0004)
        box(0, side * (d / 2 + 0.0006), 0.034, 0.078, 0.0014, 0.012, "plasticred", 0.0002)
        turn = (PI / 2, 0, 0) if side < 0 else (PI / 2, 0, PI)
        text("OIL", 0, side * (d / 2 + 0.0012), 0.058, 0.032, "plasticblack", turn)
        # Drop
        y = side * (d / 2 + 0.001)
        points = [(0, 0.107)] + [(0.0105 * math.cos(a), 0.0875 + 0.0105 * math.sin(a)) for a in (PI - 0.5 + k * (PI + 1.0) / 20 for k in range(21))]
        front = [(x, y - 0.0005, h) for x, h in points]
        loft([[(x, y + 0.0007, h) for x, h in points], front], "plasticblack")


VIEWS = {"Sensor": (0.45, -1, 0.75), "Adhesive": (0.25, -1, 1.1), "Ethanol": (0.25, -1, 0.3), "Metal": (0.45, -1, 0.75), "Plastic": (0.45, -1, 0.8), "Oil": (0.35, -1, 0.25)}
SIDE_PIXELS, MARGIN = 256, 0.03


def render_icon(o, path):
    """Inventory icon: the mesh alone on a transparent background, cut to its outline."""
    scene, corners = bpy.context.scene, [Vector(c) for c in o.bound_box]
    low, high = (Vector([f(p[i] for p in corners) for i in range(3)]) for f in (min, max))
    center, size = (low + high) / 2, (high - low).length
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    camera.data.lens = 85
    camera.data.clip_start = 0.01
    camera.location = center + Vector(VIEWS[os.path.splitext(os.path.basename(path))[0]]).normalized() * size * 2.7
    lib["look_at"](camera, center)
    scene.camera = camera
    for place, energy in (((-2, -2.5, 2.5), 75), ((2.5, 1.5, 2), 80), ((2.5, -1.5, 0.5), 35)):
        light = bpy.data.objects.new("light", bpy.data.lights.new("light", "AREA"))
        light.data.energy, light.data.size = energy * size * size / 4, size
        light.location = center + Vector(place).normalized() * size * 1.6
        lib["look_at"](light, center)
        scene.collection.objects.link(light)
    world = scene.world = bpy.data.worlds.new("world")
    world.use_nodes = True
    sky = world.node_tree.nodes.new("ShaderNodeTexEnvironment")
    sky.image = bpy.data.images.load(os.path.join(bpy.utils.resource_path("LOCAL"), "datafiles", "studiolights", "world", "interior.exr"))
    world.node_tree.links.new(sky.outputs["Color"], world.node_tree.nodes["Background"].inputs["Color"])
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.9
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.render.film_transparent = True
    scene.render.image_settings.color_mode = "RGBA"
    scene.view_settings.view_transform = "Standard"
    scene.render.resolution_x = scene.render.resolution_y = 768
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)

    image = bpy.data.images.load(path)
    pixels = np.array(image.pixels[:]).reshape(768, 768, 4)
    rows, columns = (np.flatnonzero(pixels[..., 3].max(axis=a) > 0.02) for a in (1, 0))
    cut = pixels[rows[0]:rows[-1] + 1, columns[0]:columns[-1] + 1]
    side = int(max(cut.shape[:2]) * (1 + 2 * MARGIN))
    square = np.zeros((side, side, 4))
    y, x = (side - cut.shape[0]) // 2, (side - cut.shape[1]) // 2
    square[y:y + cut.shape[0], x:x + cut.shape[1]] = cut
    icon = bpy.data.images.new("icon", side, side, alpha=True)
    icon.pixels = square.ravel()
    icon.scale(SIDE_PIXELS, SIDE_PIXELS)
    icon.filepath_raw, icon.file_format = path, "PNG"
    icon.save()


lib["render"] = render_icon
lib["PROPS"] = [prop(build) for build in (Sensor, Adhesive, Ethanol, Metal, Plastic, Oil)]
lib["FBX"], lib["PREVIEW"] = os.path.join(OUT, "fbx"), os.path.join(OUT, "icons")
lib["main"]()
