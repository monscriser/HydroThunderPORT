"""Offline fixture for native_report.py. Pass a new scratch folder."""
import json
import sys
import zipfile
from pathlib import Path
from native_report import report, samples

root = Path(sys.argv[1])
root.mkdir()
prefix = " [private-user] [native_x_renderer] renderer: frame "
start = "[2026-01-01 23:59:50.000]" + prefix + "600: frames presented 1220, completed 1219;"
end = "[2026-01-02 00:00:10.000]" + prefix + "1200: "
present = end + "frames presented 1820, completed 1819;"
zero = end + "frame generation (D123): 0 frames generated, 600 game frames without one;"
assert samples([start, present])[0]["generated"] is None
assert samples([start, zero.replace("600 game", "30 game"), present])[0]["generated"] is None
for sequence in ([start], [start, start], [present, start],
                 [start, present.replace("1820", "1")],
                 [start, present.replace("1200:", "1800:")]):
    try:
        samples(sequence)
        raise AssertionError("Invalid session accepted")
    except ValueError:
        pass
source = root / "private-user.log"
source.write_text("\n".join([start, "private-user/save.dat", zero, present]), encoding="utf8")
out = root / "local.zip"
rows = report(source, out)
assert rows[0]["generated"] == 0 and rows[0]["seconds"] == 20
assert rows[0]["presented"] == 600 and rows[0]["cpu_ms"] is None
with zipfile.ZipFile(out) as z:
    assert sorted(z.namelist()) == ["blocos.csv", "blocos.json", "relatorio.html"]
    assert json.loads(z.read("blocos.json")) == rows
    for name in z.namelist():
        assert b"private-user" not in z.read(name)
try:
    report(source, out)
    raise AssertionError("Existing report overwritten")
except FileExistsError:
    pass
print("Privacy, midnight, missing data, discontinuities and output collision OK")
