"""Synthesized sounds of the electric wire: sparks, a shock, the snap and a hum loop. usage: python make_electric_wire_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(11)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def crackle(seconds, rate, decay):
    """Short clicks at random times, denser at the start."""
    n = int(seconds * RATE)
    x = np.zeros(n)
    for _ in range(int(rate * seconds)):
        at = int(min(rng.exponential(seconds * decay), seconds * 0.95) * RATE)
        m = min(n - at, int(rng.uniform(0.0008, 0.006) * RATE))
        x[at:at + m] += rng.standard_normal(m) * np.exp(-np.arange(m) / (m * 0.3)) * rng.uniform(0.2, 1.0)
    return band(x, 1400, 14000)


def buzz(seconds, harmonics=30):
    """Mains hum with its overtones: the sound of an arc."""
    t = np.arange(int(seconds * RATE)) / RATE
    return sum(np.sin(2 * np.pi * 120 * k * t + rng.uniform(0, 6.28)) / k ** 0.7 for k in range(1, harmonics)) / 4


def save(name, x, peak_db, loop=False):
    if not loop:
        x = signal.sosfilt(signal.butter(2, 90, "highpass", fs=RATE, output="sos"), x)
        x[-960:] *= np.linspace(1, 0, 960)
    x = x * 10 ** (peak_db / 20) / np.abs(x).max()
    wavfile.write(os.path.join(sys.argv[1], name + ".wav"), RATE, (x * 32767).astype(np.int16))


for i, (seconds, rate) in enumerate(((0.45, 160), (0.6, 120), (0.35, 220)), 1):
    x = crackle(seconds, rate, 0.25)
    t = np.arange(len(x)) / RATE
    x = x / np.abs(x).max() + 0.35 * band(buzz(seconds), 200, 5000) * np.exp(-t * 14)
    save("SW_Wire_Spark%d" % i, x, -6)

t = np.arange(int(0.7 * RATE)) / RATE
shock = band(buzz(0.7, 50), 100, 7000) * np.exp(-np.maximum(t - 0.25, 0) * 16) * (0.75 + 0.25 * signal.square(2 * np.pi * 23 * t))
save("SW_Wire_Shock", shock + 0.6 * crackle(0.7, 200, 0.3), -4)

t = np.arange(int(0.5 * RATE)) / RATE
snap = band(rng.standard_normal(len(t)), 300, 6000) * np.exp(-t * 90) + 0.5 * np.sin(2 * np.pi * 180 * t) * np.exp(-t * 35)
save("SW_Wire_Snap", snap + 0.5 * crackle(0.5, 160, 0.2), -4)

# Whole periods of 60 Hz: the loop has no seam.
t = np.arange(2 * RATE) / RATE
save("SW_Wire_Hum", sum(np.sin(2 * np.pi * 60 * k * t + rng.uniform(0, 6.28)) * a for k, a in ((1, .5), (2, 1), (3, .3), (4, .5), (6, .3), (8, .15), (10, .1), (14, .05)))
     * (1 + 0.15 * np.sin(2 * np.pi * 1.5 * t)), -14, True)
