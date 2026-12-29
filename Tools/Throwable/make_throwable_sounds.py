"""Synthesize the sounds the project has no recording for. usage: python make_throwable_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

OUT, RATE = sys.argv[1], 48000
rng = np.random.default_rng(7)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def save(name, x, peak_db):
    x = x / np.abs(x).max() * 10 ** (peak_db / 20)
    wavfile.write(os.path.join(OUT, name + ".wav"), RATE, (x * 32767).astype(np.int16))


def time(seconds):
    return np.arange(int(seconds * RATE)) / RATE


os.makedirs(OUT, exist_ok=True)
# A small metal can on a hard floor: a click, a few inharmonic partials and a dull body.
for index, pitch in enumerate((1.0, 1.09, 0.93), 1):
    t = time(0.32)
    x = 0.8 * band(rng.standard_normal(len(t)), 1500, 9000) * np.exp(-t / 0.004) / 2
    for f, a, decay in ((1130, 0.55, 0.045), (1870, 0.4, 0.035), (2960, 0.3, 0.028), (4630, 0.18, 0.018), (260, 0.7, 0.03)):
        x += a * np.sin(2 * np.pi * f * pitch * (1 + rng.uniform(-0.02, 0.02)) * t + rng.uniform(0, 6)) * np.exp(-t / decay)
    x[-960:] *= np.linspace(1, 0, 960)
    save("SW_Throwable_Bounce_%02d" % index, x, -3)

# Pop, then gas that rushes out and slowly runs dry. As long as the default SmokeDuration.
t = time(15.0)
noise = rng.standard_normal(len(t))
wobble = 1 + 0.12 * signal.sosfilt(signal.butter(1, 6, fs=RATE, output="sos"), rng.standard_normal(len(t))) * 60
hiss = (band(noise, 2500, 9000) + 0.6 * band(noise, 500, 1800)) * np.clip(wobble, 0.6, 1.4)
hiss *= np.interp(t, [0, 0.05, 1.0, 4.0, 11.0, 15.0], [0, 1, 0.8, 0.45, 0.25, 0])
pop = (np.sin(2 * np.pi * 95 * t) * np.exp(-t / 0.05) + band(rng.standard_normal(len(t)), 300, 4000) * np.exp(-t / 0.02)) * 1.6
save("SW_Smoke_Hiss", hiss + pop, -4)

# A hard crack with a short room tail: brighter and shorter than the grenade.
t = time(1.6)
n = rng.standard_normal(len(t))
x = 2.2 * n * np.exp(-t / 0.006) + 0.9 * band(n, 700, 7000) * np.exp(-t / 0.05) + 0.35 * band(n, 200, 2500) * np.exp(-t / 0.28)
x += 1.4 * np.sin(2 * np.pi * 70 * t) * np.exp(-t / 0.06)
x[-4800:] *= np.linspace(1, 0, 4800)
save("SW_Flashbang_Bang", np.tanh(x * 1.2), -0.5)

# Molotov: a bottle shatters, shards rattle on the floor and the fuel catches fire with a deep whoosh.
t = time(2.2)
n = rng.standard_normal(len(t))
x = 1.6 * band(n, 2500, 14000) * np.exp(-t / 0.012) + 0.5 * band(n, 900, 5000) * np.exp(-t / 0.03)
for _ in range(34):
    start, f = int(abs(rng.normal(0.0, 0.16)) * RATE), rng.uniform(2200, 9500)
    s = t[:len(t) - start]
    x[start:] += rng.uniform(0.05, 0.3) * np.sin(2 * np.pi * f * s) * np.exp(-s / rng.uniform(0.008, 0.045))
whoosh = np.interp(t, [0, 0.06, 0.28, 0.7, 2.2], [0, 0.1, 1, 0.45, 0])
x += whoosh * (2.6 * band(rng.standard_normal(len(t)), 60, 420) + 0.6 * band(rng.standard_normal(len(t)), 400, 1800))
save("SW_Molotov_Break", np.tanh(x * 0.9), -1)


def fire(seconds, low, crackles, peak_db, name):
    """Seamless loop: roar with slow gusts, plus crackles. The end is blended into the start."""
    fade = int(0.8 * RATE)
    t = time(seconds + 0.8)
    gust = 1 + 0.35 * np.sin(2 * np.pi * 0.7 * t + 1) * np.sin(2 * np.pi * 1.9 * t) + 0.15 * np.sin(2 * np.pi * 5.3 * t)
    x = gust * (band(rng.standard_normal(len(t)), low, 380) + 0.22 * band(rng.standard_normal(len(t)), 500, 3500))
    for start in rng.integers(0, len(t) - RATE // 20, crackles):
        c = t[:RATE // 25]
        x[start:start + len(c)] += rng.uniform(0.15, 0.9) * band(rng.standard_normal(len(c)), 1200, 9000) * np.exp(-c / rng.uniform(0.001, 0.006))
    ramp = np.linspace(0, np.pi / 2, fade)
    x[:fade] = x[:fade] * np.sin(ramp) + x[-fade:] * np.cos(ramp)
    save(name, x[:-fade], peak_db)


fire(7.0, 50, 90, -5, "SW_Fire_Loop")
fire(4.0, 110, 60, -9, "SW_Burn_Loop")

# Flare: the cap scrapes over the striker, the mix catches with a hiss. At the end it sputters and dies.
t = time(1.1)
n = rng.standard_normal(len(t))
scrape = np.interp(t, [0, 0.02, 0.13, 0.16, 1.1], [0, 0.7, 0.9, 0, 0]) * (0.6 + 0.4 * np.sign(np.sin(2 * np.pi * 95 * t)))
catch = np.interp(t, [0, 0.14, 0.2, 0.42, 1.1], [0, 0, 1, 0.45, 0])
x = scrape * band(n, 1800, 7000) + catch * (1.3 * band(n, 1800, 10000) + 0.9 * band(rng.standard_normal(len(t)), 150, 900))
save("SW_Flare_Ignite", np.tanh(x * 1.4), -2)

fade = int(0.8 * RATE)
t = time(6.8)
n = rng.standard_normal(len(t))
flutter = 1 + 0.18 * np.sin(2 * np.pi * 7.3 * t) * np.sin(2 * np.pi * 1.7 * t) + 0.08 * np.sin(2 * np.pi * 23 * t)
x = flutter * (0.7 * band(n, 2200, 9000) + 0.55 * band(rng.standard_normal(len(t)), 250, 1100))
for start in rng.integers(0, len(t) - RATE // 20, 130):
    c = t[:RATE // 40]
    x[start:start + len(c)] += rng.uniform(0.2, 0.9) * band(rng.standard_normal(len(c)), 1500, 9000) * np.exp(-c / 0.002)
ramp = np.linspace(0, np.pi / 2, fade)
x[:fade] = x[:fade] * np.sin(ramp) + x[-fade:] * np.cos(ramp)
save("SW_Flare_Loop", x[:-fade], -9)

t = time(1.0)
n = rng.standard_normal(len(t))
gate = np.interp(t, [0, 0.08, 0.1, 0.2, 0.24, 0.42, 0.45, 0.6, 1.0], [0.9, 0.7, 0.15, 0.6, 0.1, 0.35, 0.08, 0.12, 0])
save("SW_Flare_End", gate * (band(n, 1500, 8000) + 0.6 * band(n, 200, 900)), -6)

# ChemLight: the glass inside breaks as the stick is bent, then light plastic on a hard floor.
t = time(0.35)
x = 0.25 * band(rng.standard_normal(len(t)), 400, 1500) * np.interp(t, [0, 0.03, 0.06, 0.35], [0, 0.5, 0, 0])
for start, level in ((0.05, 1.0), (0.062, 0.6), (0.085, 0.35)):
    c = np.clip(t - start, 0, None)
    x += (t >= start) * level * (band(rng.standard_normal(len(t)), 1800, 9000) * np.exp(-c / 0.004) + 0.3 * np.sin(2 * np.pi * 3300 * c) * np.exp(-c / 0.008))
save("SW_ChemLight_Crack", x, -5)
for index, pitch in enumerate((1.0, 1.12, 0.9), 1):
    t = time(0.16)
    x = 0.5 * band(rng.standard_normal(len(t)), 1200, 6000) * np.exp(-t / 0.003)
    for f, a, decay in ((720, 0.7, 0.014), (1450, 0.5, 0.011), (2380, 0.3, 0.008), (3900, 0.12, 0.005)):
        x += a * np.sin(2 * np.pi * f * pitch * t + rng.uniform(0, 6)) * np.exp(-t / decay)
    x[-960:] *= np.linspace(1, 0, 960)
    save("SW_ChemLight_Bounce_%02d" % index, x, -7)
