"""Writes steam_noise.png: tileable noise for M_GasSteam. R = soft billows, G = finer wisps, B = another soft layer.
Run: python make_steam_noise.py (needs numpy and OpenCV)."""
import os
import cv2
import numpy as np

SIZE = 512


def layer(seed, power, low, high):
    """Noise from a random spectrum, so it repeats without a seam."""
    rng = np.random.default_rng(seed)
    f = np.hypot(*np.meshgrid(np.fft.fftfreq(SIZE) * SIZE, np.fft.fftfreq(SIZE) * SIZE))
    amp = np.where((f >= low) & (f <= high), 1.0 / np.maximum(f, 1.0) ** power, 0.0)
    n = np.fft.ifft2(np.fft.fft2(rng.standard_normal((SIZE, SIZE))) * amp).real
    # Equal shares of dark and bright: the material can cut it at any height.
    rank = np.empty(SIZE * SIZE)
    rank[np.argsort(n, axis=None)] = np.linspace(0.0, 1.0, SIZE * SIZE)
    return rank.reshape(SIZE, SIZE)


r, g, b = layer(1, 1.9, 2, 90), layer(2, 1.5, 5, 160), layer(3, 2.3, 2, 40)
cv2.imwrite(os.path.join(os.path.dirname(os.path.abspath(__file__)), "steam_noise.png"),
            np.round(np.dstack([b, g, r]) * 255).astype(np.uint8))
