"""Models the gas mask and draws its inventory icons. usage: python make_gasmask_files.py <output folder>

Writes gasmask.json (one triangle mesh per material, read by create_gasmask_assets.py), GasMaskIMG.png and DepletedGasMaskIMG.png.
The soft parts are a signed distance field, the round and flat parts are turned on a lathe. Unit cm: the face looks along +X, +Y is one cheek, +Z is the top of the head.
"""
import json
import math
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage, sparse
from skimage.measure import marching_cubes

OUT = sys.argv[1]
VOXEL = 0.15
LOW, HIGH = np.array([-5.0, -12.0, -14.5]), np.array([14.5, 12.0, 15.0])
X, Y, Z = np.meshgrid(*[np.arange(a, b, VOXEL, dtype=np.float32) for a, b in zip(LOW, HIGH)], indexing="ij")
S = np.abs(Y)  # The mask is symmetrical.


def union(*d):
    return np.minimum.reduce(d)


def cut(*d):
    return np.maximum.reduce(d)


def soft(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def soft_cut(a, b, k):
    return -soft(-a, -b, k)


def ellipsoid(c, r, y=None):
    p = [(X - c[0]) / r[0], ((S if y is None else y) - c[1]) / r[1], (Z - c[2]) / r[2]]
    k0 = np.sqrt(sum(q * q for q in p)) + 1e-6
    k1 = np.sqrt(sum((q / s) ** 2 for q, s in zip(p, r))) + 1e-6
    return k0 * (k0 - 1) / k1


def rounded_box(u, v, half_u, half_v, r):
    a, b = np.abs(u) - half_u + r, np.abs(v) - half_v + r
    return np.hypot(np.maximum(a, 0), np.maximum(b, 0)) + np.minimum(np.maximum(a, b), 0) - r


def frame(origin, axis, up=(0, 0, 1)):
    """Coordinates (along the axis, side, up) around origin. Uses the mirrored Y."""
    a = np.array(axis, float) / np.linalg.norm(axis)
    side = np.cross(up, a)
    side /= np.linalg.norm(side)
    top = np.cross(a, side)
    d = (X - origin[0], S - origin[1], Z - origin[2])
    return [sum(q * float(n) for q, n in zip(d, e)) for e in (a, side, top)]


def cylinder(f, radius, h0, h1, r=0.15):
    q = np.hypot(f[1], f[2]) - radius + r, np.abs(f[0] - (h0 + h1) / 2) - (h1 - h0) / 2 + r
    return np.hypot(np.maximum(q[0], 0), np.maximum(q[1], 0)) + np.minimum(np.maximum(*q), 0) - r


def strap(points, normals, width, thick):
    """Flat band through points."""
    result = np.full(X.shape, 1e3, np.float32)
    for a, b, n in zip(points[:-1], points[1:], normals):
        a, b = np.array(a, float), np.array(b, float)
        t = (b - a) / np.linalg.norm(b - a)
        n = np.array(n, float) - np.dot(n, t) * t
        n /= np.linalg.norm(n)
        w, m = np.cross(n, t), (a + b) / 2
        d = (X - m[0], S - m[1], Z - m[2])
        u, v, h = [sum(q * float(c) for q, c in zip(d, e)) for e in (t, w, n)]
        half = np.linalg.norm(b - a) / 2 + 0.12
        q = np.abs(u) - half, np.abs(v) - width / 2, np.abs(h) - thick / 2
        result = np.minimum(result, np.sqrt(sum(np.maximum(c, 0) ** 2 for c in q)) + np.minimum(np.maximum.reduce(q), 0) - 0.05)
    return result


# --- face: a head shape that gets narrow at the chin, with a cup over nose and mouth
narrow = 1 - 0.22 * np.clip((-Z - 0.5) / 9, 0, 1) ** 1.3
head = ellipsoid((0, 0, 1), (9.2, 8.0, 11.2), S / narrow)
cup = ellipsoid((5.6, 0, -6.0), (5.2, 4.9, 4.7))
face = soft(head, cup, 1.6)
rim = 0.4 + 0.012 * (Z - 1) ** 2  # The edge that touches the skin runs back at forehead and chin.
back = rim - X

# --- the panoramic visor, seen from the front
half_width = 6.1 + 0.07 * (Z - 3.5)
opening = rounded_box(S, Z - 3.6, half_width, 4.7, 2.0)
front = 2.0 - X
glass = cut(np.abs(face + 0.1) - 0.3, opening - 0.2, front)
bezel = cut(soft_cut(np.abs(face - 0.2) - 0.65, np.abs(opening - 0.35) - 0.6, 0.35), front)
rubber = cut(np.abs(face) - 0.32, -opening, back)
seal = soft_cut(np.abs(face) - 0.6, np.abs(X - rim) - 0.55, 0.4)
brow = cut(soft_cut(np.abs(face - 0.1) - 0.5, np.abs(rounded_box(S, Z - 3.6, half_width + 1.5, 6.1, 2.6)) - 0.28, 0.3), front - 0.8)

# --- speaking diaphragm on the front of the cup, one filter canister on each cheek: (origin, axis)
VOICE = ((10.5, 0, -6.5), (1, 0, -0.18))
CAN = ((6.6, 3.6, -6.6), (0.62, 1.0, -0.12))
voice_seat = cylinder(frame(*VOICE), 2.95, -2.5, 0.35, 0.3)
socket = cylinder(frame(*CAN), 2.2, -1.0, 1.6, 0.2)


def lathe(place, profile, steps=48):
    """Closed ring profile (radius, height) turned around the axis. Every step has its own points, so its edges stay sharp."""
    pts, tris = [], []
    for (r0, h0), (r1, h1) in zip(profile, profile[1:]):
        base = len(pts)
        for i in range(steps):
            a = 2 * math.pi * i / steps
            pts += [(h, r * math.cos(a), r * math.sin(a)) for r, h in ((r0, h0), (r1, h1))]
        for i in range(steps):
            a, b = base + 2 * i, base + 2 * ((i + 1) % steps)
            tris += [(a, b, b + 1), (a, b + 1, a + 1)]
    return put(place, pts, tris)


def slab(place, size, at):
    pts = [[a + s * h for a, h, s in zip(at, size, signs)] for signs in np.ndindex(2, 2, 2) for signs in [np.array(signs) * 2 - 1]]
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    pts, tris = [pts[i] for f in faces for i in f], [t for k in range(6) for t in ((4 * k, 4 * k + 1, 4 * k + 2), (4 * k, 4 * k + 2, 4 * k + 3))]
    return put(place, pts, tris)


def put(place, pts, tris):
    """(along the axis, side, up) to mask space."""
    a = np.array(place[1], float) / np.linalg.norm(place[1])
    side = np.cross((0, 0, 1), a)
    side /= np.linalg.norm(side)
    return np.array(pts) @ np.array([a, side, np.cross(a, side)]) + np.array(place[0]), np.array(tris)


def both(part):
    return [part, (part[0] * (1, -1, 1), part[1][:, ::-1])]


can_profile = [(0, 1.4), (2.75, 1.4), (3.0, 1.65)]
for i in range(4):
    h = 2.75 + i * 0.75
    can_profile += [(3.0, h), (3.2, h + 0.1), (3.2, h + 0.4), (3.0, h + 0.5)]
can_profile += [(3.0, 5.7), (2.8, 5.95), (2.5, 5.95), (2.4, 5.6), (0, 5.6)]
LATHE = {
    "Filter": both(lathe(CAN, can_profile)),
    "Label": both(lathe(CAN, [(2.9, 1.8), (3.08, 1.85), (3.08, 2.5), (2.9, 2.55)])),
    "Rubber": [lathe(VOICE, [(2.3, 0.3), (2.75, 0.5), (2.85, 0.8), (2.85, 1.35), (2.7, 1.55), (2.35, 1.55), (2.2, 1.4), (2.2, 0.6), (0, 0.6)])],
    "Frame": [slab(VOICE, (0.3, math.sqrt(2.25 ** 2 - (abs(u) + 0.17) ** 2), 0.17), (1.0, 0, u)) for u in (-1.6, -0.8, 0.0, 0.8, 1.6)],
}
# Dark holes in the end of the canister.
for ring, count in ((0.0, 1), (0.9, 6), (1.8, 12)):
    for i in range(count):
        a = 2 * math.pi * i / count
        pts = [(5.62, ring * math.cos(a), ring * math.sin(a))]
        pts += [(5.62, pts[0][1] + 0.29 * math.cos(b), pts[0][2] + 0.29 * math.sin(b)) for b in np.arange(12) * math.pi / 6]
        LATHE["Rubber"] += both(put(CAN, pts, [(0, k + 1, (k + 1) % 12 + 1) for k in range(12)]))

# --- harness: five bands to a pad behind the head. It lies slack and flat, so the mask rests on it.
pad_at = np.array([-0.75, 0, 2.0])
pad = soft_cut(rounded_box(S, Z - pad_at[2], 3.0, 3.4, 1.4), np.abs(X - pad_at[0] - 0.02 * S ** 2) - 0.12, 0.1)
bands, buckles = [], []
for at, toward in (((1.9, 3.4, 11.0), (0, 0.25, 1)), ((1.6, 8.15, 3.0), (0, 1, 0)), ((1.7, 6.3, -5.6), (0, 1, -0.45))):
    at, toward = np.array(at), np.array(toward, float) / np.linalg.norm(toward)
    corner = np.array([-0.35, *(at[1:] + toward[1:] * 0.7)])
    end = pad_at + np.array([0.15, *(np.array([1.6, at[2] - pad_at[2]]) * (0.9 if abs(toward[1]) > 0.9 else 0.35))])
    end[1], end[2] = min(at[1], 2.2), pad_at[2] + np.clip(at[2] - pad_at[2], -2.6, 2.6)
    mid = (corner + end) / 2 + np.array([-0.2, 0, 0])
    bands.append(strap([at + toward * 0.7 + [0.5, 0, 0], corner, mid, end], [toward, [-1, *toward[1:] * 0.4], [-1, 0, 0]], 1.5, 0.22))
    f = frame(at + toward * 0.65, toward, (1, 0, 0.01))
    box = np.maximum(rounded_box(f[1], f[2], 1.15, 1.0, 0.25), np.abs(f[0]) - 0.35)
    buckles.append(cut(box, -np.maximum(rounded_box(f[1], f[2], 0.8, 0.28, 0.1), -f[0])))

PARTS = {
    "Rubber": union(cut(union(soft(rubber, seal, 0.3), brow, voice_seat, socket), -face - 0.32), pad),
    "Frame": union(bezel, *buckles),
    "Visor": glass,
    "Strap": union(*bands),
}
os.makedirs(OUT, exist_ok=True)
meshes = {}
for name, field in PARTS.items():
    field = np.pad(ndimage.gaussian_filter(field.astype(np.float32), 0.7), 1, constant_values=5.0)
    v, t, _, _ = marching_cubes(field, 0.0, spacing=(VOXEL,) * 3)
    v = v.astype(float) + LOW - VOXEL
    # Taubin smoothing takes the steps of the grid out without shrinking the shape.
    e = np.vstack([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]])
    links = sparse.csr_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (len(v),) * 2)
    links = links + links.T
    links = sparse.diags(1 / np.asarray(links.sum(1)).ravel()) @ links
    for _ in range(12):
        for amount in (0.5, -0.53):
            v = v + amount * (links @ v - v)
    if np.einsum("ij,ij->i", v[t[:, 0]], np.cross(v[t[:, 1]], v[t[:, 2]])).sum() < 0:
        t = t[:, ::-1]
    meshes[name] = [(v, t)]
