# Unreal editor script: import the Quaternius Modular SciFi MegaKit (free) and the Voxmill station sampler.
# Creates only new assets (existing ones are skipped). No map is touched.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import unreal, os, glob, json

SRC = "C:/Users/MS/Downloads/SciFi_Extracted/"
QS_SRC = SRC + "Quaternius/Modular SciFi MegaKit[Standard]/"
VX_SRC = SRC + "Voxmill/Free_SciFi_Station_Sampler/"
QS = "/Game/Fab/QuaterniusSciFi"
VX = "/Game/Fab/VoxmillStation"

for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0",
           "Interchange.FeatureFlags.Import.PNG 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty
TC = unreal.TextureCompressionSettings
ST = unreal.MaterialSamplerType


def texture(path, folder, kind="color"):
    name = os.path.splitext(os.path.basename(path))[0]
    asset = folder + "/" + name
    if eal.does_asset_exist(asset):
        return unreal.load_asset(asset)
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.save = False
    tools.import_asset_tasks([task])
    t = unreal.load_asset(asset)
    assert t, "texture import failed: " + path
    if kind == "normal":
        t.set_editor_property("compression_settings", TC.TC_NORMALMAP)
        t.set_editor_property("srgb", False)
        t.set_editor_property("flip_green_channel", True)  # OpenGL-style source maps
    elif kind == "masks":
        t.set_editor_property("compression_settings", TC.TC_MASKS)
        t.set_editor_property("srgb", False)
    else:
        t.set_editor_property("compression_settings", TC.TC_DEFAULT)
        t.set_editor_property("srgb", True)
    eal.save_loaded_asset(t, False)
    return t


# ---------------------------------------------------------------- materials
def node(m, cls, x, y, **props):
    n = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def out(src, pin, prop):
    assert mel.connect_material_property(src, pin, prop), "output link failed %s" % prop


def mul(m, a, apin, b, bpin, x, y):
    n = node(m, unreal.MaterialExpressionMultiply, x, y)
    assert mel.connect_material_expressions(a, apin, n, "A")
    assert mel.connect_material_expressions(b, bpin, n, "B")
    return n


def color(m, y, value=(1, 1, 1)):
    return node(m, unreal.MaterialExpressionVectorParameter, -900, y, parameter_name="Color",
                default_value=unreal.LinearColor(value[0], value[1], value[2], 1))


def scalar(m, name, value, y):
    return node(m, unreal.MaterialExpressionScalarParameter, -600, y, parameter_name=name, default_value=value)


def sample(m, name, tex, sampler, y):
    return node(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, y,
                parameter_name=name, texture=tex, sampler_type=sampler)


