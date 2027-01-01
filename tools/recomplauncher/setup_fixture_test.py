#!/usr/bin/env python3
"""Headless test of the setup tool (ht-import) with SYNTHETIC fixtures.

Nothing here is real game content: the "game" is a folder with a fake default.xex and a
fake Base.apf. So the flow can be proven up to the point where the real xextool needs a
real executable; a full success needs the player's own files and is NOT tested here.

Safety:
  * runs ht-import.exe (a console program, no window) copied into a private work folder;
  * RECOMPLAUNCHER_DATA, TMP and TEMP point inside that folder, so %APPDATA% and the
    system temp are never used;
  * only the work folder created by this script is removed at the end.

usage: python setup_fixture_test.py --tool-dir <folder with ht-import[.exe], xextool-re and DLLs> [--work-dir DIR] [--keep]
"""
import argparse
import hashlib
import http.server
import threading
import zipfile
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

WIN = os.name == "nt"
TOOL = "ht-import.exe" if WIN else "ht-import"
COPY = (["ht-import.exe", "xextool-re.exe", "libc++.dll", "libunwind.dll", "librexruntime.dll"] if WIN
        else ["ht-import", "xextool-re"])
# spaces and Latin accents (representable in the Windows ANSI code page of a pt-BR PC)
FUNNY = "Pasta de Jogo ção ñ"
CJK = "日本語"  # outside that code page: ht-import reads argv as ANSI on Windows
results = []


def record(name, ok, detail, limit=False):
    """limit=True: documents a known limitation of the current app; ok means 'behaved as documented'."""
    results.append((name, ok, detail))
    tag = ("LIMIT " if ok else "FAIL ") if limit else ("PASS " if ok else "FAIL ")
    print(tag + name + " :: " + detail)


class Env:
    def __init__(self, work, tool_dir):
        self.work = Path(work)
        self.bin = self.work / "bin"
        self.bin.mkdir(parents=True)
        for name in COPY:
            src = Path(tool_dir) / name
            if src.is_file():
                shutil.copy2(src, self.bin / name)
        self.settings = self.work / "settings"
        self.tmp = self.work / "tmp"
        self.settings.mkdir()
        self.tmp.mkdir()
        self.env = dict(os.environ, RECOMPLAUNCHER_DATA=str(self.settings), TMP=str(self.tmp), TEMP=str(self.tmp),
                        TMPDIR=str(self.tmp), HOME=str(self.work), XDG_DATA_HOME=str(self.work / "xdg"),
                        APPDATA=str(self.work / "appdata"))
        self.env.pop("HT_BOOT_TEST", None)

    def run(self, *args, env=None):
        flags = subprocess.CREATE_NO_WINDOW if WIN else 0
        use = dict(self.env)
        for key, value in (env or {}).items():
            if value is None:
                use.pop(key, None)
            else:
                use[key] = str(value)
        p = subprocess.run([str(self.bin / TOOL), *map(str, args)], env=use, capture_output=True, timeout=120,
                           creationflags=flags)
        return p.returncode, (p.stdout + p.stderr).decode("utf-8", "replace").strip()


def make_game(folder, xex=True, apf=True):
    folder.mkdir(parents=True, exist_ok=True)
    if xex:
        (folder / "default.xex").write_bytes(b"NOT-A-REAL-XEX" + bytes(64))
    if apf:
        (folder / "Base.apf").write_bytes(b"FAKE-APF" + bytes(64))
    return folder


def fake_ready_xex(path):
    """XEX2 header with the entry point this build expects (0x823EF338): lets ReadyForLaunch pass, nothing more."""
    be = lambda v: v.to_bytes(4, "big")
    path.write_bytes(b"XEX2" + bytes(16) + be(1) + be(0x00010100) + be(0x823EF338) + bytes(64))


