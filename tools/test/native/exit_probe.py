"""Check the E09 isolated virtual-event probe log and the process exit code."""
import argparse
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("log", type=Path)
p.add_argument("exit_code", type=int)
p.add_argument("--visible", action="store_true", help="auto hide disabled")
args = p.parse_args()
log = args.log.read_text(errors="replace")
if args.exit_code or any(s in log for s in ("[error]", "[critical]", "ACCESS_VIOLATION", "[exit-check] fallback")):
    raise SystemExit("Unexpected shutdown or fallback")
auto = "false" if args.visible else "true"
off = f"panel=false auto={auto}"
on = "panel=true auto=false"
expected = []
for key, alt, repeat, before, after in (
    (112, False, False, off, on), (116, False, False, on, off),
    (115, False, False, off, off), (115, False, False, off, off),
    (115, True, True, off, off), (115, True, False, off, None),
):
    expected.append(f"key={key} alt={str(alt).lower()} repeat={str(repeat).lower()} {before}")
    if after:
        expected.append("returned handled=true " + after)
events = [line.split("[exit-check] ", 1)[1] for line in log.splitlines() if "[exit-check] " in line]
if events != expected:
    raise SystemExit("Unexpected menu, key or cursor state")
tail = log.rsplit("[exit-check] ", 1)[-1]
closing = "[ht-exit] Window closing, shutting down..."
closed = "[ht-exit] Title terminated, closing host"
if not 0 <= tail.find(closing) < tail.find(closed):
    raise SystemExit("Did not finish title shutdown after Alt+F4")
print("F1, F5, F4, held Alt+F4, Alt+F4, cursor policy and exit OK")
