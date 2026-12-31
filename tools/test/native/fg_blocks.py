"""Summarize contiguous whole race blocks from one Native AA + FG log."""
import argparse
import re
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("log", type=Path)
parser.add_argument("first", type=int, help="end frame of first complete in-race block")
parser.add_argument("last", type=int, help="end frame of last complete in-race block")
args = parser.parse_args()
if not 0 < args.first <= args.last or args.first % 600 or args.last % 600:
    parser.error("Expected positive block boundaries at multiples of 600")
patterns = {
    "fg": r"frame generation \(D123\): (\d+) frames generated, (\d+) game frames without one; the game's frames ([\d.]+) ms",
    "aa": r"FSR 3.1 Native AA applied (\d+) times in (\d+) frames",
    "gpu": r"device memory (\d+) MB used",
    "draw": r"\d+ draw calls, (\d+) drawn, \d+ without targets, (\d+) failed",
}
blocks = {frame: {} for frame in range(args.first, args.last + 1, 600)}
errors = 0
for line in args.log.read_text(errors="replace").splitlines():
    errors += int("[error]" in line or "[critical]" in line)
    match = re.search(r"renderer: frame (\d+): (.*)", line)
    if not match or int(match[1]) not in blocks:
        continue
    row = blocks[int(match[1])]
    for key, pattern in patterns.items():
        result = re.match(pattern, match[2])
        if result:
            if key in row:
                raise ValueError(f"Repeated block {match[1]} {key}")
            row[key] = result.groups()

total = aa = failed = 0
times, memory = [], []
for frame, row in blocks.items():
    if row.keys() != patterns.keys():
        raise ValueError(f"Missing measurements at {frame}: {patterns.keys() - row.keys()}")
    gen, skipped, ms = row["fg"]
    applied, count = map(int, row["aa"])
    drawn, bad = map(int, row["draw"])
    if int(gen) + int(skipped) != 600 or count != 600 or drawn == 0 or applied > count:
        raise ValueError(f"Incomplete block {frame}")
    total += int(gen)
    aa += applied
    failed += bad
    times.append(float(ms))
    memory.append(int(row["gpu"][0]))
    if int(skipped) or bad or applied < count:
        print(frame, row)
print(f"game={600*len(blocks)} generated={total} AA={aa} failed_draws={failed} log_errors={errors}")
print(f"mean block ms={min(times)}..{max(times)} renderer MB={min(memory)}..{max(memory)}")
