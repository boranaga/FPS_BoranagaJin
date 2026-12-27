"""Cut the door clips from the big-robot-footstep recordings in /Game/BORANAGA/Sound/Door.

usage: python make_door_sounds.py <folder with the exported wavs> <output folder>

Each recording is a motor that winds up and ends in a metal impact. The motor becomes the moving door, the impact its stop.
"""
import os
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

SRC, OUT = sys.argv[1:3]
RATE = 48000
A = "audiopapkin-big-robot-footstep-014-445104"  # impact with metal rattling after it
B = "audiopapkin-big-robot-footstep-017-499567"  # long motor, separate second hit at 1.03 s
C = "audiopapkin-big-robot-footstep-330678"      # motor whine until 0.65 s, then a deep impact


def cut(name, start, end, highpass=0.0, speed=1.0):
    rate, x = wavfile.read(os.path.join(SRC, name + ".wav"))
    assert rate == RATE
    x = x.astype(float).mean(axis=1) / 32768.0
    if highpass:
        x = signal.sosfiltfilt(signal.butter(2, highpass, "highpass", fs=RATE, output="sos"), x)
    x = x[int(start * RATE):int(end * RATE)]
    return signal.resample(x, int(len(x) / speed)) if speed != 1.0 else x


def flatten(x, window=0.08):
    """Take out the loudness curve of the recording."""
    n = int(window * RATE)
    power = np.convolve(np.pad(x ** 2, n, mode="reflect"), np.hanning(n) / np.hanning(n).sum(), "same")[n:-n]
    level = np.sqrt(power)
    return x / np.maximum(level, level.max() * 0.03)


def shape(x, points):
    """Loudness curve as (seconds, dB) points."""
    t, db = zip(*points)
    return x * 10 ** (np.interp(np.arange(len(x)) / RATE, t, db) / 20)


def fade(x, fade_in, fade_out):
    x = x.copy()
    i, o = int(fade_in * RATE), int(fade_out * RATE)
    x[:i] *= np.linspace(0, 1, i)
    x[-o:] *= np.linspace(1, 0, o) ** 2
    return x


def save(name, x, peak_db, rms_db):
    """As loud as rms_db (over the loudest 0.2 s), but never above peak_db."""
    n = min(len(x), int(0.2 * RATE))
    loudest = np.sqrt(np.convolve(x ** 2, np.ones(n) / n, "valid").max())
    x = x * 10 ** (rms_db / 20) / loudest
    limit = 10 ** (peak_db / 20)
    x = np.tanh(x / limit) * limit
    wavfile.write(os.path.join(OUT, name + ".wav"), RATE, (x * 32767).astype(np.int16))


os.makedirs(OUT, exist_ok=True)
# The door leaves fast and slows down until it looks still after about 1 s.
MOVE = [(0, -3), (0.05, 0), (0.25, 0), (0.6, -7), (0.95, -16), (1.05, -24)]
save("SW_Door_Open", fade(shape(flatten(cut(B, 0.30, 1.33, 120)), MOVE), 0.01, 0.15), -2, -15)
save("SW_Door_Close", fade(shape(flatten(cut(C, 0.22, 1.25, 120)), MOVE), 0.01, 0.15), -2, -15)
save("SW_Door_OpenStop", fade(cut(B, 1.03, 1.42, 90), 0.003, 0.25), -2, -15)
save("SW_Door_CloseStop", fade(cut(C, 0.655, 1.30, 30), 0.003, 0.4), -1, -11)
save("SW_Door_Break", fade(cut(A, 0.42, 1.40, 30, 0.85), 0.004, 0.2), -1, -10)
save("SW_Door_Button", fade(cut(A, 0.985, 1.10, 700, 1.1), 0.002, 0.06), -6, -20)
