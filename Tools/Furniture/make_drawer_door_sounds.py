# Synthesizes a steel drawer and a steel door opening. Writes new _vN files only.
import random
from make_locker_sounds import SR, bank, clank, creak, mix, normalize, save


def noise(dur, seed):
    rng = random.Random(seed)
    return [rng.uniform(-1, 1) for _ in range(int(dur * SR))]


def slide(dur, seed):
    """Drawer on its runners: rumbling friction with little bumps, speeding up then slowing."""
    rng = random.Random(seed)
    body = bank(noise(dur, seed), [(190, 3, 2.0), (720, 4, 1.0), (2600, 3, 0.45)])
    n, bump, out = len(body), 1.0, []
    for i, v in enumerate(body):
        if i % 900 == 0:
            bump = rng.uniform(0.55, 1.25)
        p = i / n
        out.append(v * bump * min(1, p / 0.12) * min(1, (1 - p) / 0.2) * (0.6 + 0.4 * (1 - abs(2 * p - 1))))
    return out


def click(seed, freqs):
    x = [v * (1 - i / 200) if i < 200 else 0.0 for i, v in enumerate(noise(0.12, seed))]
    return bank(x, [(f, 25, 1.0) for f in freqs])


drawer = mix((normalize(click(1, (1600, 3100)), 0.45), 0.0),       # catch releases
             (normalize(slide(0.55, 2), 0.6), 0.05),                # runners
             (normalize(clank(8), 0.7), 0.58))                      # hits the stop
save("S_Furn_DrawerOpen", normalize(drawer, 0.85))

door = mix((normalize(click(3, (900, 2100, 4200)), 0.8), 0.0),     # latch
           (normalize(click(4, (500, 1500)), 0.5), 0.09),           # handle springs back
           (normalize(creak(0.65, 110, 240, 9), 0.45), 0.16),       # hinge
           (normalize(clank(6), 0.25), 0.78))                       # door wobbles to rest
save("S_Furn_DoorOpen", normalize(door, 0.85))
