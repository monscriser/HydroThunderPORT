"""Imports the player's real files with ht-import, read-only, and checks interruptions and damaged files.
Uso: import_real.py <pasta com ht-import e xextool-re> <HYDRA JOGO> <pasta nova> [bibliotecas do programa]"""
import hashlib, os, pathlib, shutil, subprocess, sys, time

tools, source, out = (pathlib.Path(a).absolute() for a in sys.argv[1:4])
out.mkdir()
exe = tools / ("ht-import.exe" if os.name == "nt" else "ht-import")
game, dlc, update = source / "JOGO BASE", source / "DLC", source / "UPDATE" / "default.xexp"
env = dict(os.environ, HT_SETTINGS_ROOT=str(out / "settings"), TEMP=str(out / "tmp"), TMP=str(out / "tmp"), TMPDIR=str(out / "tmp"))
env.pop("HT_BOOT_TEST", None)
if len(sys.argv) > 4:
    env["LD_LIBRARY_PATH"] = sys.argv[4]
(out / "tmp").mkdir()
PACK = "user_data/0000000000000000/5841096A/00000002/Pack01"


def digest(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        while b := f.read(1 << 22):
            h.update(b)
    return h.hexdigest()


def start(library, **files):
    return subprocess.Popen([str(exe), f"--library={library}"] + [f"--{k}={v}" for k, v in files.items()], env=env, cwd=out,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def run(library, **files):
    p = start(library, **files)
    text = p.communicate()[0].decode("utf8", "replace")
    return p.returncode, text


def check(name, ok, detail=""):
    print(("ok   " if ok else "FAIL ") + name, detail if not ok else "", flush=True)
    failed.append(name) if not ok else None


failed = []
origin = [p for p in (game / "default.xex", game / "Base.apf", dlc / "Pack01.apf", update)]
before = {p: (digest(p), p.stat().st_mtime_ns) for p in origin}

lib = out / "lib"
t = time.time()
code, text = run(lib, game=game, update=update, dlc=dlc)
check("importa jogo, update e DLC", code == 0, text[-600:])
print(f"     {time.time() - t:.0f} s")
xex = digest(lib / "game_data/default.xex")
check("Base.apf igual", digest(lib / "game_data/Base.apf") == before[game / "Base.apf"][0])
check("DLC igual", digest(lib / PACK / "Pack01.apf") == before[dlc / "Pack01.apf"][0])
check("sem sobras", not [p for p in lib.rglob("*") if p.name.endswith(".hth-new") or p.name == "dlc_nova"] and not any((out / "tmp").rglob("*.xex")))
check("nada preparado antes foi copiado junto", not (lib / "game_data/game_data").exists() and not (lib / "game_data/imports").exists())

# Stopped in the middle, at several moments; then the same import must finish and give the same files.
for wait in (.15, .4, .8, 1.5, 2.5):
    cut = out / f"cut{wait}"
    p = start(cut, game=game, update=update, dlc=dlc)
    time.sleep(wait)
    p.kill()
    p.communicate()
    sizes = {"game_data/Base.apf": game / "Base.apf", PACK + "/Pack01.apf": dlc / "Pack01.apf"}
    whole = all(not (cut / k).exists() or (cut / k).stat().st_size == v.stat().st_size for k, v in sizes.items())
    state = [k for k in sizes if (cut / k).exists()]
    code, text = run(cut, game=game, update=update, dlc=dlc)
    same = code == 0 and digest(cut / "game_data/default.xex") == xex and digest(cut / PACK / "Pack01.apf") == before[dlc / "Pack01.apf"][0]
    check(f"interrompida em {wait} s ({len(state)} de 2 prontos)", whole and same, text[-400:])
    shutil.rmtree(cut)  # created by this test

bad = out / "bad"
bad.mkdir()
shutil.copy(game / "default.xex", bad)
(bad / "Base.apf").write_bytes(b"x")
data = bytearray((bad / "default.xex").read_bytes())
data[len(data) // 2] ^= 1
(bad / "default.xex").write_bytes(data)
patch = bytearray(update.read_bytes())
patch[len(patch) // 2] ^= 1
(bad / "default.xexp").write_bytes(patch)
empty = out / "vazia"
empty.mkdir()
for name, files, want in (
    ("jogo com um byte trocado", dict(game=bad, update=update), "default.xex is damaged"),
    ("update com um byte trocado", dict(game=game, update=bad / "default.xexp"), "default.xexp is damaged"),
    ("pasta errada", dict(game=empty, update=update), "has no default.xex"),
    ("DLC errada", dict(dlc=empty), "has no Pack01.apf"),
    ("arquivo que nao e pacote", dict(game=update, update=update), "not an Xbox 360 package"),
    ("falta o update", dict(game=game), "wrong-input update"),
):
    target = lib if "dlc" in files else out / "nova"
    code, text = run(target, **files)
    check("recusa: " + name, code != 0 and want in text and not (out / "nova/game_data").exists(), text[-300:])

t = time.time()
code, text = run(out / "nova", game=pathlib.Path(game.anchor), update=update)
check(f"disco inteiro escolhido por engano: responde em {time.time() - t:.1f} s", time.time() - t < 20, text[-200:])
check("arquivos originais iguais", all((digest(p), p.stat().st_mtime_ns) == v for p, v in before.items()))
print("falhas:", failed or "nenhuma")
sys.exit(bool(failed))