for name, parts in LATHE.items():
    meshes.setdefault(name, []).extend(parts)
soft_count = {name: len(parts[0][1]) if name in PARTS else 0 for name, parts in meshes.items()}  # The rest must not be simplified.
for name, parts in meshes.items():
    offsets = np.cumsum([0] + [len(p[0]) for p in parts])
    v, t = np.vstack([p[0] for p in parts]), np.vstack([p[1] + o for p, o in zip(parts, offsets)])
    normal = np.zeros_like(v)
    flat = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    for i in range(3):
        np.add.at(normal, t[:, i], flat)
    normal /= np.linalg.norm(normal, axis=1, keepdims=True) + 1e-9
    meshes[name] = (v, t, normal)
    print(name, len(t), v.min(0).round(1), v.max(0).round(1))
json.dump({k: {"points": m[0].round(4).tolist(), "triangles": m[1].tolist(), "soft": soft_count[k]} for k, m in meshes.items()}, open(os.path.join(OUT, "gasmask.json"), "w"))

# --- icon: software renderer, orthographic, one normal per pixel
SIZE, SS = 512, 2
LOOK = {"Rubber": ((52, 54, 58), 0.35, 14), "Frame": ((74, 77, 83), 0.6, 30), "Visor": ((58, 88, 104), 1.0, 60),
        "Filter": ((94, 104, 84), 0.4, 22), "Label": ((196, 160, 50), 0.2, 10), "Strap": ((66, 64, 58), 0.1, 6)}


