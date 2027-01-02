"""Inventory icon of the repair kit, rendered from its mesh in an empty, unsaved level. Needs the full editor, not a commandlet:
UnrealEditor-Cmd <uproject> <empty map> -ExecCmds="py <this file>" -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
It ends the editor itself. REPAIR_ICON is the folder for the png."""
import ctypes
import os
import unreal

FOLDER, Z = os.environ["REPAIR_ICON"], 500000
PAINTED = (0,)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
kit = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, Z))
mesh = unreal.load_asset("/Game/Fab/SpaceProps/SM_SP_RepairKit")
kit.static_mesh_component.set_static_mesh(mesh)
# Bare metal is black without a room around it, so the dark metal is painted here.
paint = unreal.load_asset("/Game/BORANAGA/Weapons/ThrowableWeapon/Materials/MI_Throwable_ChemLightCap")
for slot, entry in enumerate(mesh.static_materials):
    unreal.log_warning("DOORX slot %d %s" % (slot, entry.material_interface.get_name()))
    if slot in PAINTED:
        kit.static_mesh_component.set_material(slot, paint)
# The same kit in one colour, far away, for the outline.
shape = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 5000, Z))
shape.static_mesh_component.set_static_mesh(mesh)
for slot in range(len(mesh.static_materials)):
    shape.static_mesh_component.set_material(slot, unreal.load_asset("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly"))
for turn, power in ((unreal.Rotator(0, -50, 150), 5.0), (unreal.Rotator(0, -35, -120), 3.0), (unreal.Rotator(0, -80, 20), 3.0)):
    actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, Z + 500), turn).light_component.set_intensity(power)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, Z + 500)).light_component
sky.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
sky.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
sky.set_intensity(3.0)
sky.recapture_sky()
VIEWS = {}
for name, y in (("color", 0), ("outline", 5000)):
    target = unreal.RenderingLibrary.create_render_target2d(world, 1024, 1024, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    eye, middle = unreal.Vector(70, y + 100, Z + 74), unreal.Vector(0, y, Z + 13)
    view = actors.spawn_actor_from_class(unreal.SceneCapture2D, eye, unreal.MathLibrary.find_look_at_rotation(eye, middle)).capture_component2d
    for key, value in (("texture_target", target), ("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR), ("fov_angle", 20.0), ("capture_every_frame", False)):
        view.set_editor_property(key, value)
    look = view.get_editor_property("post_process_settings")
    for key, value in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False), ("auto_exposure_bias", 0.0)):
        look.set_editor_property("override_" + key, True)
        look.set_editor_property(key, value)
    view.set_editor_property("post_process_settings", look)
    VIEWS[name] = (view, target)
STATE = {"time": 0.0}


def tick(seconds):
    STATE["time"] += seconds
    for view, _ in VIEWS.values():
        view.capture_scene()
    if STATE["time"] < 12:
        return
    for name, (_, target) in VIEWS.items():
        unreal.RenderingLibrary.export_render_target(world, target, FOLDER, name + ".png")
    kernel = ctypes.windll.kernel32
    kernel.GetCurrentProcess.restype = ctypes.c_void_p
    kernel.TerminateProcess(ctypes.c_void_p(kernel.GetCurrentProcess()), 0)


unreal.register_slate_post_tick_callback(tick)
