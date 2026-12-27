# Architectural pieces for TestWorld_2, built with the SpaceProps helpers (same metal materials).
# blender -b --factory-startup -P make_mapkit.py
# Wall pieces: back face at y=0, front toward -Y. "cyan" is the glow slot, recoloured per zone when placed.
import os, sys, json, math

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SpaceProps"))
from batch_common import lib, run

box, cyl, sph, ring, tube, hose = (lib[n] for n in ("box", "cyl", "sph", "ring", "tube", "hose"))
PI = math.pi


def KitPilaster():  # 4 m wall column with a light strip
    box(0, -0.11, 0.11, 0.52, 0.22, 0.22, "dark", 0.02)
    box(0, -0.11, 3.88, 0.52, 0.22, 0.24, "dark", 0.02)
    box(0, -0.07, 2.0, 0.40, 0.14, 3.56, "steel", 0.025)
    for x in (-0.14, 0.14):
        box(x, -0.165, 2.0, 0.07, 0.07, 3.56, "dark", 0.012)
    box(0, -0.148, 2.0, 0.06, 0.02, 3.0, "cyan", 0.004)
    for z in (0.55, 1.45, 2.55, 3.45):
        box(0, -0.165, z, 0.36, 0.07, 0.10, "steel", 0.012)
        for x in (-0.14, 0.14):
            cyl(x, -0.205, z, 0.018, 0.02, "chrome", 0.004, rot=(PI / 2, 0, 0), v=6)
    for x in (-0.235, 0.235):
        cyl(x, -0.05, 2.0, 0.022, 3.56, "copper" if x > 0 else "chrome", v=12)


def KitBeam():  # 1 m ceiling beam, stretched along X to the corridor width
    box(0, 0, 0.23, 1.0, 0.34, 0.10, "dark", 0.01)
    box(0, 0, 0.12, 1.0, 0.22, 0.14, "steel", 0.015)
    box(0, 0, 0.04, 1.0, 0.30, 0.05, "dark", 0.008)
    box(0, 0, 0.012, 0.86, 0.07, 0.014, "cyan", 0.003)
    for y in (-0.135, 0.135):
        cyl(0, y, 0.12, 0.028, 1.0, "chrome", 0, rot=(0, PI / 2, 0), v=12)


def KitFloorLine():  # 1 m guide strip in the floor
    box(0, 0, 0.004, 1.0, 0.14, 0.008, "dark", 0.002)
    box(0, 0, 0.0095, 0.92, 0.05, 0.004, "cyan", 0.001)


def KitCeilingRing():  # hangs over a junction; pivot at the ceiling
    cyl(0, 0, -0.04, 0.42, 0.08, "dark")
    cyl(0, 0, -0.16, 0.16, 0.18, "steel")
    sph(0, 0, -0.28, 0.13, "cyan", (1, 1, 0.6))
    ring(0, 0, -0.42, 1.25, 0.085, "steel")
    ring(0, 0, -0.50, 1.25, 0.028, "cyan")
    ring(0, 0, -0.42, 0.72, 0.045, "dark")
    for i in range(6):
        a = i * PI / 3
        c, s = math.cos(a), math.sin(a)
        tube((0.14 * c, 0.14 * s, -0.16), (1.25 * c, 1.25 * s, -0.42), 0.028, "dark")
        box(1.25 * c, 1.25 * s, -0.42, 0.26, 0.20, 0.22, "dark", 0.025, (0, 0, a))
        box(1.25 * c, 1.25 * s, -0.54, 0.14, 0.08, 0.02, "cyan", 0.004, (0, 0, a))
    for i in range(3):
        a = i * 2 * PI / 3 + PI / 6
        tube((1.25 * math.cos(a), 1.25 * math.sin(a), -0.42), (0.9 * math.cos(a), 0.9 * math.sin(a), 0), 0.014, "chrome")


def KitWallPanel():  # 1.6 x 1.1 m service panel; pivot at its centre on the wall
    box(0, -0.025, 0, 1.6, 0.05, 1.1, "dark", 0.012)
    box(-0.42, -0.062, 0.02, 0.66, 0.03, 0.94, "steel", 0.015)
    box(0.36, -0.058, 0.24, 0.76, 0.02, 0.50, "white", 0.012)
    for i in range(6):
        box(0.36, -0.062, -0.12 - i * 0.065, 0.72, 0.03, 0.028, "steel", 0.006, (0.5, 0, 0))
    for i in range(5):
        box(0.08 + i * 0.13, -0.072, 0.40, 0.07, 0.012, 0.028, "cyan" if i < 3 else "rubber", 0.003)
    box(0.36, -0.072, 0.20, 0.56, 0.012, 0.16, "glass", 0.004)
    box(0.20, -0.08, 0.20, 0.18, 0.006, 0.022, "cyan", 0.001)
    for x in (-0.68, -0.16):
        cyl(x, -0.095, 0.0, 0.028, 0.90, "chrome" if x < -0.4 else "copper", v=14)
        for z in (-0.34, 0.34):
            box(x, -0.09, z, 0.09, 0.05, 0.06, "dark", 0.008)
    cyl(-0.42, -0.09, 0.0, 0.14, 0.04, "dark", rot=(PI / 2, 0, 0))
    ring(-0.42, -0.115, 0.0, 0.10, 0.014, "yellow", (PI / 2, 0, 0))
    for x in (-0.76, 0.76):
        for z in (-0.51, 0.51):
            cyl(x, -0.055, z, 0.018, 0.012, "chrome", 0.003, rot=(PI / 2, 0, 0), v=6)