def master(folder, name, build, blend=None, two_sided=False):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    m = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    if blend:
        m.set_editor_property("blend_mode", blend)
    m.set_editor_property("two_sided", two_sided)
    build(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def build_flat(m):
    c = color(m, -200)
    out(c, "", MP.MP_BASE_COLOR)
    out(scalar(m, "Metallic", 0.0, 100), "", MP.MP_METALLIC)
    out(scalar(m, "Roughness", 0.5, 200), "", MP.MP_ROUGHNESS)
    out(mul(m, c, "", scalar(m, "Emissive", 0.0, 320), "", -350, 300), "", MP.MP_EMISSIVE_COLOR)


def build_glass(m):
    out(color(m, -200), "", MP.MP_BASE_COLOR)
    out(scalar(m, "Roughness", 0.08, 100), "", MP.MP_ROUGHNESS)
    out(scalar(m, "Opacity", 0.14, 200), "", MP.MP_OPACITY)


def instance(folder, name, parent, vectors=None, scalars=None, textures=None):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    mi = tools.create_asset(name, folder, unreal.MaterialInstanceConstant,
                            unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, v)
    eal.save_loaded_asset(mi, False)
    return mi


# ---------------------------------------------------------------- meshes
def mesh(fbx, folder, name, scale, material_for):
    path = folder + "/" + name
    if eal.does_asset_exist(path):
        unreal.log("KIT skip existing " + path)
        return unreal.load_asset(path)
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.import_as_skeletal = False
    ui.automated_import_should_detect_type = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = ui.static_mesh_import_data
    d.import_uniform_scale = scale
    d.combine_meshes = True
    d.auto_generate_collision = False
    d.generate_lightmap_u_vs = True
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.save = False
    task.options = ui
    tools.import_asset_tasks([task])
    sm = unreal.load_asset(path)
    assert sm, "import failed: " + fbx
    for i, slot in enumerate(sm.static_materials):
        sm.set_material(i, material_for(str(slot.material_slot_name)))
    sm.get_editor_property("body_setup").set_editor_property(
        "collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    eal.save_loaded_asset(sm, False)
    return sm


def size(sm):
    b = sm.get_bounding_box()
    return (b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z)


# ================================================================ Voxmill
def voxmill():
    mats, texs = VX + "/Materials", VX + "/Textures"
    detail = texture(VX_SRC + "Textures/T_OSK_Detail.png", texs)
    screen = texture(VX_SRC + "Textures/T_OSK_Screen.png", texs)

    def build_detail(m):
        t = sample(m, "BaseColorMap", detail, ST.SAMPLERTYPE_COLOR, -200)
        out(t, "RGB", MP.MP_BASE_COLOR)
        out(scalar(m, "Roughness", 0.55, 200), "", MP.MP_ROUGHNESS)

    def build_screen(m):
        t = sample(m, "ScreenMap", screen, ST.SAMPLERTYPE_COLOR, -200)
        dark = node(m, unreal.MaterialExpressionConstant3Vector, -600, -400,
                    constant=unreal.LinearColor(0.01, 0.01, 0.01, 1))
        out(dark, "", MP.MP_BASE_COLOR)
        out(mul(m, t, "RGB", scalar(m, "Emissive", 3.0, 100), "", -350, 0), "", MP.MP_EMISSIVE_COLOR)

    flat = master(mats, "M_VX_Flat", build_flat)
    glass = master(mats, "M_VX_Glass", build_glass, unreal.BlendMode.BLEND_TRANSLUCENT, True)
    m_detail = master(mats, "M_VX_Detail", build_detail)
    m_screen = master(mats, "M_VX_Screen", build_screen)

    def lin(hexcode):  # sRGB hex -> linear
        v = [int(hexcode[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
        return tuple(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in v)

    # values from the pack's README
    table = {
        "M_OSK_Panel_White": instance(mats, "MI_OSK_Panel_White", flat, {"Color": lin("D4D8D4")}, {"Roughness": 0.55}),
        "M_OSK_Frame_Gunmetal": instance(mats, "MI_OSK_Frame_Gunmetal", flat, {"Color": lin("2F3437")},
                                         {"Roughness": 0.45, "Metallic": 0.3}),
        "M_OSK_Floor_Grip": instance(mats, "MI_OSK_Floor_Grip", flat, {"Color": lin("5A6064")}, {"Roughness": 0.8}),
        "M_OSK_Detail": instance(mats, "MI_OSK_Detail", m_detail),
        "M_OSK_Screen": instance(mats, "MI_OSK_Screen", m_screen),
        "M_OSK_Glass_Window": instance(mats, "MI_OSK_Glass_Window", glass, {"Color": lin("B8DCEB")}),
    }
    files = sorted(glob.glob(glob.escape(VX_SRC) + "Models/FBX/*/*.fbx"))
    for f in files:
        name = os.path.splitext(os.path.basename(f))[0]
        sm = mesh(f, VX + "/Meshes", name, 100.0, lambda slot: table[slot])
        unreal.log("KIT VX %s size=(%d,%d,%d)" % ((name,) + tuple(round(v) for v in size(sm))))
    unreal.log("KIT VX count=%d" % len(files))


# ================================================================ Quaternius
def quaternius():
    mats, texs = QS + "/Materials", QS + "/Textures"
    tex = {}
    for f in sorted(glob.glob(glob.escape(QS_SRC + "Textures") + "/*.png")):
        n = os.path.basename(f)
        kind = "normal" if n.endswith("_Normal.png") else "masks" if n.endswith(("_ORM.png", "_DetailMask.png")) else "color"
        tex[n] = texture(f, texs, kind)

    def build_trim(m):
        base = sample(m, "BaseColorMap", tex["T_Trim_01_BaseColor.png"], ST.SAMPLERTYPE_COLOR, -300)
        out(base, "RGB", MP.MP_BASE_COLOR)
        orm = sample(m, "ORMMap", tex["T_Trim_01_ORM.png"], ST.SAMPLERTYPE_MASKS, 0)
        out(orm, "R", MP.MP_AMBIENT_OCCLUSION)
        out(orm, "G", MP.MP_ROUGHNESS)
        out(orm, "B", MP.MP_METALLIC)
        nrm = sample(m, "NormalMap", tex["T_Trim_01_Normal.png"], ST.SAMPLERTYPE_NORMAL, 300)
        out(nrm, "RGB", MP.MP_NORMAL)

    def build_decal(m):
        t = sample(m, "DecalMap", tex["T_Decals.png"], ST.SAMPLERTYPE_COLOR, -200)
        c = color(m, 100)
        base = mul(m, t, "RGB", c, "", -350, -100)
        out(base, "", MP.MP_BASE_COLOR)
        out(t, "A", MP.MP_OPACITY_MASK)
        out(scalar(m, "Roughness", 0.5, 300), "", MP.MP_ROUGHNESS)
        out(mul(m, base, "", scalar(m, "Emissive", 0.0, 420), "", -150, 250), "", MP.MP_EMISSIVE_COLOR)

    flat = master(mats, "M_QS_Flat", build_flat)
    trim = master(mats, "M_QS_Trim", build_trim)
    decal = master(mats, "M_QS_Decal", build_decal, unreal.BlendMode.BLEND_MASKED, True)
    glass = master(mats, "M_QS_Glass", build_glass, unreal.BlendMode.BLEND_TRANSLUCENT, True)

    # The engine projects that tint the decals are not in the free download, so these tints are ours.
    decal_tint = {"M_Decal_White": ((1, 1, 1), 0), "MI_Decal_Grey": ((0.22, 0.22, 0.22), 0),
                  "MI_Decal_Red": ((0.6, 0.03, 0.02), 0), "M_Decal_Screen": ((0.1, 0.8, 1.0), 2.0)}
    cache = {}
    defs = {}  # slot name -> {definition key: instance}

    def make(slot, gm, images, textures_list):
        def tex_of(ref):
            return os.path.basename(images[textures_list[ref["index"]]["source"]]["uri"]) if ref else None
        pbr = gm.get("pbrMetallicRoughness", {})
        base = tex_of(pbr.get("baseColorTexture"))
        orm = tex_of(pbr.get("metallicRoughnessTexture"))
        nrm = tex_of(gm.get("normalTexture"))
        col = tuple(round(v, 3) for v in pbr.get("baseColorFactor", (1, 1, 1, 1))[:3])
        if slot.startswith("MI_Trim") and not base:
            # a few window pieces export this slot empty; use the textures the slot has elsewhere
            key2 = slot.split("_Variation")[0]
            base, orm, nrm = key2[3:].join(("T_", "_BaseColor.png")), "T_%s_ORM.png" % key2[3:], "T_%s_Normal.png" % key2[3:]
        key = (slot, base, orm, nrm, col)
        if key in cache:
            return cache[key]
        n = len(defs.setdefault(slot, {}))
        name = "MI_QS_" + slot.split("_", 1)[1] + ("" if n == 0 else "_%d" % (n + 1))
        if slot.startswith("MI_Trim") or slot == "MI_PaddedWall":
            mi = instance(mats, name, trim,
                          textures={"BaseColorMap": tex[base], "ORMMap": tex[orm], "NormalMap": tex[nrm]})
        elif slot in decal_tint:
            tint, emit = decal_tint[slot]
            mi = instance(mats, name, decal, {"Color": tint}, {"Emissive": emit})
        elif slot == "M_Glass":
            mi = instance(mats, name, glass, {"Color": (0.45, 0.65, 0.75)}, {"Opacity": 0.18})
        elif slot == "M_Light":
            mi = instance(mats, name, flat, {"Color": (0.75, 0.9, 1.0)}, {"Emissive": 6.0})
        elif slot == "M_LightFade_Red":
            mi = instance(mats, name, flat, {"Color": (1.0, 0.05, 0.02)}, {"Emissive": 3.0})
        else:
            mi = instance(mats, name, flat, {"Color": col},
                          {"Roughness": pbr.get("roughnessFactor", 0.5), "Metallic": pbr.get("metallicFactor", 0.0)})
        cache[key] = defs[slot][key] = mi
        return mi

    files = sorted(glob.glob(glob.escape(QS_SRC + "FBX") + "/*/*.fbx"))
    gltfs = {}
    for f in files:
        cat = os.path.basename(os.path.dirname(f))
        name = os.path.splitext(os.path.basename(f))[0]
        with open(QS_SRC + "glTF/%s/%s.gltf" % (cat, name), encoding="utf-8") as fh:
            gltfs[f] = (cat, name, json.load(fh))
    # most common definition first, so it gets the plain instance name
    seen = {}
    for f in files:
        j = gltfs[f][2]
        for gm in j.get("materials", []):
            k = json.dumps([gm["name"], gm.get("pbrMetallicRoughness", {}).get("baseColorFactor"),
                            [os.path.basename(j["images"][j["textures"][r["index"]]["source"]]["uri"])
                             for r in [gm.get("pbrMetallicRoughness", {}).get("baseColorTexture")] if r]])
            seen.setdefault(k, [0, gm, j])[0] += 1
    for count, gm, j in sorted(seen.values(), key=lambda v: -v[0]):
        make(gm["name"], gm, j.get("images", []), j.get("textures", []))

    for i, f in enumerate(files):
        cat, name, j = gltfs[f]
        by_slot = {gm["name"]: gm for gm in j.get("materials", [])}
        sm = mesh(f, "%s/Meshes/%s" % (QS, cat), "SM_QS_" + name, 1.0,
                  lambda slot: make(slot, by_slot[slot], j.get("images", []), j.get("textures", [])))
        # compare with the glTF bounds (metres) to catch a wrong scale
        acc = [j["accessors"][p["attributes"]["POSITION"]] for m in j["meshes"] for p in m["primitives"]]
        want = sorted((max(a["max"][k] for a in acc) - min(a["min"][k] for a in acc)) * 100 for k in range(3))
        got = sorted(size(sm))
        if any(abs(a - b) > max(2.0, a * 0.03) for a, b in zip(want, got)):
            unreal.log_warning("KIT QS SIZE %s want=%s got=%s" % (name, [round(v) for v in want], [round(v) for v in got]))
        unreal.log("KIT QS %d/%d %s size=(%d,%d,%d)" % ((i + 1, len(files), name) + tuple(round(v) for v in size(sm))))
    unreal.log("KIT QS count=%d" % len(files))


voxmill()
quaternius()
unreal.log("KIT done")
