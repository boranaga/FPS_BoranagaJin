# Render the imported props in an unsaved blank level to check the materials. Saves no asset or map.
# UnrealEditor <uproject> -ExecCmds="py <this file>"   (closes itself; a commandlet renders black)
import unreal, os

HERE = os.path.dirname(os.path.abspath(__file__))
NAMES = ["OxygenRack", "CryoPod", "HydroponicsRack", "HoloTable", "ReactorCore", "MedScanBed",
         "CommDish", "EVAChargeStation", "VentFan", "MaintDrone", "AirlockHatch", "ServerRack"]

# no new_blank_map(): it crashes in a commandlet. Work far above whatever is loaded, never save.
Z = 500000
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

def place(sm, loc):
    # spawn_actor_from_object() crashes in a commandlet; spawn the class and assign the mesh
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, loc)
    a.static_mesh_component.set_static_mesh(sm)
    return a


for i, name in enumerate(NAMES):
    sm = unreal.load_asset("/Game/Fab/SpaceProps/SM_SP_" + name)
    a = place(sm, unreal.Vector((i % 4) * 300, (i // 4) * -420, Z))
    a.set_actor_rotation(unreal.Rotator(0, 0, -20), False)
floor = place(unreal.load_asset("/Engine/BasicShapes/Plane"), unreal.Vector(450, -400, Z - 1))
floor.set_actor_scale3d(unreal.Vector(60, 60, 1))

for rot, lux in ((unreal.Rotator(0, -45, -60), 4.0), (unreal.Rotator(0, -30, -140), 2.0),
                 (unreal.Rotator(0, -20, 60), 1.5)):
    light = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, Z + 500), rot)
    light.light_component.set_intensity(lux)
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, Z + 500))
sc = sky.light_component
sc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
sc.set_editor_property("cubemap", unreal.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"))
sc.set_intensity(1.0)
sc.recapture_sky()

rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1440, unreal.TextureRenderTargetFormat.RTF_RGBA8)
eye, target = unreal.Vector(450, 1250, Z + 850), unreal.Vector(450, -420, Z + 60)
cap = actors.spawn_actor_from_class(unreal.SceneCapture2D, eye,
                                    unreal.MathLibrary.find_look_at_rotation(eye, target))
c = cap.capture_component2d
c.set_editor_property("texture_target", rt)
c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
c.set_editor_property("fov_angle", 42)
c.set_editor_property("capture_every_frame", False)
pp = c.get_editor_property("post_process_settings")
for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL),
             ("auto_exposure_apply_physical_camera_exposure", False), ("auto_exposure_bias", 0.0)):
    pp.set_editor_property("override_" + k, True)
    pp.set_editor_property(k, v)
c.set_editor_property("post_process_settings", pp)
state = {"t": 0.0}


def tick(dt):
    state["t"] += dt
    if state["t"] < 45:  # let shaders finish compiling
        c.capture_scene()
        return
    unreal.unregister_slate_post_tick_callback(handle)
    c.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, os.path.join(HERE, "preview"), "_unreal.png")
    unreal.log("SPREVIEW done")
    # hard exit: nothing may be saved, so no save prompt either
    os._exit(0)


handle = unreal.register_slate_post_tick_callback(tick)
