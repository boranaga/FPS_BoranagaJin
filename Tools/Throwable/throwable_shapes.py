"""Shapes of the throwables as plain triangles. Used for the static meshes and for the inventory icon.

Unit cm, origin in the middle, +Z up. A part is (points, triangles, material slot): 0 body, 1 metal, 2 marking.
"""
import math

STEPS = 32


def revolve(profile, slot, steps=STEPS):
    """Closed solid from (radius, z) points, bottom to top."""
    pts, tris = [], []
    for r, z in profile:
        for i in range(steps):
            a = 2 * math.pi * i / steps
            pts.append((r * math.cos(a), r * math.sin(a), z))
    for k in range(len(profile) - 1):
        for i in range(steps):
            a, b = k * steps + i, k * steps + (i + 1) % steps
            tris += [(a, b, b + steps), (a, b + steps, a + steps)]
    for k, up in ((0, False), (len(profile) - 1, True)):
        c = len(pts)
        pts.append((0.0, 0.0, profile[k][1]))
        for i in range(steps):
            a, b = k * steps + i, k * steps + (i + 1) % steps
            tris.append((c, a, b) if up else (c, b, a))
    return pts, tris, slot


def can(radius, z0, z1, slot, bevel=0.15, steps=STEPS):
    return revolve([(radius - bevel, z0), (radius, z0 + bevel), (radius, z1 - bevel), (radius - bevel, z1)], slot, steps)


def bar(a, b, width, thick, slot):
    """Box from a to b in the XZ plane, width along Y."""
    (ax, az), (bx, bz) = a, b
    n = math.hypot(bx - ax, bz - az)
    ox, oz = -(bz - az) / n * thick / 2, (bx - ax) / n * thick / 2
    pts = [(x + s * ox, y, z + s * oz) for x, z in ((ax, az), (bx, bz)) for s in (-1, 1) for y in (-width / 2, width / 2)]
    tris = [(0, 1, 3), (0, 3, 2), (4, 6, 7), (4, 7, 5), (0, 4, 5), (0, 5, 1), (2, 3, 7), (2, 7, 6), (0, 2, 6), (0, 6, 4), (1, 5, 7), (1, 7, 3)]
    return pts, tris, slot


def ring(center, major, minor, slot, steps=24, sides=8):
    """Torus standing in the XZ plane."""
    pts, tris = [], []
    for i in range(steps):
        a = 2 * math.pi * i / steps
        for j in range(sides):
            b = 2 * math.pi * j / sides
            r = major + minor * math.cos(b)
            pts.append((center[0] + r * math.cos(a), center[1] + minor * math.sin(b), center[2] + r * math.sin(a)))
    for i in range(steps):
        for j in range(sides):
            a, b = i * sides + j, ((i + 1) % steps) * sides + j
            c, d = ((i + 1) % steps) * sides + (j + 1) % sides, i * sides + (j + 1) % sides
            tris += [(a, b, c), (a, c, d)]
    return pts, tris, slot


def dot(angle, radius, z, size, slot, sides=12):
    """Dark hole on the side of a can: a thin disc that points outwards."""
    pts, tris, _ = revolve([(size, -0.1), (size, 0.06)], slot, sides)
    c, s = math.cos(angle), math.sin(angle)
    return [((radius + h) * c - u * s, (radius + h) * s + u * c, z + v) for u, v, h in pts], tris, slot


def outward(part):
    """Same winding for every part: the signed volume is positive."""
    pts, tris, slot = part
    volume = 0.0
    for a, b, c in tris:
        (ax, ay, az), (bx, by, bz), (cx, cy, cz) = pts[a], pts[b], pts[c]
        volume += ax * (by * cz - bz * cy) - ay * (bx * cz - bz * cx) + az * (bx * cy - by * cx)
    return (pts, tris if volume > 0 else [(a, c, b) for a, b, c in tris], slot)


def fuze(neck, z, reach):
    """Neck, cap, safety lever and pull ring on top of a body that ends at z. reach: radius the lever passes at."""
    top = z + 2.1
    return [
        can(neck, z - 0.1, z + 1.2, 1), can(neck * 0.72, z + 1.1, top, 1),
        bar((-0.9, top), (neck + 0.7, top), 1.3, 0.25, 1),
        bar((neck + 0.62, top + 0.05), (reach + 0.35, z - 1.0), 1.3, 0.25, 1),
        bar((reach + 0.35, z - 0.9), (reach + 0.35, z - 5.2), 1.3, 0.25, 1),
        ring((-neck - 1.2, 0.0, z + 0.7), 1.25, 0.14, 1),
    ]


