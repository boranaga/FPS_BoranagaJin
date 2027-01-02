"""Meshes, materials, icons, Blueprints and DT_Item rows of the six crafting materials. Run headless with the editor closed, after make_material_meshes.py:
set CRAFTING_FILES=<output folder of make_material_meshes.py>
UnrealEditor <uproject> -ExecutePythonScript=<this file> -EnablePlugins=PythonScriptPlugin -unattended -RenderOffscreen
The full editor, because the commandlet crashes on texture imports. Safe to run again: existing assets and rows are updated in place."""
import json
import os
import unreal

E, D = unreal.EditorAssetLibrary, unreal.DataTableFunctionLibrary
T, M = unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialEditingLibrary
FILES = os.environ["CRAFTING_FILES"]
ITEMS, UI, LIB = "/Game/BORANAGA/Items", "/Game/BORANAGA/UI", "/Game/Fab/SpaceProps/Materials"
ROOT = ITEMS + "/CraftingMaterial"
# name of the files and Blueprints: ItemID
MATERIALS = {"Sensor": "Material_SensorUnit", "Adhesive": "Material_Adhesive", "Ethanol": "Material_Ethanol",
             "Metal": "Material_MetalPart", "Plastic": "Material_Plastic", "Oil": "Material_Oil"}
# As PLASTIC in make_material_meshes.py
PLASTIC = {"plasticwhite": ((0.62, 0.63, 0.62), 0.45), "plasticblue": ((0.03, 0.16, 0.42), 0.4), "plasticyellow": ((0.75, 0.38, 0.02), 0.42),
           "plasticblack": ((0.02, 0.021, 0.024), 0.45), "plasticred": ((0.5, 0.03, 0.02), 0.42), "paper": ((0.72, 0.70, 0.64), 0.75), "board": ((0.01, 0.13, 0.05), 0.45)}
say = lambda text: unreal.log_warning("CRAFTX " + text)
for name in ("FBX", "FBX.ToLevel", "PNG"):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.%s 0" % name)


def cls(path):
    c = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    assert c, path
    return c


def run_import(file, folder, name, options=None):
    task = unreal.AssetImportTask()
    for key, value in (("filename", file), ("destination_path", folder), ("destination_name", name), ("automated", True), ("replace_existing", True),
                       ("replace_existing_settings", True), ("save", False), ("options", options)):
        if value is not None:
            task.set_editor_property(key, value)
    T.import_asset_tasks([task])
    asset = E.load_asset(folder + "/" + name)
    assert asset, file
    return asset


# --- materials that the space props do not have
for name, (color, rough) in PLASTIC.items():
    path = "%s/MI_CM_%s" % (ROOT, name.capitalize())
    mi = E.load_asset(path) if E.does_asset_exist(path) else T.create_asset(path.rsplit("/", 1)[1], ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(mi, E.load_asset(LIB + "/M_SP_Metal"))
    M.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*color, 1))
    for key, value in (("Metallic", 0.0), ("Roughness", rough), ("Emissive", 0.0), ("Wear", 0.35)):
        M.set_material_instance_scalar_parameter_value(mi, key, value)
    E.save_loaded_asset(mi, False)

rows_wanted = {}
for name, item_id in MATERIALS.items():
    # --- mesh
    options = unreal.FbxImportUI()
    for key, value in (("import_mesh", True), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("import_as_skeletal", False),
                       ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        options.set_editor_property(key, value)
    data = options.static_mesh_import_data
    data.import_uniform_scale = 100.0  # the FBX arrives in metres
    data.combine_meshes, data.auto_generate_collision, data.generate_lightmap_u_vs = True, False, True
    mesh = run_import(os.path.join(FILES, "fbx", "SM_SP_%s.fbx" % name), ROOT, "SM_Material_" + name, options)
    for slot, entry in enumerate(mesh.static_materials):
        key = str(entry.material_slot_name).replace("M_SP_", "")
        look = E.load_asset("%s/MI_CM_%s" % (ROOT, key.capitalize()) if key in PLASTIC else "%s/MI_SP_%s" % (LIB, key.capitalize()))
        assert look, key
        mesh.set_material(slot, look)
    mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    E.save_loaded_asset(mesh, False)
    box = mesh.get_bounding_box()
    say("%s %.1f x %.1f x %.1f cm, bottom %.2f" % (name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, box.min.z))

    # --- icon
    icon = run_import(os.path.join(FILES, "icons", name + ".png"), UI, "Material%sImg" % name)
    for key, value in (("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI), ("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON),
                       ("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS), ("srgb", True)):
        icon.set_editor_property(key, value)
    E.save_loaded_asset(icon, False)

    # --- Blueprints, from the repair kit, which has no use of its own either
    item_path, pickup_path = "%s/BP_%sItem" % (ITEMS, name), "%s/ItemPickUp/BP_PickUp_%s" % (ITEMS, name)
    for source, target in ((ITEMS + "/BP_RepairKitItem", item_path), (ITEMS + "/ItemPickUp/BP_PickUp_RepairKit", pickup_path)):
        if not E.does_asset_exist(target):
            assert E.duplicate_asset(source, target)
    bp = E.load_asset(item_path)
    unreal.BlueprintEditorLibrary.reparent_blueprint(bp, unreal.load_class(None, "/Script/FPS_BoranagaJin.CraftingMaterialItem"))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    item, pickup = unreal.get_default_object(cls(item_path)), unreal.get_default_object(cls(pickup_path))
    # unreal.ItemName is the actor class of the same name.
    item_name = getattr(type(item.get_editor_property("item_name")), "ITEM_NAME_" + name.upper())
    for key, value in (("item_name", item_name), ("item_id", item_id), ("item_pick_up_class", cls(pickup_path)), ("can_random_spawn", False)):
        item.set_editor_property(key, value)
    pickup.set_editor_property("item_class", cls(item_path))
    pickup.set_editor_property("item_name", item_name)
    body = next(c for c in pickup.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == "IntactMesh")
    for key, value in (("static_mesh", mesh), ("override_materials", []), ("relative_scale3d", unreal.Vector(1, 1, 1))):
        body.set_editor_property(key, value)
    for path in (item_path, pickup_path):
        E.save_asset(path, False)
    rows_wanted[item_id] = {"Name": item_id, "ItemName": "ItemName_" + name, "ItemImage": "/Script/Engine.Texture2D'%s'" % icon.get_path_name(),
                            "DepletedItemImage": "None", "LowItemImage": "None", "SlotQuantity": 0}

# --- DT_Item
table = E.load_asset("/Game/BORANAGA/DataTables/DT_Item")
rows = json.loads(D.export_data_table_to_json_string(table))
new = [row for item_id, row in rows_wanted.items() if not any(r["Name"] == item_id for r in rows)]
if new:
    assert D.fill_data_table_from_json_string(table, json.dumps(rows + new))
    after = json.loads(D.export_data_table_to_json_string(table))
    assert len(after) == len(rows) + len(new)
    for want, got in zip(rows, after):
        for key in want:
            assert got.get(key) == want[key] or want[key] == "(INVALID)", (want["Name"], key, got.get(key), want[key])
    E.save_loaded_asset(table, False)
say("done, %d new rows" % len(new))
