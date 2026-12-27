# A completely new TestWorld_2: hand-drawn floor plan on a 4 m grid, built from the Quaternius modules
# and new pieces. Pure data, shared by the Blender preview and the Unreal builder.
# Coordinates: metres, x = column, y = -row (Blender style). Unreal: (ORIGIN + (100x, -100y), FLOOR).
import math, collections

CELL = 4.0
ORIGIN, FLOOR = (8500, 1200), -58125     # Unreal position of cell (0, 0): same area as the old map

PLAN = """
AAAA......MMMM......
AAAAA##...MMMMM.....
AAAA..##..MMMM##....
.A.....##..MM...##..
.#......###MM....#..
.##...LLLL.#.....##.
..#..LLLLL##...SSSS.
..##.LLLLL.#..SSSSSS
CCC#..LLL..##.SSSSSS
CCCC##.#....#..SSSS.
CCCCC.##...RRR..#...
.CCC..#...RRRRR.##..
..#...##RRRRRRRR.#..
..##...#RRRRRRR###..
...##..#RRRRRRR.....
....##..RRRRRRR##...
.HHHH#...RRRRR..##..
HHHHHH##..RRR....#..
HHHHHH.#...#...EEEE.
HHHHH..##.##..EEEEE.
.HHH....###...EEEEE.
..#......#.....EEE..
..##...GGG##....#...
...#..GGGGG##..##...
...##.GGGGG.####....
....##.GGG.....#....
.....#..#....XXXX...
.....########XXXXX..
.............XXXX...
""".strip().split("\n")

NAMES = {"#": "corridor", "A": "arrival", "M": "medbay", "L": "lab", "S": "storage", "C": "quarters",
         "R": "reactor", "H": "hydroponics", "E": "security", "G": "generator", "X": "exit"}
STYLE = {  # wall, corner, top, floor
    "corridor": ("WallBand", "Round", "TopCables", "Platform_Metal2"),
    "arrival": ("WallBand", "Round", "TopSimple", "Platform_DarkPlates"),
    "medbay": ("WallAstra", "Round", "TopPlastic", "Platform_Simple"),
    "lab": ("WallWindow", "Round", "TopAstra", "Platform_Simple2"),
    "storage": ("WallBand", "Square", "TopCables", "Platform_DarkPlates"),
    "quarters": ("WallAstra", "Round", "TopSimple", "Platform_Squares"),
    "reactor": ("WallAstra", "Round", "TopCables", "Platform_Metal"),
    "hydroponics": ("WallWindow", "Round", "TopSimple", "Platform_3Plates"),
    "security": ("WallAstra", "Round", "TopPlastic", "Platform_CenterPlate"),
    "generator": ("WallBand", "Square", "TopCables", "Platform_X"),
    "exit": ("WallAstra", "Round", "TopSimple", "Platform_DarkPlates"),
}
LIGHT = {  # colour, strength
    "corridor": ((1.0, 0.16, 0.08), 0.55), "arrival": ((0.8, 0.9, 1.0), 1.4), "medbay": ((0.75, 1.0, 0.95), 1.3),
    "lab": ((0.4, 1.0, 0.55), 1.0), "storage": ((1.0, 0.65, 0.3), 1.1), "quarters": ((1.0, 0.8, 0.55), 0.9),
    "reactor": ((0.3, 0.75, 1.0), 1.5), "hydroponics": ((0.55, 1.0, 0.4), 1.2), "security": ((0.55, 0.7, 1.0), 1.1),
    "generator": ((1.0, 0.45, 0.1), 1.2), "exit": ((0.3, 1.0, 0.6), 1.3),
}
DIRS = {"W": (-1, 0, 0), "S": (0, -1, 90), "E": (1, 0, 180), "N": (0, 1, 270)}
CORNERS = {("N", "W"): 0, ("S", "W"): 90, ("E", "S"): 180, ("E", "N"): 270}
OPPOSITE = {"N": "S", "S": "N", "E": "W", "W": "E"}

cells = {(x, -row): NAMES[ch] for row, line in enumerate(PLAN) for x, ch in enumerate(line) if ch != "."}


def step(c, d):
    return (c[0] + DIRS[d][0], c[1] + DIRS[d][1])


# ---------------------------------------------------------------- doors: one per shared stretch of wall
border = collections.defaultdict(list)
for c, region in cells.items():
    for d in ("E", "S"):
        n = step(c, d)
        if n in cells and cells[n] != region:
            border[(tuple(sorted((region, cells[n]))), d)].append((c, d))
