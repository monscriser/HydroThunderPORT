"""Freeze prepared FidelityFX sources for private, repeatable offline Linux builds."""
import argparse
import hashlib
from pathlib import Path
import zipfile


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def freeze(source, archive):
    files = []
    for folder in ("src", "shaders"):
        directory = source / folder
        if not directory.is_dir() or directory.is_symlink():
            raise ValueError(folder)
        for path in directory.rglob("*"):
            if path.is_symlink():
                raise ValueError(path)
            if path.is_file() and path.suffix in (".cpp", ".h", ".hpp"):
                files.append(path.relative_to(source))
    if not any(p.parts[0] == "shaders" for p in files):
        raise ValueError("Missing shader headers")
    if Path("src/compat/ufc_provider.cpp") not in files:
        raise ValueError("Missing provider")
    with zipfile.ZipFile(archive, "x") as out:
        for name in sorted(files):
            out.writestr(zipfile.ZipInfo(name.as_posix()), (source / name).read_bytes())
    print(digest(archive), len(files))


def prepare(archive, target, expected):
    if digest(archive) != expected:
        raise ValueError("Unexpected source archive hash")
    with zipfile.ZipFile(archive) as source:
        target.mkdir()
        for item in source.infolist():
            name = Path(item.filename)
            if (not name.parts or name.parts[0] not in ("src", "shaders") or
                    ".." in name.parts or "\\" in item.filename or
                    name.suffix not in (".cpp", ".h", ".hpp")):
                raise ValueError(name)
            dest = target / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            with dest.open("xb") as out:
                out.write(source.read(item))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    save = sub.add_parser("freeze")
    save.add_argument("source", type=Path)
    save.add_argument("archive", type=Path)
    load = sub.add_parser("prepare")
    load.add_argument("archive", type=Path)
    load.add_argument("target", type=Path)
    load.add_argument("sha256")
    args = parser.parse_args()
    if args.command == "freeze":
        freeze(args.source, args.archive)
    else:
        prepare(args.archive, args.target, args.sha256)
