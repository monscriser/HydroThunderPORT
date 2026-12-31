"""Verify all active Hydro viewports and whole generated images in a complete race block."""
import argparse
import re
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("case", type=Path, help="fsr_native folder with data/logs and out/generated")
p.add_argument("players", type=int, choices=(2, 3, 4))
p.add_argument("--frame", type=int, default=3000)
p.add_argument("--generated", action="store_true")
args = p.parse_args()
slots = set(range(4, 6) if args.players == 2 else range(args.players))
seen = set()
total = 0
complete = 0
fallback = None
for path in (args.case / "data/logs").glob("*.log"):
    for line in path.read_text(errors="replace").splitlines():
        if "[error]" in line or "[critical]" in line:
            raise ValueError(line)
        if f"renderer: frame {args.frame}: " not in line:
            continue
        match = re.search(r"split Native AA slot (\d+) applied (\d+) votes (\d+) motion (\d+) in (\d+)", line)
        if match:
            slot, applied, votes, motion, count = map(int, match.groups())
            if applied == votes == motion == 0:
                continue
            if slot in seen or slot not in slots or applied != 600 or count != 600 or votes != 600 or not motion:
                raise ValueError(line)
            seen.add(slot)
            total += applied
        match = re.search(r"complete split frames generated (\d+)", line)
        if match:
            complete += int(match[1])
        match = re.search(r"split-screen antialiasing .* applied (\d+) times", line)
        if match:
            fallback = int(match[1])
if slots != seen or fallback != 0 or complete != (600 if args.generated else 0):
    raise ValueError((seen, slots, fallback, complete))
print(f"{args.players} players, {total} FSR applications, {complete} complete generated frames")
