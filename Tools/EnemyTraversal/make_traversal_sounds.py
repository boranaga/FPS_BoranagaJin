"""Synthesized sounds of the special movement: claws on a wall, crawling in sheet metal, a grate that falls off, the warning before a drop.
usage: python make_traversal_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(23)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def times(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def rings(t, tones, decay):
    """A struck plate: tones that are no multiples of each other, high ones die first."""
    return sum(np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * a * np.exp(-t * decay * (0.6 + f / 900)) for f, a in tones)


def scrape(t, start, length, low, high, rough):
    """Noise that catches again and again, like something hard dragged over a surface."""
    shape = np.clip((t - start) / 0.015, 0, 1) * np.clip((start + length - t) / (length * 0.6), 0, 1)
    catch = 0.45 + 0.55 * np.abs(signal.sawtooth(2 * np.pi * rough * t + 2 * np.sin(2 * np.pi * 5 * t)))
    return band(rng.standard_normal(len(t)), low, high) * shape * catch


def one(x):
    return x / np.abs(x).max()


def save(name, x, peak_db):
    x = signal.sosfilt(signal.butter(2, 60, "highpass", fs=RATE, output="sos"), x)
    # Short peaks would keep the rest quiet next to the footsteps.
    x = np.tanh(one(x) * 3)
    x[-960:] *= np.linspace(1, 0, 960)
    wavfile.write(os.path.join(sys.argv[1], name + ".wav"), RATE, (one(x) * 10 ** (peak_db / 20) * 32767).astype(np.int16))


for i in range(1, 5):
    # Three claws land one after the other, then slip a little.
    t = times(0.32)
    x = np.zeros(len(t))
    for k in range(3):
        at = 0.004 + k * rng.uniform(0.012, 0.028)
        x += one(band(rng.standard_normal(len(t)), 1500, 7000) * np.exp(-np.maximum(t - at, 0) * 260) * (t >= at)) * rng.uniform(0.5, 1.0)
    x += 0.7 * np.sin(2 * np.pi * rng.uniform(85, 110) * t) * np.exp(-t * 38)
    x += 0.45 * one(scrape(t, 0.05, rng.uniform(0.12, 0.2), 1800, 6500, rng.uniform(45, 70)))
    save("SW_Enemy_Climb%d" % i, x, -6)

    # The sheet gives way under the weight, the claws drag along it.
    t = times(0.55)
    f = rng.uniform(0.9, 1.12)
    x = one(rings(t, ((92 * f, 1.0), (147 * f, 0.8), (233 * f, 0.5), (391 * f, 0.35), (642 * f, 0.2)), 9))
    x += 0.5 * one(band(rng.standard_normal(len(t)), 200, 2500) * np.exp(-t * 70))
    x += 0.4 * one(scrape(t, 0.08, rng.uniform(0.25, 0.38), 900, 5200, rng.uniform(28, 48)))
    save("SW_Enemy_VentCrawl%d" % i, x, -5)

for i in range(1, 3):
    # Torn off, hits the floor, and once more.
    t = times(1.5)
    x = 0.6 * one(scrape(t, 0.0, 0.16, 700, 6000, 60))
    for at, loud in ((0.34, 1.0), (0.62 + 0.05 * i, 0.5), (0.8 + 0.05 * i, 0.25), (0.9 + 0.06 * i, 0.14)):
        s = np.maximum(t - at, 0)
        f = rng.uniform(0.94, 1.08)
        hit = one(rings(s, ((310 * f, 0.7), (523 * f, 1.0), (871 * f, 0.8), (1370 * f, 0.6), (2210 * f, 0.4), (3490 * f, 0.25)), 3.2) + 0.8 * band(rng.standard_normal(len(t)), 800, 9000) * np.exp(-s * 120))
        x += hit * (t >= at) * loud
    save("SW_Enemy_VentCover%d" % i, x, -4)

    # Lets go: claws grate over the ceiling with a low growl. Rises, so that it cannot be taken for a step.
    t = times(0.6)
    rise = np.clip(t / 0.3, 0, 1) ** 1.5 * np.clip((0.6 - t) / 0.12, 0, 1)
    pitch = 62 + 5 * i + 34 * t
    growl = signal.sawtooth(2 * np.pi * np.cumsum(pitch) / RATE) * (0.6 + 0.4 * np.sin(2 * np.pi * 27 * t))
    x = one(band(growl, 90, 900) * rise) + 0.9 * one(scrape(t, 0.0, 0.58, 1300, 7000, 34 + 6 * i) * rise)
    save("SW_Enemy_CeilingDrop%d" % i, x, -4)
