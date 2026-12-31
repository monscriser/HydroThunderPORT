#!/usr/bin/env python3
"""guard.py: says whether a test may be believed. Every run of the bench goes through it; a run it refuses has no numbers.

  stamp <data>                       after a build that worked: what it was built from, and the files it made
  fresh <data>                       before a run: the program is the one of today's sources
  log <log> [cvar=value ...]         after a run: no error, and each option was applied, in that order
  laps <a.csv> <b.csv>               two laps recorded by the analyzer: the boat went along the course, over the same ground
  test                               checks the guard itself with runs that must be refused
"""
import csv, hashlib, json, pathlib, re, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
FILES = ("hydrothunder.exe", "rexgpu-native.dll")


def sources(root=ROOT):
    h = hashlib.sha256()
    for folder in ("app/src", "native/nxr/src", "native/nxr/include"):
        for f in sorted((root / folder).rglob("*")):
            if f.is_file():
                h.update(f.relative_to(root).as_posix().encode() + hashlib.sha256(f.read_bytes()).digest())
    return h.hexdigest()


def made(data):
    return {n: hashlib.sha256((data / n).read_bytes()).hexdigest() for n in FILES}


def stamp(data, root=ROOT):
    (data / "guard.json").write_text(json.dumps({"sources": sources(root), "files": made(data)}))


def fresh(data, root=ROOT):
    mark = data / "guard.json"
    if not mark.exists():
        return ["no build that worked is marked"]
    was, wrong = json.loads(mark.read_text()), []
    if was["sources"] != sources(root):
        wrong.append("the sources changed after the last build that worked: it would measure the old program")
    if was["files"] != made(data):
        wrong.append("the program is not the one that build made")
    return wrong


def log(path, wanted):
    text = pathlib.Path(path).read_text(encoding="utf-8", errors="replace")
    wrong = [f"{len(re.findall(p, text))} x {what}" for p, what in ((r"\[error\]", "error in the log"), (r"VEH tid", "crash in the log")) if re.search(p, text)]
    at = 0
    for w in (one for several in wanted for one in several.split(";") if one):
        found = text.find(f"[ht-test] set {w}", at)
        if found < 0:
            wrong.append(f"{w} was not applied (or not in its turn)")
        else:
            at = found + 1
    return wrong


def cells(path):
    out = {}
    for r in csv.DictReader(open(path, encoding="utf-8", errors="replace")):
        try:
            if float(r["kmh"]) < 0 or r["segment"] == "0":
                continue
            out.setdefault((round(float(r["x"]) / 150), round(float(r["y"]) / 150)), []).append(float(r["kmh"]))
        except (TypeError, ValueError):
            continue  # the last line
    return out


def laps(a, b):
    a, b, wrong = cells(a), cells(b), []
    for name, lap in (("first", a), ("second", b)):
        frames = sum(map(len, lap.values()))
        stuck = max(map(len, lap.values()), default=0) / max(frames, 1)
        if len(lap) < 6:
            wrong.append(f"the {name} lap has only {len(lap)} places of 150 m: the boat did not go along the course")
        elif stuck > 0.45:
            wrong.append(f"the {name} lap was {stuck:.0%} of the time in one place")
    common = len(set(a) & set(b))
    if common < 0.6 * max(len(a), len(b), 1):
        wrong.append(f"only {common} of {max(len(a), len(b))} places are in both laps")
    return wrong


def check_itself():
    with tempfile.TemporaryDirectory() as t:
        t = pathlib.Path(t)
        root, data = t / "r", t / "d"
        for d in ("app/src", "native/nxr/src", "native/nxr/include"):
            (root / d).mkdir(parents=True)
        data.mkdir()
        (root / "app/src/a.h").write_text("1")
        for n in FILES:
            (data / n).write_text("p")
        assert fresh(data, root)
        stamp(data, root)
        assert not fresh(data, root)
        (root / "app/src/a.h").write_text("2")
        assert fresh(data, root)
        (root / "app/src/a.h").write_text("1")
        (data / FILES[0]).write_text("other")
        assert fresh(data, root)
        good = t / "g.log"
        good.write_text("[ht-test] set a=1\n[ht-test] set b=2\n[ht-test] set a=3\n")
        assert not log(good, ["a=1", "b=2", "a=3"]) and not log(good, ["a=1;b=2", "a=3"]) and log(good, ["a=1;c=2"])
        assert log(good, ["b=2", "a=1"]) and log(good, ["c=1"])
        good.write_text("[ht-test] set a=1\n[x] [error] y\n")
        assert log(good, ["a=1"])
        def lap(name, places, each=30):
            (t / name).write_text("t_s,x,y,kmh,segment\n" + "".join(f"0,{x},0,90,1\n" for x in places for _ in range(each)))
            return t / name
        far = range(0, 3000, 150)
        assert not laps(lap("a", far), lap("b", far))
        assert laps(lap("a", far), lap("b", [0])) and laps(lap("a", far), lap("b", range(6000, 9000, 150)))
    return []


if __name__ == "__main__":
    what, rest = sys.argv[1], sys.argv[2:]
    if what == "stamp":
        stamp(pathlib.Path(rest[0]))
        sys.exit(0)
    wrong = {"fresh": lambda: fresh(pathlib.Path(rest[0])), "log": lambda: log(rest[0], rest[1:]), "laps": lambda: laps(*rest), "test": check_itself}[what]()
    for w in wrong:
        print("NOT VALID:", w)
    if not wrong and what != "fresh":
        print("valid:", what)
    sys.exit(3 if wrong else 0)
