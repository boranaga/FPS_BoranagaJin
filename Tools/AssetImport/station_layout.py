# Station layout built from the Quaternius modules. Pure data: used by the Blender preview and the Unreal builder.
# Coordinates are Blender-style metres (x east, y north, z up), yaw counter-clockwise in degrees.
# Unreal equivalent: location (100x, -100y, 100z), yaw -yaw.
import math

CELL = 4.0
# region: (x0, y0, x1, y1) in cells, inclusive
REGIONS = {
    "airlock": (0, 0, 1, 1),
    "hall_s": (0, 2, 0, 4),
    "hub": (-1, 5, 2, 7),
    "hall_w": (-3, 6, -2, 6),
    "storage": (-6, 5, -4, 7),
    "hall_e": (3, 6, 4, 6),
    "lab": (5, 5, 7, 7),
    "hall_n": (0, 8, 0, 9),
    "control": (-1, 10, 2, 12),
}
# door openings: (cell, direction) pairs
DOORS = [((0, 1), "N"), ((0, 4), "N"), ((-1, 6), "W"), ((-3, 6), "W"), ((2, 6), "E"), ((4, 6), "E"),
         ((0, 7), "N"), ((0, 9), "N")]
STYLE = {  # wall, corner, top, top corner, floor, trim
    "airlock": ("WallBand", "Square", "TopCables", "Square", "Platform_DarkPlates", "BottomMetal"),
    "hall_s": ("WallAstra", "Round", "TopSimple", "Round", "Platform_Metal2", "BottomSimple"),
    "hub": ("WallAstra", "Round", "TopPlastic", "Round", "Platform_Metal", "BottomMetal"),
    "hall_w": ("WallBand", "Square", "TopCables", "Square", "Platform_Metal2", "BottomSimple"),
    "storage": ("WallBand", "Square", "TopCables", "Square", "Platform_DarkPlates", "BottomMetal"),
    "hall_e": ("WallAstra", "Round", "TopSimple", "Round", "Platform_Metal2", "BottomSimple"),
    "lab": ("WallWindow", "Square", "TopAstra", "Round", "Platform_Simple", "BottomSimple"),
    "hall_n": ("WallAstra", "Round", "TopSimple", "Round", "Platform_Metal2", "BottomSimple"),
    "control": ("WallAstra", "Round", "TopPlastic", "Round", "Platform_Squares", "BottomMetal"),
}
DIRS = {"W": (-1, 0, 0), "S": (0, -1, 90), "E": (1, 0, 180), "N": (0, 1, 270)}
CORNERS = {("N", "W"): 0, ("S", "W"): 90, ("E", "S"): 180, ("E", "N"): 270}

items = []   # (folder, mesh, x, y, z, yaw, roll, scale)
lights = []  # (folder, x, y, z, (r, g, b), intensity_scale, radius_m)


def put(folder, mesh, x, y, z=0.0, yaw=0.0, roll=0.0, scale=1.0):
    items.append((folder, mesh, round(x, 3), round(y, 3), round(z, 3), yaw % 360, roll, scale))


def rot(x, y, deg):
    a = math.radians(deg)
    return x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)


cells = {}
for name, (x0, y0, x1, y1) in REGIONS.items():
    for i in range(x0, x1 + 1):
        for j in range(y0, y1 + 1):
            assert (i, j) not in cells
            cells[(i, j)] = name
opening = set()
for (i, j), d in DOORS:
    dx, dy, _ = DIRS[d]
    opening.add(((i, j), d))
    opening.add(((i + dx, j + dy), {"N": "S", "S": "N", "E": "W", "W": "E"}[d]))

# ---------------------------------------------------------------- shell
for (i, j), region in cells.items():
    wall, ctype, top, ttype, floor, trim = STYLE[region]
    cx, cy = i * CELL, j * CELL
    put(region + "/Floor", floor, cx, cy)
    put(region + "/Ceiling", "Platform_DarkPlates", cx, cy, 5.0, 0, 180)
    walls = [d for d, (dx, dy, _) in DIRS.items()
             if cells.get((i + dx, j + dy)) != region and ((i, j), d) not in opening]
    done = set()
    for pair, yaw in CORNERS.items():
        if set(pair) <= set(walls) and not (set(pair) & done):
            ox, oy = rot(2, -2, yaw)
            put(region + "/Walls", "%s_Corner_%s_Inner" % (wall, ctype), cx + ox, cy + oy, 0, yaw)
            tname = "%s_%s_%s_Inner" % (top, "Curve" if top == "TopWindow" else "Corner", ttype)
            put(region + "/Walls", tname, cx + ox, cy + oy, 0, yaw)
            put(region + "/Trim", "%s_Corner_%s_Inner" % (trim, ctype), cx + ox, cy + oy, 0.01, yaw)
            done |= set(pair)
    for d in walls:
        if d in done:
            continue
        yaw = DIRS[d][2]
        put(region + "/Walls", wall + "_Straight", cx, cy, 0, yaw)
        put(region + "/Walls", top + "_Straight", cx, cy, 0, yaw)
        put(region + "/Trim", trim + "_Straight", cx, cy, 0.01, yaw)

