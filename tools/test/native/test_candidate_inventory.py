"""Run in a fresh scratch folder with synthetic bytes only."""
import json
import stat
import sys
from pathlib import Path
from zipfile import ZipFile, ZipInfo
from candidate_inventory import inventory, review

scratch = Path(sys.argv[1])
scratch.mkdir()
folder = scratch / "fixture"
folder.mkdir()
manifest = scratch / "inventory.json"
commit = "a" * 40


def rejects(call, *args):
    try:
        call(*args)
    except (ValueError, FileExistsError):
        return
    raise AssertionError("Unexpected acceptance")


rejects(inventory, folder)
app = folder / "test.AppImage"
app.write_bytes(b"sample")
with ZipFile(folder / "test.zip", "x") as z:
    z.writestr("bin/test.dll", b"abc")
    z.writestr("licenses/test.txt", b"fixture")
review(folder, manifest, commit, True)
review(folder, manifest, commit, False)
entry = json.loads(manifest.read_text(encoding="utf8"))["files"]["test.zip"]["members"]
assert entry["bin/test.dll"]["sha256"] == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
rejects(review, folder, manifest, commit, True)
rejects(review, folder, folder / "inside.json", commit, True)
rejects(review, folder, manifest, "b" * 40, False)
app.write_bytes(b"samplE")
rejects(review, folder, manifest, commit, False)
app.write_bytes(b"sample")
(folder / "unknown.txt").write_bytes(b"extra")
rejects(review, folder, manifest, commit, False)
for i, name in enumerate(("user_data/player.dat", "save_backups/s", "source-123.txt",
                          "Game_Data/a", "other/Base.apf", "default.xex", "a/../bad",
                          "a/b.zip", "/absolute", "name:extra", "a/TEST.dll", "link")):
    case = scratch / str(i)
    case.mkdir()
    with ZipFile(case / "x.zip", "x") as z:
        z.writestr("a/test.dll", b"data")
        if name == "link":
            info = ZipInfo(name)
            info.create_system = 3
            info.external_attr = (stat.S_IFLNK | 0o777) << 16
            z.writestr(info, b"target")
        else:
            z.writestr(name, b"ignored")
    rejects(inventory, case)
print("Inventory comparison, private content, duplicate names and links OK")
