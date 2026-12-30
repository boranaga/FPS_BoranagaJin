"""Placeholder breath of the Enemies: the breath clips of the player, made deeper and rougher.
usage: python make_enemy_breath.py <folder with SW_PlayerBreath_*.wav exported from the editor> <output folder>"""
import glob
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

CLIPS, OUT = sys.argv[1:3]
RATE = 48000
DEEPER = 0.72  # Pitch. The clips get longer by the same factor.
# Longest clip (s): a little more than half a breath at the highest speed of the tier. Growl: share of the throat sound. Level: RMS of the loud part.
TIERS = {"Light": (1.9, 0.25, -27), "Medium": (1.3, 0.45, -23), "Heavy": (0.95, 0.7, -19), "Injured": (1.6, 0.55, -23)}
rng = np.random.default_rng(23)
os.makedirs(OUT, exist_ok=True)


def band(x, low, high, order=2):
    return signal.sosfilt(signal.butter(order, [low, high], "bandpass", fs=RATE, output="sos"), x)


def wander(n, points, low, high):
    return np.interp(np.arange(n), np.linspace(0, n - 1, points), rng.uniform(low, high, points))


for file in sorted(glob.glob(os.path.join(CLIPS, "SW_PlayerBreath_*.wav"))):
    tier, half, number = os.path.basename(file)[:-4].split("_")[2:]
    if tier not in TIERS:
        continue
    longest, growl, level = TIERS[tier]
    rate, x = wavfile.read(file)
    x = x.astype(np.float64)
    x = x.mean(axis=1) if x.ndim > 1 else x
    x = x / np.abs(x).max()
    x = np.interp(np.arange(0, len(x) / rate / DEEPER, 1 / RATE) * DEEPER * rate, np.arange(len(x)), x)
    n = len(x)
    envelope = np.clip(signal.sosfiltfilt(signal.butter(2, 12, fs=RATE, output="sos"), np.abs(x)), 0, None)
    envelope /= envelope.max()
    # Vocal folds that flap: uneven pulses, through a big throat and chest.
    speed = wander(n, 9, 38, 58) * (1.0 if half == "Out" else 1.25)
    phase = np.cumsum(speed) / RATE
    flap = np.exp(-6 * (phase % 1)) * wander(n, max(int(phase[-1]) + 2, 4), 0.4, 1)
    source = (flap - flap.mean()) * (1 + 0.8 * rng.standard_normal(n))
    throat = band(source, 90, 260) + 0.7 * band(source, 380, 720) + 0.25 * band(source, 1100, 1900)
    throat *= envelope ** 1.3
    throat *= np.sqrt(np.mean(x ** 2) / np.mean(throat ** 2))
    amount = growl * (1.0 if half == "Out" else 0.6)
    air = x * (1 - 0.6 * amount * (1 - flap / flap.max()))  # The flaps also chop the air.
    air = air + 0.8 * band(x, 150, 500)
    y = np.tanh(1.5 * ((1 - 0.5 * amount) * air + amount * throat))
    y = signal.sosfilt(signal.butter(2, 60, "highpass", fs=RATE, output="sos"), y)
    y = y[:int(longest * RATE)]
    rise, fall = int(0.02 * RATE), min(int(0.25 * RATE), len(y) // 3)
    y[:rise] *= np.linspace(0, 1, rise)
    y[-fall:] *= np.cos(np.linspace(0, np.pi / 2, fall)) ** 2
    loud = np.sort(y ** 2)[len(y) // 2:]
    y *= 10 ** (level / 20) / np.sqrt(loud.mean())
    y *= min(1, 0.9 / np.abs(y).max())
    name = "SW_EnemyBreath_%s_%s_%s" % (tier, half, number)
    wavfile.write(os.path.join(OUT, name + ".wav"), RATE, (y * 32767).astype(np.int16))
    print("%-34s %.2f s from %.2f s  peak %.1f dB" % (name, len(y) / RATE, n / RATE * DEEPER, 20 * np.log10(np.abs(y).max())))
