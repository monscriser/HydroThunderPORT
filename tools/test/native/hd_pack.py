"""hd_pack.py <hd_pack program> <new folder>: the HD pack's download against a server that misbehaves."""
import hashlib, http.server, os, pathlib, random, re, shutil, subprocess, sys, threading, time, zipfile

program, work = str(pathlib.Path(sys.argv[1]).resolve()), pathlib.Path(sys.argv[2]).resolve()
work.mkdir()
rng = random.Random(4)
release, mode, requests = {}, {"kind": "ok"}, []


class Server(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_): pass

    def do_GET(self):
        name, kind = self.path.strip("/"), mode["kind"]
        asked = self.headers.get("Range")
        requests.append((name, asked))
        data = release.get(name)
        if data is None or kind == "down" and name != "SHA256.txt":
            return self.send_error(404)
        start = int(re.match(r"bytes=(\d+)-", asked)[1]) if asked and kind != "norange" else 0
        if start >= len(data) and start:
            return self.send_error(416)
        self.send_response(206 if start else 200)
        self.send_header("Content-Length", str(len(data) - start))
        if start:
            self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
        self.end_headers()
        body = data[start:]
        if kind in ("cut", "norange") and name.endswith(".zip") and mode.setdefault("cuts", 3) > 0:
            mode["cuts"] -= 1
            body = body[:len(body) // 3]
        try:
            for i in range(0, len(body), 65536):
                self.wfile.write(body[i:i + 65536])
                if kind == "slow": time.sleep(.01)
        except OSError:
            pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
threading.Thread(target=server.serve_forever, daemon=True).start()
env = dict(os.environ, HT_TEST_HD=f"http://127.0.0.1:{server.server_port}/", HT_SETTINGS_ROOT=str(work / "settings"))


def publish(seed, parts=3, files=12, size=400_000):
    r = random.Random(seed)
    release.clear()
    content, lines = {}, ""
    for p in range(1, parts + 1):
        path = work / "p.zip"
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            for i in range(files):
                name = f"{seed:04x}{p:04x}{i:08x}_512x512_bc1.dds"
                data = r.randbytes(r.randrange(size)) + bytes(r.randrange(size)) + r.randbytes(4000) * 20
                z.writestr("hd_textures/" + name, data)
                content[name] = data
        release[f"pack-{p}.zip"] = path.read_bytes()
        lines += f"{hashlib.sha256(release[f'pack-{p}.zip']).hexdigest()}  pack-{p}.zip\n"
    release["SHA256.txt"] = lines.encode()
    return content


def run(place, *words, kill=None):
    process = subprocess.Popen([program, str(place), *map(str, words)], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if kill:
        time.sleep(kill)
        process.kill()
    out, err = process.communicate(timeout=120)
    if kill: return None
    assert process.returncode == 0, (process.returncode, out, err[-3000:])
    found = re.match(r"phase (\d) installed (\d) ours (\d) partial (\d) update (\d) back (\d) error (.*)", out)
    assert found and (found[6] == "0" or mode["kind"] == "norange"), out  # the bar only goes back when the server starts over
    return (*map(int, found.groups()[:5]), found[7])


def have(place):
    return {p.name: p.read_bytes() for p in (place / "hd_textures").iterdir() if p.name != "pack.txt"} if (place / "hd_textures").exists() else {}


def fresh(name, kind="ok"):
    mode.clear(); mode["kind"] = kind; requests.clear()
    place = work / name
    place.mkdir()
    return place


DONE, REMOVED, ERROR = 5, 6, 7
first = publish(1)
ok = (DONE, 1, 1, 0, 0, "")

p = fresh("pasta com ação")
assert run(p, "get") == ok and have(p) == first and [x.name for x in p.iterdir()] == ["hd_textures"]
assert run(p, "check")[4] == 0
print("whole download, nothing left behind")

for kind in ("cut", "norange"):
    p = fresh(kind, kind)
    assert run(p, "get") == ok and have(p) == first
    ranges = [r for n, r in requests if r]
    assert ranges, requests
print("connection lost three times: goes on by itself, also when the server only sends whole files")

p = fresh("stop", "slow")
for stop in (.05, .4, .7, .95):
    got = run(p, "get", stop)
    assert got == (0, 0, 0, 1, 0, "") and have(p) == {}, got
asked = [n for n, r in requests]
assert run(p, "get") == ok and have(p) == first
assert any(r for n, r in requests) and asked.count("pack-1.zip") <= 3, requests
print("cancelled four times: never half a pack in place, goes on from there")

p = fresh("killed", "slow")
for i in range(14):
    run(p, "get", kill=.15 + rng.random() * .5)
    assert have(p) in ({}, first)
mode["kind"] = "ok"
assert run(p, "get") == ok and have(p) == first and [x.name for x in p.iterdir()] == ["hd_textures"]
print("killed 14 times at any point, then finished")

p = fresh("full part")  # killed between the last byte and the check
names = "".join(f"{hashlib.sha256(release[n]).hexdigest()} {n}\n" for n in release if n.endswith(".zip"))
d, sha = p / "hd_textures_download", hashlib.sha256(release["pack-1.zip"]).hexdigest()


def waiting(data, total):
    d.mkdir()
    (d / "state.txt").write_text(f"hydrothunder-hd 1\nlist {hashlib.sha256(names.encode()).hexdigest()}\n", newline="\n")
    (d / "part.txt").write_text(f"{sha} {total}\n", newline="\n"); (d / "part.zip").write_bytes(data)


for total in (len(release["pack-1.zip"]), 0):
    waiting(release["pack-1.zip"], total)
    requests.clear()
    assert run(p, "get") == ok and have(p) == first
    assert ("pack-1.zip" in [n for n, _ in requests]) == (total == 0)
    run(p, "remove")
waiting(b"x" * 1000, 0)
got = run(p, "get")
assert got[0] == ERROR and got[5] == "The download is damaged." and have(p) == {}
assert run(p, "get") == ok and have(p) == first
print("a part already whole, or with a wrong beginning")

p = fresh("damaged")
good = release["pack-2.zip"]
release["pack-2.zip"] = good[:5000] + bytes([good[5000] ^ 1]) + good[5001:]
got = run(p, "get")
assert got[0] == ERROR and got[3] == 1 and got[5] == "The download is damaged." and have(p) == {}
release["pack-2.zip"] = good
requests.clear()
assert run(p, "get") == ok and have(p) == first and "pack-1.zip" not in [n for n, _ in requests]
print("one wrong byte is refused; the good parts are not downloaded again")

p = fresh("down", "down")
got = run(p, "get")
assert got[0] == ERROR and got[5] == "Could not reach the update server."
run(p, "discard")
assert list(p.iterdir()) == []
print("server down; discarding leaves nothing")

p = fresh("evil")
keep = dict(release)
for name in ("hd_textures/../../x.dds", "x.dds", "hd_textures/a/b.dds", "hd_textures/a.exe", "hd_textures/pack.txt", "hd_textures/C:a.dds"):
    with zipfile.ZipFile(work / "p.zip", "w") as z: z.writestr(name, b"bad")
    release.clear(); release["e.zip"] = (work / "p.zip").read_bytes()
    release["SHA256.txt"] = f"{hashlib.sha256(release['e.zip']).hexdigest()}  e.zip\n".encode()
    got = run(p, "get")
    assert got[0] == ERROR and have(p) == {}, (name, got)
release["SHA256.txt"] = b"<html>not a list</html>"
assert run(p, "get")[0] == ERROR
print("paths out of the folder are refused")

# An update keeps the player's files, drops the old pack's, and can be cut anywhere.
release.clear(); release.update(keep)
p = fresh("update")
assert run(p, "get") == ok
(p / "hd_textures" / "mine_64x64_bc1.dds").write_bytes(b"mine")
second = publish(2)
assert run(p, "check")[4] == 1
after = {**second, "mine_64x64_bc1.dds": b"mine"}
shutil.copytree(p, work / "before")
assert run(p, "get") == ok and have(p) == after
shutil.copytree(p, work / "after")
new, old, d = p / "hd_textures", work / "before" / "hd_textures", "hd_textures_download"
for step in range(4):
    q = work / f"step{step}"; (q / d).mkdir(parents=True)
    shutil.copy(new / "pack.txt", q / d / "state.txt")
    text = (q / d / "state.txt").read_text()
    (q / d / "state.txt").write_text(text + "".join(f"part pack-{i}.zip\n" for i in (1, 2, 3)))
    full = {**second}
    if step in (0, 1):
        (q / d / "files").mkdir()
        for n, b in second.items(): (q / d / "files" / n).write_bytes(b)
        shutil.copy(new / "pack.txt", q / d / "files" / "pack.txt")
    if step == 0: shutil.copytree(old, q / "hd_textures")           # before the first rename
    else: shutil.copytree(old, q / d / "old")                        # between, and after, the two
    if step in (2, 3):
        (q / "hd_textures").mkdir()
        for n, b in second.items(): (q / "hd_textures" / n).write_bytes(b)
        shutil.copy(new / "pack.txt", q / "hd_textures" / "pack.txt")
    if step == 3: (q / d / "old" / "mine_64x64_bc1.dds").rename(q / "hd_textures" / "mine_64x64_bc1.dds")
    assert run(q, "get")[0] == DONE and have(q) == after and not (q / d).exists(), step
q = work / "lost"; (q / d).mkdir(parents=True); shutil.copytree(old, q / d / "old"); shutil.copy(old / "pack.txt", q / d / "state.txt")
run(q, "discard")
assert have(q) == {**first, "mine_64x64_bc1.dds": b"mine"}
print("update keeps the player's own files, also cut between its steps")

got = run(p, "remove")
assert got[0] == REMOVED and have(p) == {"mine_64x64_bc1.dds": b"mine"}
p = fresh("by hand"); (p / "hd_textures").mkdir(); (p / "hd_textures" / "a_4x4_bc1.dds").write_bytes(b"a")
assert run(p, "remove")[1:3] == (1, 0) and have(p) == {"a_4x4_bc1.dds": b"a"}
print("removal takes only what was downloaded")
print("ok")
