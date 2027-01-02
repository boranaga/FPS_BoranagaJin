"""Synthesized placeholder sounds of melee weapons. usage: python make_melee_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(11)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def metal(partials, decay, seconds, noise=0.4):
    """Struck metal: partials that die away, high ones first, and a short burst of noise."""
    t = np.arange(int(seconds * RATE)) / RATE
    x = sum(a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t * decay * (1 + f / 4000)) for f, a in partials)
    return x + noise * band(rng.standard_normal(len(t)), 900, 7000) * np.exp(-t * 160)


def thud(start, end, decay, seconds, flesh=0.5):
    """A falling low tone under a dull slap."""
    t = np.arange(int(seconds * RATE)) / RATE
    f = end + (start - end) * np.exp(-t * 35)
    return np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t * decay) + flesh * band(rng.standard_normal(len(t)), 200, 1600) * np.exp(-t * 55)


def whoosh(seconds, peak, low, high):
    t = np.arange(int(seconds * RATE)) / RATE
    noise = rng.standard_normal(len(t))
    shape = np.exp(-((t - peak) / (seconds * 0.17)) ** 2)
    mix = shape[:, None]
    return band(noise, low, high * 0.5) * (1 - mix[:, 0]) * shape + band(noise, low * 2, high) * shape * mix[:, 0]


def add(*parts):
    """(signal, start, gain)"""
    x = np.zeros(max(int(at * RATE) + len(p) for p, at, _ in parts))
    for p, at, gain in parts:
        i = int(at * RATE)
        x[i:i + len(p)] += p * gain / np.abs(p).max()
    return x


def save(name, x, peak_db):
    x = signal.sosfilt(signal.butter(2, 45, "highpass", fs=RATE, output="sos"), x)
    x[-1440:] *= np.linspace(1, 0, 1440)
    x *= 10 ** (peak_db / 20) / np.abs(x).max()
    wavfile.write(os.path.join(sys.argv[1], name + ".wav"), RATE, (x * 32767).astype(np.int16))
    print(name, "%.2f s" % (len(x) / RATE))


save("SW_Melee_Equip", add((whoosh(0.3, 0.14, 300, 2600), 0, 0.5), (metal(((1900, 1), (3100, 0.5)), 60, 0.15), 0.2, 0.25)), -14)
save("SW_Melee_Swing_Crowbar", whoosh(0.32, 0.16, 450, 4200), -10)
save("SW_Melee_Swing_PipeWrench", whoosh(0.5, 0.28, 220, 2400), -9)
save("SW_Melee_Flesh", add((thud(150, 62, 22, 0.35, 0.8), 0, 1.0), (metal(((700, 1), (1650, 0.5)), 60, 0.15, 0.1), 0, 0.12)), -5)
save("SW_Melee_Hard", add((metal(((520, 1), (1290, 0.8), (2380, 0.6), (3900, 0.35)), 11, 0.7), 0, 1.0), (thud(180, 90, 40, 0.2), 0, 0.5)), -5)
save("SW_Melee_Immune", add((metal(((240, 1), (655, 0.9), (1180, 0.7), (2050, 0.4), (3300, 0.3)), 6, 1.1, 0.7), 0, 1.0), (thud(120, 55, 18, 0.4, 0.3), 0, 0.7)), -4)
save("SW_Melee_Block", add((thud(170, 75, 24, 0.35, 0.6), 0, 1.0), (metal(((430, 1), (1010, 0.7), (2200, 0.4)), 16, 0.45), 0.005, 0.6)), -5)
save("SW_Melee_GuardBreak", add((thud(190, 50, 12, 0.6, 1.0), 0, 1.0), (metal(((390, 1), (940, 0.8), (1750, 0.5)), 9, 0.7), 0.02, 0.7), (metal(((620, 1), (1500, 0.6)), 20, 0.3), 0.2, 0.3)), -4)
