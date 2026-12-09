# Read-only: list material slots / parents / parameters of the intact meshes and existing broken MIs.
import unreal
MESHES = ["/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Main",
          "/Game/StarterBundle/ModularScifiHallways/Meshes/SM_Hall_Ceiling_Sec_B",
          "/Game/StarterBundle/ModularSci_Int/Meshes/SM_Win_Ceiling_B"]
MEL = unreal.MaterialEditingLibrary
def dump(mi, tag):
    if mi is None: return
    par = mi.get_editor_property("parent") if isinstance(mi, unreal.MaterialInstance) else None
    base = mi.get_base_material()
    vec = [str(n) for n in MEL.get_vector_parameter_names(mi)]
    sca = [str(n) for n in MEL.get_scalar_parameter_names(mi)]
    tex = [str(n) for n in MEL.get_texture_parameter_names(mi)]
    vals = {}
    for n in vec:
        try: vals[n] = str(MEL.get_material_instance_vector_parameter_value(mi, n)) if isinstance(mi, unreal.MaterialInstanceConstant) else "?"
        except Exception as e: vals[n] = "err"
    unreal.log("MATINFO %s %s parent=%s base=%s vec=%s sca=%s tex=%s vals=%s" % (tag, mi.get_path_name(), par.get_path_name() if par else None, base.get_path_name() if base else None, vec, sca, tex, vals))
for p in MESHES:
    sm = unreal.load_asset(p)
    for i, s in enumerate(sm.static_materials):
        dump(s.material_interface, "%s[%d:%s]" % (p.split('/')[-1], i, s.material_slot_name))
for n in ["MI_SM_BrokenLED_Dark", "MI_SM_BrokenLED_Mat0", "MI_SM_BrokenLongLED_Mat0", "MI_SM_BrokenLongLED_Dark1"]:
    dump(unreal.load_asset("/Game/BORANAGA/Objects/BrokenMeshes/" + n), "existing")
