"""Mesh and materials of the gas mask, and the pickup Blueprint that shows them. Run headless with the editor closed:
set GASMASK_FILES=<folder of make_gasmask_files.py>
UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin,GeometryScripting
    -unattended -RenderOffscreen -AllowCommandletRendering
Safe to run again. The icons are imported by import_gasmask_icons.py.
"""
import json
import os
import unreal

E = unreal.EditorAssetLibrary
M = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty
ROOT = "/Game/BORANAGA/Items/GasMask"
PICKUP = "/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask"
DATA = json.load(open(os.path.join(os.environ["GASMASK_FILES"], "gasmask.json")))
# color, metallic, roughness, triangles left of the soft part
LOOK = {"Rubber": ((0.018, 0.019, 0.021), 0.0, 0.62, 11000), "Frame": ((0.05, 0.054, 0.062), 0.35, 0.42, 5000),
        "Visor": ((0.012, 0.03, 0.042), 0.0, 0.06, 1500), "Strap": ((0.05, 0.047, 0.038), 0.0, 0.92, 1600),
        "Filter": ((0.10, 0.125, 0.075), 0.15, 0.5, 0), "Label": ((0.55, 0.36, 0.03), 0.0, 0.5, 0)}


def material(name, color, metallic, roughness):
    path = "%s/M_GasMask_%s" % (ROOT, name)
    m = E.load_asset(path) if E.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_GasMask_" + name, ROOT, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    c = M.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, 0)
    c.set_editor_property("constant", unreal.LinearColor(*color, 1))
    assert M.connect_material_property(c, "", P.MP_BASE_COLOR)
    for value, prop, y in ((metallic, P.MP_METALLIC, 200), (roughness, P.MP_ROUGHNESS, 300)):
        n = M.create_material_expression(m, unreal.MaterialExpressionConstant, -400, y)
        n.set_editor_property("r", value)
        assert M.connect_material_property(n, "", prop)
    M.recompile_material(m)
    E.save_loaded_asset(m, False)
    return m


# The mask lies on its harness with the visor up: +X of the model becomes +Z.
points = [p for part in DATA.values() for p in part["points"]]
low, high = [min(p[i] for p in points) for i in range(3)], [max(p[i] for p in points) for i in range(3)]


def place(p):
    return unreal.Vector((low[2] + high[2]) / 2 - p[2], p[1], p[0] - low[0])


def buffers(points, triangles):
    used = sorted({i for t in triangles for i in t})
    index = {old: new for new, old in enumerate(used)}
    b = unreal.GeometryScriptSimpleMeshBuffers()
    b.set_editor_property("vertices", [place(points[i]) for i in used])
    b.set_editor_property("uv0", [unreal.Vector2D(points[i][1] * 0.05, points[i][2] * 0.05) for i in used])
    b.set_editor_property("triangles", [unreal.IntVector(*(index[i] for i in t)) for t in triangles])
    return b


mesh, slots = unreal.DynamicMesh(), []
edit, query = unreal.GeometryScript_MeshEdits, unreal.GeometryScript_MeshQueries
for slot, (name, (color, metallic, roughness, count)) in enumerate(LOOK.items()):
    slots.append((name, material(name, color, metallic, roughness)))
    part = DATA[name]
    soft, hard = part["triangles"][:part["soft"]], part["triangles"][part["soft"]:]
    if soft:
        piece = unreal.DynamicMesh()
        edit.append_buffers_to_mesh(piece, buffers(part["points"], soft), 0)
        unreal.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(piece, count, unreal.GeometryScriptSimplifyMeshOptions())
        unreal.GeometryScript_Materials.enable_material_i_ds(piece)
        unreal.GeometryScript_Materials.clear_material_i_ds(piece, slot)
        edit.append_mesh(mesh, piece, unreal.Transform())
    if hard:
        edit.append_buffers_to_mesh(mesh, buffers(part["points"], hard), slot)
if query.get_mesh_volume_area(mesh)[1] < 0:
    unreal.GeometryScript_Normals.flip_normals(mesh)
split = unreal.GeometryScriptSplitNormalsOptions()
split.set_editor_property("opening_angle_deg", 50.0)
unreal.GeometryScript_Normals.compute_split_normals(mesh, split, unreal.GeometryScriptCalculateNormalsOptions())

PATH = ROOT + "/SM_GasMask"
if E.does_asset_exist(PATH):
    asset = E.load_asset(PATH)
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, asset, unreal.GeometryScriptCopyMeshToAssetOptions(), unreal.GeometryScriptMeshWriteLOD())
else:
    asset = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, PATH, unreal.GeometryScriptCreateNewStaticMeshAssetOptions())[0]
asset.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=m, material_slot_name=n) for n, m in slots])
options = unreal.GeometryScriptCollisionFromMeshOptions()
options.set_editor_property("method", unreal.GeometryScriptCollisionGenerationMethod.ALIGNED_BOXES)
options.set_editor_property("max_shape_count", 1)
unreal.GeometryScript_Collision.set_static_mesh_collision_from_mesh(mesh, asset, options)
E.save_loaded_asset(asset, False)
unreal.log_warning("GM mesh triangles %d box %s slots %d" % (asset.get_num_triangles(0), asset.get_bounding_box(), asset.get_num_sections(0)))

pickup = unreal.get_default_object(unreal.load_class(None, PICKUP + ".BP_PickUp_GasMask_C"))
body = next(c for c in pickup.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "IntactMesh")
body.set_editor_property("static_mesh", asset)
body.set_editor_property("override_materials", [])
body.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
E.save_asset(PICKUP, False)
unreal.log_warning("GM done")
