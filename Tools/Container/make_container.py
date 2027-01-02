# Hollow storage box, its lid and its debris, in the style of the other SpaceProps.
# blender -b --factory-startup -P make_container.py          (writes fbx/ and preview/ next to this file)
# The front is +X, the long side is Y. The origin of the lid is its hinge.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "SpaceProps"))
from batch_common import lib

box, hazard = lib["box"], lib["hazard"]
W, L, H, T = 0.50, 1.00, 0.40, 0.025  # depth (X), length (Y), height without the lid, wall


def side(x, y, m="dark"):
    """One of the four walls."""
    if x:
        return box(x * (W / 2 - T / 2), 0, H / 2 + 0.02, T, L - 0.02, H - 0.04, m, 0.006)
    return box(0, y * (L / 2 - T / 2), H / 2 + 0.02, W - 0.02, T, H - 0.04, m, 0.006)


def ContainerBody():
    box(0, 0, 0.045, W - 0.02, L - 0.02, 0.03, "dark", 0.006)
    for s in (-1, 1):
        side(s, 0)
        side(0, s)
        # rim
        box(s * (W / 2 - 0.015), 0, H - 0.02, 0.04, L, 0.04, "steel", 0.008)
        box(0, s * (L / 2 - 0.015), H - 0.02, W, 0.04, 0.04, "steel", 0.008)
        for t in (-1, 1):
            box(s * (W / 2 - 0.02), t * (L / 2 - 0.04), H / 2, 0.055, 0.1, H, "steel", 0.012)
        # handles
        box(0, s * (L / 2 + 0.012), 0.27, 0.2, 0.03, 0.03, "rubber", 0.01)
    for y in (-0.22, 0.22):
        box(W / 2 + 0.004, y, H - 0.05, 0.02, 0.09, 0.07, "chrome", 0.006)
    box(W / 2, 0, 0.2, 0.012, 0.26, 0.09, "rubber", 0.004)
    box(W / 2 + 0.006, 0, 0.2, 0.008, 0.2, 0.02, "amber", 0.002)


def lid(x, y, z, rot=(0, 0, 0)):
    from mathutils import Euler, Vector
    turn = Euler(rot)

    def part(px, py, pz, *size):
        box(*(Vector((x, y, z)) + turn.to_matrix() @ Vector((px, py, pz))), *size, rot=rot)
    c = W / 2 + 0.005
    part(c, 0, 0.0275, W + 0.02, L + 0.02, 0.05, "steel", 0.014)
    part(c, 0, 0.055, W - 0.1, L - 0.12, 0.02, "dark", 0.008)
    for s in (-1, 1):
        part(c, s * 0.22, 0.03, W + 0.035, 0.07, 0.066, "chrome", 0.008)


def ContainerLid():
    lid(0, 0, 0)


def ContainerBroken():
    # Everything lies flat where it fell, so it needs no physics.
    box(0, 0, 0.02, W - 0.02, L - 0.02, 0.03, "dark", 0.006, (0, 0, 0.06))
    box(0.46, 0.06, 0.018, H - 0.04, L - 0.02, T, "dark", 0.006, (0, 0, 0.18))
    box(-0.48, -0.05, 0.018, H - 0.04, L - 0.02, T, "dark", 0.006, (0, 0, -0.1))
    box(0.06, 0.73, 0.018, W - 0.02, H - 0.04, T, "dark", 0.006, (0, 0, 0.35))
    box(-0.05, -0.74, 0.018, W - 0.02, H - 0.04, T, "dark", 0.006, (0, 0, -0.22))
    for x, y, a in ((0.33, 0.62, 0.9), (-0.36, 0.58, -0.4), (0.36, -0.62, 2.0), (-0.42, -0.72, 0.3)):
        box(x, y, 0.05, H, 0.1, 0.055, "steel", 0.012, (0, 0, a))
    for x, y, a in ((0.2, 0.2, 0.5), (0.62, -0.35, 1.2), (-0.3, 0.3, -0.7)):
        box(x, y, 0.055, 0.6, 0.04, 0.035, "steel", 0.008, (0, 0, a))
    lid(-0.95, 0.25, 0.01, (0, 0, 0.5))


lib["PROPS"] = [ContainerBody, ContainerLid, ContainerBroken]
lib["FBX"] = os.path.join(HERE, "fbx")
lib["PREVIEW"] = os.path.join(HERE, "preview")
lib["main"]()
