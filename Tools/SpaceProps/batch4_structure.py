# Batch 4: modular structure pieces (4 m grid).  blender -b --factory-startup -P batch4_structure.py
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from batch_common import lib, run

box, cyl, sph, ring, tube, hose, hazard, bolts = (lib[n] for n in
    ("box", "cyl", "sph", "ring", "tube", "hose", "hazard", "bolts_front"))
PI = math.pi
FRONT = (PI / 2, 0, 0)
SIDE = (0, PI / 2, 0)


def Stairs():
    for i in range(10):
        box(0, i * 0.3, 0.1 + i * 0.2, 1.4, 0.32, 0.05, "steel", 0.008)
        box(0, i * 0.3 - 0.15, 0.115 + i * 0.2, 1.3, 0.035, 0.035, "yellow", 0.004)
    for x in (-0.76, 0.76):
        tube((x, -0.2, 0.05), (x, 2.85, 2.08), 0.07, "dark")
        for i in (0, 3, 6, 9):
            tube((x, i * 0.3, 0.1 + i * 0.2), (x, i * 0.3, 1.1 + i * 0.2), 0.028, "chrome")
        tube((x, -0.15, 1.0), (x, 2.8, 2.97), 0.038, "chrome")


def Catwalk():
    for y in (-0.7, 0.7):
        box(0, y, 0.1, 4.0, 0.1, 0.2, "dark", 0.02)
        for i in range(5):
            tube((-1.9 + i * 0.95, y, 0.2), (-1.9 + i * 0.95, y, 1.2), 0.03, "steel")
        for z in (0.72, 1.2):
            tube((-2.0, y, z), (2.0, y, z), 0.033, "yellow" if z > 1 else "steel")
    for i in range(21):
        box(-2.0 + i * 0.2, 0, 0.17, 0.07, 1.34, 0.04, "steel", 0.006)
    for y in (-0.35, 0, 0.35):
        box(0, y, 0.135, 4.0, 0.04, 0.03, "dark")


def WallPanel():
    box(0, 0.08, 1.5, 4.0, 0.1, 3.0, "steel", 0.02)
    for x in (-1.93, -0.65, 0.65, 1.93):
        box(x, -0.02, 1.5, 0.14, 0.12, 3.0, "dark", 0.025)
    for x in (-1.29, 0, 1.29):
        box(x, 0.0, 1.75, 1.08, 0.08, 1.5, "white", 0.05)
        box(x, 0.0, 0.48, 1.08, 0.08, 0.7, "dark", 0.04)
        bolts(-0.045, (x - 0.46, x + 0.46), (1.08, 2.42))
    box(0, -0.04, 2.72, 3.85, 0.05, 0.09, "cyan", 0.005)
    hazard(0, -0.09, 0.07, 3.9, 0.14, 36)
    for z, m in ((0.95, "copper"), (2.55, "rubber")):
        tube((-2.0, -0.09, z), (2.0, -0.09, z), 0.03, m)
    for i in range(6):
        box(0, -0.05, 0.3 + i * 0.075, 0.8, 0.02, 0.025, "chrome", 0.004)


def WindowWall():
    for z in (0.35, 2.75):
        box(0, 0, z, 4.0, 0.22, 0.7 if z < 1 else 0.5, "steel", 0.04)
    for x in (-1.86, 0, 1.86):
        box(x, 0, 1.6, 0.28 if x else 0.14, 0.24, 1.9, "dark", 0.05)
    for x in (-0.89, 0.89):
        for z in (0.76, 2.44):
            box(x, -0.02, z, 1.66, 0.2, 0.1, "chrome", 0.025)
        for s in (-1, 1):
            tube((x + s * 0.8, -0.1, 0.8), (x + s * 0.55, -0.1, 0.72), 0.02, "dark")
    hazard(0, -0.118, 0.12, 3.9, 0.14, 36)
    box(0, -0.115, 2.82, 3.6, 0.02, 0.07, "amber", 0.004)
    bolts(-0.118, (-1.86, 1.86), (0.45, 1.0, 1.6, 2.2, 2.75), 0.03)


