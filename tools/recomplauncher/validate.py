#!/usr/bin/env python3
"""Validate tools/recomplauncher/recomplauncher.json.

1. Schema: checks the manifest against the OFFICIAL schema (a path you give).
   The schema belongs to the RecompLauncher repo (GPL-3.0), so it is NOT copied
   here. Download it yourself and pass it with --schema or RECOMPLAUNCHER_SCHEMA:
     https://raw.githubusercontent.com/elripalda/RecompLauncher/main/docs/recomplauncher.schema.json
   The version used for the E11 evidence is recorded in SCHEMA_REFERENCE below;
   a different file only produces a warning.
2. Rules from the official guide that the schema cannot express (unique ids,
   {input:...} placeholders, one-token optional arguments, paths).
3. Cross-check with the Hydro sources: every executable, argument and
   environment variable named by the manifest must exist in this repository.

Needs the third-party package `jsonschema` (pip install jsonschema) only for step 1.
Exit code: 0 ok, 1 problems found, 2 usage or missing file.
"""
import argparse
import hashlib
import json
import os
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_REPO = HERE.parent.parent
DEFAULT_MANIFEST = HERE / "recomplauncher.json"

SCHEMA_REFERENCE = {
    "url": "https://raw.githubusercontent.com/elripalda/RecompLauncher/main/docs/recomplauncher.schema.json",
    "commit": "1612b60f633c129dd76c26e5289946765aa3f0d6",
    "sha256": "4227bdc66fb498f116e6ab0ba71f32b0728a1770fa9466b6fc3aab788e3246d1",
    "license": "GPL-3.0 (whole repository): not vendored",
}

# Placeholders documented in DEVELOPERS.md, section "Paths".
KNOWN_PLACEHOLDERS = {"install", "data", "documents", "local", "config", "appdata", "home", "pad", "value"}
# Never allowed in start/prepare args (guide: only {install} and {data} may be written to).
FORBIDDEN_IN_ARGS = {"documents", "local", "config", "appdata", "home"}
PLACEHOLDER = re.compile(r"\{([A-Za-z_]+)(?::([A-Za-z0-9_-]+))?\}")


def read(path):
    try:
        return Path(path).read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


class Report:
    def __init__(self):
        self.errors, self.warnings, self.notes = [], [], []

    def error(self, msg):
        self.errors.append(msg)

    def warn(self, msg):
        self.warnings.append(msg)

    def note(self, msg):
        self.notes.append(msg)


# ---------------------------------------------------------------- schema
def check_schema(manifest, schema, report):
    try:
        from jsonschema import Draft7Validator
    except ImportError:
        report.error("python package 'jsonschema' is missing (pip install jsonschema)")
        return
    validator = Draft7Validator(schema)
    for err in sorted(validator.iter_errors(manifest), key=lambda e: list(e.absolute_path)):
        where = "/".join(str(p) for p in err.absolute_path) or "(root)"
        report.error(f"schema: {where}: {err.message}")


def schema_fingerprint(schema_path, report):
    digest = hashlib.sha256(Path(schema_path).read_bytes()).hexdigest()
    if digest != SCHEMA_REFERENCE["sha256"]:
        report.warn(f"schema file differs from the reference used in E11 (sha256 {digest[:12]}..., "
                    f"reference {SCHEMA_REFERENCE['sha256'][:12]}... commit {SCHEMA_REFERENCE['commit'][:10]}); "
                    "the result is still valid for the file you gave")
    else:
        report.note(f"schema matches reference commit {SCHEMA_REFERENCE['commit'][:10]}")


# ---------------------------------------------------------------- guide rules
def walk_strings(node):
    if isinstance(node, str):
        yield node
    elif isinstance(node, list):
        for item in node:
            yield from walk_strings(item)
    elif isinstance(node, dict):
        for item in node.values():
            yield from walk_strings(item)


