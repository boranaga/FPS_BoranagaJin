"""Bake six independent Niagara assets using the same presets as runtime."""
import os
from pathlib import Path
import unreal as ue

ROOT = "/Game/BORANAGA/Effect/Fire/"
PRESETS = (
    ("SMALL_BURN", "SmallBurn"),
    ("CARGO_BURN", "CargoBurn"),
    ("HEAVY_BURN", "HeavyBurn"),
    ("PROJECTILE_BLAST", "ProjectileBlast"),
    ("GRENADE_BLAST", "GrenadeBlast"),
    ("TANK_BLAST", "TankBlast"),
)
TAG = "BoranagaFirePreset"
assets = ue.EditorAssetLibrary


def run():
    mode = os.environ.get("BJ_FIRE_MODE", "create")
    if mode not in ("create", "verify"):
        raise RuntimeError("Unknown mode")
    work = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "FireEffects"
    work.mkdir(exist_ok=True)
    marker = work / (mode + ".ok")
    marker.unlink(missing_ok=True)
    results = []
    for enum_name, label in PRESETS:
        preset = getattr(ue.FireVisualPreset, enum_name)
        src = ue.FireVisualLibrary.get_fire_source(preset)
        dst = ROOT + "NS_BJ_" + label
        if assets.does_asset_exist(dst):
            obj = assets.load_asset(dst)
        elif mode == "create":
            if not isinstance(assets.load_asset(src), ue.NiagaraSystem):
                raise RuntimeError("Missing Niagara source " + src)
            obj = assets.duplicate_asset(src, dst)
            if not isinstance(obj, ue.NiagaraSystem):
                raise RuntimeError("Cannot duplicate " + src)
            changed = ue.FireVisualLibrary.bake_fire_preset(obj, preset)
            if changed < 3:
                raise RuntimeError(f"Unexpected parameter layout {src} ({changed})")
            assets.set_metadata_tag(obj, TAG, label)
            if not assets.save_loaded_asset(obj, only_if_is_dirty=False):
                raise RuntimeError("Cannot save " + dst)
            ue.log(f"FireEffects: {dst} configured {changed} parameters")
        else:
            raise RuntimeError("Missing " + dst)
        if not isinstance(obj, ue.NiagaraSystem) or assets.get_metadata_tag(obj, TAG) != label:
            raise RuntimeError("Unexpected asset, refusing to overwrite " + dst)
        results.append(dst)
    marker.write_text("\n".join(results), encoding="utf-8")
    ue.log(f"FireEffects: {mode} passed for {len(results)} systems")


run()
