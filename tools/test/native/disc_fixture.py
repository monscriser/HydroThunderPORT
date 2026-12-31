"""Exercise ht-import with an inert Xbox disc image. No actual game files."""
from pathlib import Path
import os
import struct
import subprocess
import sys

exe = Path(sys.argv[1]).resolve(strict=True)
root = Path(sys.argv[2]).absolute()
root.mkdir()
library = root / "library"
config = root / "settings"
tmp = root / "temp"
tmp.mkdir()
disc = root / "Mídia de teste.ISO"
env = dict(os.environ, HT_BOOT_TEST="1", HT_SETTINGS_ROOT=str(config),
           TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp))


def run(*args, accept=True):
    result = subprocess.run([exe, *args], cwd=root, env=env, capture_output=True)
    if (result.returncode == 0) != accept:
        raise RuntimeError((result.returncode, result.stdout[-800:], result.stderr[-800:]))
    return result.stdout


def image(second):
    raw = bytearray(36 * 2048)
    struct.pack_into("<20sII", raw, 32 * 2048, b"MICROSOFT*XBOX*MEDIA", 33, 2048)
    # Minimal header for the installer's entry point check. No executable code.
    stub = bytearray(64)
    stub[:4] = b"XEX2"
    struct.pack_into(">III", stub, 20, 1, 0x10100, 0x823EF338)
    for index, (name, data) in enumerate(((b"Base.apf", b"fixture"), (second, stub))):
        sector = 34 + index
        struct.pack_into("<HHIIBB", raw, 33*2048+32*index, 0, 8 if index == 0 else 0,
                         sector, len(data), 0x20, len(name))
        start = 33*2048+32*index+14
        raw[start:start+len(name)] = name
        raw[sector*2048:sector*2048+len(data)] = data
    return raw


bad = root / "other.iso"
bad.write_bytes(image(b"other.bin"))
assert b"wrong-input game" in run(f"--library={library}", f"--game={bad}", accept=False)
assert not library.exists()
fixture = image(b"default.xex")
disc.write_bytes(fixture)
run(library, disc, "", "")
assert (library / "game_data/Base.apf").read_bytes() == b"fixture"
assert disc.read_bytes() == fixture
record, = config.glob("source-*.txt")
assert disc.name in record.read_text(encoding="utf8")
assert b"wrong-input game" not in run(f"--library={library}", f"--game={disc}")
print("ISO validation, extraction, remembered source and unchanged input OK")

# The install root may be the same directory as the selected extracted game.
# A second import must not recursively copy its own output or private data.
direct = root / "Pasta com instalação"
direct.mkdir()
original = fixture[35 * 2048:35 * 2048 + 64]
(direct / "default.xex").write_bytes(original)
(direct / "Base.apf").write_bytes(b"base")
(direct / "tracks").mkdir()
(direct / "tracks/fixture.dat").write_bytes(b"track")
private = ("user_data", "HD_Textures", "save_backups", "_to_delete", "dados do jogador")
for name in private:
    folder = direct / name
    folder.mkdir()
    (folder / "private.dat").write_bytes(b"preserve")
(config / "user-data-location.txt").write_text(
    'HTH-USERDATA-1\r\n"' + (direct / private[-1]).as_posix() + '"\n', encoding="utf8", newline="")
for selection in (direct, direct / "default.xex"):
    run(direct, selection, "", "")
    game = direct / "game_data"
    assert (game / "tracks/fixture.dat").read_bytes() == b"track"
    assert (direct / "default.xex").read_bytes() == original
    assert (direct / "Base.apf").read_bytes() == b"base"
    for name in private:
        assert (direct / name / "private.dat").read_bytes() == b"preserve"
        assert not (game / name).exists(), name
    assert not (game / "game_data").exists() and not (game / "imports").exists()
assert not list(tmp.rglob("private.dat"))
print("Repeated folder import, private paths and original files OK")
