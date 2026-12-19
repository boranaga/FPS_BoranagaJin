"""Generate original, deterministic UI sounds. Standard library only."""
import math
import struct
import wave
from pathlib import Path

RATE = 48000
OUT = Path(__file__).resolve().parent.parent / "UISound" / "Waves"
SPECS = {
    "Hover": (0.055, 1550, 1050),
    "Click": (0.095, 1150, 720),
    "Open": (0.190, 520, 1080),
    "Close": (0.160, 1080, 440),
    "Confirm": (0.160, 880, 1320),
    "Error": (0.170, 490, 300),
    "DragStart": (0.070, 620, 840),
    "DropSuccess": (0.110, 820, 530),
    "TabChange": (0.075, 940, 1200),
}

def generate():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (duration, start, end) in SPECS.items():
        count = round(duration * RATE)
        phase = 0.0
        data = []
        for i in range(count):
            t = i / RATE
            u = i / (count - 1)
            phase += 2 * math.pi * (start + (end - start) * u) / RATE
            attack = min(1.0, t / 0.003)
            release = (1.0 - u) ** 1.7
            tone = math.sin(phase) + 0.22 * math.sin(2 * phase) + 0.08 * math.sin(3 * phase)
            data.append(round(32767 * 0.50 * attack * release * tone / 1.30))
        path = OUT / f"SW_UI_{name}.wav"
        with wave.open(str(path), "wb") as wav:
            wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            wav.writeframes(struct.pack(f"<{count}h", *data))
        print(f"{path.name}: {count} samples, {duration:.3f}s")

if __name__ == "__main__":
    generate()
