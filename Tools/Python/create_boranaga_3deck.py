"""Run via CreateBoranaga3Deck.cmd with the full UE editor."""
from collections import Counter
from pathlib import Path
import hashlib
import json
import math
import os
import traceback

import unreal as ue


ROOT = Path(__file__).resolve().parents[2]
SOURCE = "/Game/LevelS/Boranaga/LV_Boranaga_5"
TARGET = SOURCE + "_3Deck"
WORK = ROOT / "Saved" / "Boranaga3Deck"
REPORT = WORK / "manifest.json"
MARK = "DeckCopySource_"
SUB = ue.get_editor_subsystem(ue.EditorActorSubsystem)
MAP = ue.EditorLoadingAndSavingUtils
LINKS = {
    "BP_Room_C": ("doors", "sirens", "room_windows", "gas_pipes", "manual_neighbors"),
    "BP_CCTVMonitor_C": ("target_camera",),
    "BP_ScanHologram_C": ("detector", "detectors"),
}
ARRAYS = {"doors", "sirens", "room_windows", "gas_pipes", "manual_neighbors", "detectors"}


def disk(package):
    return ROOT / "Content" / (package[len("/Game/"):] + ".umap")


def digest(package):
    return hashlib.sha256(disk(package).read_bytes()).hexdigest()


def check(ok, message):
    if not ok:
        raise RuntimeError(message)


def kind(a):
    return a.get_class().get_name()


def selected(a):
    c = kind(a)
    return c in {"StaticMeshActor", "PointLight", "SkeletalMeshActor"} or (
        c.startswith("BP_") and not c.startswith(("BP_PickUp_", "BP_Enemy", "BP_ItemSpawnPoint"))
    )


def fields(a):
    c = kind(a)
    if c.startswith("BP_GasPipe"):
        return ("target_room",)
    if c.startswith("BP_DestructibleWindow"):
        return ("target_volume",)
    return LINKS.get(c, ())


def references(a, key):
    value = a.get_editor_property(key)
    return list(value) if key in ARRAYS else [value]


def load(package):
    world = MAP.load_map(package)
    check(world and world.get_path_name().split(".")[0] == package, "Cannot load " + package)
    return world


def inventory():
    return {a.get_name(): a for a in SUB.get_all_level_actors()}


def spacing(actors):
    low, high = math.inf, -math.inf
    for a in actors:
        # Ignore light attenuation, detector ranges and editor icons.
        components = a.get_components_by_class(ue.StaticMeshComponent)
        if kind(a) == "BP_Room_C":
            components = list(components) + list(a.get_components_by_class(ue.BoxComponent))
        for component in components:
            if isinstance(component, ue.StaticMeshComponent) and not component.get_editor_property("static_mesh"):
                continue
            origin, extent, _ = ue.SystemLibrary.get_component_bounds(component)
            if extent.z > 0:
                low, high = min(low, origin.z - extent.z), max(high, origin.z + extent.z)
    check(math.isfinite(high - low), "No mesh bounds found")
    step = max(1000, math.ceil((high - low + 100) / 100) * 100)
    check(step <= 5000, f"Unexpected geometry height, inspect Z bounds {low} .. {high}")
    return step, [low, high]


def folder(a, deck):
    old = str(a.get_folder_path())
    return deck if old in ("", "None") else deck + "/" + old


