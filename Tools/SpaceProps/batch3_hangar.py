# Batch 3: hangar, engineering and exterior.  blender -b --factory-startup -P batch3_hangar.py
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from batch_common import lib, run

box, cyl, sph, ring, tube, hose, hazard, bolts = (lib[n] for n in
    ("box", "cyl", "sph", "ring", "tube", "hose", "hazard", "bolts_front"))
PI = math.pi
FRONT = (PI / 2, 0, 0)
SIDE = (0, PI / 2, 0)


def EscapePod():
    cyl(0, 0, 1.0, 0.75, 1.2, "white", 0.05, rot=SIDE, v=16)
    cyl(-0.85, 0, 1.0, 0.75, 0.5, "steel", 0.04, rot=(0, -PI / 2, 0), v=16, r2=0.35)
    cyl(0.85, 0, 1.0, 0.75, 0.5, "dark", 0.04, rot=SIDE, v=16, r2=0.55)
    for x in (-0.6, 0.6):
        ring(x, 0, 1.0, 0.76, 0.035, "dark", SIDE)
    cyl(0, -0.74, 1.08, 0.34, 0.09, "steel", 0.02, rot=FRONT)
    cyl(0, -0.8, 1.08, 0.23, 0.05, "glass", rot=FRONT)
    ring(0, -0.79, 1.08, 0.26, 0.03, "chrome", FRONT)
    hazard(0, -0.745, 0.62, 0.8, 0.09, 9)
    for y in (-0.25, 0.25):
        cyl(1.16, y, 1.0, 0.17, 0.25, "copper", rot=SIDE, r2=0.22)
        cyl(1.27, y, 1.0, 0.13, 0.04, "amber", rot=SIDE)
    for x in (-0.55, 0.55):
        for y in (-0.55, 0.55):
            tube((x, y * 0.75, 0.55), (x * 1.15, y * 1.1, 0.07), 0.055, "chrome")
            cyl(x * 1.15, y * 1.1, 0.04, 0.13, 0.08, "dark")


def SolarArray():
    cyl(0, 0, 0.07, 0.45, 0.14, "dark", 0.03, v=8)
    cyl(0, 0, 0.8, 0.08, 1.4, "steel")
    cyl(0, 0, 1.5, 0.14, 0.34, "yellow", rot=SIDE)
    tube((-1.75, 0, 1.5), (1.75, 0, 1.5), 0.045, "chrome")
    t = (0.55, 0, 0)
    for s in (-1, 1):
        cx = s * 1.0
        box(cx, 0, 1.5, 1.45, 0.95, 0.05, "steel", 0.012, t)
        for i in range(5):
            for j in range(3):
                dy = -0.3 + j * 0.3
                box(cx - 0.56 + i * 0.28, dy * math.cos(0.55) - 0.032 * math.sin(0.55),
                    1.5 + dy * math.sin(0.55) + 0.032 * math.cos(0.55), 0.25, 0.27, 0.012, "glass", 0.003, t)


def CargoLoader():
    box(0, 0, 0.4, 1.5, 0.9, 0.35, "yellow", 0.08)
    hazard(0, -0.458, 0.3, 1.2, 0.1, 12)
    for x in (-0.55, 0.55):
        for y in (-0.5, 0.5):
            cyl(x, y, 0.24, 0.24, 0.16, "rubber", 0.04, rot=FRONT)
            cyl(x, y * 1.18, 0.24, 0.11, 0.03, "chrome", rot=FRONT, v=8)
    box(0.35, 0, 0.82, 0.6, 0.75, 0.5, "steel", 0.1)
    box(0.67, 0, 0.9, 0.02, 0.55, 0.22, "glass", 0.008)
    for x, z in ((0.1, 1.7), (0.6, 1.7)):
        for y in (-0.33, 0.33):
            tube((x, y, 1.0), (x, y, z), 0.03, "dark")
    box(0.35, 0, 1.73, 0.65, 0.8, 0.06, "yellow", 0.02)
    sph(0.35, 0, 1.82, 0.07, "amber")
    for y in (-0.28, 0.28):
        box(-0.79, y, 0.95, 0.07, 0.1, 1.5, "dark")
        box(-1.18, y, 0.46, 0.75, 0.14, 0.05, "steel")
    for z in (0.55, 1.05, 1.6):
        box(-0.79, 0, z, 0.06, 0.66, 0.08, "chrome")


