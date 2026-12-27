# Blender preview and walkability check of station_v2.py.
# blender -b --factory-startup -P preview_v2.py -- <views...>
import bpy, sys, os, glob, math, collections, json
from mathutils import Vector, Matrix, Euler
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import station_v2 as L

ROOT = "C:/Users/MS/Downloads/SciFi_Extracted/Quaternius/Modular SciFi MegaKit[Standard]/glTF"
SPFBX = os.path.join(HERE, "..", "SpaceProps", "fbx")
OUT = os.path.join(HERE, "preview", "v2")
os.makedirs(OUT, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
gltf = {os.path.basename(p)[:-5]: p for p in glob.glob(glob.escape(ROOT) + "/*/*.gltf")}
own = {os.path.basename(p)[6:-4]: p for p in glob.glob(glob.escape(SPFBX) + "/**/SM_SP_*.fbx", recursive=True)}
missing = sorted({m for _, m, *_ in L.items if (m[3:] not in own if m.startswith("SP:") else m not in gltf)})
assert not missing, "unknown meshes: %s" % missing
library = {}


def meshes_of(name):
    if name not in library:
        before = set(bpy.data.objects)
        if name.startswith("SP:"):
            bpy.ops.import_scene.fbx(filepath=own[name[3:]])
        else:
            bpy.ops.import_scene.gltf(filepath=gltf[name])
        new = [o for o in bpy.data.objects if o not in before]
        bpy.context.view_layer.update()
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
        o["folder"], o["mesh"] = folder, name
        objs.append(o)
bpy.context.view_layer.update()

# ---------------------------------------------------------------- can a player get everywhere?
verts, faces = [], []
for o in objs:
    if "Floor" in o["folder"] or "Ceiling" in o["folder"] or o["mesh"] == "SP:BioGrowth":
        continue
    base, mw = len(verts), o.matrix_world
    verts += [mw @ v.co for v in o.data.vertices]
    faces += [[base + i for i in p.vertices] for p in o.data.polygons]
tree = BVHTree.FromPolygons(verts, faces)
STEP, RADIUS = 0.25, 0.40
free = {}


def is_free(i, j):
    if (i, j) not in free:
        x, y = i * STEP, j * STEP
        cell = (math.floor(x / L.CELL + 0.5), math.floor(y / L.CELL + 0.5))
        free[(i, j)] = cell in L.cells and all(
            tree.find_nearest(Vector((x, y, z)), RADIUS)[0] is None for z in (0.55, 1.1, 1.6))
    return free[(i, j)]


start = (0, 0)
while not is_free(*start):
    start = (start[0] + 1, start[1])
seen, todo = {start}, [start]
while todo:
    i, j = todo.pop()
    for n in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
        if n not in seen and is_free(*n):
            seen.add(n)
            todo.append(n)
reached = {(math.floor(i * STEP / L.CELL + 0.5), math.floor(j * STEP / L.CELL + 0.5)) for i, j in seen}
cut = sorted((c[0], -c[1]) for c in L.cells if c not in reached)
print("V2 walk reached=%d/%d unreachable=%s" % (len(reached), len(L.cells), cut))
print("V2 report", L.report())

# ---------------------------------------------------------------- pictures
for img in bpy.data.images:
    f = os.path.join(os.path.dirname(ROOT), "Textures", os.path.basename(img.filepath or img.name))
    if img.source == "FILE" and os.path.exists(f):
        img.filepath = f
        img.reload()
for m in bpy.data.materials:
    if m.name.startswith("M_Glass"):
        m.node_tree.nodes.get("Principled BSDF").inputs["Alpha"].default_value = 0.18
        m.surface_render_method = "BLENDED"
for _, x, y, z, color, power, radius in L.lights:
    d = bpy.data.lights.new("p", "POINT")
    d.color, d.energy, d.use_custom_distance, d.cutoff_distance = color, 220 * power, True, radius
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


def c(col, row, z=1.7, dx=0.0, dy=0.0):
    return Vector((col * L.CELL + dx, -row * L.CELL + dy, z))


VIEWS = {
    "reactor": (c(9, 14, 2.3, -1.0, -0.8), c(12, 13, 2.2)),
    "corridor": (c(6, 27, 1.7, -1.5), c(12, 27, 1.4)),
    "hydro": (c(0, 17, 2.8, -0.8, 0.8), c(4, 20, 0.8)),
    "medbay": (c(11, 3, 2.4, -0.8, -0.8), c(12, 0, 1.0)),
    "lab": (c(8, 8, 2.3, 0.9, -0.9), c(6, 6, 1.2)),
}
inside = lambda p: (math.floor(p.x / L.CELL + 0.5), math.floor(p.y / L.CELL + 0.5)) in L.cells
assert all(inside(p) for p, _ in VIEWS.values()), {k: inside(p) for k, (p, _) in VIEWS.items()}
for view in sys.argv[sys.argv.index("--") + 1:]:
    if view == "top":
        # flat shading for the plan: it has to read, not look pretty
        scene.render.engine = "BLENDER_WORKBENCH"
        sh = scene.display.shading
        sh.light, sh.color_type, sh.show_cavity = "STUDIO", "OBJECT", True
        tint = {"corridor": (0.34, 0.36, 0.4), "arrival": (0.3, 0.55, 0.9), "medbay": (0.55, 0.85, 0.8),
                "lab": (0.35, 0.75, 0.4), "storage": (0.85, 0.6, 0.25), "quarters": (0.75, 0.55, 0.45),
                "reactor": (0.25, 0.6, 0.95), "hydroponics": (0.55, 0.8, 0.3), "security": (0.55, 0.5, 0.85),
                "generator": (0.9, 0.45, 0.2), "exit": (0.3, 0.9, 0.55)}
        for o in objs:
            region = o["folder"].split("/")[0]
            o.color = (*tint.get(region, (0.7, 0.7, 0.72)), 1)
            if "Props" in o["folder"] or "Hiding" in o["folder"]:
                o.color = (0.95, 0.95, 0.92, 1)
            if o["mesh"] == "SP:DebrisBarricade":
                o.color = (0.95, 0.2, 0.15, 1)
            if o["mesh"] == "SP:BioGrowth":
                o.color = (0.95, 0.15, 0.55, 1)
            o.hide_render = "Ceiling" in o["folder"] or "Lights" in o["folder"] or o["mesh"] == "SP:AlarmLamp"
        cam.type, cam.sensor_fit, cam.ortho_scale = "ORTHO", "VERTICAL", 119
        cam_o.location, cam_o.rotation_euler = (38, -56, 80), (0, 0, 0)
        cam.clip_start, cam.clip_end = 80 - 2.4, 90
        scene.render.resolution_x, scene.render.resolution_y = 1400, 1900
    else:
        scene.render.engine = "BLENDER_EEVEE"
        for o in objs:
            o.hide_render = False
        cam.type, cam.lens, cam.sensor_fit = "PERSP", 17, "AUTO"
        cam.clip_start, cam.clip_end = 0.05, 300
        pos, target = VIEWS[view]
        cam_o.location = pos
        cam_o.rotation_euler = (target - pos).to_track_quat("-Z", "Y").to_euler()
        scene.render.resolution_x, scene.render.resolution_y = 1280, 720
    for m in bpy.data.materials:
        if not m.name.startswith(("M_Glass", "M_Decal", "MI_Decal")):
            m.use_backface_culling = True
    scene.render.filepath = os.path.join(OUT, view + ".png")
    bpy.ops.render.render(write_still=True)
print("V2 done items=%d lights=%d" % (len(L.items), len(L.lights)))
