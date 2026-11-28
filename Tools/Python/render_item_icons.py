"""
Render inventory icons (512x512, transparent PNG) for the exit-door items by software-rendering their
3D models with their base-color textures. Pure python, no dependencies.

Inputs (made by the UE export step): items.json + textures in a folder.
Usage: python render_item_icons.py <input_dir> <texture_dir> <output_dir> [Item ...]
"""
import json
import math
import os
import struct
import sys
import time
import zlib

SIZE = 512
SS = 2                       # supersampling factor
MARGIN = 0.86                # icon fills this fraction of the canvas


# ------------------------------------------------------------------ PNG io
def read_png(path):
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    pos, idat, plte = 8, b"", None
    while pos < len(data):
        ln, typ = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + ln]
        if typ == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif typ == b"PLTE":
            plte = body
        elif typ == b"IDAT":
            idat += body
        pos += 12 + ln
    assert depth == 8 and interlace == 0, f"unsupported png {path}"
    bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(idat)
    stride = w * bpp
    out = bytearray(h * stride)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]
        row = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        if ft == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 255
        elif ft == 2:
            row = bytearray((a + b) & 255 for a, b in zip(row, prev))
        elif ft == 3:
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + ((left + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 255
        out[y * stride:(y + 1) * stride] = row
        prev = row
    rgba = bytearray(w * h * 4)
    for i in range(w * h):
        if ctype == 6:
            rgba[i * 4:i * 4 + 4] = out[i * 4:i * 4 + 4]
        elif ctype == 2:
            rgba[i * 4:i * 4 + 3] = out[i * 3:i * 3 + 3]; rgba[i * 4 + 3] = 255
        elif ctype == 0:
            rgba[i * 4:i * 4 + 3] = bytes([out[i]]) * 3; rgba[i * 4 + 3] = 255
        elif ctype == 4:
            rgba[i * 4:i * 4 + 3] = bytes([out[i * 2]]) * 3; rgba[i * 4 + 3] = out[i * 2 + 1]
        else:
            idx = out[i]; rgba[i * 4:i * 4 + 3] = plte[idx * 3:idx * 3 + 3]; rgba[i * 4 + 3] = 255
    return w, h, rgba


def write_png(path, w, h, rgba):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += rgba[y * w * 4:(y + 1) * w * 4]

    def chunk(t, b):
        c = struct.pack(">I", len(b)) + t + b
        return c + struct.pack(">I", zlib.crc32(t + b) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


# ------------------------------------------------------------------ math
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def rot_matrix(yaw, pitch, roll):
    """World -> camera. Camera looks down -Z, +Y is up in the image, +X right."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
    rz = ((cy, -sy, 0), (sy, cy, 0), (0, 0, 1))          # yaw about world Z
    rx = ((1, 0, 0), (0, cp, sp), (0, -sp, cp))          # pitch: 0 = top view, 90 = front view (camera at -Y)
    rr = ((cr, -sr, 0), (sr, cr, 0), (0, 0, 1))          # roll in the image plane
    def mm(a, b): return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)) for i in range(3))
    return mm(rr, mm(rx, rz))


def apply(m, v): return (dot(m[0], v), dot(m[1], v), dot(m[2], v))


def smooth_vertex_normals(tris, limit_deg=55.0):
    cos_lim = math.cos(math.radians(limit_deg))
    fn = [norm(cross(sub(t[1], t[0]), sub(t[2], t[0]))) for t in tris]
    wel = {}
    for i, t in enumerate(tris):
        for p in t:
            wel.setdefault((round(p[0], 3), round(p[1], 3), round(p[2], 3)), []).append(i)
    res = []
    for i, t in enumerate(tris):
        ns = []
        for p in t:
            acc = (0.0, 0.0, 0.0)
            for j in wel[(round(p[0], 3), round(p[1], 3), round(p[2], 3))]:
                if abs(dot(fn[i], fn[j])) >= cos_lim:
                    s = 1.0 if dot(fn[i], fn[j]) >= 0 else -1.0
                    acc = (acc[0] + fn[j][0] * s, acc[1] + fn[j][1] * s, acc[2] + fn[j][2] * s)
            ns.append(norm(acc))
        res.append(ns)
    return res


# ------------------------------------------------------------------ rendering
def render(item, textures, view, slots=None, base_tint=None):
    tris = [t for t in item["tris"] if slots is None or t[0] in slots]
    pos = [t[1] for t in tris]
    nrm_w = smooth_vertex_normals(pos)
    m = rot_matrix(*[math.radians(a) for a in view])
    cam = [[apply(m, p) for p in t] for t in pos]
    cnrm = [[apply(m, n) for n in ns] for ns in nrm_w]
    xs = [p[0] for t in cam for p in t]
    ys = [p[1] for t in cam for p in t]
    w_, h_ = max(xs) - min(xs), max(ys) - min(ys)
    n = SIZE * SS
    scale = n * MARGIN / max(w_, h_)
    cx, cy = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    zbuf = [-1e30] * (n * n)
    col = bytearray(n * n * 4)
    L = norm((-0.45, 0.65, 0.75))
    Fill = norm((0.6, -0.2, 0.5))
    H = norm((L[0], L[1], L[2] + 1.0))
    for ti, t in enumerate(tris):
        grp, _, uvs = t[0], t[1], t[2]
        tex = textures.get(grp)
        v = [(n / 2 + (p[0] - cx) * scale, n / 2 - (p[1] - cy) * scale, p[2]) for p in cam[ti]]
        minx, maxx = max(0, int(min(q[0] for q in v))), min(n - 1, int(max(q[0] for q in v)) + 1)
        miny, maxy = max(0, int(min(q[1] for q in v))), min(n - 1, int(max(q[1] for q in v)) + 1)
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = v
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-9:
            continue
        n0, n1, n2 = cnrm[ti]
        u0, u1, u2 = uvs
        for py in range(miny, maxy + 1):
            fy = py + 0.5
            for px in range(minx, maxx + 1):
                fx = px + 0.5
                a = ((y1 - y2) * (fx - x2) + (x2 - x1) * (fy - y2)) / den
                b = ((y2 - y0) * (fx - x2) + (x0 - x2) * (fy - y2)) / den
                c = 1 - a - b
                if a < 0 or b < 0 or c < 0:
                    continue
                z = a * z0 + b * z1 + c * z2
                idx = py * n + px
                if z <= zbuf[idx]:
                    continue
                if tex:
                    tw, th, tp = tex
                    u = (a * u0[0] + b * u1[0] + c * u2[0]) % 1.0
                    vv = (a * u0[1] + b * u1[1] + c * u2[1]) % 1.0
                    o = (int(vv * th) * tw + int(u * tw)) * 4
                    if tp[o + 3] < 128:
                        continue
                    r, g, bl = tp[o], tp[o + 1], tp[o + 2]
                else:
                    r, g, bl = base_tint or (180, 180, 180)
                nx = a * n0[0] + b * n1[0] + c * n2[0]
                ny = a * n0[1] + b * n1[1] + c * n2[1]
                nz = a * n0[2] + b * n1[2] + c * n2[2]
                nl = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
                nx, ny, nz = nx / nl, ny / nl, nz / nl
                if nz < 0:
                    nx, ny, nz = -nx, -ny, -nz
                diff = max(0.0, nx * L[0] + ny * L[1] + nz * L[2])
                fill = max(0.0, nx * Fill[0] + ny * Fill[1] + nz * Fill[2])
                spec = max(0.0, nx * H[0] + ny * H[1] + nz * H[2]) ** 28 * 0.22
                k = 0.42 + 0.62 * diff + 0.18 * fill
                zbuf[idx] = z
                o4 = idx * 4
                col[o4] = min(255, int(r * k + 255 * spec))
                col[o4 + 1] = min(255, int(g * k + 255 * spec))
                col[o4 + 2] = min(255, int(bl * k + 255 * spec))
                col[o4 + 3] = 255
    # downsample (premultiplied average)
    out = bytearray(SIZE * SIZE * 4)
    for y in range(SIZE):
        for x in range(SIZE):
            r = g = b = a = 0
            for dy in range(SS):
                row = ((y * SS + dy) * n + x * SS) * 4
                for dx in range(SS):
                    o = row + dx * 4
                    if col[o + 3]:
                        r += col[o]; g += col[o + 1]; b += col[o + 2]; a += 255
            if a:
                o = (y * SIZE + x) * 4
                cnt = a // 255
                out[o] = r // cnt; out[o + 1] = g // cnt; out[o + 2] = b // cnt
                out[o + 3] = a // (SS * SS)
    return out


# view = (yaw, pitch, roll) in degrees, world Z up; slots = material slots drawn
CONFIG = {
    "KeyCard": dict(view=(20, 78, -10), tex={0: "base_color.png"}),
    "Battery": dict(view=(30, 70, 28), tex={0: "T_Battery_18650_Green_BaseColor.png"}),
    "Fuse":    dict(view=(-35, 70, 20), tex={0: "electronic_fuse_texture_0.png", 1: "electronic_fuse_texture_3.png"}),
    "Chip":    dict(view=(0, 0, 48), tex={1: "ram_2_gb_front.png"}, slots={1}),
}


def main():
    indir, texdir, outdir = sys.argv[1:4]
    only = sys.argv[4:] or list(CONFIG)
    items = json.load(open(os.path.join(indir, "items.json")))
    os.makedirs(outdir, exist_ok=True)
    cache = {}
    for name in only:
        t0 = time.time()
        cfg = CONFIG[name]
        textures = {}
        for slot, fn in cfg["tex"].items():
            if fn not in cache:
                cache[fn] = read_png(os.path.join(texdir, fn))
            textures[slot] = cache[fn]
        view = cfg.get("override_view") or cfg["view"]
        img = render(items[name], textures, view, cfg.get("slots"))
        write_png(os.path.join(outdir, f"{name}.png"), SIZE, SIZE, img)
        print(f"{name}: {time.time() - t0:.1f}s", flush=True)


if __name__ == "__main__":
    main()
