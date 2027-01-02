"""Synthesized repair sounds: a ratchet with two metal taps, and a closing clank. usage: python make_repair_sounds.py <output folder>"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 48000
rng = np.random.default_rng(7)


def hit(partials, decay, seconds, noise=0.3):
    """Struck metal: detuned partials that die away, high ones first, and a short burst of noise."""
    t = np.arange(int(seconds * RATE)) / RATE
    x = sum(a * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28)) * np.exp(-t * decay * (1 + f / 4000)) for f, a in partials)
    burst = signal.sosfilt(signal.butter(2, [900, 7000], "bandpass", fs=RATE, output="sos"), rng.standard_normal(len(t)))
    return x + noise * burst * np.exp(-t * 180)


def put(track, x, at, gain):
    i = int(at * RATE)
    n = min(len(x), len(track) - i)
    track[i:i + n] += x[:n] * gain


def save(name, x, peak_db):
    x = signal.sosfilt(signal.butter(2, 120, "highpass", fs=RATE, output="sos"), x)
    x[-960:] *= np.linspace(1, 0, 960)
    x *= 10 ** (peak_db / 20) / np.abs(x).max()
    wavfile.write(os.path.join(sys.argv[1], name + ".wav"), RATE, (x * 32767).astype(np.int16))


work = np.zeros(int(1.35 * RATE))
for start, count, step in ((0.0, 9, 0.036), (0.47, 8, 0.04)):
    for i in range(count):
        put(work, hit(((2300, 1), (3650, 0.6), (5400, 0.3)), 120, 0.05, 0.6), start + i * step + rng.uniform(0, 0.004), rng.uniform(0.25, 0.4))
for at, gain in ((0.92, 0.9), (1.1, 0.7)):
    put(work, hit(((640, 1), (1480, 0.7), (2210, 0.5), (3900, 0.25)), 24, 0.24), at, gain)
save("SW_Repair_Work", work, -7)

done = np.zeros(int(0.9 * RATE))
put(done, hit(((310, 1), (820, 0.8), (1530, 0.5), (2750, 0.3)), 14, 0.5, 0.6), 0.0, 1.0)
put(done, hit(((1250, 0.8), (2480, 0.5), (3720, 0.3)), 11, 0.6, 0.2), 0.16, 0.6)
save("SW_Repair_Done", done, -6)