doors = []
for edges in border.values():
    edges.sort()
    run = [edges[0]]
    for e in edges[1:] + [None]:
        if e and abs(e[0][0] - run[-1][0][0]) + abs(e[0][1] - run[-1][0][1]) == 1:
            run.append(e)
            continue
        doors.append(run[len(run) // 2])
        run = [e]
opening = set()
for c, d in doors:
    opening |= {(c, d), (step(c, d), OPPOSITE[d])}


def can_go(c, d):
    n = step(c, d)
    return n in cells and (cells[n] == cells[c] or (c, d) in opening)


# ---------------------------------------------------------------- checks for a chase game
def report():
    seen, todo = set(), [next(iter(cells))]
    while todo:
        c = todo.pop()
        if c not in seen:
            seen.add(c)
            todo += [step(c, d) for d in DIRS if can_go(c, d)]
    ways = sum(can_go(c, d) for c in cells for d in ("E", "N"))
    dead = [(c[0], -c[1]) for c in cells if sum(can_go(c, d) for d in DIRS) < 2]
    runs = []
    for c, region in cells.items():
        if region != "corridor":
            continue
        for d, back in (("E", "W"), ("S", "N")):
            if can_go(c, back) and cells[step(c, back)] == "corridor":
                continue
            n, p = 1, c
            while can_go(p, d):
                p, n = step(p, d), n + 1
            if n > 5:
                runs.append((c[0], -c[1], d, n))
    door_count = collections.Counter()
    for c, d in doors:
        door_count[cells[c]] += 1
        door_count[cells[step(c, d)]] += 1
    door_count.pop("corridor", None)
    return {"cells": len(cells), "reached": len(seen), "dead_ends": dead, "long_straights": runs,
            "doors": dict(door_count)}


# ---------------------------------------------------------------- shell
items, lights = [], []   # items: (folder, mesh, x, y, z, yaw, roll, scale)


def put(folder, mesh, x, y, z=0.0, yaw=0.0, roll=0.0, scale=1.0):
    items.append((folder, mesh, round(x, 3), round(y, 3), round(z, 3), yaw % 360, roll, scale))


def rot(x, y, deg):
    a = math.radians(deg)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


for (i, j), region in cells.items():
    wall, ctype, top, floor = STYLE[region]
    cx, cy = i * CELL, j * CELL
    put(region + "/Floor", floor, cx, cy)
    put(region + "/Ceiling", "Platform_DarkPlates", cx, cy, 5.0, 0, 180)
    walls = [d for d in DIRS if not can_go((i, j), d)]
    done = set()
    for pair, yaw in CORNERS.items():
        if set(pair) <= set(walls) and not (set(pair) & done) and not any(((i, j), d) in opening for d in pair):
            ox, oy = rot(2, -2, yaw)
            put(region + "/Walls", "%s_Corner_%s_Inner" % (wall, ctype), cx + ox, cy + oy, 0, yaw)
            tname = "%s_%s_%s_Inner" % (top, "Curve" if top == "TopWindow" else "Corner", ctype)
            put(region + "/Walls", tname, cx + ox, cy + oy, 0, yaw)
            done |= set(pair)
    for d in walls:
        if d not in done:
            yaw = DIRS[d][2]
            put(region + "/Walls", wall + "_Straight", cx, cy, 0, yaw)
            put(region + "/Walls", top + "_Straight", cx, cy, 0, yaw)
    # inside corners: the two neighbouring walls leave a notch, a column covers it
    for a, b in (("N", "E"), ("N", "W"), ("S", "E"), ("S", "W")):
        if can_go((i, j), a) and can_go((i, j), b) and cells.get(step(step((i, j), a), b)) != region:
            put(region + "/Walls", "Column_Simple", cx + DIRS[b][0] * 2, cy + DIRS[a][1] * 2)

for c, d in doors:
    dx, dy, _ = DIRS[d]
    put("Doors", "Door_Frame_Square", c[0] * CELL + dx * 2, c[1] * CELL + dy * 2, 0, 0 if d in "NS" else 90)

# ---------------------------------------------------------------- light
for (i, j), region in cells.items():
    color, power = LIGHT[region]
    cx, cy = i * CELL, j * CELL
    every = 3 if region == "corridor" else 4
    if (i + 2 * j) % every == 0:
        put(region + "/Lights", "Prop_Light_Small", cx, cy, 4.97)
        lights.append((region, cx, cy, 4.3, color, power * 1.6, 11))


# ---------------------------------------------------------------- dressing
def at(col, row, dx=0.0, dy=0.0):
    return col * CELL + dx, -row * CELL + dy


def prop(region, mesh, col, row, dx=0.0, dy=0.0, z=0.0, yaw=0.0, scale=1.0):
    assert (col, -row) in cells, "%s outside the plan at %d,%d" % (mesh, col, row)
    x, y = at(col, row, dx, dy)
    put(region + "/Props", mesh, x, y, z, yaw, 0, scale)


def glow(region, col, row, color, power, dx=0.0, dy=0.0, z=1.8, radius=5):
    x, y = at(col, row, dx, dy)
    lights.append((region, x, y, z, color, power, radius))


# reactor: one huge core in the middle that the chase circles around, four pillars around it
x, y = at(11, 13, 2.0, -2.0)
put("reactor/Props", "SP:ReactorTower", x, y)
lights.append(("reactor", x + 3.4, y, 2.4, (0.3, 0.8, 1.0), 2.0, 9))
lights.append(("reactor", x - 3.4, y, 2.4, (0.3, 0.8, 1.0), 2.0, 9))
for col, row in ((9, 12), (13, 12), (9, 15), (13, 15)):
    prop("reactor", "Column_Hollow", col, row, 0.0, 0.0)
for col, row, yaw in ((11, 11, 0), (11, 16, 180), (8, 13, 90), (14, 13, 270)):
    prop("reactor", "Prop_Computer", col, row, 0, 0, 0, yaw)
# hydroponics: rows of planters to weave between
for row in (17, 19):
    for col in (1, 2, 3, 4):
        prop("hydroponics", "SP:HydroPlanter", col, row, 0.0, 0.0)
# storage: stacks that make a small maze
for col, row, m, z, yaw in ((16, 7, "Prop_Crate4", 0.56, 0), (16, 7, "Prop_Crate4", 1.68, 14),
                            (17, 7, "Prop_Crate3", 0.5, 0), (18, 8, "Prop_Crate4", 0.56, 20),
                            (18, 8, "Prop_Crate3", 1.62, 0), (15, 8, "Prop_Crate3", 0.5, -10),
                            (17, 9, "Prop_Chest", 0, 30)):
    prop("storage", m, col, row, 0.0, 0.0, z, yaw)
for col, row in ((16, 9), (19, 7)):
    for k in (-0.6, 0.0, 0.6):
        prop("storage", "Prop_Barrel_Large", col, row, k, 0.9)
# medbay, lab, quarters, security, generator
for col in (11, 13):
    prop("medbay", "SP:MedScanBed", col, 1, 0, 0)
    prop("medbay", "SP:CryoPod", col, 0, 0, 1.0)
prop("medbay", "SP:DeconShower", 11, 3, 0.9, 0)
for col, row in ((6, 6), (8, 6), (7, 8)):
    prop("lab", "SP:SpecimenTank", col, row)
    glow("lab", col, row, (0.3, 1.0, 0.5), 0.7, 0, -1.2)
prop("lab", "Alien_Scolitex", 7, 7, 0, 0, 0, 25)
for col, row in ((0, 8), (0, 9), (0, 10)):
    prop("quarters", "SP:LoungeSofa", col, row, -0.8, 0, 0, 90)
prop("quarters", "SP:MessTable", 2, 9)
prop("quarters", "SP:CrewDesk", 4, 10, 0.6, 0, 0, 270)
for col in (15, 16, 17, 18):
    prop("security", "Prop_Computer", col, 20, 0, -1.2, 0, 180)
prop("security", "SP:HoloTable", 17, 19)
for col, row in ((7, 23), (10, 23), (7, 24), (10, 24)):
    prop("generator", "Column_Pipes", col, row, 0, 0)
prop("generator", "SP:PowerCellDock", 8, 22, 0, 1.2)

# things that break a view and give something to hide behind
for col, row, yaw in ((7, 2, 40), (10, 4, 0), (17, 3, 25), (2, 6, 90), (12, 7, 0), (7, 10, 90),
                      (16, 13, 0), (4, 15, 45), (16, 16, 0), (9, 21, 90), (3, 23, 90), (12, 24, 10), (9, 27, 0)):
    if (col, -row) in cells:
        prop("corridor", "SP:DebrisBarricade", col, row, 1.1 if (col + row) % 2 else -1.1, 0, 0, yaw)
# things growing where the creature has been
for col, row in ((1, 4), (7, 4), (18, 5), (11, 7), (6, 12), (3, 14), (16, 12), (18, 17), (9, 19), (2, 22),
                 (6, 27), (15, 24), (7, 13), (11, 27)):
    if (col, -row) in cells:
        prop("corridor", "SP:BioGrowth", col, row, 0, 0, 0, (col * 67 + row * 31) % 360)
        glow("corridor", col, row, (0.9, 0.2, 0.5), 0.35, 0, 0, 0.8, 4)
for (i, j), region in cells.items():
    if region == "corridor" and (i * 3 - j) % 5 == 0:
        put("corridor/Props", "SP:AlarmLamp", i * CELL, j * CELL, 4.95)

# ---------------------------------------------------------------- long straights get a staggered pair, alcoves a crate
for col, row, d, n in report()["long_straights"]:
    for k, side in ((n // 2 - 1, 1), (n // 2, -1)):
        c = (col, -row)
        for _ in range(k):
            c = step(c, d)
        if cells[c] == "reactor":     # the core already breaks the view there
            continue
        x, y = c[0] * CELL, c[1] * CELL
        if d == "E":
            put("corridor/Props", "SP:DebrisBarricade", x, y + 0.9 * side, 0, 90)
        else:
            put("corridor/Props", "SP:DebrisBarricade", x + 0.9 * side, y, 0, 0)
for col, row in report()["dead_ends"]:
    x, y = at(col, row)
    put(cells[(col, -row)] + "/Hiding", "Prop_Crate4", x + 0.6, y + 0.6, 0.56, 15)
