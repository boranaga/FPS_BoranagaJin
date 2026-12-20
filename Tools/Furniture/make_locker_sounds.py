# Synthesizes the locker hinge creaks (no third-party audio). Usage: python make_locker_sounds.py
# Stick-slip model: a jittery pulse train (the hinge catching) rings a few metal resonances.
import math, os, random, struct, wave

SR = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "audio")
os.makedirs(OUT, exist_ok=True)


def resonate(x, freq, q, gain):
    w = 2 * math.pi * freq / SR
    r = math.exp(-w / (2 * q))
    a1, a2 = 2 * r * math.cos(w), -r * r
    y1 = y2 = 0.0
    out = []
    for v in x:
        y = v * (1 - r) + a1 * y1 + a2 * y2
        out.append(y * gain)
        y2, y1 = y1, y
    return out


def bank(x, modes):
    return [sum(s) for s in zip(*(resonate(x, *m) for m in modes))]


def creak(dur, f0, f1, seed):
    rng = random.Random(seed)
    n = int(dur * SR)
    x = [0.0] * n
    t, drift = 0.0, 1.0
    while t < dur:
        p = t / dur
        drift = min(1.25, max(0.8, drift * (1 + rng.uniform(-0.07, 0.07))))
        rate = (f0 + (f1 - f0) * p + 35 * math.sin(math.pi * p * 3)) * drift
        env = math.sin(math.pi * min(1, p * 0.94 + 0.03)) ** 0.6 * (0.65 + 0.35 * math.sin(p * 17 + seed))
        i = int(t * SR)
        amp = env * rng.uniform(0.6, 1.0)
        for k in range(24):  # each slip is a very short noisy click
            if i + k < n:
                x[i + k] += amp * (1 - k / 24) * (1 + rng.uniform(-0.4, 0.4))
        t += (1 + rng.uniform(-0.06, 0.06)) / rate
    return bank(x, [(1450, 40, 0.6), (2350, 70, 1.0), (3600, 80, 0.9), (5200, 70, 0.6), (7100, 50, 0.35)])


def clank(seed):
    rng = random.Random(seed)
    n = int(0.35 * SR)
    x = [rng.uniform(-1, 1) * math.exp(-i / (0.004 * SR)) for i in range(n)]
    y = bank(x, [(180, 12, 2.2), (540, 40, 1.4), (1180, 60, 1.0), (2900, 40, 0.5)])
    return [v * math.exp(-i / (0.09 * SR)) for i, v in enumerate(y)]


def rattle(dur, hits, seed):
    """Wire mesh shaking: uneven taps ringing high, inharmonic wire modes."""
    rng = random.Random(seed)
    n = int(dur * SR)
    x = [0.0] * n
    for at, strength in hits:
        t, amp = at, strength
        while amp > 0.06 * strength and t < dur:  # each jolt bounces a few times
            i = int(t * SR)
            for k in range(60):
                if i + k < n:
                    x[i + k] += amp * rng.uniform(-1, 1) * (1 - k / 60)
            t += rng.uniform(0.012, 0.035)
            amp *= rng.uniform(0.6, 0.85)
    return bank(x, [(1870, 90, 0.6), (2930, 120, 1.0), (4410, 140, 0.9), (6230, 120, 0.7), (8350, 90, 0.4)])


def mix(*tracks):
    out = [0.0] * max(len(t) + int(o * SR) for t, o in tracks)
    for t, o in tracks:
        for i, v in enumerate(t):
            out[int(o * SR) + i] += v
    return out


def normalize(x, peak):
    m = max(abs(v) for v in x)
    return [v / m * peak for v in x]


def save(name, x):
    v = 1  # never overwrite: each run writes the next free _vN
    while os.path.exists(os.path.join(OUT, "%s_v%d.wav" % (name, v))):
        v += 1
    name = "%s_v%d" % (name, v)
    fade = int(0.008 * SR)
    for i in range(fade):
        x[i] *= i / fade
        x[-1 - i] *= i / fade
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(b"".join(struct.pack("<h", int(v * 32767)) for v in x))
    rms = math.sqrt(sum(v * v for v in x) / len(x))
    print(name, "%.2fs rms=%.3f" % (len(x) / SR, rms))


if __name__ == "__main__":
    opening = mix((normalize(creak(0.8, 260, 620, 3), 0.6), 0),
                  (normalize(rattle(0.8, [(0.0, 1.0), (0.21, 0.35), (0.47, 0.5), (0.68, 0.7)], 7), 0.55), 0))
    save("S_Furn_LockerOpen", normalize(opening, 0.85))

    closing = mix((normalize(creak(0.7, 560, 240, 11), 0.5), 0),
                  (normalize(rattle(0.6, [(0.05, 0.4), (0.33, 0.5)], 13), 0.3), 0),
                  (normalize(clank(5), 0.6), 0.66),
                  (normalize(rattle(0.45, [(0.0, 1.0), (0.09, 0.6), (0.17, 0.35)], 21), 0.8), 0.66))
    save("S_Furn_LockerClose", normalize(closing, 0.85))