for (i, j), d in DOORS:
    dx, dy, _ = DIRS[d]
    x, y = i * CELL + dx * 2, j * CELL + dy * 2
    yaw = 0 if d in "NS" else 90
    put("Doors", "Door_Frame_Square", x, y, 0, yaw)

# ---------------------------------------------------------------- lighting
for (i, j), region in cells.items():
    cx, cy = i * CELL, j * CELL
    color = {"lab": (0.45, 1.0, 0.6), "storage": (1.0, 0.72, 0.45), "airlock": (1.0, 0.55, 0.35),
             "control": (0.45, 0.7, 1.0)}.get(region, (0.85, 0.92, 1.0))
    if region.startswith("hall"):
        yaw = 90 if region in ("hall_s", "hall_n") else 0
        put(region + "/Lights", "Prop_Light_Wide", cx, cy, 4.97, yaw)
        lights.append((region, cx, cy, 4.2, color, 1.2, 8))
    elif (i + j) % 2 == 0:
        put(region + "/Lights", "Prop_Light_Wide", cx, cy, 4.97, 0)
        lights.append((region, cx, cy, 4.2, color, 2.2 if region == "storage" else 1.6, 10))


def at(cell, dx=0.0, dy=0.0):
    return cell[0] * CELL + dx, cell[1] * CELL + dy


def prop(folder, mesh, cell, dx=0.0, dy=0.0, z=0.0, yaw=0.0, scale=1.0):
    x, y = at(cell, dx, dy)
    put(folder + "/Props", mesh, x, y, z, yaw, 0, scale)


# ---------------------------------------------------------------- dressing
# airlock: cargo waiting by the walls
prop("airlock", "Prop_Crate4", (1, 0), 0.9, -0.9, 0.56)
prop("airlock", "Prop_Crate3", (1, 0), 1.0, 0.3, 0.5, 12)
prop("airlock", "Prop_Crate3", (1, 0), 0.95, -0.85, 1.62, -18)
prop("airlock", "Prop_Barrel_Large", (0, 0), -1.1, -1.1)
prop("airlock", "Prop_Barrel_Large", (0, 0), -0.55, -1.25)
prop("airlock", "Prop_Computer", (0, 1), -1.3, 0.4, 0, 90)
prop("airlock", "Prop_Cable_3", (1, 1), 0.2, -0.6, 0.02, 40, 0.8)
prop("airlock", "Prop_Vent_Big", (0, 0), 1.6, 0.6, 0.02)

# south corridor: cables and a fallen barrel
prop("hall_s", "Prop_Cable_1", (0, 2), -1.0, 0.3, 0.02, 15)
prop("hall_s", "Prop_Barrel_Large", (0, 3), -1.25, 0.8)
prop("hall_s", "Prop_Chest", (0, 4), 1.1, -0.4, 0, 90)

# hub: central column with consoles around it
x, y = at((0, 6), 2.0, 0.0)
put("hub/Props", "Column_Large_Straight", x, y, -2.5)
for k, (dx, dy, yaw) in enumerate([(0, -2.2, 0), (0, 2.2, 180), (-2.2, 0, 270), (2.2, 0, 90)]):
    put("hub/Props", "Prop_Computer", x + dx, y + dy, 0, yaw)
    lights.append(("hub", x + dx * 0.8, y + dy * 0.8, 1.6, (0.2, 0.8, 1.0), 0.25, 3))
for cell, dx, dy in [((-1, 5), -0.9, -0.9), ((2, 7), 0.9, 0.9), ((-1, 7), -0.9, 0.9), ((2, 5), 0.9, -0.9)]:
    prop("hub", "Column_Pipes", cell, dx, dy)