def ServiceRobot():
    for x in (-0.32, 0.32):
        box(x, 0, 0.17, 0.24, 0.8, 0.34, "rubber", 0.15)
        for y in (-0.24, 0, 0.24):
            cyl(x * 1.4, y, 0.17, 0.09, 0.03, "chrome", rot=SIDE, v=8)
    box(0, 0, 0.38, 0.55, 0.55, 0.16, "dark", 0.04)
    cyl(0, 0, 0.55, 0.1, 0.22, "chrome")
    box(0, 0, 0.92, 0.66, 0.44, 0.55, "white", 0.13)
    box(0, -0.23, 0.95, 0.34, 0.02, 0.24, "dark")
    for i, m in enumerate(("green", "cyan", "amber")):
        box(-0.09 + i * 0.09, -0.245, 0.98, 0.055, 0.008, 0.055, m, 0.003)
    cyl(0, 0, 1.25, 0.06, 0.14, "dark")
    box(0, 0, 1.45, 0.48, 0.34, 0.28, "steel", 0.11)
    for x in (-0.11, 0.11):
        cyl(x, -0.18, 1.47, 0.07, 0.06, "dark", rot=FRONT)
        sph(x, -0.21, 1.47, 0.043, "cyan", (1, 0.5, 1))
    for s in (-1, 1):
        p = ((s * 0.4, 0, 1.08), (s * 0.55, -0.02, 0.76), (s * 0.45, -0.34, 0.7))
        hose(list(p), 0.05, "steel")
        for q in p:
            sph(*q, 0.082, "dark")
        for d in (-1, 1):
            hose([p[2], (p[2][0] + d * 0.08, -0.43, 0.7), (p[2][0] + d * 0.035, -0.52, 0.7)], 0.02, "chrome")


def WaterRecycler():
    box(0, 0, 0.09, 1.7, 0.75, 0.18, "dark", 0.04)
    for x, h, m in ((-0.52, 1.4, "steel"), (0.05, 1.7, "white")):
        cyl(x, 0, 0.18 + h / 2, 0.25, h, m, 0.07)
        for k in range(3):
            ring(x, 0, 0.42 + k * h * 0.34, 0.253, 0.02, "dark")
        sph(x, 0, 0.18 + h, 0.2, m, (1, 1, 0.45))
    box(0.6, 0, 0.55, 0.42, 0.5, 0.74, "steel", 0.05)
    box(0.6, -0.258, 0.66, 0.28, 0.012, 0.16, "cyan", 0.003)
    for i, z in enumerate((0.42, 0.3)):
        cyl(0.52 + i * 0.15, -0.265, z, 0.05, 0.03, "chrome", rot=FRONT)
    cyl(0.05, -0.245, 1.05, 0.07, 0.04, "cyan", rot=FRONT)
    ring(0.05, -0.265, 1.05, 0.085, 0.015, "chrome", FRONT)
    hose([(-0.52, 0, 1.66), (-0.52, 0, 1.96), (0.05, 0, 2.14), (0.05, 0, 1.96)], 0.05, "copper")
    hose([(0.28, 0, 1.6), (0.6, 0, 1.6), (0.6, 0, 0.92)], 0.04, "copper")
    ring(0.6, -0.1, 1.3, 0.09, 0.016, "red", FRONT)
    tube((0.6, -0.1, 1.3), (0.6, 0, 1.3), 0.015, "chrome")


def Thruster():
    for x in (-0.55, 0.55):
        box(x, 0, 0.3, 0.16, 0.9, 0.6, "dark", 0.04)
        box(x, 0, 0.66, 0.22, 0.4, 0.14, "steel")
    cyl(0, 0.25, 0.85, 0.48, 0.8, "steel", 0.06, rot=FRONT, v=20)
    for y in (0.0, 0.25, 0.5):
        ring(0, y, 0.85, 0.49, 0.03, "copper", FRONT)
    cyl(0, -0.45, 0.85, 0.58, 0.62, "dark", 0.02, rot=FRONT, r2=0.34)
    ring(0, -0.76, 0.85, 0.57, 0.04, "chrome", FRONT)
    cyl(0, -0.765, 0.85, 0.45, 0.012, "cyan", rot=FRONT)
    cyl(0, -0.78, 0.85, 0.2, 0.012, "white", rot=FRONT)
    for i in range(8):
        a = i * PI / 4
        hose([(math.cos(a) * 0.3, 0.68, 0.85 + math.sin(a) * 0.3), (math.cos(a) * 0.54, 0.45, 0.85 + math.sin(a) * 0.54),
              (math.cos(a) * 0.47, -0.2, 0.85 + math.sin(a) * 0.47)], 0.028, "chrome")
    sph(0, 0.66, 0.85, 0.3, "dark", (1, 0.6, 1))