def check_rules(manifest, report):
    inputs = manifest.get("inputs", [])
    ids = [i.get("id") for i in inputs]
    for dup in {x for x in ids if ids.count(x) > 1}:
        report.error(f"rules: duplicate input id '{dup}'")
    if "game" in manifest:
        report.error("rules: top-level 'game' is deprecated; write the copy as inputs[id=game]")
    optional = {i["id"] for i in inputs if i.get("optional")}
    used = set()
    for section in ("start", "prepare"):
        block = manifest.get(section)
        if not block:
            continue
        for key in ("args", "env"):
            values = block.get(key, [])
            values = list(values.values()) if isinstance(values, dict) else values
            for index, value in enumerate(values):
                for kind, name in PLACEHOLDER.findall(value):
                    if kind not in KNOWN_PLACEHOLDERS and kind != "input":
                        report.error(f"rules: {section}.{key}: unknown placeholder {{{kind}}} in '{value}'")
                    if kind in FORBIDDEN_IN_ARGS:
                        report.error(f"rules: {section}.{key}: {{{kind}}} is read-only; the game may only write to {{install}} and {{data}}")
                    if kind == "input":
                        if name not in ids:
                            report.error(f"rules: {section}.{key}: {{input:{name}}} has no matching input")
                        used.add(name)
                        if name in optional and key == "args" and not re.fullmatch(r"--[A-Za-z0-9_.-]+=\{input:[A-Za-z0-9_-]+\}", value):
                            report.error(f"rules: {section}.args: optional input '{name}' must be ONE argument "
                                         f"'--flag={{input:{name}}}' (SETUP-INPUTS.md), found '{value}'")
        for done in block.get("done", []):
            for kind, _ in PLACEHOLDER.findall(done):
                if kind not in ("install", "data"):
                    report.error(f"rules: {section}.done: only {{install}} and {{data}} are allowed, found '{done}'")
        for option in block.get("options", []):
            for value in option.get("args", []):
                for kind, name in PLACEHOLDER.findall(value):
                    if kind == "input":
                        used.add(name)
    for path_text in walk_strings(manifest.get("saves", [])):
        if not re.match(r"\{(install|data)\}", path_text):
            report.error(f"rules: saves: '{path_text}' must start with {{install}} or {{data}}")
    for i in inputs:
        if i["id"] not in used and not i.get("into") and not i.get("destination"):
            report.error(f"rules: input '{i['id']}' is asked from the player but no start/prepare argument uses it")
    if inputs and not manifest.get("prepare") and not used:
        report.error("rules: inputs declared but nothing consumes them")


# ---------------------------------------------------------------- source cross-check
class Sources:
    """Facts read from the Hydro repository."""

    def __init__(self, repo):
        self.repo = Path(repo)
        src = self.repo / "app/src"
        self.src_text = {p.name: read(p) for p in list(src.glob("*.cpp")) + list(src.glob("*.h"))}
        self.all_src = "\n".join(self.src_text.values())
        self.cmake = read(self.repo / "app/CMakeLists.txt")
        self.apprun = read(self.repo / "tools/AppRun")
        pkg = self.repo / "tools/wsl"
        self.package_scripts = {p.name: read(p) for p in pkg.glob("package_*")}
        self.import_main = self.src_text.get("ht_import_main.cpp", "")
        self.launcher_main = self.src_text.get("ht_launcher_main.cpp", "")
        self.cvars = set(re.findall(r"REXCVAR_DEFINE_[A-Z0-9_]+\(\s*([A-Za-z0-9_]+)", self.all_src))
        self.cvar_types = dict((n, t) for t, n in re.findall(r"REXCVAR_DEFINE_([A-Z0-9_]+)\(\s*([A-Za-z0-9_]+)", self.all_src))
        self.profile_ids = set(re.findall(r'"(B13EBABEBABEBA[0-9A-F]{2})"', self.src_text.get("ht_save_editor.h", "")))
        self.content_install = self.src_text.get("ht_content_install.cpp", "")
        self.getenvs = set(re.findall(r'getenv\(\s*L?"([A-Za-z0-9_]+)"', self.all_src))
        self.cmake_targets = set(re.findall(r"add_executable\(\s*([A-Za-z0-9_.-]+)", self.cmake))
        # Names the packaging scripts really put in the final archives.
        self.package_exes = set()
        for text in self.package_scripts.values():
            for name in re.findall(r"'([A-Za-z0-9_.-]+\.exe)'", text):
                self.package_exes.add(name.lower())
        self.appimage_scripts = [n for n, t in self.package_scripts.items() if ".AppImage" in t]

    def ok(self):
        return bool(self.src_text) and bool(self.cmake)


