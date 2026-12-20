# Unreal editor script: placeable Blueprint of the C++ ASteelLocker, next to its meshes.
import unreal

PATH, NAME = "/Game/Fab/Furniture", "BP_SteelLocker"
if not unreal.EditorAssetLibrary.does_asset_exist(PATH + "/" + NAME):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.load_class(None, "/Script/FPS_BoranagaJin.SteelLocker"))
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PATH, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
cls = unreal.load_class(None, PATH + "/" + NAME + "." + NAME + "_C")
meshes = [c.static_mesh.get_name() for c in unreal.get_default_object(cls).get_components_by_class(unreal.StaticMeshComponent)]
unreal.log("LOCKERBP %s meshes=%s" % (cls.get_name(), meshes))
