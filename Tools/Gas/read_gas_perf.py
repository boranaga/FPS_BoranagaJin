"""Table of a run of FPS.GasPerf.Cases: python read_gas_perf.py <csv> <log> [column ...]. Mean of the frames of every case, in ms.
Add max: before a column for its longest frame, such as max:GameThreadTime."""
import csv
import re
import sys

COLUMNS = ["FrameTime", "GPUTime", "GPU/Translucency", "GameThreadTime", "RenderThreadTime", "Exclusive/GameThread/Effects", "Exclusive/AllWorkers/Effects"]
path, log, wanted = sys.argv[1], sys.argv[2], sys.argv[3:] or COLUMNS
rows = list(csv.reader(open(path, encoding="utf-8", errors="ignore")))
# The header is complete only at the end of the file: columns can appear while the capture runs.
header = max((row for row in rows if "EVENTS" in row), key=len)
if wanted == ["list"]:
    print("\n".join(sorted(header)))
    sys.exit()
case = header.index("GasPerf/Case")
names = dict(re.findall(r"GasPerf case (\d+)\|([^|]+)\|", open(log, encoding="utf-8", errors="ignore").read()))
frames = {}
for row in rows:
    if len(row) > case and re.fullmatch(r"[\d.]+", row[case]) and float(row[case]) > 0:
        frames.setdefault(int(float(row[case])), []).append(row)
print("| case | frames | " + " | ".join(wanted) + " |")
for number in sorted(frames):
    cells = []
    for name in wanted:
        longest, name = name.startswith("max:"), name.removeprefix("max:")
        index = header.index(name) if name in header else -1
        values = [float(row[index] or 0) for row in frames[number] if 0 <= index < len(row)]
        cells.append("%.3f" % (max(values) if longest else sum(values) / len(values)) if values else "-")
    print("| %d %s | %d | " % (number, names.get(str(number), ""), len(frames[number])) + " | ".join(cells) + " |")
