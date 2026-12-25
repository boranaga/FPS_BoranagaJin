# Unreal editor script: SM_Furn_SteelLocker_DoorL_Vent, a copy of SM_Furn_SteelLocker_DoorL whose
# black vent bars are real holes. The original mesh and materials are not modified.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
#     "-EnablePlugins=PythonScriptPlugin,GeometryScripting" -AllowCommandletRendering
#
# The holes can be moved up and down per actor: vertex color R (upper group) and G (lower group) tell the
# material how far each vertex follows VentUpperOffset / VentLowerOffset (custom primitive data 0 and 1).
# ADestructibleCabinet fills them in. The sockets VentUpper / VentLower mark the modeled heights.
import math
import unreal

DIR = "/Game/Fab/Furniture"
SRC, DST = DIR + "/SM_Furn_SteelLocker_DoorL", DIR + "/SM_Furn_SteelLocker_DoorL_Vent"
MAT_SRC, MAT = DIR + "/Materials/M_Furn_Master", DIR + "/Materials/M_Furn_LockerDoorVent"
MI_SRC, MI = DIR + "/Materials/MI_Furn_LockerPaint", DIR + "/Materials/MI_Furn_LockerDoorVent"

# Door slab and bars of the original mesh, in cm (see locker() in make_furniture.py)
X0, X1, Z0, Z1, Y = 0.3, 38.5, -88.7, 88.7, 0.9
BAR_X0, BAR_X1, BAR_R, BAR_STEP = 8.73, 30.07, 0.5, 3.0
GROUPS = ((-68.0, unreal.LinearColor(0, 1, 0, 1)), (68.0, unreal.LinearColor(1, 0, 0, 1)))
STILL = unreal.LinearColor(0, 0, 0, 1)
BAND_X0, BAND_X1 = 5.0, 33.8  # the part around the bars that moves without stretching
ARC = 8

eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
edits, queries = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_MeshQueries


def log(text):
    unreal.log("LOCKERVENT " + text)


def fresh_copy(src, dst):
    if eal.does_asset_exist(dst):
        assert eal.delete_asset(dst), "cannot replace " + dst
    asset = eal.duplicate_asset(src, dst)
    assert asset, "cannot create " + dst
    return asset


