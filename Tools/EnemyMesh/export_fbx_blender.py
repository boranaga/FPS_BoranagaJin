# Step 4. blender -b --factory-startup -P export_fbx_blender.py : SK_Enemy_Gaunt.fbx. Then import_enemy_mesh.py in Unreal.
import bpy
D=__import__("os").environ["ENEMY_MESH_FILES"].rstrip("/\\")+"/"
bpy.ops.wm.open_mainfile(filepath=D+'gaunt.blend'); ob=bpy.data.objects['SK_Enemy_Gaunt']; arm=ob.parent
M=arm.matrix_world.copy(); arm.parent=None; arm.matrix_world=M; ob.data.materials[0].name='Skin'
bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); arm.select_set(True); bpy.context.view_layer.objects.active=arm
bpy.ops.export_scene.fbx(filepath=D+'SK_Enemy_Gaunt.fbx',use_selection=True,object_types={'ARMATURE','MESH'},axis_forward='-Y',axis_up='Z',add_leaf_bones=False,bake_anim=False,mesh_smooth_type='OFF',use_tspace=False,primary_bone_axis='Y',secondary_bone_axis='X',use_armature_deform_only=False,apply_scale_options='FBX_SCALE_NONE')
