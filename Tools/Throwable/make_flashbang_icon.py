"""Draw the inventory icon of a throwable. usage: python make_flashbang_icon.py <output png> [shape]"""
import math
import sys
import numpy as np
from PIL import Image
from throwable_shapes import build

SIZE, SS = 256, 4
COLORS = {"Grenade": ((70, 80, 45), (95, 98, 95), (200, 160, 30)), "SmokeGrenade": ((95, 95, 60), (120, 122, 120), (225, 225, 220)),
          "Flashbang": ((150, 155, 160), (62, 65, 70), (60, 120, 200)), "Molotov": ((120, 66, 22), (205, 195, 170), (190, 175, 135)),
          "Flare": ((190, 28, 22), (60, 58, 56), (225, 215, 190)),
          "ChemLight": ((60, 215, 90), (205, 215, 205), (205, 215, 205))}


def render(name):
    n = SIZE * SS
    color, depth = np.zeros((n, n, 4)), np.full((n, n), -1e9)
    yaw, roll, tilt = math.radians(-35), math.radians(28), math.radians(14)
    rz = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1]])
    rx = np.array([[1, 0, 0], [0, math.cos(tilt), -math.sin(tilt)], [0, math.sin(tilt), math.cos(tilt)]])
    ry = np.array([[math.cos(roll), 0, math.sin(roll)], [0, 1, 0], [-math.sin(roll), 0, math.cos(roll)]])
    turn = ry @ rx @ rz
    light, half = np.array([-0.45, -0.7, 0.55]), np.array([-0.25, -0.93, 0.3])
    light, half = light / np.linalg.norm(light), half / np.linalg.norm(half)
    parts = [(np.array(p) @ turn.T, t, s) for p, t, s in build(name)]
    everything = np.vstack([p for p, _, _ in parts])
    low, high = everything.min(0), everything.max(0)
    scale, middle = n * 0.88 / max(high[0] - low[0], high[2] - low[2]), (low + high) / 2
    for pts, tris, slot in parts:
        for tri in tris:
            a, b, c = pts[list(tri)]
            normal = np.cross(b - a, c - a)
            if normal[1] >= 0 or not normal.any():
                continue
            normal /= np.linalg.norm(normal)
            x = n / 2 + (np.array([a[0], b[0], c[0]]) - middle[0]) * scale
            y = n / 2 - (np.array([a[2], b[2], c[2]]) - middle[2]) * scale
            x0, x1, y0, y1 = int(max(0, x.min())), int(min(n - 1, x.max() + 1)), int(max(0, y.min())), int(min(n - 1, y.max() + 1))
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if abs(area) < 1e-9:
                continue
            v = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area
            w = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area
            z = -(a[1] + v * (b[1] - a[1]) + w * (c[1] - a[1]))
            block = depth[y0:y1 + 1, x0:x1 + 1]
            inside = (v >= -1e-6) & (w >= -1e-6) & (v + w <= 1 + 1e-6) & (z > block)
            shade = 0.35 + 0.75 * max(0.0, normal @ light)
            rgb = np.clip(np.array(COLORS[name][slot]) * shade + 110 * max(0.0, normal @ half) ** 24, 0, 255)
            block[inside] = z[inside]
            color[y0:y1 + 1, x0:x1 + 1][inside] = (*rgb, 255)
    return Image.fromarray(color.astype(np.uint8), "RGBA").resize((SIZE, SIZE), Image.LANCZOS)


render(sys.argv[2] if len(sys.argv) > 2 else "Flashbang").save(sys.argv[1])
