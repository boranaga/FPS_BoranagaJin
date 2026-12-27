# Batch 2: crew quarters, lab and security.  blender -b --factory-startup -P batch2_crew.py
import math, os, sys, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from batch_common import lib, run

box, cyl, sph, ring, tube, hose, hazard, bolts = (lib[n] for n in
    ("box", "cyl", "sph", "ring", "tube", "hose", "hazard", "bolts_front"))
PI = math.pi
FRONT = (PI / 2, 0, 0)


def BunkPod():
    for z in (0.3, 1.45):
        box(0, 0, z, 2.2, 0.95, 0.12, "steel", 0.03)
        box(0.03, -0.02, z + 0.12, 2.0, 0.82, 0.14, "white", 0.06)
        box(-0.75, -0.02, z + 0.24, 0.38, 0.58, 0.11, "steel", 0.05)
        box(0.38, -0.03, z + 0.2, 1.2, 0.86, 0.05, "dark", 0.02)
        box(0, 0.4, z + 0.75, 1.9, 0.03, 0.035, "amber", 0.004)
        box(0, -0.46, z + 0.2, 1.2, 0.04, 0.08, "dark")
    box(0, 0.5, 1.2, 2.3, 0.1, 2.4, "dark", 0.03)
    for x in (-1.15, 1.15):
        box(x, 0, 1.2, 0.1, 1.05, 2.4, "steel", 0.04)
    box(0, 0, 2.42, 2.4, 1.1, 0.12, "steel", 0.04)
    for z in (0.5, 0.8, 1.1, 1.4, 1.7):
        tube((0.72, -0.52, z), (1.02, -0.52, z), 0.022, "chrome")
    for x in (0.72, 1.02):
        tube((x, -0.52, 0.2), (x, -0.52, 1.9), 0.028, "chrome")