class HdServer:
    """A made-up release of the HD pack: two small parts and their SHA256.txt."""

    def __init__(self, work):
        self.broken, self.parts, self.files, self.release = False, 0, {}, {}
        lines = ""
        for p in (1, 2):
            path = work / f"hd{p}.zip"
            with zipfile.ZipFile(path, "w") as z:
                for i in range(4):
                    name, data = f"{p:08x}{i:08x}_64x64_bc1.dds", os.urandom(50000)
                    self.files[name] = data
                    z.writestr("hd_textures/" + name, data)
            self.release[f"pack-{p}.zip"] = path.read_bytes()
            lines += f"{hashlib.sha256(path.read_bytes()).hexdigest()}  pack-{p}.zip\n"
        self.release["SHA256.txt"] = lines.encode()

    def __enter__(self):
        outer = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *_): pass

            def do_GET(self):
                name = self.path.strip("/")
                outer.parts += name.endswith(".zip")
                data = outer.release.get(name)
                if data is None or outer.broken and name.endswith(".zip"):
                    return self.send_error(404)
                self.send_response(200)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.url = f"http://127.0.0.1:{self.server.server_port}/"
        return self

    def __exit__(self, *_): self.server.shutdown()

    def same(self, folder):
        return all((folder / n).is_file() and (folder / n).read_bytes() == d for n, d in self.files.items())


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    ap = argparse.ArgumentParser()
    ap.add_argument("--tool-dir", required=True)
    ap.add_argument("--work-dir", default=None, help="parent for the private work folder (default: system temp)")
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    if not (Path(a.tool_dir) / TOOL).is_file():
        print(f"{TOOL} not found in {a.tool_dir}", file=sys.stderr)
        return 2
    work = Path(tempfile.mkdtemp(prefix="ht-e11-fixture-", dir=a.work_dir))
    try:
        e = Env(work / FUNNY, a.tool_dir)
        root = e.work / "Biblioteca ç com espaço"
        src = e.work / "Origem é"

        code, out = e.run()
        record("no arguments", code == 2 and "Usage" in out, f"exit={code} {out!r}")
        code, out = e.run(e.work / "nao-existe.pkg", e.work / "saida")
        record("two arguments = package extract mode", code in (0, 1), f"exit={code} (not the 4-argument setup) {out!r}")

        code, out = e.run(root, src / "nao-existe", "", "")
        record("game path missing", code == 1 and "Selecione" in out, f"exit={code} {out!r}")

        wrong = src / "arquivo errado.txt"
        wrong.parent.mkdir(parents=True, exist_ok=True)
        wrong.write_text("isto nao e um jogo")
        code, out = e.run(root, wrong, "", "")
        record("wrong file as game", code == 1 and "Selecione" in out, f"exit={code} {out!r}")

        code, out = e.run(root, make_game(src / "sem xex", xex=False), "", "")
        record("folder without default.xex", code == 1 and "default.xex" in out, f"exit={code} {out!r}")

        code, out = e.run(root, make_game(src / "sem apf", apf=False), "", "")
        record("folder without Base.apf", code == 1 and "Base.apf" in out, f"exit={code} {out!r}")
        record("failed import left no game_data", not (root / "game_data").exists(), str((root / "game_data").exists()))

        good = make_game(src / "jogo ção com espaços")
        code, out = e.run(root, good, "", "")
        record("fake game folder, no update (stops asking for the update)",
               code == 1 and "Selecione o update" in out, f"exit={code} {out!r}")
        record("game copied to path with spaces/Unicode",
               (root / "game_data/default.xex").is_file() and (root / "game_data/Base.apf").is_file()
               and (root / "imports/jogo/default-original.xex").is_file(), "game_data + default-original.xex present")
        record("original source untouched",
               (good / "default.xex").read_bytes().startswith(b"NOT-A-REAL-XEX"), "source default.xex unchanged")
        record("private staging removed",
               not any((e.tmp / "HydroThunderRecompiled-import").iterdir()) if (e.tmp / "HydroThunderRecompiled-import").exists() else True,
               "no leftover stage folders")

        upd = src / "update ç" / "default.xexp"
        upd.parent.mkdir(parents=True, exist_ok=True)
        upd.write_bytes(b"FAKE-XEXP" + bytes(32))
        code, out = e.run(root, "", "", upd)
        has_tool = (e.bin / ("xextool-re.exe" if WIN else "xextool-re")).is_file()
        want = "nao corresponde" if has_tool else "ferramenta de importacao"
        record("fake update is refused by the patch tool", code == 1 and want in out, f"exit={code} {out!r}")

        dlc_bad = src / "dlc sem pack"
        dlc_bad.mkdir(parents=True, exist_ok=True)
        (dlc_bad / "outro.bin").write_bytes(b"x")
        code, out = e.run(root, "", dlc_bad, "")
        record("DLC folder without Pack01.apf", code == 1 and "Pack01.apf" in out, f"exit={code} {out!r}")

        dlc = src / "dlc ç ok"
        (dlc / "Pack01.apf").parent.mkdir(parents=True, exist_ok=True)
        (dlc / "Pack01.apf").write_bytes(b"FAKE-DLC")
        code, out = e.run(root, "", dlc, "")
        landed = root / "user_data/0000000000000000/5841096A/00000002/Pack01/Pack01.apf"
        record("fake DLC folder lands in the DLC location", landed.is_file(), f"{landed.relative_to(root)} exists={landed.is_file()} exit={code}")

        code, out = e.run(root, root / "game_data", "", "")
        record("source inside the destination library is refused or handled",
               code in (0, 1), f"exit={code} {out!r}")

        try:
            link = src / "com link"
            make_game(link)
            os.symlink(str(good), str(link / "atalho"), target_is_directory=True)
            code, out = e.run(e.work / "Biblioteca link", link, "", "")
            record("symlink inside the source is refused", code == 1 and "simbolicos" in out, f"exit={code} {out!r}")
        except (OSError, NotImplementedError) as exc:
            record("symlink inside the source is refused (SKIPPED: cannot create symlink)", True, str(exc))

        cjk_game = make_game(src / ("jogo " + CJK))
        code, out = e.run(e.work / ("Biblioteca " + CJK), cjk_game, "", "")
        record("legacy 4 arguments: game folder with CJK characters in the path",
               code == 1 and "Selecione o update" in out, f"exit={code} {out!r}")

        # ---- named options (RecompLauncher prepare) ----
        lib = e.work / "lib nomeada \u00e7"
        code, out = e.run(f"--library={lib}")
        record("named: nothing given on a new library asks for game and update",
               code == 1 and "wrong-input game" in out and "wrong-input update" in out, f"exit={code} {out!r}")
        code, out = e.run("--library")
        record("named: option without value is a usage error", code == 2, f"exit={code} {out!r}")
        code, out = e.run("--bogus=1")
        record("named: unknown option is a usage error", code == 2 and "Unknown option" in out, f"exit={code} {out!r}")

        code, out = e.run(f"--library={lib}", f"--game={wrong}", f"--dlc={dlc}", f"--update={upd}")
        record("named: wrong game file is reported as wrong-input game", code == 1 and "wrong-input game" in out, f"exit={code} {out!r}")
        record("named: nothing imported when one input is wrong (no partial DLC)",
               not (lib / "user_data").exists() and not (lib / "game_data").exists(), "no user_data, no game_data")

        code, out = e.run(f"--library={lib}", f"--game={good}", f"--dlc={dlc_bad}", f"--update={upd}")
        record("named: bad DLC reported before the game is copied",
               code == 1 and "wrong-input dlc" in out and not (lib / "game_data").exists(), f"exit={code} {out!r}")

        code, out = e.run(f"--library={lib}", f"--game={good}", f"--update={e.work / 'nao existe.xexp'}")
        record("named: missing update file reported", code == 1 and "wrong-input update" in out and not (lib / "game_data").exists(),
               f"exit={code} {out!r}")

        code, out = e.run(f"--library={lib}", f"--game={good}")
        record("named: game without any update asks for the update and copies nothing",
               code == 1 and "wrong-input update" in out and not (lib / "game_data").exists(), f"exit={code} {out!r}")

        code, out = e.run(f"--library={lib}", f"--game={good}", f"--update={upd}")
        record("named: valid inputs run, progress lines printed, bad update refused as wrong-input update",
               code == 1 and "progress 0.10" in out and "wrong-input update" in out, f"exit={code} {out!r}")

        data = e.work / "recompdata \u00e7"
        code, out = e.run(f"--game={good}", f"--update={upd}", env={"RECOMPLAUNCHER_DATA": data})
        landed = data / "library/imports/update/default.xexp"  # refused: nothing of it stays, the folder was still chosen
        record("named: RECOMPLAUNCHER_DATA moves the default library to <data>/library",
               not landed.exists() and (data / "library").is_dir() and not (e.work / "appdata").exists(), f"{landed.relative_to(e.work)} exists={landed.is_file()} exit={code}")

        first = work / "ascii-settings"  # ASCII only: HT_SETTINGS_ROOT is read as narrow text
        code, out = e.run(f"--game={good}", f"--update={upd}", env={"HT_SETTINGS_ROOT": first})
        record("named: HT_SETTINGS_ROOT still wins over RECOMPLAUNCHER_DATA",
               (first / "library").is_dir(), f"exit={code}")

        ready = e.work / "lib pronta"
        (ready / "game_data").mkdir(parents=True)
        fake_ready_xex(ready / "game_data/default.xex")
        (ready / "game_data/Base.apf").write_bytes(b"FAKE-APF")
        code, out = e.run(f"--library={ready}")
        record("named: already prepared library is reused, nothing copied",
               code == 0 and "progress 1 Already built" in out, f"exit={code} {out!r}")
        code, out = e.run(f"--library={ready}", f"--dlc={dlc}")
        landed = ready / "user_data/0000000000000000/5841096A/00000002/Pack01/Pack01.apf"
        record("named: DLC alone added to a prepared library", code == 0 and landed.is_file(), f"exit={code} {out!r}")

        # ---- put in place whole, once, one run at a time (ht_prepare_steps.h) ----
        code, out = e.run("--prepare", f"--library={ready}", f"--dlc={dlc}")
        record("named: the same files again change nothing", code == 0 and "progress 1 Already built" in out and "Copying" not in out, f"exit={code} {out!r}")
        newer = src / "jogo novo"
        newer.mkdir()
        fake_ready_xex(newer / "default.xex")
        (newer / "Base.apf").write_bytes(b"NEWER-APF")
        for own in ("user_data_reworked", "save_backups_reworked", "ANALISES"):  # the player's, beside a game already played
            (newer / own).mkdir()
            (newer / own / "pessoal.txt").write_text("minha")
        (ready / "game_data/save_backups").mkdir()
        (ready / "game_data/save_backups/copia.txt").write_text("minha")
        code, out = e.run("--prepare", f"--library={ready}", f"--game={newer}")
        record("named: another game replaces the folder whole and keeps the copies of the saves",
               code == 0 and "progress 1 Ready to play" in out and (ready / "game_data/Base.apf").read_bytes() == b"NEWER-APF"
               and (ready / "game_data/save_backups/copia.txt").is_file() and not (ready / "game_data.old").exists()
               and not (ready / "prepare.partial").exists() and (ready / "hydrothunder-prepared.txt").is_file(), f"exit={code} {out!r}")
        record("named: what belongs to the player is not copied with the game", not list((ready / "game_data").rglob("pessoal.txt")), "")
        os.rename(ready / "game_data", ready / "game_data.old")
        code, out = e.run("--prepare", f"--library={ready}", f"--game={newer}")
        record("named: a swap that was cut short is undone", code == 0 and "Already built" in out and (ready / "game_data/Base.apf").is_file(), f"exit={code} {out!r}")
        code, out = e.run("--prepare", f"--library={ready}", f"--game={ready / 'game_data'}")
        record("named: a file of the library itself is refused", code == 1 and "wrong-input game" in out, f"exit={code} {out!r}")
        code, out = e.run("--prepare", f"--library={ready}", f"--game={good}", f"--update={upd}")
        record("named: a refused update leaves the installed game as it was",
               code == 1 and "wrong-input update" in out and (ready / "game_data/Base.apf").read_bytes() == b"NEWER-APF"
               and not (ready / "prepare.partial").exists(), f"exit={code} {out!r}")
        with open(ready / "prepare.lock", "w") as held:
            if WIN:
                pass  # any open handle is enough: the tool asks for the file alone
            else:
                import fcntl
                fcntl.flock(held, fcntl.LOCK_EX)
            code, out = e.run("--prepare", f"--library={ready}")
        record("named: a second run at the same time is refused", code == 1 and "Another setup" in out, f"exit={code} {out!r}")

        # ---- --fetch-hd-textures, against a server of this computer ----
        with HdServer(e.work) as hd:
            pack = ready / "hd_textures"
            env = {"HT_TEST_HD": hd.url}
            hd.broken = True
            code, out = e.run("--prepare", f"--library={ready}", "--fetch-hd-textures", env=env)
            record("hd: a server that fails gives an error and leaves the game ready",
                   code == 1 and not pack.exists() and (ready / "game_data/Base.apf").is_file(), f"exit={code} {out!r}")
            hd.broken = False
            code, out = e.run("--prepare", f"--library={ready}", "--fetch-hd-textures", env=env)
            record("hd: the next run brings it, with progress, into the library",
                   code == 0 and "HD textures" in out and "progress 1" in out and hd.same(pack), f"exit={code} {out!r}")
            asked = hd.parts
            code, out = e.run("--prepare", f"--library={ready}", "--fetch-hd-textures", env=env)
            record("hd: a pack already there is not downloaded again", code == 0 and hd.parts == asked and hd.same(pack), f"exit={code} {out!r}")
            asked = hd.parts
            code, out = e.run("--prepare", f"--library={ready}", env=env)
            record("hd: nothing is downloaded when the option is off", code == 0 and hd.parts == asked, f"exit={code} {out!r}")

        leaked = [p for p in (e.work / "appdata").rglob("*")] if (e.work / "appdata").exists() else []
        record("nothing written to the fake APPDATA", not leaked, f"{len(leaked)} entries")
    finally:
        if not a.keep:
            shutil.rmtree(work, ignore_errors=True)
        else:
            print("kept:", work)
    failed = [r for r in results if not r[1]]
    print(f"\n{len(results) - len(failed)}/{len(results)} checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
