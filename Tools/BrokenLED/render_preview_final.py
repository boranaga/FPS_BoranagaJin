# Final preview: soot comes from the mesh's vertex colour R (same mask Unreal will use).
# Blender: render intact (original textures) vs broken (dark/burnt look) side by side.
# blender -b --python render_preview.py -- <intact.fbx> <broken.fbx> <tex_dir> <out_prefix>
# Writes <out_prefix>_bottom.png (player view from the floor) and <out_prefix>_angle.png (grazing).
import bpy, sys, os, math
from mathutils import Vector, Euler
from mathutils.bvhtree import BVHTree

a = sys.argv[sys.argv.index("--") + 1:]
INTACT, BROKEN, TEX, OUT = a[0], a[1], a[2], a[3]

# material slot -> (diffuse texture, emissive texture, emissive strength)
TEXMAP = {
    "MI_Hall_Ceiling_Main_M": ("T_Hall_Ceiling_Main_Diff", "T_Hall_Ceiling_Main_EM", 3.5),
    "MI_Hall_Ceiling_Sec_B_M": ("T_Hall_Ceiling_Sec_B_Diff", "T_Hall_Ceiling_Sec_B_EM", 3.0),
    "MI_Trims_AB_M": ("T_Trims_A_Diff_B", None, 0),
    "MI_Trims_A_M": ("T_Trims_A_Diff", None, 0),
    "MI_Win_Ceiling_B": ("T_Win_Ceiling_B_Diff", None, 0),
    "MI_Trims_B": ("T_Trims_B_Diff", None, 0),
    "MI_Trims_B_2": ("T_Trims_B_Diff_B", None, 0),
}

bpy.ops.wm.read_factory_settings(use_empty=True)


def load(path):
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.fbx(filepath=path)
    o = [x for x in bpy.context.scene.objects if x not in before and x.type == 'MESH'][0]
    return o


def img(name):
    if not name:
        return None
    p = os.path.join(TEX, name + ".png")
    return bpy.data.images.load(p, check_existing=True) if os.path.exists(p) else None


def base_name(m):
    return m.name.split(".")[0]