prop("hub", "Prop_Chest", (2, 5), -0.6, -1.3)
prop("hub", "Prop_Crate3", (-1, 5), 0.8, -1.2, 0.5, 8)

# storage: rows of crates with an aisle down the middle
for cell, dx, dy, m, z, yaw in [
        ((-6, 7), -0.8, 0.8, "Prop_Crate4", 0.56, 0), ((-6, 7), 0.45, 0.85, "Prop_Crate4", 0.56, 4),
        ((-6, 7), -0.7, 0.8, "Prop_Crate3", 1.62, 20), ((-5, 7), -0.3, 0.9, "Prop_Crate3", 0.5, 0),
        ((-5, 7), 0.8, 0.9, "Prop_Crate3", 0.5, -6), ((-4, 7), 0.6, 0.8, "Prop_Crate4", 0.56, 0),
        ((-6, 5), -0.8, -0.8, "Prop_Crate4", 0.56, 0), ((-6, 5), -0.8, -0.8, "Prop_Crate4", 1.68, 12),
        ((-6, 5), 0.5, -0.9, "Prop_Crate3", 0.5, 30), ((-5, 5), 0.0, -1.0, "Prop_Chest", 0, 0),
        ((-4, 5), 0.7, -0.8, "Prop_Barrel_Large", 0, 0), ((-4, 5), 0.1, -1.1, "Prop_Barrel_Large", 0, 0),
        ((-4, 5), 1.1, -0.25, "Prop_Barrel_Large", 0, 0), ((-6, 6), -1.2, 0.0, "Prop_Chest", 0, 90)]:
    prop("storage", m, cell, dx, dy, z, yaw)

# lab: specimen columns along both sides
ALIENS = ["Alien_Cyclop", "Alien_Oculichrysalis", "Alien_Scolitex"]
for k, (cell, dx, dy) in enumerate([((5, 7), 0.0, 0.7), ((6, 7), 0.0, 0.7), ((7, 7), 0.0, 0.7)]):
    x, y = at(cell, dx, dy)
    put("lab/Props", "Prop_Chest", x, y)
    put("lab/Props", ALIENS[k], x, y, 0.73, 0, 0, 0.6)
    lights.append(("lab", x, y - 0.7, 2.4, (0.3, 1.0, 0.45), 0.5, 4))
    prop("lab", "Prop_Computer", (cell[0], 5), 0.0, -1.3, 0, 180)
prop("lab", "Prop_Cable_3", (6, 6), 0.3, 0.0, 0.02, 75, 0.7)
prop("lab", "Prop_Barrel_Large", (7, 5), 1.0, -0.8)

# control room: console bank at the far wall
for i in (-1, 0, 1, 2):
    prop("control", "Prop_Computer", (i, 12), 0.0, 0.9, 0, 0)
    lights.append(("control", i * CELL, 12 * CELL + 0.3, 1.7, (0.2, 0.8, 1.0), 0.3, 3.5))
prop("control", "Prop_Computer", (-1, 11), -0.9, 0.0, 0, 90)
prop("control", "Prop_Computer", (2, 11), 0.9, 0.0, 0, 270)
x, y = at((0, 11), 2.0, 0.0)
# central command island: two consoles back to back between supply chests
put("control/Props", "Prop_Computer", x, y - 0.45, 0, 0)
put("control/Props", "Prop_Computer", x, y + 0.45, 0, 180)
put("control/Props", "Prop_Chest", x - 1.2, y, 0, 90)
put("control/Props", "Prop_Chest", x + 1.2, y, 0, 90)
lights.append(("control", x, y, 2.2, (0.2, 0.8, 1.0), 0.5, 4))
prop("control", "Prop_Crate3", (-1, 10), -0.9, -0.9, 0.5, 10)
prop("control", "Prop_Chest", (2, 10), 0.6, -1.2)

# ---------------------------------------------------------------- doors with leaves
def leaves(folder, x, y, west=0.0, east=0.0):
    """Two leaves in a north/south facing frame; west/east = how far each has slid open (m)."""
    put(folder, "Door_DarkMetal", x - west, y, 0, 0)
    put(folder, "Door_DarkMetal", x + east, y, 0, 180)


# sealed outer airlock door on the south wall
put("Doors", "Door_Frame_Square", 0, -1.78, 0, 0)
leaves("Doors", 0, -1.78)
# a jammed door on the way to the control room
leaves("Doors", 0, 9 * CELL + 2, 0.0, 1.7)