def Centrifuge():
    box(0, 0, 0.45, 1.0, 1.0, 0.9, "white", 0.12)
    cyl(0, 0, 0.94, 0.46, 0.1, "steel", 0.025)
    cyl(0, 0, 1.0, 0.4, 0.02, "dark")
    for i in range(10):
        a = i * PI / 5
        tube((math.cos(a) * 0.15, math.sin(a) * 0.15, 1.04), (math.cos(a) * 0.34, math.sin(a) * 0.34, 1.01), 0.038,
             ("red", "cyan", "green")[i % 3])
    cyl(0, 0, 1.06, 0.11, 0.1, "chrome")
    ring(0, 0, 1.0, 0.42, 0.03, "chrome")
    tube((-0.34, 0.44, 0.98), (0.34, 0.44, 0.98), 0.028, "dark")
    ring(0, 0.62, 1.34, 0.42, 0.035, "steel", (1.95, 0, 0))
    cyl(0, 0.62, 1.34, 0.4, 0.015, "glass", rot=(1.95, 0, 0))
    box(-0.15, -0.508, 0.6, 0.4, 0.015, 0.18, "green", 0.004)
    for i in range(2):
        cyl(0.18 + i * 0.15, -0.51, 0.6, 0.05, 0.04, "chrome", rot=FRONT)
    hazard(0, -0.508, 0.18, 0.75, 0.09, 8)


def ToolCart():
    box(0, 0, 0.55, 1.0, 0.55, 0.72, "red", 0.035)
    for i, z in enumerate((0.3, 0.45, 0.58, 0.71, 0.83)):
        box(0, -0.282, z, 0.9, 0.015, 0.11, "red", 0.005)
        tube((-0.32, -0.305, z + 0.025), (0.32, -0.305, z + 0.025), 0.014, "chrome")
    for x in (-0.43, 0.43):
        for y in (-0.21, 0.21):
            cyl(x, y, 0.09, 0.085, 0.06, "rubber", rot=FRONT)
            box(x, y, 0.17, 0.08, 0.08, 0.05, "steel")
    box(0, 0, 0.935, 1.04, 0.59, 0.035, "steel")
    hose([(0.52, -0.2, 0.75), (0.63, -0.2, 0.85), (0.63, 0.2, 0.85), (0.52, 0.2, 0.75)], 0.022, "chrome")
    tube((-0.35, -0.1, 0.98), (0.0, 0.02, 0.98), 0.018, "chrome")
    ring(0.03, 0.03, 0.98, 0.038, 0.014, "chrome")
    box(0.22, -0.05, 1.0, 0.26, 0.09, 0.08, "yellow", 0.025)
    cyl(0.39, -0.05, 1.0, 0.014, 0.12, "dark", rot=SIDE)
    for i in range(3):
        cyl(-0.32 + i * 0.11, 0.17, 1.02, 0.04, 0.13, ("cyan", "copper", "white")[i])


def BeaconPost():
    cyl(0, 0, 0.06, 0.3, 0.12, "dark", 0.025, v=8)
    cyl(0, 0, 0.75, 0.06, 1.3, "yellow")
    for z in (0.35, 0.65, 0.95):
        cyl(0, 0, z, 0.063, 0.12, "rubber", 0.003)
    cyl(0, 0, 1.43, 0.13, 0.09, "dark")
    cyl(0, 0, 1.56, 0.1, 0.17, "amber")
    for i in range(4):
        a = i * PI / 2 + PI / 4
        tube((math.cos(a) * 0.12, math.sin(a) * 0.12, 1.46), (math.cos(a) * 0.12, math.sin(a) * 0.12, 1.68), 0.01, "chrome")
    cyl(0, 0, 1.69, 0.14, 0.05, "dark")
    for k in range(3):
        ring(0, -0.11, 1.2, 0.02 + k * 0.022, 0.006, "rubber", FRONT)
    box(0, -0.085, 1.2, 0.17, 0.05, 0.17, "steel", 0.02)