def make_mat(src, broken):
    key = base_name(src)
    m = bpy.data.materials.new(("BRK_" if broken else "OK_") + key)
    m.use_nodes = True
    nt = m.node_tree; N = nt.nodes; Lk = nt.links
    N.clear()
    out = N.new("ShaderNodeOutputMaterial")
    bsdf = N.new("ShaderNodeBsdfPrincipled")
    Lk.new(bsdf.outputs[0], out.inputs[0])
    uv = N.new("ShaderNodeUVMap"); uv.uv_map = ""
    is_light = "Light" in key
    diff_name, em_name, em_str = TEXMAP.get(key, (None, None, 0))
    if is_light:
        if broken:
            # dead light: dark cracked plastic
            bsdf.inputs["Base Color"].default_value = (0.03, 0.035, 0.04, 1)
            bsdf.inputs["Roughness"].default_value = 0.35
            vor = N.new("ShaderNodeTexVoronoi"); vor.feature = 'DISTANCE_TO_EDGE'
            vor.inputs["Scale"].default_value = 6.0
            ramp = N.new("ShaderNodeValToRGB")
            ramp.color_ramp.elements[0].position = 0.0; ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1)
            ramp.color_ramp.elements[1].position = 0.04; ramp.color_ramp.elements[1].color = (0.05, 0.055, 0.06, 1)
            Lk.new(vor.outputs["Distance"], ramp.inputs[0]); Lk.new(ramp.outputs[0], bsdf.inputs["Base Color"])
        else:
            bsdf.inputs["Base Color"].default_value = (0.2, 0.5, 1.0, 1)
            bsdf.inputs["Emission Color"].default_value = (0.2, 0.5, 1.0, 1)
            bsdf.inputs["Emission Strength"].default_value = 4.0
        return m
    di = img(diff_name)
    col = None
    if di:
        t = N.new("ShaderNodeTexImage"); t.image = di
        Lk.new(uv.outputs[0], t.inputs[0]); col = t.outputs["Color"]
    if not broken:
        if col: Lk.new(col, bsdf.inputs["Base Color"])
        bsdf.inputs["Roughness"].default_value = 0.45
        bsdf.inputs["Metallic"].default_value = 0.4
        ei = img(em_name)
        if ei:
            e = N.new("ShaderNodeTexImage"); e.image = ei
            Lk.new(uv.outputs[0], e.inputs[0])
            Lk.new(e.outputs["Color"], bsdf.inputs["Emission Color"])
            bsdf.inputs["Emission Strength"].default_value = em_str
        return m
    # broken: darken ~0.4x, desaturate, soot grime around dents/cracks, no emission
    hsv = N.new("ShaderNodeHueSaturation")
    hsv.inputs["Saturation"].default_value = 0.35
    hsv.inputs["Value"].default_value = 0.33
    if col: Lk.new(col, hsv.inputs["Color"])
    else: hsv.inputs["Color"].default_value = (0.5, 0.5, 0.5, 1)
    attr = N.new("ShaderNodeAttribute"); attr.attribute_name = "Col"
    sep = N.new("ShaderNodeSeparateColor"); Lk.new(attr.outputs["Color"], sep.inputs[0])
    tc = N.new("ShaderNodeTexCoord")
    nz = N.new("ShaderNodeTexNoise"); nz.inputs["Scale"].default_value = 0.06; nz.inputs["Detail"].default_value = 8.0
    Lk.new(tc.outputs["Object"], nz.inputs["Vector"])
    # grime mask = dent * 1.6 + noise patches
    mul = N.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = 0.85
    Lk.new(sep.outputs[0], mul.inputs[0])
    nr = N.new("ShaderNodeMapRange"); nr.inputs["From Min"].default_value = 0.5; nr.inputs["From Max"].default_value = 0.75
    nr.inputs["To Max"].default_value = 0.55
    Lk.new(nz.outputs["Fac"], nr.inputs["Value"])
    add = N.new("ShaderNodeMath"); add.operation = 'ADD'; add.use_clamp = True
    Lk.new(mul.outputs[0], add.inputs[0]); Lk.new(nr.outputs[0], add.inputs[1])
    mix = N.new("ShaderNodeMix"); mix.data_type = 'RGBA'
    mix.inputs[7].default_value = (0.018, 0.014, 0.011, 1)  # soot
    Lk.new(add.outputs[0], mix.inputs["Factor"]); Lk.new(hsv.outputs[0], mix.inputs[6])
    Lk.new(mix.outputs[2], bsdf.inputs["Base Color"])
    rmix = N.new("ShaderNodeMapRange"); rmix.inputs["To Min"].default_value = 0.6; rmix.inputs["To Max"].default_value = 0.95
    Lk.new(add.outputs[0], rmix.inputs["Value"]); Lk.new(rmix.outputs[0], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.25
    return m


intact = load(INTACT)
broken = load(BROKEN)
for o in (intact, broken):
    for s in o.material_slots:
        if s.material:
            s.material = make_mat(s.material, o is broken)

# dent attribute: how far each broken vertex sits from the intact surface (0..1)
dg = bpy.context.evaluated_depsgraph_get()
bvh = BVHTree.FromObject(intact, dg)
bme = broken.data
dist = []
inv = intact.matrix_world.inverted()
for v in bme.vertices:
    wco = broken.matrix_world @ v.co
    hit = bvh.find_nearest(inv @ wco)
    dist.append(hit[3] if hit[0] is not None else 0.0)
mxd = max(max(dist), 1e-6)
at = bme.color_attributes.new("dent_dbg", 'FLOAT_COLOR', 'POINT')
for i, d in enumerate(dist):
    f = min(1.0, (d / mxd) ** 0.6)
    at.data[i].color = (f, f, f, 1)
print("BROKENLED preview max dent (local units)", round(mxd, 3))
for p in bme.polygons:
    p.use_smooth = True

bpy.context.view_layer.update()


def wb(o):
    cs = [o.matrix_world @ Vector(c) for c in o.bound_box]
    return Vector([min(c[k] for c in cs) for k in range(3)]), Vector([max(c[k] for c in cs) for k in range(3)])


mn, mx = wb(intact); sz = mx - mn
long_x = sz.x >= sz.y
gap = (sz.y if long_x else sz.x) * 1.15
broken.location += Vector((0, gap, 0)) if long_x else Vector((gap, 0, 0))
bpy.context.view_layer.update()
bmn, bmx = wb(broken)
amn = Vector([min(mn[k], bmn[k]) for k in range(3)]); amx = Vector([max(mx[k], bmx[k]) for k in range(3)])
cen = (amn + amx) / 2; ext = amx - amn

s = bpy.context.scene
try:
    s.render.engine = 'BLENDER_EEVEE_NEXT'
except TypeError:
    s.render.engine = 'BLENDER_EEVEE'
s.view_settings.view_transform = 'AgX'
w = bpy.data.worlds.new("w"); s.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.57, 0.6, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 0.9
# a key light from below (the floor side), like a flashlight/room light
ld = bpy.data.lights.new("key", 'SUN'); ld.energy = 2.5
lo = bpy.data.objects.new("key", ld); s.collection.objects.link(lo)
lo.rotation_euler = Euler((math.radians(160), math.radians(25), math.radians(30)))

cd = bpy.data.cameras.new("c"); c = bpy.data.objects.new("c", cd); s.collection.objects.link(c); s.camera = c
cd.clip_end = 100000
# view 1: from the floor straight up
cd.type = 'ORTHO'
big, small = max(ext.x, ext.y), min(ext.x, ext.y)
s.render.resolution_x = 1600
s.render.resolution_y = max(600, int(1600 * small / big * 1.1))
cd.ortho_scale = big * 1.06
c.location = cen - Vector((0, 0, big * 2))
c.rotation_euler = Euler((math.pi, 0, 0 if ext.x >= ext.y else math.pi / 2))
s.render.filepath = OUT + "_bottom.png"; bpy.ops.render.render(write_still=True)
# view 2: grazing angle from below
cd.type = 'PERSP'; cd.lens = 28
s.render.resolution_x, s.render.resolution_y = 1600, 900
side = Vector((0, -1, 0)) if long_x else Vector((-1, 0, 0))
along = Vector((1, 0, 0)) if long_x else Vector((0, 1, 0))
c.location = cen + side * big * 0.75 + along * big * 0.15 + Vector((0, 0, -big * 0.3))
c.rotation_euler = (cen - c.location).to_track_quat('-Z', 'Z').to_euler()
s.render.filepath = OUT + "_angle.png"; bpy.ops.render.render(write_still=True)
