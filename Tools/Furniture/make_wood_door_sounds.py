# Original synthesis of a wooden door opening / closing. Timing and frequency ranges follow
# measurements of a reference effect the user picked; no audio from it is used.
import math, random, sys
sys.dont_write_bytecode = True
from make_locker_sounds import SR, bank, mix, normalize, save


def burst(dur, decay, modes, seed):
    rng = random.Random(seed)
    x = [rng.uniform(-1, 1) * math.exp(-i / (0.006 * SR)) for i in range(int(dur * SR))]
    return [v * math.exp(-i / (decay * SR)) for i, v in enumerate(bank(x, modes))]


def squeak(dur, seed):
    """Dry hinge: high, grainy stick-slip that fades as the door swings."""
    rng = random.Random(seed)
    n = int(dur * SR)
    x, t = [0.0] * n, 0.0
    while t < dur:
        p, i = t / dur, int(t * SR)
        env = min(1, p / 0.08) * (1 - p) ** 1.3
        for k in range(20):
            if i + k < n:
                x[i + k] += env * rng.uniform(0.3, 1) * rng.uniform(-1, 1)
        t += rng.uniform(0.8, 1.2) / (240 - 90 * p)
    return bank(x, [(2350, 14, 0.7), (3050, 22, 1.0), (3550, 20, 0.9), (4900, 12, 0.4)])


def swing(dur, f0, f1):
    """Falling whine just before the door hits the frame."""
    out, phase = [], 0.0
    for i in range(int(dur * SR)):
        p = i / (dur * SR)
        phase += 2 * math.pi * f0 * (f1 / f0) ** p / SR
        out.append((math.sin(phase) + 0.25 * math.sin(2 * phase)) * p ** 1.5 * min(1, (1 - p) / 0.1))
    return out


latch = burst(0.35, 0.09, [(190, 8, 1.6), (260, 10, 1.0), (590, 14, 1.0), (940, 16, 0.7)], 2)
opening = mix((normalize(latch, 0.8), 0.0),
              (normalize(squeak(0.8, 4), 0.34), 0.25))
save("S_Furn_WoodDoorOpen", normalize(opening, 0.85))

slam = burst(0.55, 0.11, [(70, 6, 2.0), (117, 9, 1.6), (445, 12, 1.4), (900, 14, 0.5), (2200, 8, 0.25)], 6)
closing = mix((normalize(swing(0.34, 1900, 650), 0.3), 0.0),
              (normalize(burst(0.08, 0.02, [(3600, 18, 1.0)], 8), 0.2), 0.35),
              (normalize(slam, 0.9), 0.47))
save("S_Furn_WoodDoorClose", normalize(closing, 0.9))
