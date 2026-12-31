"""Report virtual Start to pause-menu capture bounds from the off-screen E06 probe."""
import sys
from pathlib import Path
from statistics import median

import numpy as np
from PIL import Image


def measure(trial):
    lines = (trial / "times.csv").read_text().splitlines()
    times = np.array([list(map(int, row.split(","))) for row in lines[1:]]) - int(lines[0])
    if len(times) < 5 or times[0, 1] >= 0 or np.any(np.diff(times.flatten()) < 0):
        raise ValueError(f"Invalid capture timing in {trial}")
    # The blue option bars sit at the right of the Portuguese pause menu.
    counts = []
    for i in range(len(times)):
        with Image.open(trial / f"{i}.png") as image:
            if image.size != (160, 90): raise ValueError(image.size)
            red, green, blue = np.asarray(image.convert("RGB"), dtype=int)[30:54, 96:130].T
            counts.append(int(((blue > 95) & (blue > red + 65) & (green > red + 35)).sum()))
    hits = np.array(counts) >= 100
    if not hits.any() or hits[times[:, 0] < 0].any() or not (times[:, 0] < 0).any():
        raise ValueError((trial, counts))
    first = hits.argmax()
    if not hits[first:].all() or len(times) - first < 3:
        raise ValueError((trial, counts))
    return max(0, times[first - 1, 0]), times[first, 1], max(counts[:first]), min(counts[first:])


for folder in sys.argv[1:]:
    logs = list((Path(folder) / "logs").glob("*.log"))
    if len(logs) != 1 or logs[0].read_text(errors="replace").count("Player 1 polled buttons=16 RT=255 ") != 6:
        raise ValueError("Expected six Start presses with throttle in one race log")
    rows = [measure(Path(folder) / f"T{i}") for i in range(6)]
    print(folder, "ms (previous capture start to first positive capture end), blue counts before/after")
    for row in rows:
        print(*row)
    print("median lower/upper", *(median(row[i] for row in rows) for i in range(2)))
