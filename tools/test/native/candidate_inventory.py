"""Local QA inventory. No extraction, execution, packaging, or network access."""
import argparse
import hashlib
import json
import re
import stat
from pathlib import Path, PurePosixPath
from zipfile import ZipFile

PRIVATE = {"user_data", "save_backups", "game_data", "imports", "_to_delete",
           "achievements", "hd_textures", "logs", "shader_cache", "cache_windows",
           "cache_windows-native", "ht2save.dat", "ht_test_input.txt", "rex_log.txt",
           "library-location.txt", "user-data-location.txt"}
CONTENT = {".apf", ".xex", ".xexp", ".iso", ".log"}


def validate(name, seen):
    parts = name.split("/")
    if (not name or any(c in name for c in "\\:") or any(ord(c) < 32 for c in name)
            or any(part in ("", ".", "..") or part.endswith((" ", ".")) for part in parts)):
        raise ValueError("Caminho inválido no inventário")
    key = name.casefold()
    if key in seen:
        raise ValueError("Nome repetido ou ambíguo")
    seen.add(key)
    if (PRIVATE.intersection(key.split("/")) or PurePosixPath(key).suffix in CONTENT
            or re.fullmatch(r"source-\d+\.txt", parts[-1], re.I)):
        raise ValueError("Possível conteúdo privado ou original no pacote")


def fingerprint(stream):
    digest = hashlib.sha256()
    size = 0
    while chunk := stream.read(1024 * 1024):
        size += len(chunk)
        digest.update(chunk)
    return {"bytes": size, "sha256": digest.hexdigest()}


def inventory(folder):
    if folder.is_symlink() or not folder.is_dir():
        raise ValueError("Informe a pasta de teste")
    seen, result = set(), {}
    for path in sorted(folder.rglob("*")):
        name = path.relative_to(folder).as_posix()
        validate(name, seen)
        if path.is_symlink() or getattr(path.lstat(), "st_file_attributes", 0) & 1024:
            raise ValueError("Atalho ou redirecionamento de pasta")
        if path.is_dir():
            continue
        if not path.is_file():
            raise ValueError("Entrada especial")
        with path.open("rb") as stream:
            result[name] = fingerprint(stream)
            if path.suffix.lower() == ".zip":
                members, names = {}, set()
                with ZipFile(stream) as archive:
                    for info in archive.infolist():
                        member = info.filename.removesuffix("/")
                        validate(member, names)
                        mode = stat.S_IFMT(info.external_attr >> 16)
                        if mode not in (0, stat.S_IFREG, stat.S_IFDIR):
                            raise ValueError("Entrada especial no ZIP")
                        if info.is_dir():
                            continue
                        if PurePosixPath(member).suffix.lower() == ".zip":
                            raise ValueError("Arquivo ZIP interno requer revisão separada")
                        with archive.open(info) as content:
                            members[member] = fingerprint(content)
                result[name]["members"] = members
    if not result:
        raise ValueError("Pasta sem arquivos")
    return result


def review(folder, manifest, commit, create):
    if not re.fullmatch("[0-9a-f]{40}", commit):
        raise ValueError("Informe o commit completo")
    if manifest.resolve().is_relative_to(folder.resolve()):
        raise ValueError("Guarde o inventário fora da pasta avaliada")
    current = {"format": 1, "commit": commit, "files": inventory(folder)}
    if create:
        with manifest.open("x", encoding="utf8") as output:
            json.dump(current, output, ensure_ascii=False, indent=2, sort_keys=True)
    elif json.loads(manifest.read_text(encoding="utf8")) != current:
        raise ValueError("Arquivos ou commit divergentes. Revalidar a compilação.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["record", "compare"])
    parser.add_argument("folder", type=Path)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("commit")
    args = parser.parse_args()
    review(args.folder, args.manifest, args.commit, args.mode == "record")
    print("Inventário concluído. Certificação e autorização de publicação são separadas.")
