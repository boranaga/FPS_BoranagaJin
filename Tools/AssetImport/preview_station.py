# Blender preview of station_layout.py, using the pack's glTF files.
# blender -b --factory-startup -P preview_station.py -- <views...>
import bpy, sys, os, glob, math, json
from mathutils import Vector, Matrix, Euler

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import station_layout as L

ROOT = "C:/Users/MS/Downloads/SciFi_Extracted/Quaternius/Modular SciFi MegaKit[Standard]/glTF"
OUT = os.path.join(HERE, "preview")
os.makedirs(OUT, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
paths = {os.path.basename(p)[:-5]: p for p in glob.glob(glob.escape(ROOT) + "/*/*.gltf")}
missing = sorted({m for _, m, *_ in L.items if m not in paths})
assert not missing, "unknown meshes: %s" % missing

library = {}


def meshes_of(name):
    if name not in library:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=paths[name])
        new = [o for o in bpy.data.objects if o not in before]
        library[name] = [(o.data, o.matrix_world.copy()) for o in new
                         if o.type == "MESH" and not o.data.name.startswith("Icosphere")]
        for o in new:
            bpy.data.objects.remove(o)
    return library[name]


objs = []
for folder, name, x, y, z, yaw, roll, scale in L.items:
    for data, base in meshes_of(name):
        o = bpy.data.objects.new(name, data)
        scene.collection.objects.link(o)
        o.matrix_world = Matrix.LocRotScale((x, y, z), Euler((math.radians(roll), 0, math.radians(yaw))),
                                            (scale,) * 3) @ base
        o["folder"] = folder
        objs.append(o)

# the glTF files point at textures that sit in a sibling folder
for img in bpy.data.images:
    f = os.path.join(os.path.dirname(ROOT), "Textures", os.path.basename(img.filepath or img.name))
    if img.source == "FILE" and os.path.exists(f):
        img.filepath = f
        img.reload()

for m in bpy.data.materials:  # show the windows as glass, like the Unreal material
    if m.name.startswith("M_Glass"):
        b = m.node_tree.nodes.get("Principled BSDF")
        b.inputs["Alpha"].default_value = 0.18
        m.surface_render_method = "BLENDED"

# Unreal culls back faces on the opaque materials, so the preview does too
for m in bpy.data.materials:
    if not m.name.startswith(("M_Glass", "M_Decal", "MI_Decal")):
        m.use_backface_culling = True

# world bounds of every item, to check the Unreal placement against
bpy.context.view_layer.update()
bounds = []
it = iter(objs)
for folder, name, *_ in L.items:
    pts = []
    for _data, _base in meshes_of(name):
        o = next(it)
        pts += [o.matrix_world @ v.co for v in o.data.vertices]
    bounds.append([[min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]])
json.dump(bounds, open(os.path.join(OUT, "bounds.json"), "w"))

for _, x, y, z, color, power, radius in L.lights:
    d = bpy.data.lights.new("p", "POINT")
    d.color = color
    d.energy = 220 * power
    d.use_custom_distance = True
    d.cutoff_distance = radius
    o = bpy.data.objects.new("p", d)
    o.location = (x, y, z)
    scene.collection.objects.link(o)

world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.055, 0.07, 1)

cam = bpy.data.cameras.new("cam")
cam_o = bpy.data.objects.new("cam", cam)
scene.collection.objects.link(cam_o)
scene.camera = cam_o
scene.render.engine = "BLENDER_EEVEE"
scene.render.resolution_x, scene.render.resolution_y = 1280, 720

# name: (camera, target) in metres
VIEWS = {
    "top": None,
    "hall": ((0.0, 6.6, 1.7), (0.0, 20.0, 1.6)),
    "hub": ((-4.5, 19.0, 2.2), (6.0, 27.0, 1.2)),
    "storage": ((-14.5, 24.0, 2.2), (-24.0, 25.0, 1.0)),
    "lab": ((19.0, 22.0, 2.2), (27.0, 28.0, 1.2)),
    "control": ((0.0, 39.0, 2.0), (2.0, 49.0, 1.4)),
    "airlock": ((4.8, 5.0, 2.2), (-1.0, -1.0, 1.0)),
}
for view in sys.argv[sys.argv.index("--") + 1:]:
    top = view == "top"
    for o in objs:
        o.hide_render = top and ("Ceiling" in o["folder"] or "/Lights" in o["folder"])
    if top:
        cam.type, cam.ortho_scale = "ORTHO", 64
        cam_o.location, cam_o.rotation_euler = (2, 23, 60), (0, 0, 0)
        scene.render.resolution_x, scene.render.resolution_y = 1280, 1280
        sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        sun.data.energy = 2.5
        sun.rotation_euler = (math.radians(30), math.radians(20), 0)
        scene.collection.objects.link(sun)
    else:
        sun = None
        cam.type, cam.lens = "PERSP", 18
        pos, target = map(Vector, VIEWS[view])
        cam_o.location = pos
        cam_o.rotation_euler = (target - pos).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y = 1280, 720
    scene.render.filepath = os.path.join(OUT, view + ".png")
    bpy.ops.render.render(write_still=True)
    if sun:
        bpy.data.objects.remove(sun)
print("PREVIEW done items=%d lights=%d" % (len(L.items), len(L.lights)))
