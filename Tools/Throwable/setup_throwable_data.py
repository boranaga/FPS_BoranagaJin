"""Step 2: data tables, data assets, Blueprint defaults and the item spawn list. Same command line as step 1."""
import json
import unreal

E = unreal.EditorAssetLibrary
D = unreal.DataTableFunctionLibrary
W = "/Game/BORANAGA/Weapons"
MESH = W + "/ThrowableWeapon/Meshes/SM_"
SND = "/Game/BORANAGA/Sound/Throwable/"
FX = "/Game/BORANAGA/Effect/Throwable/"


def ref(kind, path):
    assert E.does_asset_exist(path), path
    return "/Script/%s'%s.%s'" % (kind, path, path.rsplit("/", 1)[1])


def update(path, change):
    table = E.load_asset(path)
    rows = json.loads(D.export_data_table_to_json_string(table))
    change({r["Name"]: r for r in rows}, rows)
    assert D.fill_data_table_from_json_string(table, json.dumps(rows))
    after = json.loads(D.export_data_table_to_json_string(table))
    for want, got in zip(rows, after):
        for key, value in want.items():
            if got.get(key) != value:
                unreal.log_error("THROW %s.%s is %s, not %s" % (want["Name"], key, got.get(key), value))
    E.save_loaded_asset(table, False)


def copy_row(named, rows, source, name):
    if name not in named:
        named[name] = dict(named[source], Name=name)
        rows.append(named[name])
    return named[name]


def projectiles(named, rows):
    flash = copy_row(named, rows, "Grenade", "Flashbang")
    for r in rows:
        r.update(HitSound_Default=ref("Engine.SoundCue", SND + "SCue_Throwable_Bounce"), InitialRadius=5.5, MaxSpeed=100000, bVisualizeExplosionRadius=False)
    named["Grenade"].update(bIsExplosive=True, DetonationSound=ref("Engine.SoundCue", SND + "SCue_Grenade_Explosion"))
    named["SmokeGrenade"].update(FuseTime=2, SmokeEffect=ref("Niagara.NiagaraSystem", FX + "NS_SmokeGrenade"),
                                 SmokeStartSound=ref("Engine.SoundWave", SND + "Clips/SW_Smoke_Hiss"))
    flash.update(ProjectileType="Flashbang", FuseTime=1.8, bIsExplosive=False, ExplosionEffect="None", DetonationSound="None",
                 FlashEffect=ref("Niagara.NiagaraSystem", FX + "NS_Flashbang"), FlashSound=ref("Engine.SoundCue", SND + "SCue_Flashbang_Bang"))


def weapons(named, rows):
    icon = ref("Engine.Texture2D", "/Game/BORANAGA/UI/FlashbangImg")
    copy_row(named, rows, "SmokeGrenade", "Flashbang").update(
        WeaponName="ThrowableWeaponName_Flashbang", ThrowableWeaponPDA="ThrowableWeapon:PDA_Flashbang", WeaponImage_HUD=icon, WeaponImage_Inventory=icon)


update("/Game/BORANAGA/DataTables/DT_ThrowableWeaponProjectile", projectiles)
update("/Game/BORANAGA/DataTables/DT_ThrowableWeapon", weapons)


def cls(path):
    c = unreal.load_class(None, "%s.%s_C" % (path, path.rsplit("/", 1)[1]))
    assert c, path
    return c


def enum(owner, prop, name):
    """The enum type is taken from the value: unreal.ItemName is an actor class."""
    return getattr(type(owner.get_editor_property(prop)), name)


def show(component, name, transform=None):
    component.set_editor_property("static_mesh", E.load_asset(MESH + name))
    component.set_editor_property("override_materials", [])
    component.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
    if transform:
        component.set_editor_property("relative_location", transform[0])
        component.set_editor_property("relative_rotation", transform[1])


def component(owner, name):
    return next(c for c in owner.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == name)


for name in ("Grenade", "SmokeGrenade", "Flashbang"):
    projectile = W + "/ThrowableWeaponProjectile/BP_%sProjectile" % name
    o = unreal.get_default_object(cls(projectile))
    row = o.get_editor_property("projectile_data_table_handle")
    row.set_editor_property("row_name", name)
    o.set_editor_property("projectile_data_table_handle", row)
    show(component(o, "ProjectileMesh"), name)
    E.save_asset(projectile, False)

    pda = E.load_asset("/Game/GameAttributes/DataAssets/PDA_" + name)
    pda.set_editor_property("projectile_class", cls(projectile))
    pda.set_editor_property("fire_sound", E.load_asset(SND + "SCue_Throwable_Throw"))
    E.save_loaded_asset(pda, False)

    pickup, weapon = W + "/PickUp/BP_PickUp_" + name, W + "/ThrowableWeapon/BP_" + name
    p, w = unreal.get_default_object(cls(pickup)), unreal.get_default_object(cls(weapon))
    # It lies on its side on the floor.
    show(component(p, "IntactMesh"), name, (unreal.Vector(0, 0, 4), unreal.Rotator(0, 90, 0)))
    if name == "Flashbang":
        w.set_editor_property("weapon_row_name", name)
        w.set_editor_property("throwable_weapon_name", enum(w, "throwable_weapon_name", "THROWABLE_WEAPON_NAME_FLASHBANG"))
        w.set_editor_property("item_name", enum(w, "item_name", "ITEM_NAME_FLASHBANG"))
        w.set_editor_property("item_id", name)
        w.set_editor_property("item_pick_up_class", cls(pickup))
        p.set_editor_property("item_class", cls(weapon))
        p.set_editor_property("item_name", enum(p, "item_name", "ITEM_NAME_FLASHBANG"))
    E.save_asset(pickup, False)
    E.save_asset(weapon, False)
    unreal.log_warning("THROW %s id=%s item=%s row=%s pickup=%s refresh=%s idx=%s" % (
        name, w.get_editor_property("item_id"), w.get_editor_property("item_name"), w.get_editor_property("weapon_row_name"),
        w.get_editor_property("item_pick_up_class").get_name(), w.get_editor_property("trajectory_refresh_interval"), type(w).__mro__[1]))

config = E.load_asset("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default")
pool = list(config.get_editor_property("item_pool"))
flash = cls(W + "/ThrowableWeapon/BP_Flashbang")
if not any("BP_Flashbang" in str(i.get_editor_property("item_class")) for i in pool):
    entry = pool[-1].copy()
    entry.set_editor_property("item_class", flash)
    pool.append(entry)
    config.set_editor_property("item_pool", pool)
    E.save_loaded_asset(config, False)
unreal.log_warning("THROW pool %s" % [str(i.get_editor_property("item_class"))[-60:] for i in config.get_editor_property("item_pool")][-3:])
unreal.log_warning("THROW step 2 done")