def Pillar():
    cyl(0, 0, 0.12, 0.55, 0.24, "dark", 0.04, v=8)
    cyl(0, 0, 3.0, 0.55, 0.24, "dark", 0.04, v=8)
    cyl(0, 0, 1.56, 0.28, 2.66, "steel", 0.02, v=8)
    for i in range(4):
        a = i * PI / 2
        x, y = math.cos(a) * 0.34, math.sin(a) * 0.34
        box(x, y, 1.56, 0.12, 0.12, 2.66, "dark", 0.025, (0, 0, a))
        box(x * 1.19, y * 1.19, 1.56, 0.012, 0.035, 1.9, "cyan", 0.002, (0, 0, a))
    for z in (0.45, 2.67):
        ring(0, 0, z, 0.41, 0.045, "yellow")
    for z in (1.1, 2.0):
        ring(0, 0, z, 0.36, 0.022, "chrome")


def DoorFrame():
    for s in (-1, 1):
        box(s * 1.45, 0, 1.5, 0.55, 0.45, 3.0, "steel", 0.08)
        box(s * 1.15, 0, 1.4, 0.09, 0.3, 2.6, "dark", 0.02)
        box(s * 1.45, -0.232, 1.5, 0.09, 0.012, 1.9, "amber", 0.003)
        cyl(s * 1.45, -0.24, 2.7, 0.07, 0.05, "red", rot=FRONT)
    box(0, 0, 3.05, 3.55, 0.55, 0.5, "dark", 0.1)
    box(0, -0.285, 3.05, 1.2, 0.02, 0.22, "steel", 0.02)
    box(0, -0.3, 3.05, 0.9, 0.012, 0.07, "green", 0.003)
    box(0, 0, 0.04, 2.4, 0.5, 0.08, "chrome", 0.015)
    hazard(0, -0.258, 0.04, 2.25, 0.07, 24)
    box(1.62, -0.25, 1.25, 0.18, 0.06, 0.3, "dark", 0.02)
    box(1.62, -0.285, 1.32, 0.11, 0.012, 0.09, "cyan", 0.003)


def CeilingLight():
    box(0, 0, 0.55, 2.4, 0.5, 0.14, "steel", 0.04)
    box(0, 0, 0.45, 2.15, 0.34, 0.06, "dark", 0.015)
    for y in (-0.09, 0.09):
        tube((-1.02, y, 0.4), (1.02, y, 0.4), 0.045, "cyan")
    for i in range(6):
        x = -1.0 + i * 0.4
        for y in (-0.19, 0.19):
            box(x, y, 0.38, 0.035, 0.035, 0.13, "chrome", 0.006)
        tube((x, -0.19, 0.325), (x, 0.19, 0.325), 0.012, "chrome")
    for x in (-0.9, 0.9):
        tube((x, 0, 0.6), (x, 0, 1.0), 0.022, "dark")
        cyl(x, 0, 1.0, 0.1, 0.04, "steel")


def DuctCorner():
    for i in range(4):
        box(-1.5 + i * 0.45, 0, 1.0, 0.43, 0.6, 0.5, "steel", 0.025)
        box(-1.28 + i * 0.45, 0, 1.0, 0.05, 0.68, 0.58, "dark", 0.012)
    box(0.33, 0, 1.0, 0.66, 0.66, 0.58, "white", 0.08)
    for i in range(3):
        y = 0.55 + i * 0.45
        box(0.33, y, 1.0, 0.6, 0.43, 0.5, "steel", 0.025)
        box(0.33, y + 0.22, 1.0, 0.68, 0.05, 0.58, "dark", 0.012)
    for k in range(5):
        box(0.33, -0.34, 0.84 + k * 0.08, 0.44, 0.02, 0.03, "rubber", 0.004)
    for x in (-1.3, 0.33):
        for y in (-0.2, 0.2):
            tube((x, y, 1.3), (x, y, 1.75), 0.018, "chrome")


