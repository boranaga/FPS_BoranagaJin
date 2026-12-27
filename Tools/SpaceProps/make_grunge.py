# Writes tex/T_SP_Grunge.png (tileable): R = mottling, G = scratches. Standard library only.
import math, os, random, struct, zlib

N = 512
random.seed(11)


def value_noise(cells):
    g = [[random.random() for _ in range(cells)] for _ in range(cells)]
    fade = lambda t: t * t * (3 - 2 * t)
    out = []
    for y in range(N):
        fy = y * cells / N
        y0, ty = int(fy), fade(fy % 1)
        a, b = g[y0 % cells], g[(y0 + 1) % cells]
        row = []
        for x in range(N):
            fx = x * cells / N
            x0, tx = int(fx), fade(fx % 1)
            x1 = (x0 + 1) % cells
            top = a[x0] + (a[x1] - a[x0]) * tx
            bot = b[x0] + (b[x1] - b[x0]) * tx
            row.append(top + (bot - top) * ty)
        out.append(row)
    return out


layers = [(value_noise(c), w) for c, w in ((5, .45), (11, .27), (29, .17), (97, .11))]
mottle = [[sum(l[y][x] * w for l, w in layers) for x in range(N)] for y in range(N)]

scratch = [[0.0] * N for _ in range(N)]
for _ in range(520):
    x, y = random.uniform(0, N), random.uniform(0, N)
    a = random.gauss(0.5, 0.9)
    length, strength = random.randint(8, 70), random.uniform(.25, 1)
    for i in range(length):
        px, py = int(x + math.cos(a) * i) % N, int(y + math.sin(a) * i) % N
        scratch[py][px] = max(scratch[py][px], strength * math.sin(math.pi * (i + 1) / (length + 1)))

raw = bytearray()
for y in range(N):
    raw.append(0)
    for x in range(N):
        r = min(max((mottle[y][x] - .5) * 1.6 + .5, 0), 1)
        raw += bytes((int(r * 255), int(scratch[y][x] * 255), 0))


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tex")
os.makedirs(out, exist_ok=True)
with open(os.path.join(out, "T_SP_Grunge.png"), "wb") as f:
    f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
print("grunge written")
