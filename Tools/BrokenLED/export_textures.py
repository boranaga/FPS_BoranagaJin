# Read-only: export the Diffuse/Mask/Emissive textures used by the intact meshes' MIs to Tools/BrokenLED/preview/tex (nothing saved in Content).
import unreal, os
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools", "BrokenLED", "preview", "tex")
os.makedirs(OUT, exist_ok=True)
MESHES = ["/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Main",
          "/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Sec_B",
          "/Game/StarterBundle/ModularSci_Int/Meshes/SM_Win_Ceiling_B"]
MEL = unreal.MaterialEditingLibrary
done = set()
for p in MESHES:
    for s in unreal.load_asset(p).static_materials:
        mi = s.material_interface
        for pname in ("Diffuse", "Mask", "Emissive"):
            try:
                tex = MEL.get_material_instance_texture_parameter_value(mi, pname)
            except Exception as e:
                tex = None
            if not tex:
                continue
            fn = os.path.join(OUT, tex.get_name() + ".png")
            if tex.get_name() not in done:
                t = unreal.AssetExportTask(); t.object = tex; t.filename = fn
                t.automated = True; t.prompt = False; t.replace_identical = True
                t.exporter = unreal.TextureExporterPNG()
                ok = unreal.Exporter.run_asset_export_task(t); done.add(tex.get_name())
            else:
                ok = "dup"
            unreal.log("TEXEXPORT %s %s %s -> %s ok=%s" % (p.split('/')[-1], mi.get_name(), pname, tex.get_name(), ok))
        for v in ("R Color", "G Color", "Other Color", "Light Color"):
            try:
                c = MEL.get_material_instance_vector_parameter_value(mi, v)
                sc = {n: round(MEL.get_material_instance_scalar_parameter_value(mi, n), 3) for n in ("Light Intensity", "Diffuse Desaturation", "Brightness", "Desaturation")}
                unreal.log("TEXPARAM %s %s=(%.2f,%.2f,%.2f) %s" % (mi.get_name(), v, c.r, c.g, c.b, sc))
            except Exception:
                pass