def PipeManifold():
    box(0, 0.25, 1.0, 1.8, 0.08, 1.6, "dark", 0.025)
    for i, (z, m) in enumerate(((0.45, "copper"), (1.0, "steel"), (1.55, "yellow"))):
        tube((-1.05, 0.05, z), (1.05, 0.05, z), 0.11, m)
        for x in (-0.95, -0.35, 0.95):
            ring(x, 0.05, z, 0.115, 0.03, "chrome", SIDE)
            box(x + 0.09, 0.17, z, 0.06, 0.12, 0.28, "steel")
        x = -0.05 + i * 0.3
        tube((x, -0.02, z), (x, -0.2, z), 0.035, "chrome")
        ring(x, -0.21, z, 0.11, 0.018, "red", FRONT)
        for a in (0, PI / 3, 2 * PI / 3):
            tube((x - math.cos(a) * 0.11, -0.21, z - math.sin(a) * 0.11),
                 (x + math.cos(a) * 0.11, -0.21, z + math.sin(a) * 0.11), 0.01, "red")
    for x in (-0.65, 0.65):
        cyl(x, -0.09, 1.0, 0.09, 0.06, "white", rot=FRONT)
        tube((x, -0.125, 1.0), (x + 0.04, -0.125, 1.05), 0.008, "red")


def FloorHatch():
    box(0, 0, 0.05, 2.0, 2.0, 0.1, "steel", 0.025)
    ring(0, 0, 0.11, 0.72, 0.05, "dark")
    cyl(0, 0, 0.12, 0.68, 0.05, "white", 0.012, v=48)
    for a in (PI / 4, 3 * PI / 4):
        box(0, 0, 0.155, 1.2, 0.09, 0.03, "steel", 0.008, (0, 0, a))
    ring(0, 0, 0.2, 0.22, 0.028, "red")
    cyl(0, 0, 0.18, 0.06, 0.07, "chrome")
    for a in (0, PI / 2):
        tube((-math.cos(a) * 0.22, -math.sin(a) * 0.22, 0.2), (math.cos(a) * 0.22, math.sin(a) * 0.22, 0.2), 0.018, "red")
    for i in range(12):
        a = i * PI / 6
        cyl(math.cos(a) * 0.6, math.sin(a) * 0.6, 0.155, 0.028, 0.025, "chrome", v=6)
    for x in (-0.85, 0.85):
        for y in (-0.85, 0.85):
            box(x, y, 0.105, 0.2, 0.2, 0.012, "yellow", 0.003)


def Railing():
    for x in (-1.9, -0.95, 0, 0.95, 1.9):
        box(x, 0, 0.02, 0.18, 0.18, 0.04, "dark")
        cyl(x, 0, 0.57, 0.035, 1.1, "steel")
    tube((-2.0, 0, 1.12), (2.0, 0, 1.12), 0.05, "yellow")
    for x in (-1.425, -0.475, 0.475, 1.425):
        box(x, 0, 0.62, 0.83, 0.02, 0.55, "dark", 0.008)
        box(x, -0.014, 0.62, 0.72, 0.008, 0.035, "cyan", 0.002)
    box(0, 0, 0.14, 3.9, 0.04, 0.12, "steel")


def Ladder():
    for x in (-0.3, 0.3):
        tube((x, 0, 0), (x, 0, 3.2), 0.035, "chrome")
        for z in (0.4, 1.6, 2.8):
            tube((x, 0, z), (x, 0.22, z), 0.025, "dark")
            box(x, 0.23, z, 0.12, 0.03, 0.18, "steel")
    for i in range(11):
        tube((-0.3, 0, 0.25 + i * 0.27), (0.3, 0, 0.25 + i * 0.27), 0.022, "steel")
    for z in (2.0, 2.5, 3.0):
        hose([(-0.3, 0, z), (-0.42, -0.35, z), (0, -0.55, z), (0.42, -0.35, z), (0.3, 0, z)], 0.02, "yellow")
    for x in (-0.3, 0, 0.3):
        tube((x * 1.4, -0.35 if x else -0.55, 2.0), (x * 1.4, -0.35 if x else -0.55, 3.0), 0.012, "yellow")


run("b4", [Stairs, Catwalk, WallPanel, WindowWall, Pillar, DoorFrame, CeilingLight, DuctCorner, PipeManifold,
           FloorHatch, Railing, Ladder])
