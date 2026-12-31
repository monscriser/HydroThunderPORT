"""Files the launcher's updater reads (app/src/ht_updater.h), to attach to a release next to the packages.

  make_update.py key <private key file>
      A new key pair. Prints the public half, for kKey in ht_updater.h. The private file never goes to the repository.
  make_update.py pack <version> <private key file> <output folder> [--windows <folder>] [--linux <AppImage>]
      <folder> holds HydroThunder.exe, Launcher-Config.exe and data/.
"""
import argparse, hashlib, os, pathlib, shutil, sys, zipfile

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, NoEncryption, PrivateFormat, PublicFormat

PLAYER = {"game_data", "user_data", "hd_textures", "save_backups", "update", "logs", "library", "shader_cache",
          "cache_windows", "cache_linux", "_to_delete"}


def public(key):
    return key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw).hex()


def digest(path):
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def windows(folder, version, target):
    if sorted(p.name for p in folder.iterdir()) != ["HydroThunder.exe", "Launcher-Config.exe", "data"]:
        sys.exit("The package holds only HydroThunder.exe, Launcher-Config.exe and data/.")
    names = sorted(p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
    names = [n for n in names if n != "data/package.txt"]
    for name in names:
        if name.startswith("data/") and name.split("/")[1].lower() in PLAYER:
            sys.exit(f"Player data does not belong in a package: {name}")
    lines = ["hydrothunder-package 1", f"version {version}"]
    lines += [f"{digest(folder / n)} {(folder / n).stat().st_size} {n}" for n in names]
    with zipfile.ZipFile(target, "x", zipfile.ZIP_DEFLATED, compresslevel=9) as package:
        package.writestr("data/package.txt", "\n".join(lines) + "\n")
        for name in names:
            package.write(folder / name, name)


def main():
    parser = argparse.ArgumentParser()
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("key").add_argument("file", type=pathlib.Path)
    pack = commands.add_parser("pack")
    pack.add_argument("version")
    pack.add_argument("key", type=pathlib.Path)
    pack.add_argument("out", type=pathlib.Path)
    pack.add_argument("--windows", type=pathlib.Path)
    pack.add_argument("--linux", type=pathlib.Path)
    args = parser.parse_args()
    if args.command == "key":
        key = Ed25519PrivateKey.generate()
        with os.fdopen(os.open(args.file, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as file:
            file.write(key.private_bytes(Encoding.Raw, PrivateFormat.Raw, NoEncryption()))
        print(public(key))
        return
    key = Ed25519PrivateKey.from_private_bytes(args.key.read_bytes())
    args.out.mkdir(parents=True, exist_ok=True)
    lines = ["hydrothunder-update 1", f"version {args.version}"]
    for target, source, suffix in (("windows-x64", args.windows, ".zip"), ("linux-x64", args.linux, ".AppImage")):
        if not source:
            continue
        file = args.out / f"HydroThunderPORT-{args.version}-{target}{suffix}"
        windows(source, args.version, file) if suffix == ".zip" else shutil.copyfile(source, file)
        lines.append(f"file {target} {file.stat().st_size} {digest(file)}")
    text = ("\n".join(lines) + "\n").encode()
    (args.out / "hydrothunder-update.txt").write_bytes(text)
    (args.out / "hydrothunder-update.sig").write_text(key.sign(text).hex() + "\n", newline="\n")
    print("public key:", public(key))


main()