# ---------------------------------------------------------------- material
def make_material():
    mat = fresh_copy(MAT_SRC, MAT)

    def node(cls, x, y, **props):
        n = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(a, b, pin, out=""):
        assert mel.connect_material_expressions(a, out, b, pin), "cannot connect %s" % pin

    color = node(unreal.MaterialExpressionVertexColor, -1500, 500)
    moved = []
    for i, (name, channel) in enumerate((("VentUpperOffset", "R"), ("VentLowerOffset", "G"))):
        p = node(unreal.MaterialExpressionScalarParameter, -1500, 700 + 150 * i, parameter_name=name,
                 default_value=0.0, use_custom_primitive_data=True, primitive_data_index=i)
        m = node(unreal.MaterialExpressionMultiply, -1250, 600 + 150 * i)
        link(color, m, "A", channel)
        link(p, m, "B")
        moved.append(m)
    offset = node(unreal.MaterialExpressionAdd, -1050, 650)  # cm along the local Z axis of the mesh
    link(moved[0], offset, "A")
    link(moved[1], offset, "B")

    zero = node(unreal.MaterialExpressionConstant2Vector, -1050, 850, r=0.0, g=0.0)
    local = node(unreal.MaterialExpressionAppendVector, -850, 700)
    link(zero, local, "A")
    link(offset, local, "B")
    world = node(unreal.MaterialExpressionTransform, -650, 700,
                 transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                 transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(local, world, "")
    assert mel.connect_material_property(world, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

    # Keep the paint where it is while the holes move through it: V = 1 - Z / 100.
    scale = node(unreal.MaterialExpressionMultiply, -1050, 100, const_b=-0.01)
    link(offset, scale, "A")
    none = node(unreal.MaterialExpressionConstant, -1050, 0, r=0.0)
    shift = node(unreal.MaterialExpressionAppendVector, -900, 50)
    link(none, shift, "A")
    link(scale, shift, "B")
    coord = node(unreal.MaterialExpressionTextureCoordinate, -900, -100)
    uv = node(unreal.MaterialExpressionAdd, -700, 0)
    link(coord, uv, "A")
    link(shift, uv, "B")
    for prop in (unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_ROUGHNESS, unreal.MaterialProperty.MP_NORMAL):
        link(uv, mel.get_material_property_input_node(mat, prop), "UVs")
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat, False)

    mi = fresh_copy(MI_SRC, MI)
    mel.set_material_instance_parent(mi, mat)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    return mi


# ---------------------------------------------------------------- geometry
class Patch:
    """Triangles with their own vertices, so that their edges stay hard."""

    def __init__(self):
        self.v, self.n, self.uv, self.c, self.t = [], [], [], [], []

    def vert(self, p, n, uv, c):
        self.v.append(unreal.Vector(*p))
        self.n.append(unreal.Vector(*n))
        self.uv.append(unreal.Vector2D(*uv))
        self.c.append(c)
        return len(self.v) - 1

    def tri(self, a, b, c):
        # Unreal is left-handed: the front face normal is (c - a) x (b - a).
        p, q, r = self.v[a], self.v[b], self.v[c]
        up = (r - p).cross(q - p)
        assert up.length() > 1e-6, "degenerate triangle"
        self.t.append(unreal.IntVector(a, b, c) if up.dot(self.n[a]) > 0 else unreal.IntVector(a, c, b))

    def append_to(self, mesh):
        b = unreal.GeometryScriptSimpleMeshBuffers()
        for k, v in (("vertices", self.v), ("normals", self.n), ("uv0", self.uv), ("vertex_colors", self.c), ("triangles", self.t)):
            b.set_editor_property(k, v)
        edits.append_buffers_to_mesh(mesh, b, 0)


def bar_loop(zc):
    """Outline of one bar with round ends, counterclockwise in X/Z from the bottom right."""
    pts = []
    for cx, start in ((BAR_X1 - BAR_R, -90), (BAR_X0 + BAR_R, 90)):
        for i in range(ARC + 1):
            a = math.radians(start + 180.0 * i / ARC)
            pts.append((cx + BAR_R * math.cos(a), zc + BAR_R * math.sin(a), math.cos(a), math.sin(a)))
    return pts


def sheet(side):
    """Front (side=1) or back (side=-1) of the door with the holes left open."""
    s = Patch()

    def vert(x, z, c):
        return s.vert((x, side * Y, z), (0, side, 0), (x / 100.0, 1 - z / 100.0), c)

    bl, br, tl, tr = (vert(x, z, STILL) for z in (Z0, Z1) for x in (X0, X1))
    left, right = [], []
    for center, c in GROUPS:
        rows = [center - 2 * BAR_STEP - 1.0] + [center + (k + 0.5) * BAR_STEP for k in (-2, -1, 0, 1)] + [center + 2 * BAR_STEP + 1.0]
        l, r = ([vert(x, z, c) for z in rows] for x in (BAND_X0, BAND_X1))
        for k in range(5):
            p = [vert(x, z, c) for x, z, _, _ in bar_loop(center + (k - 2) * BAR_STEP)]
            h = ARC // 2
            ra, la = p[:ARC + 1], p[ARC + 1:]  # right end upwards, left end downwards
            for i in range(h):
                s.tri(ra[i], ra[i + 1], r[k])
                s.tri(ra[h + i], ra[h + i + 1], r[k + 1])
                s.tri(la[i], la[i + 1], l[k + 1])
                s.tri(la[h + i], la[h + i + 1], l[k])
            s.tri(ra[h], r[k], r[k + 1])
            s.tri(la[h], l[k], l[k + 1])
            s.tri(l[k], r[k], ra[0]); s.tri(l[k], ra[0], la[-1])
            s.tri(l[k + 1], r[k + 1], ra[-1]); s.tri(l[k + 1], ra[-1], la[0])
        if left:  # between the two groups
            s.tri(left[-1], right[-1], r[0]); s.tri(left[-1], r[0], l[0])
        left += l
        right += r
    # Every triangle outside the groups spans two straight lines, so moving a group never flips one.
    for a, b, inner in ((bl, tl, left), (br, tr, right)):
        for i in range(len(inner) - 1):
            s.tri(a, inner[i], inner[i + 1])
        s.tri(a, b, inner[-1])
    s.tri(bl, br, left[0]); s.tri(br, left[0], right[0])
    s.tri(tl, tr, left[-1]); s.tri(tr, left[-1], right[-1])
    return s


def walls():
    """Inside of the holes."""
    s = Patch()
    for center, c in GROUPS:
        for k in range(5):
            loop = bar_loop(center + (k - 2) * BAR_STEP)
            dist, prev, ring = 0.0, loop[-1], []
            for x, z, nx, nz in loop + loop[:1]:
                dist += math.hypot(x - prev[0], z - prev[1])
                prev = (x, z)
                ring.append([s.vert((x, y, z), (-nx, 0, -nz), (dist / 100.0, y / 100.0), c) for y in (-Y, Y)])
            for a, b in zip(ring, ring[1:]):
                s.tri(a[0], a[1], b[1]); s.tri(a[0], b[1], b[0])
    return s


def make_mesh(mi):
    sm = fresh_copy(SRC, DST)
    box = sm.get_bounding_box()
    lod = unreal.GeometryScriptMeshReadLOD()
    mesh, _ = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(
        sm, unreal.new_object(unreal.DynamicMesh), unreal.GeometryScriptCopyMeshFromAssetOptions(), lod)

    slots = [str(m.material_slot_name) for m in sm.static_materials]
    paint, rubber = (next(i for i, n in enumerate(slots) if k in n) for k in ("LockerPaint", "Rubber"))
    assert paint == 0
    doomed, bars, faces = [], 0, 0
    for t in range(queries.get_num_triangle_i_ds(mesh)):
        if not queries.is_valid_triangle_id(mesh, t):
            continue
        m = unreal.GeometryScript_Materials.get_triangle_material_id(mesh, t)
        m = m[0] if isinstance(m, tuple) else m
        r = queries.get_triangle_positions(mesh, t)
        pts = [p for p in (r if isinstance(r, tuple) else (r,)) if isinstance(p, unreal.Vector)]
        assert len(pts) == 3
        if m == rubber:
            doomed.append(t); bars += 1
        elif m == paint and any(all(abs(p.y - y) < 0.01 for p in pts) for y in (-Y, Y)):
            doomed.append(t); faces += 1
    log("removing %d bar and %d face triangles" % (bars, faces))
    assert bars == 440 and faces == 4, "the source door is not the expected mesh"
    ids = unreal.GeometryScript_List.convert_array_to_index_list(doomed, unreal.GeometryScriptIndexType.TRIANGLE)
    edits.delete_triangles_from_mesh(mesh, ids)
    unreal.GeometryScript_VertexColors.set_mesh_constant_vertex_color(mesh, STILL, unreal.GeometryScriptColorFlags(), True)
    for patch in (sheet(1), sheet(-1), walls()):
        patch.append_to(mesh)

    opt = unreal.GeometryScriptCopyMeshToAssetOptions()
    opt.set_editor_property("enable_recompute_normals", False)
    opt.set_editor_property("enable_recompute_tangents", True)
    opt.set_editor_property("enable_remove_degenerates", False)
    opt.set_editor_property("emit_transaction", False)
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, sm, opt, unreal.GeometryScriptMeshWriteLOD())
    sm.set_material(paint, mi)

    for name, (center, _) in zip(("VentLower", "VentUpper"), GROUPS):
        socket = unreal.new_object(unreal.StaticMeshSocket, sm)
        socket.set_editor_property("socket_name", name)
        socket.set_editor_property("relative_location", unreal.Vector((BAR_X0 + BAR_X1) / 2, 0, center))
        sm.add_socket(socket)
    # The holes are for looking only: the original solid box stops bullets and enemy sight, also for complex traces.
    sm.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    eal.save_loaded_asset(sm, False)

    new = sm.get_bounding_box()
    assert (new.min - box.min).length() < 0.05 and (new.max - box.max).length() < 0.05, "bounds changed"
    log("saved %s sections=%d triangles=%d" % (sm.get_path_name(), sm.get_num_sections(0), sm.get_num_triangles(0)))


make_mesh(make_material())
log("done")
