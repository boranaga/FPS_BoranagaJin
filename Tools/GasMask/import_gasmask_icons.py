"""Replaces the two gas mask icons in place, so DT_Item keeps its references. The import needs the full editor, not a commandlet:
set GASMASK_FILES=<folder of make_gasmask_files.py>
UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
With GASMASK_SHOT=<png>, and -ExecCmds="py <this file>" instead of -ExecutePythonScript so that the editor keeps running, it also takes a picture of the pickup in an empty level that is not saved.
"""
import os
import unreal

FOLDER, UI = os.environ["GASMASK_FILES"], "/Game/BORANAGA/UI"
for name in ("GasMaskIMG", "DepletedGasMaskIMG"):
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(FOLDER, name + ".png")), ("destination_path", UI), ("destination_name", name),
                       ("automated", True), ("replace_existing", True), ("replace_existing_settings", True), ("save", False)):
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = unreal.EditorAssetLibrary.load_asset(UI + "/" + name)
    t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    t.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    t.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_loaded_asset(t, False)
    unreal.log_warning("GM icon %s %dx%d" % (name, t.blueprint_get_size_x(), t.blueprint_get_size_y()))

SHOT, STATE = os.environ.get("GASMASK_SHOT"), {"ticks": 0}


def stage():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level("/Temp/GasMaskShot")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    floor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, -5))
    floor.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    floor.set_actor_scale3d(unreal.Vector(10, 10, 0.1))
    for at, power, radius in (((60, 80, 120), 9000, 15), ((-90, -60, 90), 4000, 25)):
        light = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(*at))
        light.point_light_component.set_editor_property("intensity", power)
        light.point_light_component.set_editor_property("source_radius", radius)
    pickup = actors.spawn_actor_from_class(unreal.load_class(None, "/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C"), unreal.Vector(0, 0, 0))
    body = next(c for c in pickup.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "IntactMesh")
    unreal.log_warning("GM pickup shows %s" % body.static_mesh.get_path_name())
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for i, eye in enumerate(((62, 18, 58), (48, -60, 26))):
        target = unreal.RenderingLibrary.create_render_target2d(world, 1200, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
        eye = unreal.Vector(*eye)
        camera = actors.spawn_actor_from_class(unreal.SceneCapture2D, eye, unreal.MathLibrary.find_look_at_rotation(eye, unreal.Vector(0, 0, 5)))
        capture = camera.capture_component2d
        capture.set_editor_property("texture_target", target)
        capture.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        capture.set_editor_property("fov_angle", 32.0)
        capture.set_editor_property("always_persist_rendering_state", True)
        STATE.setdefault("views", []).append((capture, target))
    STATE["world"] = world


def tick(_):
    STATE["ticks"] += 1
    for capture, target in STATE["views"]:
        capture.capture_scene()
    if STATE["ticks"] == 250:
        unreal.unregister_slate_post_tick_callback(STATE["handle"])
        for i, (_, target) in enumerate(STATE["views"]):
            unreal.RenderingLibrary.export_render_target(STATE["world"], target, os.path.dirname(SHOT), "%d_%s" % (i, os.path.basename(SHOT)))
        unreal.SystemLibrary.quit_editor()


if SHOT:
    stage()
    STATE["handle"] = unreal.register_slate_post_tick_callback(tick)
else:
    unreal.SystemLibrary.quit_editor()