def grenade():
    body = [(1.7, -5.0), (2.6, -4.7)]
    outline = [(3.35, -3.9), (3.9, -2.4), (4.05, -0.9), (3.9, 0.6), (3.3, 2.0)]
    for i, (r, z) in enumerate(outline):
        body += [(r - 0.12, z - 0.55), (r, z - 0.4), (r, z + 0.4), (r - 0.12, z + 0.55)]
        if i < len(outline) - 1:
            body.append(((r + outline[i + 1][0]) / 2 - 0.42, (z + outline[i + 1][1]) / 2))
    body += [(2.1, 3.0)]
    return [revolve(body, 0), can(1.95, 2.9, 3.3, 2, 0.05)] + fuze(1.5, 3.3, 3.75)


def smoke():
    return [can(3.3, -5.4, 3.3, 0), can(3.42, -5.5, -5.1, 1, 0.08), can(3.42, 3.0, 3.4, 1, 0.08),
            can(3.33, -3.4, -1.8, 2, 0.02)] + fuze(1.5, 3.4, 3.3)


def flashbang():
    parts = [can(2.6, -4.6, 2.6, 0), can(3.2, -5.4, -4.2, 1, 0.2, 6), can(3.2, 2.2, 3.4, 1, 0.2, 6), can(2.63, -0.95, -0.55, 2, 0.02)]
    for row, z in enumerate((-3.1, -1.9, 0.4, 1.5)):
        parts += [dot(math.pi / 3 * (i + 0.5 * (row % 2)), 2.6, z, 0.42, 1) for i in range(6)]
    return parts + fuze(1.35, 3.4, 3.1)


def cloth(points, width, thick, slot):
    """Folded strip along points in the XZ plane."""
    return [bar(a, b, width, thick, slot) for a, b in zip(points, points[1:])]


def molotov():
    """Bottle 20 cm high with a rag in the neck. The wick flame burns at the socket TrailStart, 12 cm above the middle."""
    glass = [(2.6, -10.0), (3.3, -9.8), (3.5, -9.3), (3.5, 1.2), (3.3, 2.6), (2.7, 4.0), (1.9, 5.3), (1.45, 6.6), (1.3, 8.0),
             (1.3, 8.9), (1.6, 9.0), (1.6, 9.7), (1.35, 9.8)]
    # Tied around the neck, one end hangs down, the other one sticks out and burns.
    rag = [can(1.05, 9.0, 11.2, 1, 0.3, 14), can(1.62, 6.6, 7.7, 1, 0.25, 18)]
    rag += cloth([(0.2, 11.0), (0.7, 12.0), (0.4, 12.6)], 1.4, 0.7, 1)
    rag += cloth([(1.4, 7.2), (2.4, 6.6), (3.1, 5.0), (3.5, 3.4)], 1.5, 0.25, 1)
    return [revolve(glass, 0), can(3.54, -7.0, -1.2, 2, 0.02)] + rag


def flare():
    """Stick 22 cm long, 3 cm thick. It burns at the upper end, at the socket FlareTip, 11 cm above the middle."""
    return [can(1.5, -11.0, 8.6, 0), can(1.62, -11.2, -9.6, 1, 0.1), can(1.6, 6.6, 8.9, 1, 0.1), can(1.0, 8.8, 10.6, 1, 0.2, 18),
            can(1.53, -5.0, -4.3, 2, 0.02), can(1.53, -3.6, 1.6, 2, 0.02), can(1.53, 2.3, 3.0, 2, 0.02)]


def chemlight():
    """Glow stick 15 cm long, 2 cm thick, with a hook to hang it up. Slot 0 is the part that glows."""
    return [can(1.0, -6.6, 5.6, 0), can(1.08, -7.2, -6.4, 1, 0.15), can(1.08, 5.4, 6.4, 1, 0.15), ring((0.0, 0.0, 7.0), 0.75, 0.16, 1)]


SHAPES = {"Grenade": grenade, "SmokeGrenade": smoke, "Flashbang": flashbang, "Molotov": molotov, "Flare": flare, "ChemLight": chemlight}


def build(name):
    return [outward(p) for p in SHAPES[name]()]
