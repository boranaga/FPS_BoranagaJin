# Batch 5: small pickups and interactables.  blender -b --factory-startup -P batch5_items.py
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from batch_common import lib, run

box, cyl, sph, ring, tube, hose, hazard, bolts = (lib[n] for n in
    ("box", "cyl", "sph", "ring", "tube", "hose", "hazard", "bolts_front"))
PI = math.pi
FRONT = (PI / 2, 0, 0)
SIDE = (0, PI / 2, 0)


def Keycard():
    box(0, 0, 0.008, 0.16, 0.1, 0.008, "white", 0.003)
    box(0, 0.028, 0.013, 0.15, 0.022, 0.002, "red", 0.001)
    box(-0.04, -0.012, 0.013, 0.035, 0.03, 0.002, "copper", 0.001)
    for i, w in enumerate((0.06, 0.045, 0.055)):
        box(0.01 + w / 2, -0.0 - i * 0.015, 0.013, w, 0.006, 0.001, "dark", 0.0004)


def MedKit():
    box(0, 0, 0.13, 0.46, 0.18, 0.26, "white", 0.03)
    box(0, -0.094, 0.13, 0.11, 0.008, 0.035, "green", 0.002)
    box(0, -0.095, 0.13, 0.035, 0.008, 0.11, "green", 0.002)
    box(0, 0, 0.13, 0.47, 0.19, 0.012, "dark", 0.003)
    for x in (-0.15, 0.15):
        box(x, -0.098, 0.135, 0.04, 0.018, 0.06, "chrome", 0.004)
    hose([(-0.1, 0, 0.26), (-0.08, 0, 0.32), (0.08, 0, 0.32), (0.1, 0, 0.26)], 0.016)


def DataPad():
    box(0, 0, 0.012, 0.3, 0.21, 0.022, "dark", 0.008)
    box(0.012, 0, 0.0245, 0.23, 0.175, 0.003, "glass", 0.001)
    for i, w in enumerate((0.17, 0.11, 0.14, 0.08, 0.16)):
        box(-0.085 + w / 2, 0.06 - i * 0.028, 0.027, w, 0.009, 0.001, "cyan", 0.0004)
    cyl(-0.127, 0, 0.026, 0.011, 0.005, "chrome")
    for y in (-0.085, 0.085):
        box(-0.127, y, 0.026, 0.018, 0.018, 0.006, "rubber", 0.002)


def OxygenCanister():
    cyl(0, 0, 0.15, 0.06, 0.26, "white", 0.015)
    sph(0, 0, 0.28, 0.06, "white", (1, 1, 0.55))
    cyl(0, 0, 0.33, 0.018, 0.05, "chrome")
    box(0, -0.02, 0.36, 0.035, 0.08, 0.022, "red", 0.005)
    ring(0, 0, 0.19, 0.061, 0.008, "cyan")
    ring(0, 0, 0.08, 0.061, 0.006, "dark")
    hose([(0, 0, 0.34), (0.08, 0, 0.36), (0.11, 0, 0.26), (0.09, -0.03, 0.14)], 0.01)
    cyl(0.09, -0.04, 0.12, 0.028, 0.04, "rubber", rot=FRONT)


def EnergyCell():
    cyl(0, 0, 0.14, 0.055, 0.2, "cyan")
    for z in (0.03, 0.25):
        cyl(0, 0, z, 0.08, 0.06, "dark", 0.012, v=8)
    for i in range(4):
        a = i * PI / 2 + PI / 4
        tube((math.cos(a) * 0.066, math.sin(a) * 0.066, 0.05), (math.cos(a) * 0.066, math.sin(a) * 0.066, 0.23), 0.009, "chrome")
    ring(0, 0, 0.14, 0.064, 0.007, "copper")
    cyl(0, 0, 0.295, 0.025, 0.03, "copper")


def WeldingTorch():
    tube((-0.16, 0, 0.14), (0.14, 0, 0.14), 0.045, "yellow")
    tube((0.14, 0, 0.14), (0.24, 0, 0.14), 0.03, "steel")
    tube((0.24, 0, 0.14), (0.33, 0, 0.12), 0.012, "copper")
    sph(0.34, 0, 0.118, 0.015, "cyan")
    box(-0.04, 0, 0.06, 0.06, 0.045, 0.13, "rubber", 0.015, (0, 0.28, 0))
    box(0.012, 0, 0.085, 0.015, 0.02, 0.055, "red", 0.004, (0, 0.28, 0))
    for x in (-0.09, 0.05):
        ring(x, 0, 0.14, 0.047, 0.007, "dark", SIDE)
    cyl(-0.11, 0, 0.21, 0.028, 0.14, "white", rot=SIDE)
    hose([(-0.16, 0, 0.14), (-0.23, 0, 0.11), (-0.24, 0, 0.02)], 0.012)


