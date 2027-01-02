"""Inventory icons of the melee weapons, rendered from their meshes in an empty, unsaved level. Needs the full editor, not a commandlet:
set MELEE_ICONS=<folder>
UnrealEditor-Cmd <uproject> /Engine/Maps/Templates/Template_Default -ExecCmds="py <this file>" -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
It ends the editor itself. Then: python cut_melee_icons.py <folder>"""
import ctypes
import os
import unreal

FOLDER, Z = os.environ["MELEE_ICONS"], 500000
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for turn, power in ((unreal.Rotator(0, -50, 60), 5.0), (unreal.Rotator(0, -35, -120), 3.0), (unreal.Rotator(0, -80, 20), 3.0)):
    actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, Z + 500), turn).light_component.set_intensity(power)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, Z + 500)).light_component
sky.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
sky.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
sky.set_intensity(4.0)
sky.recapture_sky()
VIEWS = {}
for index, name in enumerate(("Crowbar", "PipeWrench")):
    mesh = unreal.load_asset("/Game/Fab/SpaceProps/SM_SP_" + name)
    for outline in (False, True):
        y = index * 10000 + (5000 if outline else 0)
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, y, Z), unreal.Rotator(0, 0, 45))
        actor.static_mesh_component.set_static_mesh(mesh)
        for slot, entry in enumerate(mesh.static_materials):
            if outline:
                actor.static_mesh_component.set_material(slot, unreal.load_asset("/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly"))
            else:
                unreal.log_warning("MELEEX %s slot %d %s" % (name, slot, entry.material_interface.get_name()))
        target = unreal.RenderingLibrary.create_render_target2d(world, 1024, 1024, unreal.TextureRenderTargetFormat.RTF_RGBA8)
        view = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, y, Z + 250), unreal.Rotator(0, -90, 0)).capture_component2d
        for key, value in (("texture_target", target), ("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR), ("fov_angle", 20.0), ("capture_every_frame", False)):
            view.set_editor_property(key, value)
        # Without this the camera model of the capture is in the picture.
        view.set_editor_property("primitive_render_mode", unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
        view.show_only_actor_components(actor)
        look = view.get_editor_property("post_process_settings")
        for key, value in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False), ("auto_exposure_bias", 1.2)):
            look.set_editor_property("override_" + key, True)
            look.set_editor_property(key, value)
        view.set_editor_property("post_process_settings", look)
        VIEWS[name + ("_outline" if outline else "")] = (view, target)
STATE = {"time": 0.0}


def tick(seconds):
    STATE["time"] += seconds
    for view, _ in VIEWS.values():
        view.capture_scene()
    if STATE["time"] < 8:
        return
    for name, (_, target) in VIEWS.items():
        unreal.RenderingLibrary.export_render_target(world, target, FOLDER, name + ".png")
    kernel = ctypes.windll.kernel32
    kernel.GetCurrentProcess.restype = ctypes.c_void_p
    kernel.TerminateProcess(ctypes.c_void_p(kernel.GetCurrentProcess()), 0)


unreal.register_slate_post_tick_callback(tick)
