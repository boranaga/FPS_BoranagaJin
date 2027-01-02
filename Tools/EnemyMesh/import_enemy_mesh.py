"""Imports the gaunt enemy (mesh, textures, materials) onto the skeleton of Monster_10. Needs the full editor:
set ENEMY_MESH_FILES=<folder with SK_Enemy_Gaunt.fbx and T_Enemy_Gaunt_*.png>
UnrealEditor-Cmd <uproject> /Engine/Maps/Entry -ExecCmds="py <this file>" -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
Set ENEMY_MESH_QUIT=1 to close the editor at the end.
"""
import os
import unreal

FOLDER, OUT = os.environ["ENEMY_MESH_FILES"], "/Game/BORANAGA/Enemy/Mesh/Gaunt"
SKELETON = "/Game/Monster_Pack_3/Meshes/Monster_10/SKEL_Monster_10_Skeleton"
PHYSICS = OUT + "/PA_Enemy_Gaunt"
L, T, M = unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialEditingLibrary


def run(name, file, options=None):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(FOLDER, file)), ("destination_path", OUT), ("destination_name", name), ("automated", True),
                       ("replace_existing", True), ("replace_existing_settings", True), ("save", False), ("options", options)):
        if value is not None:
            task.set_editor_property(key, value)
    T.import_asset_tasks([task])
    return unreal.load_asset(OUT + "/" + name)


def texture(name, kind, srgb):
    t = run(name, name + ".png")
    t.set_editor_property("compression_settings", kind)
    t.set_editor_property("srgb", srgb)
    t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_CHARACTER_NORMAL_MAP if name.endswith("_N") else unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
    L.save_loaded_asset(t, False)
    return t


def material(name):
    path = OUT + "/" + name
    m = unreal.load_asset(path) if L.does_asset_exist(path) else T.create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
    M.delete_all_material_expressions(m)
    m.set_editor_property("used_with_skeletal_mesh", True)
    return m


def sample(m, tex, name, kind, y):
    e = M.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("texture", tex)
    e.set_editor_property("sampler_type", kind)
    return e


def scaled(m, source, pin, name, value, y, prop):
    p = M.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, y + 120)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", value)
    x = M.create_material_expression(m, unreal.MaterialExpressionMultiply, -200, y)
    M.connect_material_expressions(source, pin, x, "A")
    M.connect_material_expressions(p, "", x, "B")
    M.connect_material_property(x, "", prop)


C, P, K = unreal.TextureCompressionSettings, unreal.MaterialProperty, unreal.MaterialSamplerType


def main():
    colour, normal = texture("T_Enemy_Gaunt_D", C.TC_DEFAULT, True), texture("T_Enemy_Gaunt_N", C.TC_NORMALMAP, False)
    orm, eye = texture("T_Enemy_Gaunt_ORM", C.TC_MASKS, False), texture("T_Enemy_Gaunt_Eye_D", C.TC_DEFAULT, True)

    skin = material("M_Enemy_Gaunt")
    scaled(skin, sample(skin, colour, "BaseColor", K.SAMPLERTYPE_COLOR, 0), "RGB", "Brightness", 1.0, 0, P.MP_BASE_COLOR)
    M.connect_material_property(sample(skin, normal, "Normal", K.SAMPLERTYPE_NORMAL, 300), "RGB", P.MP_NORMAL)
    packed = sample(skin, orm, "OcclusionRoughness", K.SAMPLERTYPE_MASKS, 600)
    M.connect_material_property(packed, "R", P.MP_AMBIENT_OCCLUSION)
    scaled(skin, packed, "G", "RoughnessScale", 1.0, 600, P.MP_ROUGHNESS)
    wet = material("M_Enemy_Gaunt_Eye")
    scaled(wet, sample(wet, eye, "BaseColor", K.SAMPLERTYPE_COLOR, 0), "RGB", "Brightness", 1.0, 0, P.MP_BASE_COLOR)
    r = M.create_material_expression(wet, unreal.MaterialExpressionScalarParameter, -400, 400)
    r.set_editor_property("parameter_name", "Roughness")
    r.set_editor_property("default_value", 0.18)
    M.connect_material_property(r, "", P.MP_ROUGHNESS)
    for m in (skin, wet):
        M.recompile_material(m)
        L.save_loaded_asset(m, False)

    ui = unreal.FbxImportUI()
    for key, value in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH), ("skeleton", unreal.load_asset(SKELETON)),
                       ("create_physics_asset", False), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("automated_import_should_detect_type", False)):
        ui.set_editor_property(key, value)
    data = ui.skeletal_mesh_import_data
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    data.set_editor_property("update_skeleton_reference_pose", False)
    data.set_editor_property("use_t0_as_ref_pose", False)
    mesh = run("SK_Enemy_Gaunt", "SK_Enemy_Gaunt.fbx", ui)
    slots = []
    for old in mesh.materials:
        slot = unreal.SkeletalMaterial()
        slot.set_editor_property("material_slot_name", old.material_slot_name)
        slot.set_editor_property("material_interface", wet if "Eye" in str(old.material_slot_name) else skin)
        slots.append(slot)
    mesh.set_editor_property("materials", slots)
    if not mesh.physics_asset and L.does_asset_exist(PHYSICS):
        unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).assign_physics_asset(mesh, unreal.load_asset(PHYSICS))
    L.save_loaded_asset(mesh, False)
    unreal.log("MESH %s slots %s bounds %s physics %s skeleton %s" % (mesh.get_path_name(), [(str(s.material_slot_name), s.material_interface.get_name()) for s in mesh.materials], mesh.get_bounds(), mesh.physics_asset and mesh.physics_asset.get_path_name(), mesh.skeleton.get_name()))
    return mesh


mesh = main()
if os.environ.get("ENEMY_MESH_QUIT"):
    unreal.log("MESH dirty %s" % [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()])
    unreal.SystemLibrary.quit_editor()