def program_kind(entry):
    name = entry.replace("\\", "/").split("/")[-1]
    low = name.lower()
    if low.endswith(".appimage"):
        return "appimage", name
    if low.endswith(".exe"):
        return "exe", name
    return "binary", name


def cross_check(manifest, sources, report):
    if not sources.ok():
        report.error("sources: app/src or app/CMakeLists.txt not found; pass --repo-root")
        return
    for section in ("start", "prepare"):
        block = manifest.get(section)
        if not block:
            continue
        flags_seen = []
        for entry in block.get("program", []):
            kind, name = program_kind(entry)
            low = name.lower()
            if kind == "appimage":
                if not sources.appimage_scripts or not sources.apprun:
                    report.error(f"sources: {section}.program '{entry}': no AppImage packaging script or tools/AppRun found")
                elif "./hydrothunder" not in sources.apprun:
                    report.error(f"sources: {section}.program '{entry}': tools/AppRun does not start ./hydrothunder")
                else:
                    report.note(f"{section}: '{entry}' is an AppImage ({', '.join(sources.appimage_scripts[:2])}...); AppRun starts hydrothunder with the arguments")
            elif kind == "exe":
                stem = low[:-4]
                if low in sources.package_exes:
                    report.note(f"{section}: '{entry}' is named by the Windows packaging scripts")
                elif stem in sources.cmake_targets:
                    report.warn(f"sources: {section}.program '{entry}' is a CMake target but not named in the Windows packaging scripts")
                else:
                    report.error(f"sources: {section}.program '{entry}' is not a Windows executable of this project "
                                 f"(known: {sorted(sources.package_exes)})")
            else:
                if name in sources.cmake_targets:
                    report.note(f"{section}: '{entry}' is a CMake target")
                else:
                    report.error(f"sources: {section}.program '{entry}' is not a CMake target or AppImage")
            flags_seen.append((kind, name))
        args = list(block.get("args", []))
        for option in block.get("options", []):
            args += option.get("args", [])
        for arg in args:
            m = re.match(r"--([A-Za-z0-9_.-]+)(?:=(.*))?$", arg)
            if not m:
                continue
            flag, value = m.group(1), m.group(2)
            # The AppRun hands --prepare over to ht-import, and everything after it.
            is_import = any(n.lower().startswith("ht-import") for _, n in flags_seen) or "--prepare" in args
            if is_import:
                if f'"--{flag}' not in sources.import_main:
                    report.error(f"sources: {section}.args '{arg}': ht-import (ht_import_main.cpp) has no flag --{flag}; "
                                 "today it only takes 4 positional arguments")
                continue
            if flag in sources.cvars:
                ctype = sources.cvar_types.get(flag, "")
                if ctype == "BOOL" and value not in ("true", "false"):
                    report.error(f"sources: {section}.args '{arg}': cvar {flag} is boolean, use =true or =false")
                else:
                    report.note(f"{section}: --{flag} is a cvar defined in app/src ({ctype})")
            else:
                report.error(f"sources: {section}.args '{arg}': no REXCVAR_DEFINE for '{flag}' in app/src")
        # HydroThunder.exe is the small program beside data; data/hydrothunder.exe is the game and reads its arguments.
        if section == "start" and args and any(
                program_kind(e)[0] == "exe" and not e.startswith("data/") for e in block.get("program", [])):
            if re.search(r"wWinMain\(HINSTANCE,HINSTANCE,LPWSTR,int\)", sources.launcher_main):
                report.warn("start.args are ignored by HydroThunder.exe (wWinMain does not read its command line; it "
                            "always passes --ht_direct_launch=true itself). They only reach the AppImage on Linux.")
        env = block.get("env", {})
        for name in env:
            if name not in sources.getenvs:
                report.error(f"sources: {section}.env '{name}': app/src never reads this variable (getenv)")
            else:
                report.note(f"{section}: env {name} is read by app/src")
    check_data_layout(manifest, sources, report)
    check_settings(manifest, sources, report)