def CameraDome():
    box(0, 0.25, 1.1, 0.4, 0.06, 0.45, "steel", 0.03)
    bolts(0.21, (-0.14, 0.14), (0.93, 1.27), 0.02)
    hose([(0, 0.22, 1.1), (0, 0.0, 1.2), (0, -0.25, 1.18)], 0.045, "dark")
    cyl(0, -0.25, 1.12, 0.2, 0.12, "white", 0.03)
    sph(0, -0.25, 1.04, 0.17, "glass", (1, 1, 0.85))
    cyl(0, -0.4, 1.02, 0.06, 0.06, "dark", rot=FRONT)
    sph(0, -0.435, 1.02, 0.028, "red")
    ring(0, -0.25, 1.06, 0.195, 0.012, "chrome")
    cyl(0.14, -0.39, 1.12, 0.014, 0.02, "green", rot=FRONT)
    hose([(0.12, 0.22, 0.92), (0.2, 0.15, 0.75), (0.1, 0.25, 0.65)], 0.015)


def Satellite():
    box(0, 0, 1.1, 0.6, 0.6, 0.75, "copper", 0.05)
    box(0, 0, 1.52, 0.66, 0.66, 0.08, "steel", 0.02)
    box(0, 0, 0.68, 0.66, 0.66, 0.08, "steel", 0.02)
    cyl(0, 0, 0.34, 0.1, 0.6, "dark")
    cyl(0, 0, 0.05, 0.4, 0.1, "dark", 0.025, v=8)
    for s in (-1, 1):
        tube((s * 0.3, 0, 1.1), (s * 0.55, 0, 1.1), 0.03, "chrome")
        box(s * 1.05, 0, 1.1, 1.0, 0.035, 0.55, "steel")
        for i in range(4):
            for j in range(2):
                box(s * 1.05 - 0.36 + i * 0.24, -0.024, 0.97 + j * 0.26, 0.21, 0.012, 0.23, "glass", 0.003)
    cyl(0, -0.33, 1.15, 0.16, 0.07, "white", rot=FRONT, r2=0.08)
    sph(0, -0.37, 1.15, 0.035, "amber")
    for x, h in ((-0.18, 0.5), (0.15, 0.32)):
        tube((x, 0.1, 1.55), (x, 0.1, 1.55 + h), 0.012, "chrome")
        sph(x, 0.1, 1.56 + h, 0.025, "red")


def DockingClamp():
    box(0, 0, 0.14, 1.4, 1.0, 0.28, "dark", 0.06)
    hazard(0, -0.508, 0.14, 1.2, 0.12, 12)
    cyl(0, 0, 0.4, 0.34, 0.24, "steel", 0.04, v=12)
    for s in (-1, 1):
        cyl(s * 0.48, 0, 0.42, 0.13, 0.55, "steel", rot=FRONT)
        tube((s * 0.48, 0, 0.42), (s * 0.66, 0, 1.15), 0.11, "yellow")
        cyl(s * 0.66, 0, 1.15, 0.13, 0.34, "dark", rot=FRONT)
        tube((s * 0.66, 0, 1.15), (s * 0.3, 0, 1.55), 0.085, "yellow")
        box(s * 0.27, 0, 1.56, 0.14, 0.3, 0.22, "rubber", 0.04)
        tube((s * 0.2, -0.15, 0.48), (s * 0.59, -0.15, 0.92), 0.05, "chrome")
        tube((s * 0.2, -0.15, 0.48), (s * 0.4, -0.15, 0.71), 0.07, "dark")
    ring(0, 0, 0.55, 0.22, 0.03, "amber")


run("b3", [EscapePod, SolarArray, CargoLoader, ServiceRobot, WaterRecycler, Thruster, Centrifuge, ToolCart,
           BeaconPost, CameraDome, Satellite, DockingClamp])
