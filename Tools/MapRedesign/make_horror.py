# New pieces for the rebuilt station, made with the SpaceProps helpers.
# blender -b --factory-startup -P make_horror.py
import os, sys, math, random

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SpaceProps"))
from batch_common import lib, run
import bpy

box, cyl, sph, ring, tube, hose = (lib[n] for n in ("box", "cyl", "sph", "ring", "tube", "hose"))
PI = math.pi


def custom(key, rgb, metal, rough, emit=0.0):
    m = bpy.data.materials.new("M_SP_" + key)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*rgb, 1)
    b.inputs["Metallic"].default_value = metal
    b.inputs["Roughness"].default_value = rough
    if emit:
        b.inputs["Emission Color"].default_value = (*rgb, 1)
        b.inputs["Emission Strength"].default_value = emit
    m.diffuse_color = (*rgb, 1)
    lib["MATS"][key] = m


def ReactorTower():  # floor to ceiling, about 5 m across
    cyl(0, 0, 0.25, 2.6, 0.5, "dark", 0.05, v=12)
    cyl(0, 0, 0.62, 2.0, 0.25, "steel", 0.03, v=12)
    cyl(0, 0, 2.5, 0.75, 3.6, "cyan", v=32)
    for z in (1.0, 1.9, 3.1, 4.0):
        ring(0, 0, z, 0.95, 0.11, "steel")
    cyl(0, 0, 4.55, 2.0, 0.3, "steel", 0.03, v=12)
    cyl(0, 0, 4.85, 2.6, 0.3, "dark", 0.05, v=12)
    for i in range(6):
        a = i * PI / 3
        c, s = math.cos(a), math.sin(a)
        box(1.75 * c, 1.75 * s, 2.5, 0.42, 0.55, 3.9, "dark", 0.05, (0, 0, a))
        box(1.98 * c, 1.98 * s, 2.5, 0.06, 0.16, 3.0, "cyan", 0.008, (0, 0, a))
        for z in (1.2, 3.8):
            tube((1.6 * c, 1.6 * s, z), (0.85 * c, 0.85 * s, z), 0.09, "copper")
        hose([(2.3 * c, 2.3 * s, 0.5), (2.55 * c, 2.55 * s, 0.56), (2.9 * c, 2.9 * s, 0.06)], 0.09)


def DebrisBarricade():  # fallen frame and panels, about 2.2 m wide and 2.3 m tall
    r = random.Random(4)
    box(-0.1, 0, 1.05, 0.22, 0.26, 2.45, "steel", 0.03, (0, 0.62, 0))
    box(0.25, 0.1, 0.9, 0.18, 0.2, 2.2, "dark", 0.03, (0, -0.8, 0.15))
    box(0.0, -0.05, 0.75, 1.55, 0.07, 1.35, "dark", 0.02, (0.12, -0.14, 0.05))
    box(-0.45, 0.16, 1.55, 0.9, 0.05, 0.75, "steel", 0.02, (-0.2, 0.45, 0))
    box(0.55, -0.12, 0.45, 0.75, 0.06, 0.85, "white", 0.02, (0.25, 0.3, -0.2))
    for i in range(14):
        box(r.uniform(-1.0, 1.0), r.uniform(-0.35, 0.35), r.uniform(0.05, 0.4),
            r.uniform(0.15, 0.6), r.uniform(0.1, 0.35), r.uniform(0.05, 0.2),
            r.choice(("dark", "steel", "dark")), 0.012, (r.uniform(-0.5, 0.5), r.uniform(-0.5, 0.5), r.uniform(0, PI)))
    for x, m in ((-0.7, "copper"), (0.15, "rubber"), (0.75, "chrome")):
        hose([(x, -0.2, 0.05), (x + 0.2, -0.25, 0.8), (x - 0.15, -0.05, 1.6), (x + 0.1, 0.1, 2.0)], 0.035, m)
    box(0.62, -0.17, 1.45, 0.32, 0.03, 0.09, "amber", 0.004, (0, 0.5, 0))


def BioGrowth():  # something left behind by the creature: flesh mound, pods and tendrils
    custom("flesh", (0.16, 0.012, 0.03), 0.0, 0.25)
    custom("pod", (0.9, 0.08, 0.35), 0.0, 0.35, 2.2)
    r = random.Random(9)
    sph(0, 0, 0.02, 0.62, "flesh", (1, 0.85, 0.32), 20)
    for i in range(22):
        a, d = r.uniform(0, 2 * PI), r.uniform(0.2, 0.95)
        s = r.uniform(0.08, 0.24)
        sph(d * math.cos(a), d * math.sin(a), s * 0.25, s, "flesh", (1, 1, 0.55), 12)
    for i in range(9):
        a, d = r.uniform(0, 2 * PI), r.uniform(0.0, 0.55)
        x, y = d * math.cos(a), d * math.sin(a)
        sph(x, y, 0.24 - d * 0.22, r.uniform(0.05, 0.11), "pod", (1, 1, 1.3), 12)
    for i in range(8):
        a = i * PI / 4 + r.uniform(-0.25, 0.25)
        pts = [(0.3 * math.cos(a), 0.3 * math.sin(a), 0.12)]
        for k in (1, 2, 3):
            a += r.uniform(-0.45, 0.45)
            d = 0.3 + k * 0.38
            pts.append((d * math.cos(a), d * math.sin(a), 0.11 - k * 0.028))
        for k, (p, q) in enumerate(zip(pts, pts[1:])):
            tube(p, q, 0.075 - k * 0.022, "flesh")


def HydroPlanter():  # long bed with tall plants, about 3 x 1 m, 1.7 m tall
    r = random.Random(2)
    box(0, 0, 0.3, 3.0, 0.95, 0.6, "dark", 0.05)
    box(0, 0, 0.62, 2.84, 0.8, 0.06, "soil", 0.01)
    for y in (-0.49, 0.49):
        box(0, y, 0.45, 2.7, 0.02, 0.06, "green", 0.004)
    for i in range(46):
        x, y, h = r.uniform(-1.35, 1.35), r.uniform(-0.3, 0.3), r.uniform(0.35, 1.05)
        tube((x, y, 0.62), (x + r.uniform(-0.1, 0.1), y + r.uniform(-0.1, 0.1), 0.62 + h), 0.012, "leaf")
        for k in range(4):
            sph(x + r.uniform(-0.14, 0.14), y + r.uniform(-0.14, 0.14), 0.75 + h * r.uniform(0.3, 1.0),
                r.uniform(0.06, 0.13), "leaf", (1, 1, 0.3), 8)


def AlarmLamp():  # pivot at the ceiling
    custom("alarm", (1.0, 0.03, 0.01), 0.0, 0.3, 6.0)
    cyl(0, 0, -0.03, 0.17, 0.06, "dark")
    cyl(0, 0, -0.12, 0.11, 0.12, "alarm", v=20)
    cyl(0, 0, -0.2, 0.13, 0.04, "dark")
    for i in range(4):
        a = i * PI / 2
        tube((0.14 * math.cos(a), 0.14 * math.sin(a), -0.04), (0.14 * math.cos(a), 0.14 * math.sin(a), -0.2), 0.008, "steel")


run("horror", [ReactorTower, DebrisBarricade, BioGrowth, HydroPlanter, AlarmLamp])
