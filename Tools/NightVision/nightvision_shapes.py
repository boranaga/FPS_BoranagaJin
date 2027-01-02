"""Placeholder shape of the night vision goggles (three tubes) as plain triangles. Used for the mesh and the icons.

Unit cm, looks along +X, +Z up, lies on z = 0. A part is (points, triangles, slot): 0 body, 1 rubber, 2 lens.
"""
import math
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Throwable"))
from throwable_shapes import can, outward, revolve  # noqa: E402


def aim(part, y, z, yaw):
    """Turns a part that stands on +Z so that it points along +X, turned by yaw degrees."""
    pts, tris, slot = part
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return [(pz * c - py * s, pz * s + py * c + y, -px + z) for px, py, pz in pts], tris, slot


def box(x0, x1, y0, y1, z0, z1, slot):
    pts = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    tris = [(0, 1, 3), (0, 3, 2), (4, 6, 7), (4, 7, 5), (0, 4, 5), (0, 5, 1), (2, 3, 7), (2, 7, 6), (0, 2, 6), (0, 6, 4), (1, 5, 7), (1, 7, 3)]
    return pts, tris, slot


def tube(y, z, yaw):
    return [aim(p, y, z, yaw) for p in (
        can(2.1, -1.0, 6.2, 0), can(2.45, 5.6, 8.2, 0, 0.2), can(1.95, -3.4, -0.8, 1, 0.3),
        revolve([(2.05, 8.15), (1.9, 8.3), (1.0, 8.45)], 2))]


def build():
    parts = tube(0.0, 2.9, 0.0) + tube(5.4, 2.9, 24.0) + tube(-5.4, 2.9, -24.0)
    parts += [box(0.2, 4.2, -6.2, 6.2, 3.4, 5.6, 0), box(0.8, 3.6, -1.5, 1.5, 5.6, 7.4, 1), box(-3.6, -1.6, -7.6, 7.6, 2.2, 3.6, 1)]
    return [outward(p) for p in parts]
