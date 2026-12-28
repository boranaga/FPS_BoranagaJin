"""Draw the three inventory icons and synthesize the three sounds. usage: python make_nightvision_files.py <output folder>"""
import math
import os
import sys
import numpy as np
from PIL import Image
from scipy import signal
from scipy.io import wavfile
from nightvision_shapes import build

OUT, SIZE, SS, RATE = sys.argv[1], 256, 3, 48000
os.makedirs(OUT, exist_ok=True)
COLORS = ((82, 88, 78), (42, 44, 46), (60, 200, 95))


def render():
    n = SIZE * SS
    color, depth = np.zeros((n, n, 4)), np.full((n, n), -1e9)
    yaw, tilt = math.radians(-62), math.radians(24)
    # The lenses look at the viewer, who stands at -Y.
    rz = np.array([[math.cos(yaw), -math.sin(yaw), 0], [math.sin(yaw), math.cos(yaw), 0], [0, 0, 1]])
    rx = np.array([[1, 0, 0], [0, math.cos(tilt), -math.sin(tilt)], [0, math.sin(tilt), math.cos(tilt)]])
    turn = rx @ rz
    light, half = np.array([-0.45, -0.7, 0.55]), np.array([-0.25, -0.93, 0.3])
    light, half = light / np.linalg.norm(light), half / np.linalg.norm(half)
    parts = [(np.array(p) @ turn.T, t, s) for p, t, s in build()]
    points = np.vstack([p for p, _, _ in parts])
    low, high = points.min(0), points.max(0)
    scale, middle = n * 0.9 / max(high[0] - low[0], high[2] - low[2]), (low + high) / 2
    for pts, tris, slot in parts:
        for tri in tris:
            a, b, c = pts[list(tri)]
            normal = np.cross(b - a, c - a)
            if normal[1] >= 0 or not normal.any():
                continue
            normal /= np.linalg.norm(normal)
            x = n / 2 + (np.array([a[0], b[0], c[0]]) - middle[0]) * scale
            y = n / 2 - (np.array([a[2], b[2], c[2]]) - middle[2]) * scale
            area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if abs(area) < 1e-9:
                continue
            x0, x1, y0, y1 = int(max(0, x.min())), int(min(n - 1, x.max() + 1)), int(max(0, y.min())), int(min(n - 1, y.max() + 1))
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            v = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area
            w = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area
            z = -(a[1] + v * (b[1] - a[1]) + w * (c[1] - a[1]))
            block = depth[y0:y1 + 1, x0:x1 + 1]
            inside = (v >= -1e-6) & (w >= -1e-6) & (v + w <= 1 + 1e-6) & (z > block)
            rgb = np.array(COLORS[slot]) * (0.4 + 0.8 * max(0.0, normal @ light)) + 100 * max(0.0, normal @ half) ** 20
            block[inside] = z[inside]
            color[y0:y1 + 1, x0:x1 + 1][inside] = (*np.clip(rgb, 0, 255), 255)
    return Image.fromarray(color.astype(np.uint8), "RGBA").resize((SIZE, SIZE), Image.LANCZOS)


icon = np.asarray(render()).astype(float)
gray = icon[..., :3].mean(axis=2, keepdims=True)
for name, tint in (("NightVisionIMG", None), ("LowNightVisionIMG", (1.9, 1.05, 0.25)), ("DepletedNightVisionIMG", (1.9, 0.35, 0.3))):
    x = icon.copy()
    if tint:
        x[..., :3] = np.clip((gray + 25) * tint, 0, 255)
    Image.fromarray(x.astype(np.uint8), "RGBA").save(os.path.join(OUT, name + ".png"))

rng = np.random.default_rng(3)


def click(t, at, gain):
    s = np.clip(t - at, 0, None)
    x = rng.standard_normal(len(t)) * np.exp(-s / 0.003) * 0.6 + np.sin(2 * np.pi * 2100 * s) * np.exp(-s / 0.008) * 0.5
    return gain * x * (t >= at)


def whine(t, start, end, sweep, length):
    f = start + (end - start) * np.clip(t / sweep, 0, 1) ** 0.5
    env = np.clip(t / 0.04, 0, 1) * np.interp(t, [0, length * 0.5, length], [1, 0.6, 0])
    phase = 2 * np.pi * np.cumsum(f) / RATE
    return (np.sin(phase) + 0.25 * np.sin(2 * phase)) * env


def save(name, x, peak_db):
    x = signal.sosfilt(signal.butter(2, 9000, "lowpass", fs=RATE, output="sos"), x)
    x[-480:] *= np.linspace(1, 0, 480)
    wavfile.write(os.path.join(OUT, name + ".wav"), RATE, (x / np.abs(x).max() * 10 ** (peak_db / 20) * 32767).astype(np.int16))


t = np.arange(int(0.9 * RATE)) / RATE
save("SW_NightVision_On", click(t, 0.0, 1.0) + 0.22 * whine(t, 900, 5200, 0.6, 0.9), -9)
t = np.arange(int(0.35 * RATE)) / RATE
save("SW_NightVision_Off", click(t, 0.0, 1.0) + 0.16 * whine(t, 4200, 700, 0.3, 0.33), -10)
t = np.arange(int(0.16 * RATE)) / RATE
save("SW_NightVision_Empty", click(t, 0.0, 1.0) + click(t, 0.07, 0.6), -10)
