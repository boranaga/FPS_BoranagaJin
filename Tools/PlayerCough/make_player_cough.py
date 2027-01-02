"""Placeholder coughs of the player in gas: noise and a short voice through a throat, no recording.
usage: python make_player_cough.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

OUT = sys.argv[1]
RATE = 48000
LEVEL = -20  # RMS of the loud part (dB)
# Start (s) and strength of each cough in a clip.
CLIPS = [[(0.0, 1.0), (0.42, 0.75)], [(0.0, 0.9), (0.34, 1.0), (0.72, 0.6)], [(0.0, 1.0)], [(0.0, 0.8), (0.30, 1.0), (0.60, 0.8), (1.0, 0.5)]]
rng = np.random.default_rng(61)
os.makedirs(OUT, exist_ok=True)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "bandpass", fs=RATE, output="sos"), x)


def cough(strength):
    n = int(rng.uniform(0.34, 0.42) * RATE)
    t = np.arange(n) / RATE
    noise = rng.standard_normal(n)
    # The glottis bursts open, air rushes out, and the voice closes it again.
    burst = np.exp(-t / 0.018) * np.clip(t / 0.002, 0, 1)
    rush = np.exp(-t / 0.085) * np.clip(t / 0.012, 0, 1)
    voice_gate = np.exp(-((t - 0.10) / 0.075) ** 2)
    pitch = rng.uniform(150, 185) * np.exp(-t * 1.6) * (1 + 0.05 * np.interp(t, np.linspace(0, t[-1], 30), rng.standard_normal(30)))
    phase = np.cumsum(pitch) / RATE
    glottis = np.exp(-5 * (phase % 1))
    glottis = (glottis - glottis.mean()) * (1 + 0.5 * noise)
    source = 1.3 * burst * noise + 0.75 * rush * noise + 2.0 * voice_gate * glottis
    shift = rng.uniform(0.94, 1.06)
    y = sum(gain * band(source, c * shift * 0.8, c * shift * 1.25) for c, gain in ((620, 1.0), (1150, 0.8), (2500, 0.45), (3600, 0.25)))
    y += 0.10 * signal.sosfilt(signal.butter(2, 4500, "highpass", fs=RATE, output="sos"), source)
    y *= np.cos(np.linspace(0, np.pi / 2, n)) ** 0.7
    return strength * y / np.abs(y).max()


for number, coughs in enumerate(CLIPS, 1):
    y = np.zeros(int((coughs[-1][0] + 0.5) * RATE))
    for start, strength in coughs:
        x = cough(strength)
        i = int(start * RATE)
        y[i:i + len(x)] += x
    y = np.tanh(1.6 * y)
    y = signal.sosfilt(signal.butter(2, 90, "highpass", fs=RATE, output="sos"), y)
    loud = np.sort(y ** 2)[int(len(y) * 0.6):]
    y *= 10 ** (LEVEL / 20) / np.sqrt(loud.mean())
    y *= min(1, 0.9 / np.abs(y).max())
    wavfile.write(os.path.join(OUT, "SW_PlayerCough_%d.wav" % number), RATE, (y * 32767).astype(np.int16))
    print(number, "%.2f s, peak %.2f" % (len(y) / RATE, np.abs(y).max()))
