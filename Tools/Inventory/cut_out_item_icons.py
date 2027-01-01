"""Removes the white background of item pictures, so that they fit the dark inventory slots.
python cut_out_item_icons.py <folder with the exported png files> <output folder>
"""
import os
import sys
import numpy as np
from PIL import Image
from scipy import ndimage

# name: (background from this brightness, brightness of closed holes, gamma that lifts dark pictures)
ICONS = {
    "rifleimg": (238, 246, 1.25),
    "shotgunimg": (238, 246, 1.25),
    "pistolimg": (238, 246, 1.35),
    "T_Icon_SniperRifle": (238, 246, 1.5),
    "T_Icon_Flamethrower": (238, 246, 1.5),
    "rpgimg": (238, 246, 1.0),
    "flaregunimg": (238, 246, 1.0),
    "grenadeimg": (238, 246, 1.0),
    "HeadgearIMG": (238, 250, 1.25),
    "WeaponLightIMG": (238, 256, 1.25),
    "bandageimg": (252, 256, 1.0),
}

source, target = sys.argv[1:3]
for name, (outside, hole, gamma) in ICONS.items():
    rgb = np.asarray(Image.open(os.path.join(source, name + ".png")).convert("RGB")).astype(float)
    darkest = rgb.min(axis=2)
    labels, count = ndimage.label(darkest >= outside)
    border = np.unique(np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1]]))
    background = np.isin(labels, border[border > 0])
    # Holes such as the inside of a trigger guard.
    for index in range(1, count + 1):
        part = labels == index
        if index not in border and part.sum() >= 12 and np.median(darkest[part]) >= hole:
            background |= part
    # Drop loose marks such as the logo in the corner of the rifle picture.
    parts, count = ndimage.label(~background, np.ones((3, 3)))
    sizes = ndimage.sum(~background, parts, range(1, count + 1))
    keep = np.isin(parts, 1 + np.flatnonzero(sizes >= sizes.max() * 0.15))
    background = ~keep
    # Pixels at the edge are a mix with white: take the white out again.
    alpha = np.where(background, 0.0, 1.0)
    edge = keep & ndimage.binary_dilation(background, iterations=2)
    alpha[edge] = np.clip((255.0 - darkest[edge]) / 110.0, 0.0, 1.0)
    safe = np.maximum(alpha, 0.05)[..., None]
    color = np.clip((rgb - 255.0 * (1.0 - alpha[..., None])) / safe, 0, 255)
    # Transparent pixels take the color of the nearest solid one, so that filtering shows no bright rim.
    nearest = ndimage.distance_transform_edt(alpha < 0.6, return_distances=False, return_indices=True)
    color = np.where((alpha < 0.6)[..., None], color[tuple(nearest)], color)
    color = 255.0 * (color / 255.0) ** (1.0 / gamma)
    Image.fromarray(np.dstack([color, alpha * 255.0]).round().astype(np.uint8), "RGBA").save(os.path.join(target, name + ".png"))
