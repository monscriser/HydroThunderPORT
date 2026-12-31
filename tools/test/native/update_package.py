"""update_package.py <update_package program> <new folder>: ZIP reading, package checks and the swap cut at every step."""
import hashlib, pathlib, random, shutil, subprocess, sys, zipfile

program, work = str(pathlib.Path(sys.argv[1]).resolve()), pathlib.Path(sys.argv[2]).resolve()
work.mkdir()
rng = random.Random(8)


def run(*words):
    done = subprocess.run([program, *map(str, words)], capture_output=True, text=True, timeout=60)
    assert done.returncode in (0, 1), (words, done.returncode, done.stdout[-300:], done.stderr[-2000:])
    return done.returncode, done.stdout


def tree(folder, skip="data/update"):
    return {p.relative_to(folder).as_posix(): p.read_bytes() for p in sorted(folder.rglob("*"))
            if p.is_file() and not p.relative_to(folder).as_posix().startswith(skip)}


def write(folder, files):
    for name, data in files.items():
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_bytes(data)


def listing(version, files):
    return ("hydrothunder-package 1\nversion " + version + "\n" + "".join(
        f"{hashlib.sha256(d).hexdigest()} {len(d)} {n}\n" for n, d in files.items())).encode()


def package(path, version, files, text=None, extra=(), method=zipfile.ZIP_DEFLATED):
    with zipfile.ZipFile(path, "w", method) as z:
        z.writestr("data/package.txt", text or listing(version, files))
        for name, data in [*files.items(), *extra]:
            z.writestr(name, data)
    return path


# 1. ZIP and DEFLATE against Python's, then damaged copies: refused or identical, never a crash.
contents = {f"f{i}": data for i, data in enumerate(
    [b"", b"a", b"a" * 100000, rng.randbytes(70000), bytes(rng.choice(b"abcde \n") for _ in range(200000)),
     pathlib.Path(program).read_bytes()[:3000000]])}
for level in (0, 1, 6, 9):
    file, out = work / f"z{level}.zip", work / f"z{level}"
    out.mkdir()
    with zipfile.ZipFile(file, "w", zipfile.ZIP_DEFLATED if level else zipfile.ZIP_STORED, compresslevel=level or None) as z:
        for name, data in contents.items():
            z.writestr(name, data)
    assert run("extract", file, out)[0] == 0
    for name, data in contents.items():
        assert (out / hashlib.sha256(name.encode()).hexdigest()).read_bytes() == data, (level, name)
