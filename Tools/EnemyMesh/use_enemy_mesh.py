"""Gives BP_EnemyMonster_B the gaunt mesh, or with ENEMY_MESH_OLD=1 the mesh it had before. Run like import_enemy_mesh.py."""
import os
import unreal

L, BP = unreal.EditorAssetLibrary, "/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B"
path = "/Game/BORANAGA/Enemy/Mesh/SK_Monster_B" if os.environ.get("ENEMY_MESH_OLD") else "/Game/BORANAGA/Enemy/Mesh/Gaunt/SK_Enemy_Gaunt"
enemy = unreal.get_default_object(L.load_blueprint_class(BP))
enemy.mesh.set_skeletal_mesh_asset(unreal.load_asset(path))
unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(BP))
L.save_asset(BP, False)
mesh = unreal.get_default_object(L.load_blueprint_class(BP)).mesh
unreal.log("MESH now %s physics %s anim %s scale %s" % (mesh.get_skeletal_mesh_asset().get_name(), mesh.get_skeletal_mesh_asset().physics_asset.get_name(), mesh.get_editor_property("anim_class").get_name(), mesh.relative_scale3d.z))
if os.environ.get("ENEMY_MESH_QUIT"):
    unreal.SystemLibrary.quit_editor()
