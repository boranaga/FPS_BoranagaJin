# Blender script: build metal space-station props, export FBX and render previews.
# Usage: blender -b --factory-startup -P make_props.py -- [name ...]
import bpy, bmesh, math, os, sys, glob, random
from mathutils import Vector

ROOT = os.path.dirname(os.path.abspath(__file__))
FBX = os.path.join(ROOT, "fbx")
PREVIEW = os.path.join(ROOT, "preview")
PI = math.pi
MATS = {}


def mat(name):
    if name in MATS:
        return MATS[name]
    # base color, metallic, roughness, emission strength
    table = {
        "steel": ((0.36, 0.38, 0.40), 1.0, 0.36, 0),
        "dark": ((0.07, 0.078, 0.09), 1.0, 0.42, 0),
        "chrome": ((0.62, 0.64, 0.66), 1.0, 0.16, 0),
        "copper": ((0.55, 0.23, 0.10), 1.0, 0.30, 0),
        "white": ((0.55, 0.57, 0.58), 0.7, 0.38, 0),
        "yellow": ((0.75, 0.42, 0.02), 0.6, 0.42, 0),
        "red": ((0.40, 0.025, 0.02), 0.7, 0.38, 0),
        "rubber": ((0.012, 0.012, 0.013), 0.0, 0.7, 0),
        "soil": ((0.035, 0.02, 0.01), 0.0, 0.95, 0),
        "leaf": ((0.04, 0.22, 0.03), 0.0, 0.6, 0),
        "glass": ((0.015, 0.07, 0.10), 0.9, 0.08, 0),
        "cyan": ((0.02, 0.65, 0.90), 0.0, 0.4, 4.0),
        "amber": ((1.0, 0.33, 0.02), 0.0, 0.4, 3.5),
        "green": ((0.05, 0.9, 0.2), 0.0, 0.4, 3.0),
    }
    color, metal, rough, emit = table[name]
    m = bpy.data.materials.new("M_SP_" + name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if emit:
        b.inputs["Emission Color"].default_value = (*color, 1)
        b.inputs["Emission Strength"].default_value = emit
    elif metal > 0.5:
        coord = nt.nodes.new("ShaderNodeTexCoord")
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 7
        noise.inputs["Detail"].default_value = 9
        nt.links.new(coord.outputs["Object"], noise.inputs["Vector"])
        rng = nt.nodes.new("ShaderNodeMapRange")
        rng.inputs["From Min"].default_value = 0.3
        rng.inputs["From Max"].default_value = 0.7
        rng.inputs["To Min"].default_value = rough * 0.7
        rng.inputs["To Max"].default_value = min(rough * 1.55, 1)
        nt.links.new(noise.outputs["Fac"], rng.inputs["Value"])
        nt.links.new(rng.outputs["Result"], b.inputs["Roughness"])
        bump = nt.nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = 0.12
        bump.inputs["Distance"].default_value = 0.01
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], b.inputs["Normal"])
    MATS[name] = m
    return m


def finish(o, m, bevel, smooth=False):
    o.data.materials.clear()
    o.data.materials.append(mat(m))
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel:
        mod = o.modifiers.new("bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 2
        mod.limit_method = "ANGLE"
    if smooth:
        bpy.ops.object.shade_auto_smooth(angle=math.radians(35))
    return o


def box(x, y, z, sx, sy, sz, m="steel", bevel=0.012, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z), rotation=rot)
    o = bpy.context.object
    o.scale = (sx, sy, sz)
    return finish(o, m, min(bevel, min(sx, sy, sz) * 0.3))


def cyl(x, y, z, r, h, m="steel", bevel=0.008, rot=(0, 0, 0), v=40, r2=None):
    if r2 is None:
        bpy.ops.mesh.primitive_cylinder_add(vertices=v, radius=r, depth=h, location=(x, y, z), rotation=rot)
    else:
        bpy.ops.mesh.primitive_cone_add(vertices=v, radius1=r, radius2=r2, depth=h, location=(x, y, z), rotation=rot)
    return finish(bpy.context.object, m, min(bevel, h * 0.3, r * 0.3), True)


