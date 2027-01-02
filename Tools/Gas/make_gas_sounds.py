"""Synthesized loops of the gas pipe: gas flowing inside an intact pipe, and gas escaping through a hole.
The leak follows the loudness per third octave measured in Reference/GasEffectReference.mp4; nothing of the video is copied.
usage: python make_gas_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(23)
# Third octaves, dB. The video ends at 7 kHz (its encoder cuts there), from 8 kHz on the curve goes on falling as air does.
BANDS = 1000 * 2.0 ** (np.arange(-16, 14) / 3)
LEAK = np.array([-50, -42, -32, -25, -21.5, -16, -14, -15.5, -12.5, -9, -7.5, -8.8, -13.5, -16, -17, -17, -15.5, -13.5, -13,
                 -16, -14.3, -14.2, -15.8, -18.4, -21.5, -24.5, -28, -32, -37, -45.])


def noise(n, level):
    """Noise that repeats after n samples without a seam. level(frequency) is the amplitude."""
    f = np.fft.rfftfreq(n, 1 / RATE)
    spectrum = np.zeros(len(f), complex)
    spectrum[1:] = level(f[1:]) * (rng.standard_normal(len(f) - 1) + 1j * rng.standard_normal(len(f) - 1))
    x = np.fft.irfft(spectrum, n)
    return x / x.std()


def third_octaves(curve, low=0.0, high=1e9):
    # A third octave has a width that grows with its frequency: -10*log10(f) makes power per Hz out of it.
    return lambda f: 10 ** ((np.interp(np.log2(f), np.log2(BANDS), curve) - 10 * np.log10(f)) / 20) / np.sqrt(1 + (low / f) ** 8) / np.sqrt(1 + (f / high) ** 8)


def sway(n, low, high, depth_db):
    """Loudness that wanders irregularly between low and high times per second."""
    return 10 ** (depth_db * noise(n, lambda f: ((f >= low) & (f <= high)) / np.sqrt(f)) / 20)


def save(name, x, rms_db):
    x = x / x.std() * 10 ** (rms_db / 20)
    limit = 10 ** (-1 / 20)
    assert np.abs(x).max() < limit, (name, np.abs(x).max())
    wavfile.write(os.path.join(sys.argv[1], name + ".wav"), RATE, (x * 32767).astype(np.int16))


# --- the leak: a low roar at the hole and a wide hiss of the gas, each wandering by itself
n = 10 * RATE
roar = noise(n, third_octaves(LEAK, high=700))
hiss = noise(n, third_octaves(LEAK, low=700))
power = lambda curve, a, b: np.sqrt((10 ** (curve[(BANDS >= a) & (BANDS < b)] / 10)).sum())
leak = power(LEAK, 0, 700) * roar * sway(n, 0.3, 12, 1.0) + power(LEAK, 700, 1e9) * hiss * sway(n, 0.2, 8, 0.8)
save("SW_Gas_Leak", leak, -18)

# --- the flow: soft air that is heard through the wall of the pipe, with the resonances of the tube
n = 12 * RATE


def tube(f):
    air = (f / 90) ** 1.0 / (1 + (f / 90) ** 2) ** 0.5 / (1 + (f / 420) ** 2) ** 1.5
    rings = sum(a * np.exp(-0.5 * ((f - c) / w) ** 2) for c, w, a in ((118, 9, 2.0), (236, 13, 2.4), (361, 18, 1.7), (489, 24, 1.3), (742, 34, 0.7)))
    return air * (0.45 + rings) / np.sqrt(f / 200)


flow = noise(n, tube) * sway(n, 0.08, 0.6, 1.8)
rush = noise(n, lambda f: np.exp(-0.5 * (np.log2(f / 1100) / 0.7) ** 2) / np.sqrt(f)) * sway(n, 0.08, 0.9, 3.0)  # Gas sliding along the wall
save("SW_Gas_Flow", flow + 0.16 * rush, -24)
