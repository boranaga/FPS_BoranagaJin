"""Sounds of the temperature system, made from numbers and from the calm breath clips.
usage: python make_temperature_sounds.py <folder with SW_PlayerBreath_Light_*.wav exported from the editor> <output folder>"""
import glob
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

CLIPS, OUT = sys.argv[1:3]
rng = np.random.default_rng(11)
os.makedirs(OUT, exist_ok=True)


def save(name, rate, x, peak_db):
    x = x / np.abs(x).max() * 10 ** (peak_db / 20)
    wavfile.write(os.path.join(OUT, name + ".wav"), rate, (x * 32767).astype(np.int16))


# --- shivering breath: the calm breath, chopped by the trembling jaw
for file in sorted(glob.glob(os.path.join(CLIPS, "SW_PlayerBreath_Light_*.wav"))):
    rate, x = wavfile.read(file)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    peak = 20 * np.log10(np.abs(x).max() / 32768)
    t = np.arange(len(x)) / rate
    # 7 to 10 trembles per second that never repeat exactly.
    speed = 8.5 + 1.5 * np.interp(t, np.linspace(0, t[-1], 8), rng.uniform(-1, 1, 8))
    wave = 0.5 + 0.5 * np.sin(2 * np.pi * np.cumsum(speed) / rate + rng.uniform(0, 6))
    depth = np.interp(t, np.linspace(0, t[-1], 6), rng.uniform(0.55, 0.9, 6))
    y = x * (1 - depth * wave ** 1.5)
    y += 0.5 * signal.sosfilt(signal.butter(2, 1800, "highpass", fs=rate, output="sos"), y)  # breath through the teeth
    save(os.path.basename(file)[:-4].replace("_Light_", "_Cold_"), rate, y, peak)

# --- temperature regulator
RATE = 48000


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def machine(t):
    """Motor hum and the air of a slow fan with 7 blades."""
    hum = sum(a * np.sin(2 * np.pi * f * t + p) for f, a, p in ((60, 0.5, 0), (120, 0.35, 1), (180, 0.12, 2), (240, 0.08, 0.5)))
    blades = 1 + 0.18 * np.sin(2 * np.pi * 17.5 * t)
    air = band(rng.standard_normal(len(t)), 120, 900) + 0.25 * band(rng.standard_normal(len(t)), 900, 3500)
    return 0.45 * hum + 1.6 * blades * air


FADE = int(0.8 * RATE)
t = np.arange(int(6.8 * RATE)) / RATE  # Every tone fits a whole number of times into the 6 s that stay.
x = machine(t)
hum_free = np.linspace(0, np.pi / 2, FADE)
x[:FADE] = x[:FADE] * np.sin(hum_free) ** 2 + x[-FADE:] * np.cos(hum_free) ** 2
save("SW_Regulator_Loop", RATE, x[:-FADE], -9)


def turn(seconds, speeds, levels, name):
    """The machine runs up or down: speed and level follow the curves."""
    t = np.arange(int(seconds * RATE)) / RATE
    speed = np.interp(t / seconds, *speeds)
    phase = np.cumsum(speed) / RATE
    x = machine(phase) * np.interp(t / seconds, *levels)
    click = np.exp(-t / 0.004) * band(rng.standard_normal(len(t)), 800, 5000)
    save(name, RATE, x + 1.2 * click, -8)


turn(1.6, ([0, 1], [0.2, 1]), ([0, 0.7, 1], [0, 0.9, 0]), "SW_Regulator_Start")
turn(2.4, ([0, 1], [1, 0.1]), ([0, 0.1, 0.8, 1], [1, 0.9, 0.15, 0]), "SW_Regulator_Stop")