def sph(x, y, z, r, m="steel", scale=(1, 1, 1), seg=32):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=seg, ring_count=max(seg // 2, 4), radius=r, location=(x, y, z))
    o = bpy.context.object
    o.scale = scale
    return finish(o, m, 0, True)


def ring(x, y, z, R, r, m="steel", rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(major_radius=R, minor_radius=r, major_segments=56, minor_segments=12,
                                     location=(x, y, z), rotation=rot)
    return finish(bpy.context.object, m, 0, True)


def tube(p, q, r, m="steel"):
    p, q = Vector(p), Vector(q)
    d = q - p
    o = cyl(*((p + q) / 2), r, d.length, m, 0, v=16)
    o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    return o


def hose(points, r, m="rubber"):
    for a, b in zip(points, points[1:]):
        tube(a, b, r, m)
    for p in points[1:-1]:
        sph(*p, r * 1.02, m)


def bolts_front(y, xs, zs, r=0.018, m="chrome"):
    for x in xs:
        for z in zs:
            cyl(x, y, z, r, 0.02, m, 0.004, rot=(PI / 2, 0, 0), v=6)


def hazard(x, y, z, width, height, n=10):
    box(x, y, z, width, 0.012, height, "yellow", 0.002)
    step = width / n
    for i in range(n):
        cx = x - width / 2 + step * (i + 0.5)
        me = bpy.data.meshes.new("stripe")
        k, h, t = step * 0.28, height / 2, height * 0.35
        me.from_pydata([(cx - k - t, y - 0.008, z - h), (cx + k - t, y - 0.008, z - h),
                        (cx + k + t, y - 0.008, z + h), (cx - k + t, y - 0.008, z + h)], [], [(0, 1, 2, 3)])
        o = bpy.data.objects.new("stripe", me)
        bpy.context.collection.objects.link(o)
        me.materials.append(mat("rubber"))


# ---------------------------------------------------------------- props
def OxygenRack():
    box(0, 0, 0.05, 1.3, 0.5, 0.1, "dark")
    for x in (-0.62, 0.62):
        box(x, 0.18, 0.8, 0.07, 0.08, 1.5, "dark")
    for z in (0.55, 1.15):
        box(0, 0.2, z, 1.3, 0.05, 0.09, "steel")
        for x in (-0.39, 0, 0.39):
            ring(x, 0, z, 0.158, 0.018, "chrome")
            box(x, 0.17, z, 0.08, 0.1, 0.05, "steel")
    for i, x in enumerate((-0.39, 0, 0.39)):
        body = "white" if i != 1 else "yellow"
        cyl(x, 0, 0.73, 0.15, 1.22, body, 0.03)
        sph(x, 0, 1.34, 0.15, body, (1, 1, 0.55))
        cyl(x, 0, 1.46, 0.035, 0.1, "chrome")
        ring(x, 0, 1.53, 0.055, 0.012, "red")
        cyl(x, -0.06, 1.45, 0.045, 0.03, "dark", rot=(PI / 2, 0, 0))
        ring(x, 0, 1.0, 0.151, 0.01, "dark")
        hose([(x + 0.03, 0, 1.46), (x + 0.12, 0.08, 1.56), (x + 0.12, 0.2, 1.62)], 0.018)
    tube((-0.6, 0.2, 1.62), (0.6, 0.2, 1.62), 0.035, "copper")
    hazard(0, -0.258, 0.05, 1.2, 0.07, 14)


def CryoPod():
    box(0, 0, 0.14, 1.15, 0.85, 0.28, "dark", 0.05)
    hazard(0, -0.432, 0.14, 0.9, 0.1)
    box(0, 0.22, 1.33, 1.05, 0.3, 2.1, "steel", 0.09)
    sph(0, -0.02, 1.3, 0.4, "glass", (1, 0.55, 2.35))
    for x in (-0.43, 0.43):
        box(x, -0.02, 1.3, 0.13, 0.28, 1.95, "white", 0.05)
        box(x, -0.167, 1.3, 0.025, 0.012, 1.5, "cyan", 0.003)
        for z in (0.55, 1.3, 2.05):
            cyl(x, -0.17, z + 0.13, 0.03, 0.025, "chrome", rot=(PI / 2, 0, 0), v=6)
    for z in (0.34, 2.28):
        box(0, -0.04, z, 1.02, 0.42, 0.17, "dark", 0.045)
    box(0, -0.262, 2.28, 0.34, 0.012, 0.055, "cyan", 0.003)
    for x in (-0.56, 0.56):
        hose([(x * 0.8, 0.3, 2.2), (x * 1.2, 0.3, 1.8), (x * 1.2, 0.3, 0.6), (x * 0.8, 0.3, 0.25)], 0.045)


def HydroponicsRack():
    random.seed(4)
    for x in (-0.62, 0.62):
        for y in (-0.22, 0.22):
            box(x, y, 0.95, 0.05, 0.05, 1.9, "chrome")
            cyl(x, y, 0.02, 0.05, 0.04, "rubber")
    for z in (0.3, 0.9, 1.5):
        box(0, 0, z, 1.3, 0.52, 0.12, "steel", 0.025)
        box(0, 0, z + 0.062, 1.2, 0.43, 0.012, "soil", 0.002)
        box(0, 0, z + 0.43, 1.18, 0.3, 0.035, "dark")
        box(0, 0, z + 0.41, 1.08, 0.2, 0.008, "green" if z == 0.9 else "cyan", 0.002)
        box(-0.45, -0.265, z, 0.16, 0.012, 0.055, "green", 0.002)
        for i in range(9):
            cx = -0.52 + i * 0.13
            for _ in range(7):
                a = random.uniform(0, 2 * PI)
                h = random.uniform(0.05, 0.19)
                end = (cx + math.cos(a) * 0.06, math.sin(a) * 0.1, z + 0.07 + h)
                tube((cx, 0, z + 0.06), end, 0.005, "leaf")  # stem
                o = sph(*end, 0.038, "leaf", (1, 0.65, 0.18), 10)
                o.rotation_euler = (random.uniform(-.5, .5), random.uniform(-.5, .5), a)
    box(0, 0, 1.93, 1.32, 0.52, 0.06, "dark")
    hose([(0.64, 0.25, 0.3), (0.72, 0.25, 0.5), (0.72, 0.25, 1.5), (0.64, 0.25, 1.65)], 0.022, "copper")


def HoloTable():
    cyl(0, 0, 0.05, 0.62, 0.1, "dark", 0.02, v=8)
    cyl(0, 0, 0.45, 0.3, 0.72, "steel", 0.03, v=8, r2=0.46)
    cyl(0, 0, 0.87, 0.82, 0.14, "dark", 0.035, v=8)
    cyl(0, 0, 0.95, 0.68, 0.03, "glass", v=64)
    ring(0, 0, 0.965, 0.7, 0.018, "chrome")
    ring(0, 0, 0.968, 0.56, 0.006, "cyan")
    ring(0, 0, 0.968, 0.32, 0.004, "cyan")
    sph(0, 0, 1.32, 0.2, "glass")
    for rx, ry in ((0, 0), (PI / 2, 0), (PI / 2, PI / 2), (PI / 2, PI / 4), (PI / 2, -PI / 4)):
        ring(0, 0, 1.32, 0.205, 0.004, "cyan", (rx, 0, ry))
    ring(0, 0, 1.32, 0.34, 0.005, "amber", (0.4, 0.2, 0))
    sph(0.31, 0.12, 1.45, 0.028, "amber")
    for i in range(8):
        a = i * PI / 4 + PI / 8
        box(math.cos(a) * 0.76, math.sin(a) * 0.76, 0.87, 0.03, 0.2, 0.04, "cyan", 0.004, (0, 0, a))


def ReactorCore():
    cyl(0, 0, 0.12, 0.72, 0.24, "dark", 0.04, v=12)
    cyl(0, 0, 0.3, 0.55, 0.14, "steel", 0.025)
    cyl(0, 0, 1.15, 0.19, 1.55, "cyan")
    for z in (0.5, 0.8, 1.15, 1.5, 1.8):
        ring(0, 0, z, 0.3, 0.05, "copper")
        ring(0, 0, z, 0.3, 0.012, "chrome", (0, 0, 0))
    for i in range(6):
        a = i * PI / 3
        x, y = math.cos(a) * 0.43, math.sin(a) * 0.43
        box(x, y, 1.15, 0.1, 0.13, 1.65, "steel", 0.025, (0, 0, a))
        for z in (0.5, 1.15, 1.8):
            tube((x, y, z), (x * 0.72, y * 0.72, z), 0.03, "dark")
        hose([(x * 1.1, y * 1.1, 1.75), (x * 1.55, y * 1.55, 1.3), (x * 1.55, y * 1.55, 0.24)], 0.035)
    cyl(0, 0, 2.02, 0.55, 0.14, "steel", 0.025)
    cyl(0, 0, 2.18, 0.5, 0.2, "dark", 0.04, v=12, r2=0.28)
    ring(0, 0, 0.245, 0.64, 0.015, "amber")


def MedScanBed():
    box(0, 0, 0.08, 1.1, 0.7, 0.16, "dark", 0.04)
    box(0, 0, 0.42, 0.55, 0.4, 0.55, "steel", 0.05)
    box(0, 0, 0.75, 2.15, 0.82, 0.13, "white", 0.05)
    box(0.04, 0, 0.855, 1.9, 0.66, 0.09, "rubber", 0.04)
    box(-0.77, 0, 0.94, 0.3, 0.46, 0.09, "rubber", 0.04)
    for y in (-0.43, 0.43):
        tube((-0.7, y, 0.9), (0.7, y, 0.9), 0.022, "chrome")
        for x in (-0.7, 0.7):
            tube((x, y, 0.76), (x, y, 0.9), 0.022, "chrome")
    ring(-0.3, 0, 0.95, 0.66, 0.085, "steel", (0, PI / 2, 0))
    ring(-0.3, 0, 0.95, 0.565, 0.015, "cyan", (0, PI / 2, 0))
    box(-0.3, 0, 0.28, 0.3, 1.0, 0.14, "dark", 0.03)
    tube((0.95, 0.38, 0.8), (0.95, 0.38, 1.45), 0.028, "chrome")
    box(0.95, 0.34, 1.55, 0.42, 0.06, 0.28, "dark")
    box(0.95, 0.306, 1.55, 0.36, 0.008, 0.22, "glass", 0.002)
    for i, h in enumerate((0.02, 0.02, 0.13, 0.02, 0.07, 0.02)):
        box(0.83 + i * 0.048, 0.298, 1.53 + h / 2, 0.035, 0.006, 0.012 + h, "green", 0.001)


def CommDish():
    cyl(0, 0, 0.07, 0.5, 0.14, "dark", 0.03, v=8)
    cyl(0, 0, 0.55, 0.12, 0.85, "steel")
    for i in range(3):
        a = i * 2 * PI / 3 + PI / 2
        tube((math.cos(a) * 0.45, math.sin(a) * 0.45, 0.13), (0, 0, 0.7), 0.035, "chrome")
    sph(0, 0, 1.03, 0.16, "dark")
    bm = bmesh.new()
    n, rows = 48, []
    for j in range(1, 11):
        r = 0.75 * j / 10
        rows.append([bm.verts.new((math.cos(i * 2 * PI / n) * r, math.sin(i * 2 * PI / n) * r, r * r * 0.42))
                     for i in range(n)])
    c = bm.verts.new((0, 0, 0))
    for i in range(n):
        bm.faces.new((c, rows[0][i], rows[0][(i + 1) % n]))
        for a, b in zip(rows, rows[1:]):
            bm.faces.new((a[i], b[i], b[(i + 1) % n], a[(i + 1) % n]))
    me = bpy.data.meshes.new("dish")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("dish", me)
    bpy.context.collection.objects.link(o)
    me.materials.append(mat("white"))
    sol = o.modifiers.new("solid", "SOLIDIFY")
    sol.thickness = 0.03
    for p in me.polygons:
        p.use_smooth = True
    tilt = math.radians(48)
    base = Vector((0, 0, 1.18))
    R = lambda p: base + Vector((p[0], p[1] * math.cos(tilt) - p[2] * math.sin(tilt),
                                 p[1] * math.sin(tilt) + p[2] * math.cos(tilt)))
    o.location, o.rotation_euler = base, (tilt, 0, 0)
    ring(*R((0, 0, 0.236)), 0.75, 0.022, "chrome", (tilt, 0, 0))
    for i in range(3):
        a = i * 2 * PI / 3 - PI / 2
        tube(R((math.cos(a) * 0.72, math.sin(a) * 0.72, 0.23)), R((0, 0, 0.58)), 0.014, "steel")
    tube(R((0, 0, 0)), R((0, 0, 0.6)), 0.025, "dark")
    sph(*R((0, 0, 0.6)), 0.065, "copper")
    sph(*R((0, 0, 0.675)), 0.022, "amber")


def EVAChargeStation():
    box(0, 0, 0.07, 1.25, 0.75, 0.14, "dark", 0.035)
    hazard(0, -0.382, 0.07, 1.1, 0.085, 12)
    box(0, 0.3, 1.15, 1.15, 0.14, 2.05, "steel", 0.035)
    for x in (-0.56, 0.56):
        box(x, 0.12, 1.15, 0.1, 0.42, 2.05, "dark", 0.03)
        box(x, -0.095, 1.45, 0.03, 0.012, 0.9, "amber", 0.003)
    box(0, 0.08, 2.23, 1.23, 0.55, 0.16, "dark", 0.05)
    # suit
    sph(0, 0.04, 1.72, 0.22, "white")
    sph(0, -0.085, 1.73, 0.155, "glass", (1.05, 0.65, 0.9))
    ring(0, 0.04, 1.52, 0.17, 0.035, "chrome")
    box(0, 0.07, 1.23, 0.52, 0.3, 0.52, "white", 0.11)
    box(0, -0.1, 1.29, 0.24, 0.06, 0.17, "dark", 0.015)
    for i, c in enumerate(("green", "cyan", "amber")):
        cyl(-0.06 + i * 0.06, -0.135, 1.31, 0.016, 0.015, c, rot=(PI / 2, 0, 0))
    box(0, 0.06, 0.93, 0.42, 0.27, 0.15, "dark", 0.05)
    for s in (-1, 1):
        hose([(s * 0.26, 0.05, 1.41), (s * 0.4, 0.03, 1.12), (s * 0.42, -0.02, 0.86)], 0.085, "white")
        sph(s * 0.42, -0.025, 0.79, 0.08, "rubber")
        hose([(s * 0.13, 0.05, 0.91), (s * 0.16, 0.02, 0.57), (s * 0.17, 0.05, 0.25)], 0.11, "white")
        ring(s * 0.16, 0.02, 0.57, 0.11, 0.022, "steel")
        box(s * 0.17, -0.02, 0.2, 0.2, 0.34, 0.13, "dark", 0.05)
    hose([(0.45, 0.2, 2.1), (0.36, 0.0, 1.75), (0.2, -0.05, 1.42)], 0.025, "copper")


def VentFan():
    box(0, 0, 0.06, 1.1, 0.55, 0.12, "dark", 0.025)
    for x in (-0.55, 0.55):
        box(x, 0, 0.73, 0.14, 0.42, 1.25, "steel", 0.03)
    for z in (0.18, 1.34):
        box(0, 0, z, 1.24, 0.42, 0.14, "steel", 0.03)
    cz = 0.76
    ring(0, -0.17, cz, 0.49, 0.045, "dark", (PI / 2, 0, 0))
    cyl(0, 0.02, cz, 0.14, 0.18, "chrome", rot=(PI / 2, 0, 0))
    for i in range(7):
        a = i * 2 * PI / 7
        o = box(math.cos(a) * 0.29, 0.03, cz + math.sin(a) * 0.29, 0.36, 0.02, 0.17, "dark", 0.008)
        o.rotation_euler = (0.45, -a, 0)
        o.rotation_mode = "YXZ"
        o.rotation_euler = (0.45, -a, 0)
    for r in (0.12, 0.24, 0.36, 0.47):
        ring(0, -0.225, cz, r, 0.009, "chrome", (PI / 2, 0, 0))
    for a in (0, PI / 4, PI / 2, 3 * PI / 4):
        dx, dz = math.cos(a) * 0.5, math.sin(a) * 0.5
        tube((-dx, -0.235, cz - dz), (dx, -0.235, cz + dz), 0.01, "chrome")
    cyl(0, -0.25, cz, 0.07, 0.03, "yellow", rot=(PI / 2, 0, 0))
    bolts_front(-0.218, (-0.55, 0.55), (0.18, 0.76, 1.34), 0.028)
    box(0.33, -0.217, 1.34, 0.22, 0.01, 0.045, "green", 0.002)


def MaintDrone():
    z = 0.95
    sph(0, 0, z, 0.3, "white", (1, 1, 0.78))
    ring(0, 0, z, 0.305, 0.028, "dark")
    cyl(0, -0.27, z + 0.02, 0.12, 0.1, "dark", rot=(PI / 2, 0, 0))
    sph(0, -0.32, z + 0.02, 0.075, "glass")
    ring(0, -0.325, z + 0.02, 0.088, 0.01, "cyan", (PI / 2, 0, 0))
    for i in range(4):
        a = i * PI / 2 + PI / 4
        x, y = math.cos(a) * 0.55, math.sin(a) * 0.55
        tube((x * 0.45, y * 0.45, z), (x, y, z + 0.03), 0.035, "steel")
        ring(x, y, z + 0.03, 0.17, 0.035, "yellow")
        cyl(x, y, z + 0.03, 0.04, 0.09, "dark")
        for k in range(3):
            box(x, y, z + 0.03, 0.3, 0.035, 0.008, "chrome", 0.002, (0.15, 0, a + k * PI / 3))
        cyl(x, y, z - 0.045, 0.07, 0.03, "cyan")
    for s in (-1, 1):
        hose([(s * 0.14, -0.06, 0.76), (s * 0.27, -0.12, 0.52), (s * 0.17, -0.3, 0.34)], 0.028, "chrome")
        for p in ((s * 0.14, -0.06, 0.76), (s * 0.27, -0.12, 0.52), (s * 0.17, -0.3, 0.34)):
            sph(*p, 0.048, "dark")
        for d in (-1, 1):
            hose([(s * 0.17 + d * 0.035, -0.31, 0.33), (s * 0.17 + d * 0.065, -0.37, 0.27),
                  (s * 0.17 + d * 0.02, -0.41, 0.22)], 0.014, "dark")
    tube((0, 0.08, 1.16), (0, 0.12, 1.42), 0.01, "chrome")
    sph(0, 0.12, 1.43, 0.025, "amber")


def AirlockHatch():
    box(0, 0.08, 1.15, 2.0, 0.18, 2.3, "steel", 0.06)
    R = (PI / 2, 0, 0)
    cz = 1.17
    ring(0, -0.04, cz, 0.83, 0.095, "dark", R)
    cyl(0, -0.04, cz, 0.75, 0.13, "white", 0.03, rot=R, v=64)
    ring(0, -0.11, cz, 0.6, 0.028, "steel", R)
    for i in range(16):
        a = i * PI / 8
        cyl(math.cos(a) * 0.83, -0.135, cz + math.sin(a) * 0.83, 0.033, 0.04, "chrome", rot=R, v=6)
    ring(0, -0.23, cz, 0.3, 0.032, "red", R)
    cyl(0, -0.16, cz, 0.09, 0.16, "chrome", rot=R)
    for i in range(5):
        a = i * 2 * PI / 5 + PI / 2
        tube((0, -0.23, cz), (math.cos(a) * 0.3, -0.23, cz + math.sin(a) * 0.3), 0.022, "red")
    for a in (PI / 4, 3 * PI / 4, 5 * PI / 4, 7 * PI / 4):
        box(math.cos(a) * 0.47, -0.12, cz + math.sin(a) * 0.47, 0.36, 0.04, 0.09, "steel", 0.012, (0, -a, 0))
    for z in (0.75, 1.6):
        box(-0.82, -0.13, z, 0.26, 0.09, 0.15, "dark", 0.02)
    hazard(0, -0.018, 2.2, 1.75, 0.11, 16)
    hazard(0, -0.018, 0.11, 1.75, 0.11, 16)
    bolts_front(-0.018, (-0.92, 0.92), (0.3, 0.75, 1.2, 1.65, 2.0), 0.03)
    for x in (-0.78, 0.78):
        cyl(x, -0.03, 2.01, 0.045, 0.05, "amber", rot=R)


def ServerRack():
    box(0, 0.02, 1.05, 0.75, 0.62, 2.0, "dark", 0.025)
    for x in (-0.35, 0.35):
        box(x, -0.31, 1.05, 0.05, 0.05, 1.92, "steel")
        bolts_front(-0.34, (x,), [0.2 + i * 0.21 for i in range(9)], 0.012)
    random.seed(9)
    for i in range(9):
        z = 0.22 + i * 0.2
        box(0, -0.31, z, 0.63, 0.04, 0.17, "steel" if i % 3 else "white", 0.012)
        for k in range(7):
            box(-0.02 + k * 0.035, -0.333, z, 0.015, 0.008, 0.11, "rubber", 0.002)
        for k in range(3):
            box(-0.26 + k * 0.045, -0.335, z + 0.035, 0.022, 0.008, 0.014,
                random.choice(("green", "green", "cyan", "amber")), 0.001)
        tube((0.25, -0.365, z - 0.05), (0.25, -0.365, z + 0.05), 0.011, "chrome")
    box(0, 0.02, 2.09, 0.82, 0.68, 0.08, "steel", 0.025)
    box(0, 0.02, 0.04, 0.82, 0.68, 0.08, "steel", 0.02)
    for k, m in enumerate(("copper", "rubber", "yellow")):
        x = -0.2 + k * 0.2
        hose([(x, 0.25, 2.12), (x, 0.3, 2.32), (x, 0.52, 2.2), (x, 0.52, 0.1)], 0.025, m)


PROPS = [OxygenRack, CryoPod, HydroponicsRack, HoloTable, ReactorCore, MedScanBed,
         CommDish, EVAChargeStation, VentFan, MaintDrone, AirlockHatch, ServerRack]


# ---------------------------------------------------------------- pipeline
def merge(name):
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    o = bpy.context.object
    o.name = o.data.name = "SM_SP_" + name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(island_margin=0.002)
    bpy.ops.object.mode_set(mode="OBJECT")
    return o


def look_at(o, target):
    o.rotation_euler = (Vector(target) - o.location).to_track_quat("-Z", "Y").to_euler()


def render(o, path):
    sc = bpy.context.scene
    pts = [Vector(c) for c in o.bound_box]
    lo = Vector([min(p[i] for p in pts) for i in range(3)])
    hi = Vector([max(p[i] for p in pts) for i in range(3)])
    center, size = (lo + hi) / 2, (hi - lo).length
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, lo.z - 0.002))
    floor = bpy.context.object
    fm = bpy.data.materials.new("floor")
    fm.use_nodes = True
    fm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.045, 0.05, 0.06, 1)
    fm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.6
    floor.data.materials.append(fm)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    cam.data.lens = 65
    cam.location = center + Vector((0.55, -1, 0.42)).normalized() * size * 2.15
    look_at(cam, center)
    sc.camera = cam
    for pos, energy, color in (((-2, -2.5, 2.5), 55, (1, 0.96, 0.92)), ((2.5, 1.5, 2), 80, (0.55, 0.72, 1)),
                               ((2.5, -1.5, 0.5), 18, (1, 1, 1))):
        light = bpy.data.objects.new("l", bpy.data.lights.new("l", "AREA"))
        light.data.energy, light.data.size, light.data.color = energy * size * size / 4, size, color
        light.location = center + Vector(pos).normalized() * size * 1.6
        look_at(light, center)
        sc.collection.objects.link(light)
    world = bpy.data.worlds.new("w")
    sc.world = world
    world.use_nodes = True
    nt = world.node_tree
    bg = nt.nodes["Background"]
    hdri = glob.glob(os.path.join(bpy.utils.resource_path("LOCAL"), "datafiles", "studiolights", "world", "interior.exr"))
    if hdri:
        env = nt.nodes.new("ShaderNodeTexEnvironment")
        env.image = bpy.data.images.load(hdri[0])
        nt.links.new(env.outputs["Color"], bg.inputs["Color"])
        bg.inputs["Strength"].default_value = 0.55
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA", "HIP"):
        try:
            prefs.compute_device_type = kind
            prefs.get_devices()
            if any(d.type == kind for d in prefs.devices):
                for d in prefs.devices:
                    d.use = True
                sc.cycles.device = "GPU"
                break
        except TypeError:
            pass
    sc.render.resolution_x = sc.render.resolution_y = 640
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(FBX, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    wanted = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for fn in PROPS:
        name = fn.__name__
        if wanted and name not in wanted:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        MATS.clear()
        fn()
        o = merge(name)
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.ops.export_scene.fbx(filepath=os.path.join(FBX, o.name + ".fbx"), use_selection=True,
                                 mesh_smooth_type="FACE", apply_scale_options="FBX_SCALE_UNITS")
        o.data.calc_loop_triangles()
        d = o.dimensions
        print("PROP %s tris=%d size=%.2fx%.2fx%.2f" % (name, len(o.data.loop_triangles), d.x, d.y, d.z))
        render(o, os.path.join(PREVIEW, name + ".png"))


main()
