import bpy, os, sys
src = sys.argv[sys.argv.index("--")+1]
for f in sorted(os.listdir(src)):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=os.path.join(src,f))
    for o in bpy.context.scene.objects:
        if o.type=='MESH':
            me=o.data
            print("PROBE",f,o.name,len(me.vertices),len(me.polygons),[m.name if m else None for m in me.materials],tuple(round(d,1) for d in o.dimensions),tuple(round(s,3) for s in o.scale),tuple(round(r,3) for r in o.rotation_euler), len(me.uv_layers))