def render(yaw, tilt):
    n = SIZE * SS
    y, x = math.radians(yaw), math.radians(tilt)
    # Camera at -Y after turning the face (+X) there.
    turn = np.array([[1, 0, 0], [0, math.cos(x), -math.sin(x)], [0, math.sin(x), math.cos(x)]]) @ \
        np.array([[math.cos(y), -math.sin(y), 0], [math.sin(y), math.cos(y), 0], [0, 0, 1]])
    points = np.vstack([m[0] for m in meshes.values()]) @ turn.T
    low, high = points.min(0), points.max(0)
    scale, middle = n * 0.93 / max(high[0] - low[0], high[2] - low[2]), (low + high) / 2
    depth, normals, slot = np.full((n, n), -1e9), np.zeros((n, n, 3)), np.full((n, n), -1)
    for index, (v, t, nn) in enumerate(meshes.values()):
        p, nn = v @ turn.T, nn @ turn.T
        sx, sy = n / 2 + (p[:, 0] - middle[0]) * scale, n / 2 - (p[:, 2] - middle[2]) * scale
        t = t[np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])[:, 1] < 0]  # Those that face the camera.
        # Points spread over each triangle, close enough to fill it without gaps. Few triangles are long.
        size = np.maximum(np.ptp(sx[t], axis=1), np.ptp(sy[t], axis=1))
        for low, high in ((0, 8), (8, 16), (16, 40), (40, 100), (100, 400)):
            some, steps = t[(size >= low) & (size < high)], int(high * 1.5)
            if not len(some):
                continue
            grid = np.array([(i, j, steps - i - j) for i in range(steps + 1) for j in range(steps + 1 - i)]) / steps
            for part in np.array_split(some, len(some) * len(grid) // 4000000 + 1):
                px = (sx[part] @ grid.T).astype(int).clip(0, n - 1).ravel()
                py = (sy[part] @ grid.T).astype(int).clip(0, n - 1).ravel()
                z = -(p[:, 1][part] @ grid.T).ravel()
                order = np.argsort(z)
                order = order[z[order] > depth[py[order], px[order]]]
                px, py, (face_at, point_at) = px[order], py[order], np.divmod(order, len(grid))
                depth[py, px], slot[py, px] = z[order], index
                normals[py, px] = np.einsum("ijk,ij->ik", nn[part[face_at]], grid[point_at])
    color = np.zeros((n, n, 4))
    normals /= np.linalg.norm(normals, axis=2, keepdims=True) + 1e-9
    # Darker in creases: compare with the blurred depth.
    filled = np.where(slot >= 0, depth, depth[slot >= 0].min())
    crease = np.clip((ndimage.gaussian_filter(filled, 14) - filled) * 0.22, 0, 0.55)
    for index, name in enumerate(meshes):
        base, gloss, power = LOOK[name]
        here = slot == index
        nn = normals[here]
        shade = np.full(len(nn), 0.42)
        spec = np.zeros(len(nn))
        for direction, strength in (((-0.5, -0.65, 0.6), 0.95), ((0.85, -0.2, 0.25), 0.45), ((0.1, 0.35, 0.95), 0.5)):
            d = np.array(direction) / np.linalg.norm(direction)
            h = d + np.array([0, -1, 0])
            shade += strength * np.clip(nn @ d, 0, None)
            spec += strength * np.clip(nn @ (h / np.linalg.norm(h)), 0, None) ** power
        edge = (1 - np.clip(-nn[:, 1], 0, 1)) ** 3
        rgb = np.array(base) * (shade * (1 - crease[here]))[:, None] + (150 * gloss * spec + 55 * edge)[:, None]
        color[here] = np.concatenate([np.clip(rgb, 0, 255), np.full((len(nn), 1), 255)], axis=1)
    color[..., :3] *= color[..., 3:] / 255
    image = np.asarray(Image.fromarray(color.astype(np.uint8), "RGBA").resize((SIZE, SIZE), Image.BOX)).astype(float)
    image[..., :3] /= np.maximum(image[..., 3:] / 255, 1e-3)
    return image.clip(0, 255)


if __name__ == "__main__":
    icon = render(-90 + 24, 8)
    Image.fromarray(icon.astype(np.uint8), "RGBA").save(os.path.join(OUT, "GasMaskIMG.png"))
    red = icon.copy()
    red[..., :3] = np.clip((icon[..., :3].mean(axis=2, keepdims=True) + 25) * (1.9, 0.35, 0.3), 0, 255)
    Image.fromarray(red.astype(np.uint8), "RGBA").save(os.path.join(OUT, "DepletedGasMaskIMG.png"))
    if "--preview" in sys.argv:
        sheet = Image.new("RGB", (SIZE * 4, SIZE), (70, 72, 76))
        for i, view in enumerate(((-66, 8), (-90, 5), (0, 5), (60, 15))):
            m = Image.fromarray(render(*view).astype(np.uint8), "RGBA")
            sheet.paste(m, (i * SIZE, 0), m)
        sheet.save(os.path.join(OUT, "preview.png"))
