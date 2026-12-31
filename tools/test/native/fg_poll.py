"""Measure virtual command write to P1 poll-log time, not display latency."""
import re
import argparse
from datetime import datetime
from pathlib import Path
from statistics import median

POLL = re.compile(r"^\[([\d :.-]+)\].*\[ht-boot-test\] Player 1 polled buttons=0 RT=(140|141) at ", re.M)


def analyze(run, expected):
    logs = list((run / "logs").glob("*.log"))
    if len(logs) != 1:
        raise ValueError("Expected one game log")
    log = logs[0].read_text(errors="replace")
    enabled = "frame generation: AMD FSR 3.1" in log
    disabled = "frame generation: off," in log
    if enabled == disabled or enabled != expected:
        raise ValueError(f"Unexpected frame generation mode in {run}")
    hits = POLL.findall(log)
    if [value for _, value in hits] != ["140"] + ["141", "140"] * 10:
        raise ValueError("Expected ten distinct steering markers and releases")
    if "[error]" in log or "[critical]" in log:
        raise ValueError("Check game errors before using this run")
    values = []
    for i, (stamp, _) in enumerate(hits[1::2]):
        sample = run / f"T{i}"
        first, *frames = (sample / "times.csv").read_text().splitlines()
        start, written = first.split(",")
        bounds = [int(n) for row in frames for n in row.split(",")]
        if (len(frames) < 5 or len(bounds) != len(frames) * 2 or bounds != sorted(bounds)
                or not bounds[0] < int(start) < bounds[-1]):
            raise ValueError(f"Invalid capture timing in {sample}")
        elapsed = (datetime.fromisoformat(stamp) - datetime.fromisoformat(written[:26])).total_seconds() * 1000
        # Log timestamps truncate fractions of milliseconds.
        if not -1 < elapsed < 350:
            raise ValueError(f"Clock or pairing mismatch in {sample}: {elapsed}")
        values.append(round(elapsed, 2))
    return values


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("off", type=Path)
    parser.add_argument("on", type=Path)
    args = parser.parse_args()
    for name, mode in ((args.off, False), (args.on, True)):
        times = analyze(name, mode)
        print(name, "write to poll log (ms)", times)
        print("median", round(median(times), 2), "range", min(times), max(times))