def HelmetStand():
    cyl(0, 0, 0.03, 0.18, 0.06, "dark", 0.012, v=8)
    cyl(0, 0, 0.18, 0.025, 0.26, "chrome")
    sph(0, 0, 0.46, 0.18, "white")
    sph(0, -0.07, 0.47, 0.13, "glass", (1.05, 0.7, 0.85))
    ring(0, 0, 0.33, 0.12, 0.028, "steel")
    for x in (-0.175, 0.175):
        cyl(x, 0, 0.45, 0.055, 0.035, "dark", rot=SIDE)
        cyl(x * 1.11, 0, 0.45, 0.022, 0.01, "amber", rot=SIDE)
    box(0, -0.02, 0.645, 0.08, 0.09, 0.03, "cyan", 0.008)


def SampleCase():
    box(0, 0, 0.07, 0.6, 0.36, 0.14, "steel", 0.02)
    box(0, 0, 0.145, 0.54, 0.3, 0.012, "rubber", 0.003)
    for i in range(5):
        x = -0.2 + i * 0.1
        cyl(x, 0, 0.19, 0.028, 0.2, "green" if i % 2 else "cyan", rot=FRONT)
        for y in (-0.11, 0.11):
            cyl(x, y, 0.19, 0.035, 0.035, "chrome", rot=FRONT)
    box(0, 0.25, 0.3, 0.6, 0.06, 0.34, "steel", 0.02, (-0.22, 0, 0))
    box(0, 0.215, 0.3, 0.5, 0.012, 0.26, "dark", 0.004, (-0.22, 0, 0))
    hazard(0, -0.188, 0.07, 0.4, 0.05, 8)


def ValveWheel():
    box(0, 0.09, 0.3, 0.3, 0.05, 0.3, "steel", 0.012)
    bolts(0.06, (-0.11, 0.11), (0.19, 0.41), 0.018)
    cyl(0, 0.02, 0.3, 0.05, 0.11, "chrome", rot=FRONT)
    ring(0, -0.05, 0.3, 0.22, 0.026, "red", FRONT)
    for i in range(3):
        a = i * PI / 3
        tube((-math.cos(a) * 0.22, -0.05, 0.3 - math.sin(a) * 0.22),
             (math.cos(a) * 0.22, -0.05, 0.3 + math.sin(a) * 0.22), 0.016, "red")
    cyl(0, -0.07, 0.3, 0.04, 0.05, "yellow", rot=FRONT, v=6)


def BreakerLever():
    box(0, 0.05, 0.35, 0.42, 0.12, 0.62, "steel", 0.03)
    hazard(0, -0.018, 0.61, 0.34, 0.06, 6)
    box(0, -0.018, 0.33, 0.09, 0.012, 0.34, "rubber", 0.004)
    for x in (-0.055, 0.055):
        tube((x, -0.03, 0.33), (x, -0.17, 0.46), 0.014, "chrome")
    tube((-0.09, -0.17, 0.46), (0.09, -0.17, 0.46), 0.028, "red")
    for x, m in ((-0.13, "green"), (0.13, "amber")):
        cyl(x, -0.025, 0.14, 0.028, 0.025, m, rot=FRONT)
    hose([(0, 0.05, 0.66), (0, 0.05, 0.75), (0.1, 0.09, 0.8)], 0.03, "rubber")


def WallTerminal():
    box(0, 0.05, 0.4, 0.66, 0.1, 0.6, "dark", 0.04)
    box(0, -0.005, 0.47, 0.54, 0.012, 0.36, "glass", 0.004)
    for i, w in enumerate((0.36, 0.22, 0.3, 0.14)):
        box(-0.23 + w / 2, -0.014, 0.58 - i * 0.06, w, 0.004, 0.02, "green", 0.001)
    for i in range(8):
        box(-0.2 + (i % 4) * 0.075, -0.02, 0.2 - (i // 4) * 0.06, 0.055, 0.03, 0.04, "steel", 0.008)
    cyl(0.19, -0.025, 0.17, 0.055, 0.04, "red", rot=FRONT)
    ring(0.19, -0.02, 0.17, 0.068, 0.01, "yellow", FRONT)
    bolts(-0.003, (-0.3, 0.3), (0.13, 0.67), 0.014)


def Flare():
    for i, (x, m) in enumerate(((-0.07, "red"), (0, "red"), (0.07, "red"))):
        cyl(x, 0, 0.14, 0.028, 0.24, m)
        cyl(x, 0, 0.275, 0.022, 0.035, "amber" if i == 1 else "white")
        ring(x, 0, 0.05, 0.029, 0.005, "chrome")
    box(0, 0, 0.11, 0.23, 0.072, 0.045, "rubber", 0.01)
    box(0, -0.038, 0.11, 0.06, 0.008, 0.03, "yellow", 0.002)


run("b5", [Keycard, MedKit, DataPad, OxygenCanister, EnergyCell, WeldingTorch, HelmetStand, SampleCase,
           ValveWheel, BreakerLever, WallTerminal, Flare])
