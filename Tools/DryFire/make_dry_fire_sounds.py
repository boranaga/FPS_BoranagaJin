"""Synthesized placeholder sounds of a weapon without ammo: the trigger of a gun, and a hand that finds no throwable in the pouch.
usage: python make_dry_fire_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(23)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def tick(partials, decay, seconds, noise):
    """Small steel parts that hit each other: short partials and a burst of noise."""
    t = np.arange(int(seconds * RATE)) / RATE
    x = sum(a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t * decay) for f, a in partials)
    return x + noise * band(rng.standard_normal(len(t)), 1200, 9000) * np.exp(-t * 420)


def cloth(seconds, peak, low, high):
    """Fabric that rubs: noise with an uneven level."""
    t = np.arange(int(seconds * RATE)) / RATE
    grain = np.abs(signal.sosfilt(signal.butter(2, 45, fs=RATE, output="sos"), rng.standard_normal(len(t))))
    return band(rng.standard_normal(len(t)), low, high) * grain / grain.max() * np.exp(-((t - peak) / (seconds * 0.2)) ** 2)


def pat(seconds):
    """A hand on an empty pouch."""
    t = np.arange(int(seconds * RATE)) / RATE
    return np.sin(2 * np.pi * (95 * t + 1.6 * (1 - np.exp(-t * 40)))) * np.exp(-t * 38) + 0.6 * band(rng.standard_normal(len(t)), 250, 1500) * np.exp(-t * 70)


def add(*parts):
    """(signal, start, gain)"""
    x = np.zeros(max(int(at * RATE) + len(p) for p, at, _ in parts))
    for p, at, gain in parts:
        i = int(at * RATE)
        x[i:i + len(p)] += p * gain / np.abs(p).max()
    return x


def save(name, x, peak_db):
    x = signal.sosfilt(signal.butter(2, 60, "highpass", fs=RATE, output="sos"), x)
    x[-960:] *= np.linspace(1, 0, 960)
    x *= 10 ** (peak_db / 20) / np.abs(x).max()
    wavfile.write(os.path.join(sys.argv[1], name + ".wav"), RATE, (x * 32767).astype(np.int16))
    print(name, "%.2f s" % (len(x) / RATE))


# The trigger takes up its slack, the hammer falls, the trigger comes back.
save("SW_Weapon_DryFire", add((tick(((2900, 1), (4700, 0.5)), 170, 0.05, 0.8), 0, 0.22),
                              (tick(((1150, 1), (2350, 0.8), (3900, 0.5), (6100, 0.25)), 75, 0.12, 1.2), 0.035, 1.0),
                              (tick(((330, 1), (610, 0.6)), 60, 0.1, 0.2), 0.035, 0.45),
                              (tick(((2500, 1), (4200, 0.6)), 150, 0.06, 0.9), 0.15, 0.2)), -8)
save("SW_Throwable_Empty", add((cloth(0.26, 0.1, 500, 5200), 0, 0.75), (pat(0.16), 0.13, 1.0), (cloth(0.2, 0.06, 700, 6000), 0.2, 0.5)), -10)
