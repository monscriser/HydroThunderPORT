"""Exercise the C++ predicate in the experimental patch, without a display."""
from pathlib import Path
import subprocess
import sys

patch = Path(__file__).resolve().parents[2] / "wsl/native/experiments/fg-refresh-guard.diff"
added = "\n".join(line[1:] for line in patch.read_text().splitlines() if line.startswith("+"))
start = added.index("const auto compatible")
predicate = added[start:added.index("};", start) + 2]
source = """
#include <cstdint>
#include <cstdio>
int main() {
""" + predicate + """
  struct Case { long fps; uint32_t hz; bool expected; };
  for (auto c : {CASES}) {
    if (compatible(c.fps, c.hz) != c.expected) {
      std::printf("Failed: %ld fps, %u Hz\\n", c.fps, c.hz);
      return 1;
    }
  }
}
"""
cases = [(30, hz, True) for hz in (59, 60, 119, 120, 180, 240)]
cases += [(30, hz, False) for hz in (0, 1, 50, 58, 61, 75, 90, 118, 144, 165)]
cases += [(60, hz, hz in (119, 120, 239, 240)) for hz in (60, 75, 119, 120, 144, 180, 239, 240)]
cases += [(0, 120, False), (-1, 60, False), (241, 482, False)]
rows = ", ".join("Case{%d,%d,%d}" % case for case in cases)
binary = Path(sys.argv[1]).resolve()
if binary.exists():
    raise FileExistsError(binary)
subprocess.run(["c++", "-std=c++17", "-include", "initializer_list", "-x", "c++", "-", "-o", binary],
               input=source.replace("CASES", rows), text=True, check=True)
subprocess.run([binary], check=True)
print(f"{len(cases)} cases passed")