def KitZoneSign():  # hanging sign with the zone colour on both faces; pivot at the ceiling
    for x in (-0.55, 0.55):
        cyl(x, 0, -0.14, 0.016, 0.28, "chrome", 0, v=10)
        box(x, 0, -0.01, 0.14, 0.12, 0.02, "dark", 0.004)
    box(0, 0, -0.46, 1.46, 0.09, 0.38, "dark", 0.02)
    for y in (-0.05, 0.05):
        box(0, y, -0.46, 1.30, 0.012, 0.26, "steel", 0.004)
        box(0, y * 1.15, -0.375, 1.20, 0.008, 0.045, "cyan", 0.002)
        for i, x in enumerate((-0.36, -0.12, 0.12, 0.36)):
            for side, tilt in ((-1, 0.75), (1, -0.75)):
                box(x + side * 0.035, y * 1.15, -0.50, 0.11, 0.008, 0.03, "cyan", 0.002, (0, tilt, 0))


def KitCableTray():  # 2 m ladder tray under the ceiling; pivot at the ceiling
    for y in (-0.2, 0.2):
        box(0, y, -0.14, 2.0, 0.03, 0.08, "steel", 0.006)
    for i in range(9):
        box(-0.96 + i * 0.24, 0, -0.17, 0.035, 0.40, 0.018, "dark", 0.003)
    for x in (-0.8, 0.8):
        for y in (-0.2, 0.2):
            cyl(x, y, -0.07, 0.010, 0.14, "chrome", 0, v=8)
    for y, r, m in ((-0.11, 0.035, "rubber"), (0.0, 0.028, "copper"), (0.10, 0.045, "rubber")):
        hose([(-1.0, y, -0.14), (-0.3, y + 0.02, -0.13), (0.4, y - 0.015, -0.14), (1.0, y, -0.14)], r, m)


def KitChandelier():  # 6 m reactor crown for the two big halls; pivot at the ceiling
    cyl(0, 0, -0.10, 0.95, 0.20, "dark", 0.03)
    cyl(0, 0, -0.55, 0.34, 0.75, "steel", 0.02)
    cyl(0, 0, -1.10, 0.22, 0.42, "cyan")
    ring(0, 0, -0.90, 0.36, 0.05, "dark")
    ring(0, 0, -1.34, 0.30, 0.07, "steel")
    ring(0, 0, -0.95, 3.0, 0.14, "steel")
    ring(0, 0, -1.11, 3.0, 0.045, "cyan")
    ring(0, 0, -0.72, 1.85, 0.09, "dark")
    ring(0, 0, -0.82, 1.85, 0.03, "cyan")
    for i in range(8):
        a = i * PI / 4
        c, s = math.cos(a), math.sin(a)
        tube((0.34 * c, 0.34 * s, -0.55), (3.0 * c, 3.0 * s, -0.95), 0.05, "dark")
        tube((3.0 * c, 3.0 * s, -0.95), (2.1 * c, 2.1 * s, 0.0), 0.028, "chrome")
        box(3.0 * c, 3.0 * s, -0.98, 0.55, 0.46, 0.40, "dark", 0.05, (0, 0, a))
        box(3.0 * c, 3.0 * s, -1.20, 0.34, 0.24, 0.05, "cyan", 0.008, (0, 0, a))
        box(3.29 * c, 3.29 * s, -0.96, 0.03, 0.30, 0.10, "cyan", 0.006, (0, 0, a))


PIECES = [KitPilaster, KitBeam, KitFloorLine, KitCeilingRing, KitWallPanel, KitZoneSign, KitCableTray, KitChandelier]

# keep a copy of each merged mesh, in Unreal local coordinates, for the placement preview
merge, kit = lib["merge"], {}


def merge_and_record(name):
    o = merge(name)
    me = o.data
    me.calc_loop_triangles()
    mw = o.matrix_world
    pts = [mw @ v.co for v in me.vertices]
    kit[name] = {"v": [[round(p.x * 100, 2), round(-p.y * 100, 2), round(p.z * 100, 2)] for p in pts],
                 "t": [[t.vertices[0], t.vertices[2], t.vertices[1]] for t in me.loop_triangles],
                 "m": [me.materials[t.material_index].name[5:] for t in me.loop_triangles]}
    return o


lib["merge"] = merge_and_record
run("mapkit", PIECES)
json.dump(kit, open(os.path.join(HERE, "kit.json"), "w"))
print("KIT", len(kit))