def FoodDispenser():
    box(0, 0, 1.0, 1.0, 0.6, 2.0, "steel", 0.06)
    box(0, -0.31, 1.45, 0.82, 0.04, 0.7, "dark", 0.02)
    for r in range(3):
        for k in range(4):
            x, z = -0.3 + k * 0.2, 1.24 + r * 0.21
            cyl(x, -0.35, z, 0.055, 0.12, ("red", "yellow", "white", "copper")[(r + k) % 4])
        box(0, -0.34, 1.15 + r * 0.21, 0.76, 0.06, 0.018, "chrome", 0.003)
    box(-0.16, -0.31, 0.75, 0.42, 0.05, 0.42, "rubber", 0.02)
    cyl(-0.16, -0.36, 0.9, 0.035, 0.09, "chrome")
    cyl(-0.16, -0.36, 0.64, 0.065, 0.14, "white")
    box(-0.16, -0.37, 0.56, 0.4, 0.14, 0.025, "chrome")
    box(0.26, -0.31, 0.85, 0.26, 0.02, 0.18, "cyan", 0.004)
    for i in range(6):
        cyl(0.19 + (i % 3) * 0.07, -0.31, 0.65 - (i // 3) * 0.08, 0.022, 0.025, "amber" if i == 5 else "chrome", rot=FRONT)
    box(0, -0.31, 0.25, 0.8, 0.02, 0.28, "dark")
    for i in range(5):
        box(0, -0.325, 0.16 + i * 0.045, 0.66, 0.01, 0.016, "chrome", 0.002)
    box(0, 0, 2.04, 1.06, 0.66, 0.08, "dark", 0.025)
    box(0, -0.335, 1.9, 0.7, 0.012, 0.08, "green", 0.003)


def DeconShower():
    cyl(0, 0, 0.09, 0.82, 0.18, "dark", 0.04, v=8)
    cyl(0, 0, 2.42, 0.82, 0.2, "dark", 0.04, v=8)
    ring(0, 0, 0.19, 0.5, 0.012, "cyan")
    ring(0, 0, 2.31, 0.5, 0.025, "cyan")
    for x in (-0.65, 0.65):
        box(x, 0, 1.25, 0.16, 0.5, 2.2, "white", 0.06)
        for z in (0.6, 1.1, 1.6, 2.0):
            cyl(x * 0.82, 0, z, 0.05, 0.09, "chrome", rot=(0, PI / 2, 0))
        box(x, -0.262, 1.25, 0.04, 0.012, 1.7, "cyan", 0.003)
        tube((x * 1.15, 0.15, 0.18), (x * 1.15, 0.15, 2.3), 0.045, "copper")
    box(0, 0.55, 1.25, 1.1, 0.1, 2.2, "steel", 0.03)
    hazard(0, -0.76, 0.09, 0.55, 0.11, 7)
    cyl(0, 0, 2.3, 0.2, 0.05, "chrome")


def Treadmill():
    box(0, 0, 0.14, 1.9, 0.75, 0.18, "dark", 0.06)
    box(0.05, 0, 0.24, 1.6, 0.52, 0.03, "rubber", 0.01)
    for y in (-0.32, 0.32):
        box(0.05, y, 0.26, 1.7, 0.08, 0.05, "steel")
        tube((-0.72, y, 0.22), (-0.82, y, 1.25), 0.04, "chrome")
        hose([(-0.82, y, 1.2), (-0.5, y, 1.14), (-0.2, y, 1.1)], 0.028, "rubber")
        hose([(0.1, y * 0.9, 0.95), (0.05, y * 0.55, 1.15), (-0.1, y * 0.35, 1.05)], 0.018, "red")
        tube((0.55, y * 1.25, 0.1), (0.12, y * 0.9, 0.95), 0.025, "steel")
    box(-0.86, 0, 1.33, 0.12, 0.72, 0.28, "steel", 0.04)
    box(-0.795, 0, 1.34, 0.012, 0.46, 0.18, "green", 0.002)


def SpecimenTank():
    random.seed(3)
    cyl(0, 0, 0.22, 0.55, 0.44, "dark", 0.05, v=10)
    cyl(0, 0, 2.0, 0.5, 0.26, "dark", 0.05, v=10)
    cyl(0, 0, 0.47, 0.44, 0.08, "chrome")
    cyl(0, 0, 1.84, 0.44, 0.08, "chrome")
    ring(0, 0, 0.53, 0.33, 0.025, "green")
    ring(0, 0, 1.79, 0.33, 0.025, "green")
    for i in range(4):
        a = i * PI / 2 + PI / 4
        tube((math.cos(a) * 0.4, math.sin(a) * 0.4, 0.5), (math.cos(a) * 0.4, math.sin(a) * 0.4, 1.82), 0.022, "chrome")
    pts = [(0, 0, 0.55)]
    for i in range(1, 9):
        pts.append((math.sin(i * 1.1) * 0.13, math.cos(i * 0.9) * 0.1, 0.55 + i * 0.13))
    hose(pts, 0.04, "leaf")
    for p in pts[2::2]:
        sph(*p, 0.09, "leaf", (1, 0.8, 0.7))
    for _ in range(26):
        sph(random.uniform(-.28, .28), random.uniform(-.28, .28), random.uniform(.6, 1.75), random.uniform(.008, .025), "cyan", seg=8)
    box(0, -0.535, 0.24, 0.3, 0.02, 0.14, "green", 0.004)
    hose([(0.3, 0.3, 2.1), (0.65, 0.3, 2.15), (0.7, 0.3, 0.6), (0.45, 0.3, 0.25)], 0.05)


def RobotArm():
    cyl(0, 0, 0.1, 0.5, 0.2, "dark", 0.04, v=8)
    hazard(0, -0.475, 0.1, 0.34, 0.1, 5)
    cyl(0, 0, 0.3, 0.3, 0.22, "yellow", 0.04)
    a, b, c, d = (0, 0, 0.55), (-0.3, 0, 1.35), (0.45, 0, 1.75), (0.8, 0, 1.35)
    for p, q, r in ((a, b, 0.12), (b, c, 0.095), (c, d, 0.065)):
        tube(p, q, r, "yellow")
        for s in (-1, 1):
            tube((p[0], s * r * 1.25, p[2]), (q[0], s * r * 1.25, q[2]), 0.018, "chrome")
    for p, r in ((a, 0.19), (b, 0.16), (c, 0.12), (d, 0.085)):
        cyl(*p, r, r * 2.1, "dark", 0.02, rot=FRONT)
        cyl(p[0], -r * 1.1, p[2], r * 0.45, 0.03, "chrome", rot=FRONT, v=6)
    box(0.8, 0, 1.22, 0.2, 0.14, 0.08, "steel")
    for s in (-1, 1):
        hose([(0.8 + s * 0.08, 0, 1.2), (0.8 + s * 0.14, 0, 1.08), (0.8 + s * 0.05, 0, 0.96)], 0.024, "chrome")
    hose([(-0.05, 0.2, 0.6), (-0.45, 0.2, 1.2), (-0.25, 0.2, 1.55), (0.4, 0.17, 1.9), (0.75, 0.12, 1.5)], 0.03)


def Printer3D():
    box(0, 0, 0.3, 1.1, 0.85, 0.6, "steel", 0.05)
    for x in (-0.5, 0.5):
        for y in (-0.37, 0.37):
            box(x, y, 1.1, 0.08, 0.08, 1.05, "dark")
    box(0, 0, 1.65, 1.1, 0.85, 0.14, "steel", 0.04)
    box(0, 0.4, 1.1, 0.94, 0.03, 1.0, "dark")
    box(0, 0, 0.63, 0.8, 0.62, 0.035, "chrome")
    for i in range(9):
        cyl(0, 0, 0.66 + i * 0.028, 0.15 - 0.007 * abs(i - 3), 0.026, "copper", 0.004, v=8)
    tube((-0.48, 0, 1.2), (0.48, 0, 1.2), 0.025, "chrome")
    box(0.06, 0, 1.16, 0.2, 0.18, 0.17, "yellow", 0.03)
    cyl(0.06, 0, 1.01, 0.06, 0.13, "copper", r2=0.012, rot=(PI, 0, 0))
    box(0, 0, 1.565, 0.8, 0.06, 0.02, "cyan", 0.004)
    box(-0.22, -0.432, 0.36, 0.4, 0.012, 0.2, "cyan", 0.004)
    for i in range(3):
        cyl(0.14 + i * 0.12, -0.43, 0.36, 0.035, 0.035, "chrome", rot=FRONT)
    ring(0.66, 0, 1.3, 0.16, 0.07, "red", (0, PI / 2, 0))
    tube((0.53, 0, 1.3), (0.72, 0, 1.3), 0.04, "dark")


def Telescope():
    cyl(0, 0, 0.06, 0.6, 0.12, "dark", 0.03, v=8)
    for i in range(3):
        a = i * 2 * PI / 3 + PI / 2
        tube((math.cos(a) * 0.5, math.sin(a) * 0.5, 0.11), (0, 0, 1.0), 0.04, "steel")
    cyl(0, 0, 1.05, 0.11, 0.16, "dark")
    d = (0.82, 0, 0.57)
    base = (0, 0, 1.35)
    at = lambda t: (base[0] + d[0] * t, 0, base[2] + d[2] * t)
    tube((0, 0, 1.1), base, 0.06, "chrome")
    tube(at(-0.55), at(0.6), 0.16, "white")
    tube(at(0.55), at(0.85), 0.19, "dark")
    tube(at(-0.72), at(-0.55), 0.09, "dark")
    tube(at(-0.86), at(-0.72), 0.045, "chrome")
    for t in (-0.4, 0.1, 0.45):
        tube(at(t), at(t + 0.05), 0.172, "copper")
    tube((-0.2, -0.22, 1.38), (0.28, -0.22, 1.71), 0.045, "dark")
    sph(*at(0.84), 0.15, "glass", (0.35, 1, 1))
    cyl(0, -0.2, 1.35, 0.09, 0.06, "yellow", rot=FRONT)


def PowerCellDock():
    box(0, 0, 0.12, 1.5, 0.6, 0.24, "dark", 0.05)
    box(0, 0.22, 0.85, 1.5, 0.14, 1.25, "steel", 0.035)
    for i in range(4):
        x = -0.525 + i * 0.35
        cyl(x, -0.02, 0.62, 0.12, 0.62, "dark", 0.02)
        for k in range(5):
            ring(x, -0.02, 0.44 + k * 0.09, 0.122, 0.014, "green" if k < 5 - i else "rubber")
        cyl(x, -0.02, 0.98, 0.075, 0.09, "copper")
        box(x, -0.02, 0.29, 0.29, 0.29, 0.1, "steel", 0.025)
        hose([(x, -0.02, 1.02), (x, 0.0, 1.18), (x, 0.17, 1.22)], 0.024, "red" if i % 2 else "rubber")
        box(x, 0.145, 1.35, 0.2, 0.012, 0.08, "amber" if i > 1 else "green", 0.003)
    box(0, 0.19, 1.52, 1.56, 0.22, 0.1, "dark", 0.03)
    hazard(0, -0.308, 0.12, 1.35, 0.12, 14)


def CeilingTurret():
    box(0, 0, 1.55, 0.8, 0.8, 0.12, "steel", 0.04)
    for x in (-0.3, 0.3):
        for y in (-0.3, 0.3):
            cyl(x, y, 1.48, 0.035, 0.04, "chrome", v=6)
    cyl(0, 0, 1.34, 0.18, 0.3, "dark")
    ring(0, 0, 1.2, 0.2, 0.03, "yellow")
    sph(0, 0, 0.98, 0.3, "white", (1, 1, 0.85))
    for x in (-0.34, 0.34):
        box(x, 0, 0.98, 0.13, 0.3, 0.3, "dark", 0.05)
        for z in (0.93, 1.03):
            tube((x, -0.1, z), (x, -0.62, z), 0.032, "steel")
            tube((x, -0.54, z), (x, -0.66, z), 0.044, "dark")
    cyl(0, -0.28, 0.95, 0.1, 0.08, "dark", rot=FRONT)
    sph(0, -0.315, 0.95, 0.06, "amber")
    ring(0, -0.325, 0.95, 0.085, 0.012, "red", FRONT)


def FireStation():
    box(0, 0.12, 1.0, 1.1, 0.1, 1.7, "red", 0.03)
    hazard(0, 0.062, 1.76, 0.95, 0.1, 10)
    for x in (-0.3, 0.02):
        cyl(x, -0.05, 0.75, 0.12, 0.72, "red", 0.04)
        sph(x, -0.05, 1.11, 0.12, "red", (1, 1, 0.55))
        cyl(x, -0.05, 1.21, 0.03, 0.08, "chrome")
        box(x + 0.03, -0.05, 1.27, 0.12, 0.035, 0.025, "dark")
        ring(x, -0.05, 0.8, 0.122, 0.012, "chrome")
        hose([(x - 0.02, -0.06, 1.2), (x - 0.16, -0.1, 1.05), (x - 0.13, -0.15, 0.7)], 0.02)
        box(x, -0.02, 0.35, 0.28, 0.24, 0.05, "steel")
    for r in (0.09, 0.14, 0.19):
        ring(0.34, 0.03, 0.85, r, 0.025, "rubber", FRONT)
    cyl(0.34, 0.02, 0.85, 0.05, 0.12, "chrome", rot=FRONT)
    box(0.3, 0.04, 1.4, 0.3, 0.06, 0.22, "white", 0.02)
    cyl(0.3, -0.01, 1.4, 0.06, 0.04, "red", rot=FRONT)
    sph(0, 0.1, 1.93, 0.08, "amber")


def InfoKiosk():
    cyl(0, 0, 0.05, 0.4, 0.1, "dark", 0.03, v=8)
    box(0, 0.03, 0.62, 0.24, 0.16, 1.1, "steel", 0.05)
    o = box(0, -0.03, 1.38, 0.82, 0.09, 0.56, "dark", 0.035, (-0.32, 0, 0))
    box(0, -0.077, 1.395, 0.72, 0.012, 0.46, "glass", 0.003, (-0.32, 0, 0))
    for i, w in enumerate((0.5, 0.34, 0.42, 0.22)):
        z = 1.53 - i * 0.09
        box(-0.3 + w / 2, -0.09 + (z - 1.395) * 0.331, z, w, 0.006, 0.025, "cyan", 0.001, (-0.32, 0, 0))
    box(0, -0.17, 1.0, 0.6, 0.26, 0.05, "steel", 0.015, (0.25, 0, 0))
    for i in range(18):
        box(-0.2 + (i % 6) * 0.08, -0.24 + (i // 6) * 0.065, 1.015 + (i // 6) * 0.017, 0.055, 0.045, 0.02,
            "chrome", 0.005, (0.25, 0, 0))
    box(0, -0.052, 0.62, 0.03, 0.01, 0.8, "cyan", 0.002)


run("b2", [BunkPod, FoodDispenser, DeconShower, Treadmill, SpecimenTank, RobotArm, Printer3D, Telescope,
           PowerCellDock, CeilingTurret, FireStation, InfoKiosk])