def check_settings(manifest, sources, report):
    """Every option is one the Hydro launcher saves too, in the same file and with the same kind of value."""
    if not manifest.get("settings"):
        return
    if [p.get("path") for c in manifest.get("config", []) for p in c.get("file", [])] != ["{data}/hydrothunder.toml"]:
        report.error("sources: config must be {data}/hydrothunder.toml, the file of SettingsDirectory under RecompLauncher")
    if "SeedSettings" not in sources.src_text.get("ht_app_common.h", ""):
        report.error("sources: the game no longer completes a settings file that RecompLauncher created (SeedSettings)")
    saved = dict((k, t) for t, k in re.findall(r'Save(Bool|Value)\("([a-z_]+)"', sources.src_text.get("ht_setup_wizard.cpp", "")))
    # The effects are chosen inside the game (ht_fx_options.h), which saves whole numbers to the same file.
    saved.update((k, "Value") for k in re.findall(r'REXCVAR_DEFINE_INT32\((ht_fx_[a-z]+),', "".join(sources.src_text.values())))
    # Keyboard binds are saved through ht_keyboard_binds.h (keys::kActions).
    saved.update((k, "Value") for k in re.findall(r'"(keybind_[a-z_]+)"', sources.src_text.get("ht_keyboard_binds.h", "")))
    ids = [s.get("id") for s in manifest["settings"]]
    for twice in {i for i in ids if ids.count(i) > 1}:
        report.error(f"settings: duplicate id '{twice}'")
    owner = {}
    for item in manifest["settings"]:
        values = [c.get("set", {}) for c in item.get("choices", [])]
        keys = ({k for v in values for k in v}
                | ({item["slider"]["key"]} if item.get("slider") else set())
                | ({a["key"] for a in item["bindings"]["actions"]} if item.get("bindings") else set()))
        for value in values:
            if set(value) != keys:
                report.error(f"settings '{item['id']}': every choice must set the same keys, or the old value stays")
        if set(item.get("defaults", {})) != keys:
            report.error(f"settings '{item['id']}': defaults must name the keys it sets")
        for key in sorted(keys):
            if key in owner:
                report.error(f"settings '{item['id']}': '{key}' already belongs to '{owner[key]}'")
            owner[key] = item["id"]
            if key not in saved:
                report.error(f"sources: settings '{item['id']}': the Hydro launcher does not save '{key}'")
            for value in [v.get(key) for v in values] + [item.get("defaults", {}).get(key)]:
                if saved.get(key) == "Bool" and value not in ("true", "false"):
                    report.error(f"settings '{item['id']}': '{key}' is true or false, not {value}")