def validate(actors, info, repair=False):
    counts = Counter(kind(a) for a in actors.values())
    for c, n in info["counts"].items():
        if c != "GroupActor":
            check(counts[c] == n, f"{c}: expected {n}, found {counts[c]}")
    for deck, data in info["decks"].items():
        pairs = data["pairs"]
        check(len(set(pairs.values())) == len(pairs), "Duplicate mapping " + deck)
        for name, copy_name in pairs.items():
            a, b = actors[name], actors[copy_name]
            check(kind(a) == kind(b), "Class mismatch " + name)
            expected = a.get_actor_location() + ue.Vector(0, 0, data["offset"])
            delta = b.get_actor_location() - expected
            check(max(abs(delta.x), abs(delta.y), abs(delta.z)) < 0.1, "Position mismatch " + copy_name)
            parent = a.get_attach_parent_actor()
            if parent:
                check(b.get_attach_parent_actor() == actors[pairs[parent.get_name()]], "Parent mismatch " + name)
            for key in fields(a):
                wanted = [actors[pairs[r.get_name()]] if r else None for r in references(a, key)]
                if repair and wanted != references(b, key):
                    b.set_editor_property(key, wanted if key in ARRAYS else wanted[0])
                check(wanted == references(b, key), f"Broken reference {copy_name}.{key}")


def create():
    check(not disk(TARGET).exists() and not ue.EditorAssetLibrary.does_asset_exist(TARGET),
          "Target already exists, refusing to overwrite")
    original = digest(SOURCE)
    world = load(SOURCE)
    before = inventory()
    source = [a for a in before.values() if selected(a)]
    counts = Counter(kind(a) for a in before.values())
    check(counts["PlayerStart"] == 1 and counts["BP_Room_C"] and counts["StaticMeshActor"],
          "Unexpected level contents")
    step, bounds = spacing(source)
    counts.update([kind(a) for a in source] * 2)
    info = dict(source_sha256=original, bounds_z=bounds, spacing_cm=step, counts=counts, decks={})
    ue.log(f"Copying {len(source)} actors per deck, spacing {step} cm")
    # Temporary tags survive UE copy/paste even if the returned order changes.
    saved = [list(a.get_editor_property("tags")) for a in source]
    try:
        for index, a in enumerate(source):
            a.set_editor_property("tags", saved[index] + [ue.Name(MARK + str(index))])
        for deck, dz in (("Deck_Upper", step), ("Deck_Lower", -step)):
            pairs = {}
            for b in SUB.duplicate_actors(source, world, ue.Vector(0, 0, dz)):
                if kind(b) == "GroupActor":
                    continue
                tags = list(b.get_editor_property("tags"))
                check(tags and str(tags[-1]).startswith(MARK), "Unexpected copy " + b.get_name())
                index = int(str(tags[-1])[len(MARK):])
                a = source[index]
                b.set_editor_property("tags", saved[index])
                b.set_folder_path(ue.Name(folder(a, deck)))
                pairs[a.get_name()] = b.get_name()
            check(len(pairs) == len(source), f"{deck}: copied {len(pairs)} of {len(source)}")
            info["decks"][deck] = dict(offset=dz, pairs=pairs)
    finally:
        for a, tags in zip(source, saved):
            a.set_editor_property("tags", tags)
    validate(inventory(), info, repair=True)
    check(not disk(TARGET).exists(), "Target appeared during generation")
    check(MAP.save_map(world, TARGET), "Save As failed")
    check(digest(SOURCE) == original, "Source hash changed")
    info["target_sha256"] = digest(TARGET)
    REPORT.write_text(json.dumps(info, indent=2), encoding="utf-8")


def verify():
    info = json.loads(REPORT.read_text(encoding="utf-8"))
    check(digest(SOURCE) == info["source_sha256"], "Original map changed")
    check(digest(TARGET) == info["target_sha256"], "Generated map changed")
    load(TARGET)
    validate(inventory(), info)
    return f"Verified {TARGET}, deck spacing = {info['spacing_cm']} cm"


if __name__ == "__main__":
    WORK.mkdir(parents=True, exist_ok=True)
    mode = os.environ["BORANAGA_DECK_MODE"]
    try:
        check(mode in ("create", "verify"), "Invalid mode")
        result = verify() if mode == "verify" else create()
        (WORK / (mode + ".ok")).write_text(result or "Created", encoding="utf-8")
    except Exception:
        (WORK / "error.txt").write_text(traceback.format_exc(), encoding="utf-8")
        raise
