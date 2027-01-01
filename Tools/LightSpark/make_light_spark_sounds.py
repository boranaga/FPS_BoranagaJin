"""Synthesized sounds of a sparking lamp: a dull pop of the ballast, then fine drops that hiss and tick on the floor.
usage: python make_light_spark_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(23)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


for i, (seconds, pitch, drops) in enumerate(((1.1, 150, 26), (1.35, 125, 38), (0.95, 180, 18)), 1):
    t = np.arange(int(seconds * RATE)) / RATE
    noise = rng.standard_normal(len(t))
    pop = np.sin(2 * np.pi * pitch * t * (1 - 0.25 * np.minimum(t * 8, 1))) * np.exp(-t * 38) + 0.6 * band(noise, 400, 3000) * np.exp(-t * 70)
    # Fizz while the sparks pour out.
    fizz = band(noise, 3500, 11000) * np.minimum(t * 60, 1) * np.exp(-np.maximum(t - 0.22, 0) * 11) * (0.55 + 0.45 * np.abs(band(rng.standard_normal(len(t)), 15, 60)) * 20).clip(0, 1.2)
    ticks = np.zeros(len(t))
    for _ in range(drops):
        # They fall about half a second.
        at = int(rng.uniform(0.35, seconds - 0.08) * RATE)
        m = min(len(t) - at, int(0.02 * RATE))
        s = np.arange(m) / RATE
        ticks[at:at + m] += np.sin(2 * np.pi * rng.uniform(3500, 8500) * s) * np.exp(-s * rng.uniform(300, 700)) * rng.uniform(0.05, 0.3)
    x = pop + 0.5 * fizz / np.abs(fizz).max() + ticks * 0.8
    x = signal.sosfilt(signal.butter(2, 70, "highpass", fs=RATE, output="sos"), x)
    x[-960:] *= np.linspace(1, 0, 960)
    x *= 10 ** (-7 / 20) / np.abs(x).max()
    wavfile.write(os.path.join(sys.argv[1], "SW_Light_Spark%d.wav" % i), RATE, (x * 32767).astype(np.int16))