small = work / "small.zip"
with zipfile.ZipFile(small, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("t", contents["f4"][:4000])
good = small.read_bytes()
refused = 0
for i in range(400):
    data = bytearray(good)
    if i % 4 == 0:
        data = data[:rng.randrange(len(data))]
    else:
        for _ in range(rng.randrange(1, 4)):
            data[rng.randrange(len(data))] ^= 1 << rng.randrange(8)
    (work / "bad.zip").write_bytes(data)
    shutil.rmtree(work / "bad", ignore_errors=True)
    (work / "bad").mkdir()
    refused += run("extract", work / "bad.zip", work / "bad")[0]
print("damaged zips refused:", refused, "of 400, no crash")
assert refused > 100

# 2. Paths.
fine = ["HydroThunder.exe", "data/hydrothunder.exe", "data/ui/Barlow-Bold.ttf", "data/a b (1).txt"]
wrong = ["hydrothunder.exe", "data", "data/", "data/../x", "data/..", "/data/x", "C:/x", "data/a:b", "data/con", "data/NUL.txt",
         "data/com1.dll", "data/x.", "data/x ", "data/.hidden", "data//x", "data\\x", "data/user_data/s", "data/USER_DATA/s",
         "data/game_data/default.xex", "data/hd_textures/a", "data/save_backups/a", "data/update/state.txt", "data/caf\u00e9", "x/y"]
assert run("managed", *fine)[1] == "1" * len(fine)
wrong = [w for w in wrong if w != "data\\x" or sys.platform != "win32"]
assert run("managed", *wrong)[1] == "0" * len(wrong)

# 3. An update, with the player's files around it.
old = {"HydroThunder.exe": b"stub1", "Launcher-Config.exe": b"conf1", "data/hydrothunder.exe": b"game1" * 999,
       "data/lib.dll": b"same", "data/gone.dll": b"gone", "data/ui/a.png": b"art1", "data/hydrothunder.toml": b"defaults1"}
new = {"HydroThunder.exe": b"stub2", "Launcher-Config.exe": b"conf2", "data/hydrothunder.exe": b"game2" * 1999,
       "data/lib.dll": b"same", "data/ui/a.png": b"art2", "data/ui/sub/b.png": b"added", "data/hydrothunder.toml": b"defaults2"}
player = {"data/game_data/default.xex": b"xex", "data/user_data/save": b"save", "data/hd_textures/t": b"hd", "data/mine.txt": b"mine",
          "extra.txt": b"x"}


def installation(name, changed={}):
    root = work / name
    write(root, {**old, "data/package.txt": listing("2.0.0", old), **player, **changed})
    (root / "data/update").mkdir()
    return root, root / "data/update"


zipped = package(work / "new.zip", "2.0.1", new)
after = {**new, "data/package.txt": listing("2.0.1", new), **player}
root, update = installation("normal")
before = tree(root)
code, changes = run("prepare", zipped, "2.0.1", "2.0.0", root, update)
assert code == 0 and tree(root) == before, changes
changes = changes.splitlines()
assert "x data/gone.dll" in changes and "a data/ui/sub/b.png" in changes and not any("lib.dll" in c for c in changes)
assert {c[2:] for c in changes[-2:]} == {"HydroThunder.exe", "Launcher-Config.exe"}
assert run("swap", update, root)[0] == 0 and tree(root) == after
assert run("recover", update, root)[1] == "confirmed" and tree(root) == after
assert run("back", update, root)[0] == 0 and tree(root) == before
assert run("back", update, root)[0] == 0 and tree(root) == before
print("update and return: every byte as expected,", len(changes), "changes")

# 4. Cut at every change: the old version comes back whole, also when the recovery itself is run twice.
for i, change in enumerate(changes):
    kind, name = change.split(" ", 1)
    if kind == "x":
        continue
    root, update = installation(f"cut{i}")
    run("prepare", zipped, "2.0.1", "2.0.0", root, update)
    (update / "new" / name).unlink()
    code, text = run("swap", update, root)
    assert code == 1, change
    assert run("recover", update, root)[1] == "failed", change
    assert tree(root) == before, change
    run("recover", update, root)
    assert tree(root) == before, change
print("cut at each change: the old version came back")

# 5. What the player changed.
root, update = installation("changed", {"data/hydrothunder.toml": b"my options", "data/ui/a.png": b"my art"})
before_changed = tree(root)
assert run("prepare", zipped, "2.0.1", "2.0.0", root, update)[0] == 0
assert (update / "changed-2.0.0/data/ui/a.png").read_bytes() == b"my art"
run("swap", update, root)
assert tree(root) == {**after, "data/hydrothunder.toml": b"my options"}
run("back", update, root)
assert tree(root) == before_changed

# 6. Packages to refuse, with nothing changed.
sneaky = listing("2.0.1", new).replace(b"data/ui/a.png", b"data/../a.png")
cases = {
    "other version": package(work / "c1.zip", "2.0.2", new),
    "file not listed": package(work / "c2.zip", "2.0.1", new, extra=[("data/evil.dll", b"x")]),
    "listed file missing": package(work / "c3.zip", "2.0.1", {k: v for k, v in new.items() if k != "data/lib.dll"}, listing("2.0.1", new)),
    "wrong content": package(work / "c4.zip", "2.0.1", {**new, "data/lib.dll": b"SAME"}, listing("2.0.1", new)),
    "path outside": package(work / "c5.zip", "2.0.1", {("data/../a.png" if k == "data/ui/a.png" else k): v for k, v in new.items()}, sneaky),
    "player's folder": package(work / "c6.zip", "2.0.1", {**new, "data/user_data/save": b"bad"}),
    "no program": package(work / "c7.zip", "2.0.1", {k: v for k, v in new.items() if k != "data/hydrothunder.exe"}),
    "same name twice": package(work / "c8.zip", "2.0.1", {**new, "data/LIB.dll": b"same"}),
    "no list": small,
}
for i, (why, file) in enumerate(cases.items()):
    root, update = installation(f"refuse{i}")
    code, text = run("prepare", file, "2.0.1", "2.0.0", root, update)
    assert code == 1 and tree(root) == before and not (update / "state.txt").exists(), (why, text)
print("refused:", ", ".join(cases))
print("ALL OK")
