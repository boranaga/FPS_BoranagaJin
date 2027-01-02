"""Cuts the item pictures down to the item itself, so that every quick slot icon fills its slot.
python make_quick_slot_icons.py <folder with the exported png files> <output folder>
"""
import os
import sys
import cv2
import numpy as np
from PIL import Image

SIZE = 256
# quick slot icon: exported picture
ICONS = {
    "Rifle": "rifleimg", "ShotGun": "shotgunimg", "RocketLauncher": "rpgimg", "SniperRifle": "T_Icon_SniperRifle",
    "Flamethrower": "T_Icon_Flamethrower", "Pistol": "pistolimg", "FlareGun": "flaregunimg", "Grenade": "GrenadeWheelImg",
    "SmokeGrenade": "SmokeGrenadeWheelImg", "Flashbang": "FlashbangImg", "Molotov": "MolotovImg", "Flare": "FlareImg",
    "ChemLight": "ChemLightImg", "FlashLight": "IMG_FlashLight", "Crowbar": "CrowbarImg", "PipeWrench": "PipeWrenchImg",
}


def cut_flashlight(path):
    """The flashlight picture is opaque: take the flashlight off its dark background."""
    image = cv2.resize(cv2.imread(path), (800, 450))
    mask = np.zeros(image.shape[:2], np.uint8)
    cv2.setRNGSeed(1)
    cv2.grabCut(image, mask, (56, 54, 704, 297), np.zeros((1, 65)), np.zeros((1, 65)), 8, cv2.GC_INIT_WITH_RECT)
    solid = np.isin(mask, (1, 3)).astype(np.uint8)
    _, labels, stats, _ = cv2.connectedComponentsWithStats(solid)
    alpha = np.where(labels == 1 + np.argmax(stats[1:, 4]), 255, 0).astype(np.uint8)
    return Image.fromarray(np.dstack([image[..., ::-1], cv2.GaussianBlur(alpha, (0, 0), 1.0)]), "RGBA")


source, target = sys.argv[1:3]
os.makedirs(target, exist_ok=True)
for name, picture in ICONS.items():
    path = os.path.join(source, picture + ".png")
    icon = cut_flashlight(path) if name == "FlashLight" else Image.open(path).convert("RGBA")
    alpha = np.asarray(icon)[..., 3]
    if alpha.min() > 0:
        raise SystemExit(picture + " has no transparent background")
    icon = icon.crop(Image.fromarray(np.where(alpha > 40, 255, 0).astype(np.uint8)).getbbox())
    icon.thumbnail((SIZE, SIZE), Image.LANCZOS)
    icon.save(os.path.join(target, "T_QuickSlot_" + name + ".png"))
    print(name, icon.size)