def check_data_layout(manifest, sources, report):
    """saves/done/--library must describe what the code really does, not what we wish."""
    prepare = manifest.get("prepare") or {}
    libraries = [a.split("=", 1)[1] for a in prepare.get("args", []) if a.startswith("--library=")]
    declared = list(manifest.get("saves", [])) + list(prepare.get("done", [])) + libraries
    if not any("{data}" in d for d in declared):
        return
    if "RECOMPLAUNCHER_DATA" not in sources.getenvs:
        report.error("sources: manifest places files under {data}, but app/src never reads RECOMPLAUNCHER_DATA "
                     "(SettingsDirectory in ht_library_paths.h)")
    if '"library"' not in sources.src_text.get("ht_app_common.h", ""):
        report.error("sources: the game no longer derives its library as <settings>/library (ht_app_common.h)")
    for lib in libraries:
        if lib != "{data}/library":
            report.error(f"sources: --library={lib}: the game only looks in {{data}}/library when RECOMPLAUNCHER_DATA is set")
    root = "{data}/library"
    if "--prepare" in prepare.get("args", []) and "usr/bin/ht-import" not in sources.apprun:
        report.error("sources: tools/AppRun does not hand --prepare to ht-import")
    for path in manifest.get("saves", []):
        # Settings, and what the port keeps beside the profiles.
        own = re.fullmatch(r"\{data\}/(?:library/user_data(?:_reworked)?/)?([a-z_-]+(?:\.txt|\.toml)?)", path)
        if own and f'"{own.group(1)}"' in sources.all_src:
            report.note(f"saves: {path} is written by app/src")
            continue
        m = re.fullmatch(re.escape(root) + r"/user_data(?:_reworked)?/([0-9A-Fa-f]{16})", path)
        if not m:
            report.error(f"sources: saves '{path}': expected {root}/user_data/<profile id> (UserDataRoot = library/user_data)")
        elif m.group(1).upper() not in sources.profile_ids:
            report.error(f"sources: saves '{path}': profile id not in ht_save_editor.h {sorted(sources.profile_ids)}")
        else:
            report.note(f"saves: {path} is a player profile folder named in ht_save_editor.h")
    for path in prepare.get("done", []):
        base = path.rsplit("/", 1)[-1]
        if path == root + "/hydrothunder-prepared.txt" and f'"{base}"' in sources.import_main:
            continue  # written last, by ht-import
        if not path.startswith(root + "/game_data/") or f'"{base}"' not in sources.content_install:
            report.error(f"sources: done '{path}': must be a file of {root}/game_data that ReadyForLaunch checks")
        else:
            report.note(f"done: {path} is checked by ReadyForLaunch")


# ---------------------------------------------------------------- driver
def validate(manifest_path, schema_path=None, repo_root=DEFAULT_REPO, cross=True):
    report = Report()
    try:
        manifest = json.loads(Path(manifest_path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        report.error(f"manifest: cannot read JSON: {exc}")
        return report
    if schema_path:
        try:
            schema = json.loads(Path(schema_path).read_text(encoding="utf-8"))
        except (OSError, ValueError) as exc:
            report.error(f"schema: cannot read {schema_path}: {exc}")
            return report
        schema_fingerprint(schema_path, report)
        check_schema(manifest, schema, report)
    else:
        report.warn("schema not checked (no --schema / RECOMPLAUNCHER_SCHEMA given)")
    check_rules(manifest, report)
    if cross:
        cross_check(manifest, Sources(repo_root), report)
    return report


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("manifest", nargs="?", default=str(DEFAULT_MANIFEST))
    ap.add_argument("--schema", default=os.environ.get("RECOMPLAUNCHER_SCHEMA"), help="path to the official recomplauncher.schema.json")
    ap.add_argument("--repo-root", default=str(DEFAULT_REPO))
    ap.add_argument("--schema-only", action="store_true", help="skip the cross-check with the Hydro sources")
    ap.add_argument("--quiet", action="store_true", help="hide notes")
    args = ap.parse_args(argv)
    if not Path(args.manifest).is_file():
        print(f"manifest not found: {args.manifest}", file=sys.stderr)
        return 2
    if args.schema and not Path(args.schema).is_file():
        print(f"schema not found: {args.schema}", file=sys.stderr)
        return 2
    report = validate(args.manifest, args.schema, args.repo_root, not args.schema_only)
    if not args.quiet:
        for line in report.notes:
            print("ok:   ", line)
    for line in report.warnings:
        print("WARN: ", line)
    for line in report.errors:
        print("ERROR:", line)
    print(f"result: {len(report.errors)} error(s), {len(report.warnings)} warning(s)")
    return 1 if report.errors else 0


if __name__ == "__main__":
    sys.exit(main())
