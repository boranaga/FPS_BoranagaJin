"""Run inside Unreal Editor (Python Editor Script Plugin enabled).
Creates /Game/Radar/Materials/M_LaserRadar without overwriting existing assets.
Assign it to BP_LaserRadar > Radar|Visual > LaserMaterial afterwards.
"""
import unreal

FOLDER = "/Game/Radar/Materials"
NAME = "M_LaserRadar"
PATH = f"{FOLDER}/{NAME}"


def create_material():
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(PATH):
        material = assets.load_asset(PATH)
        if not isinstance(material, unreal.Material):
            raise RuntimeError(f"Existing asset is not a Material: {PATH}")
        unreal.log_warning(f"{PATH} already exists; left unchanged. Verify LaserColor and EmissiveStrength.")
        return material
    if not assets.does_directory_exist(FOLDER):
        assets.make_directory(FOLDER)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew()
    )
    if material is None:
        raise RuntimeError(f"Unable to create {PATH}")

    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("used_with_instanced_static_meshes", True)

    mel = unreal.MaterialEditingLibrary
    color = mel.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -560, -80)
    color.set_editor_property("parameter_name", "LaserColor")
    color.set_editor_property("default_value", unreal.LinearColor(0.02, 0.3, 1.0, 1.0))
    strength = mel.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -560, 150)
    strength.set_editor_property("parameter_name", "EmissiveStrength")
    strength.set_editor_property("default_value", 12.0)
    multiply = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -270, -30)
    if not mel.connect_material_expressions(color, "", multiply, "A"):
        raise RuntimeError("Could not connect LaserColor to Multiply.A")
    if not mel.connect_material_expressions(strength, "", multiply, "B"):
        raise RuntimeError("Could not connect EmissiveStrength to Multiply.B")
    if not mel.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Could not connect Multiply to Emissive Color; check material editor/Substrate settings.")
    mel.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError(f"Could not save {PATH}")
    unreal.log(f"Created {PATH}; assign it to LaserMaterial on BP_LaserRadar.")
    return material


if __name__ == "__main__":
    create_material()
