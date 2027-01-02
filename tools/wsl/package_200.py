#!/usr/bin/env python3
"""Packages of HydroThunderPORT Reworked: the Windows folder and ZIP, the Linux AppImage, their hashes. Run in WSL.

  package_200.py <output folder> --version 2.0.0 --id <commit> --windows <binaries> --linux <binaries> --runtime <AppImage>

<binaries> hold exactly the programs that were tested (WINDOWS and LINUX below). Everything else comes from files tracked
by Git. --runtime is any earlier AppImage, for the loader at its start. Stops at the first thing that is not right.
"""
import argparse, hashlib, json, os, pathlib, re, shutil, struct, subprocess, sys, zipfile

REPO = pathlib.Path(__file__).resolve().parents[2]

# Program -> licenses of what is inside it, besides our own code.
RUNTIME = ["ReXGlue-LICENSE.txt", "Xenia-LICENSE.txt", "FFmpeg-LGPLv2.1.txt", "FFmpeg-LICENSE.md", "imgui-LICENSE.txt",
           "sdl3-LICENSE.txt", "fmt-LICENSE", "spdlog-LICENSE", "tomlplusplus-LICENSE", "utfcpp-LICENSE", "xxHash-LICENSE",
           "o1heap-LICENSE", "simde-COPYING", "libmspack-LICENSE.txt", "aes_128-LICENSE", "vulkan-headers-LICENSE.md",
           "vulkan-loader-LICENSE.txt", "vulkan-memory-allocator-LICENSE.txt", "glslang-LICENSE.txt",
           "spirv-headers-LICENSE", "spirv-tools-LICENSE"]
RENDERER = ["NativeXRenderer-LICENSE.txt", "DiligentCore-LICENSE.txt", "SPIRV-Cross-LICENSE.txt", "volk-LICENSE.md",
            "SMAA-LICENSE.txt", "AMD-CAS-LICENSE.txt", "AMD-FSR1-LICENSE.txt", "NVIDIA-NIS-LICENSE.txt",
            "KingKongRecompiled-LICENSE.txt", "AMD-FidelityFX-SDK-LICENSE.txt", "glslang-LICENSE.txt"]
TOOLCHAIN = ["LLVM-MinGW-LICENSE.txt", "MinGW-runtime-LICENSE.txt"]
# What to compile before the first race (app/src/ht_pipeline_seed.h). It has the game's small shader programs, so it is
# kept out of Git and checked by hash, as the libraries are.
SHADERS = '5841096A.pipelines'
# The materials with the effects in them, already compiled (app/src/ht_fx_shaders.h, Store): kept out of Git for the same reason.
EFFECTS = 'enhanced-shaders.bin'
WINDOWS = {
    'HydroThunder.exe': TOOLCHAIN, 'Launcher-Config.exe': TOOLCHAIN, 'hydrothunder.exe': TOOLCHAIN,
    'ht-import.exe': ["libmspack-LICENSE.txt"], 'xextool-re.exe': ["XexTool-RE-LICENSE.txt"],
    'librexruntime.dll': RUNTIME, 'rexgpu-native.dll': RENDERER,
    'rexgpu-xenos.dll': RUNTIME,  # rexgpu-native loads it to follow the game's command buffer
    'libc++.dll': TOOLCHAIN, 'libunwind.dll': TOOLCHAIN,
    'amd_fidelityfx_vk.dll': ["AMD-FidelityFX-SDK-LICENSE.txt"], 'libxess.dll': ["Intel-XeSS-LICENSE.txt"],
    SHADERS: [], EFFECTS: [],
}
LINUX = {
    "hydrothunder": [], "ht-launcher": [], "ht-import": ["libmspack-LICENSE.txt"], "xextool-re": ["XexTool-RE-LICENSE.txt"],
    "librexruntime.so": RUNTIME, "librexgpu-native.so": RENDERER, "librexgpu-xenos.so": RUNTIME,
    "libamd_fidelityfx_vk.so": ["AMD-FidelityFX-SDK-LICENSE.txt"], SHADERS: [], EFFECTS: [],
}
# The fonts and data files.
CONTENT = {
    "ui/Barlow-Regular.ttf": ["Barlow-OFL.txt"], "ui/Barlow-SemiBold.ttf": ["Barlow-OFL.txt"],
    "ui/Barlow-ExtraBoldItalic.ttf": ["Barlow-OFL.txt"], "ui/Roboto-Medium.ttf": ["LICENSE-Roboto-Apache-2.0.txt"],
    "ui/letters.bin": ["LICENSE-Roboto-Apache-2.0.txt", "NotoSansSC-OFL.txt"],
    "ui/launcher/background.png": [], "ui/launcher/race.png": [], "ui/launcher/logo.png": [],
    "translations/pt-br-base.txt": [], "translations/pt-br-dlc.txt": [],
    "steam_art/ORIGEM.md": [], "steam_art/grid.png": [], "steam_art/icon.ico": [], "steam_art/icon.png": [],
    "steam_art/logo.png": [], "steam_art/monscriser/banner.png": [], "steam_art/monscriser/hero.png": [],
}
CONTENT |= {p.relative_to(REPO).as_posix(): ["NotoSansSC-OFL.txt"] for p in sorted(REPO.glob("ui/letters-*.ttf"))}  # the launcher in Chinese, Japanese and Korean
CONTENT |= {p.relative_to(REPO).as_posix(): [] for f in ("translations/reworked-*.txt", "translations/game-*.txt", "translations/port-*.txt", "ui/launcher/fx-*.jpg", "ui/stickers/*.png") for p in sorted(REPO.glob(f))}
RENAMED = {"assets/LEIA-ME.md": "LEIA-ME.md", "assets/gamecontrollerdb.txt": "gamecontrollerdb.txt",
           "assets/icon.ico": "ui/icon.ico", "app/config/hydrothunder.package.toml": "hydrothunder.toml"}
LICENSE_ONLY = {"Karla-OFL.txt", "NVIDIA-DLSS-LICENSE.txt"}  # in the repository, not bundled in the release package

# Windows' own libraries. Microsoft's C++ runtime is not one: only the optional scalers may ask for it.
SYSTEM_DLL = re.compile(r"^(api-ms-win-.*|kernel32|user32|gdi32|advapi32|shell32|shlwapi|ole32|oleaut32|comdlg32|winhttp|"
                        r"winmm|bcrypt|ws2_32|iphlpapi|dxgi|setupapi|imm32|version|hid|vulkan-1|ntdll|crypt32|wintrust)\.dll$", re.I)
MSVC = re.compile(r"^(msvcp140|vcruntime140|vcruntime140_1)\.dll$", re.I)
SCALERS = {"amd_fidelityfx_vk.dll", "libxess.dll"}
SYSTEM_SO = {"libm.so.6", "libc.so.6", "ld-linux-x86-64.so.2", "libstdc++.so.6", "libgcc_s.so.1", "libX11.so.6",
             "libX11-xcb.so.1", "libxcb.so.1", "libwayland-client.so.0", "libvulkan.so.1", "libdl.so.2", "libpthread.so.0"}
# Game, player and private files that must never be in a package.
FORBIDDEN = re.compile(r"(^|/)(game_data|user_data|content_ui|hd_textures|save_backups|logs|cache_[^/]*|_to_delete)(/|$)|"
                       r"\.(xex|apf|iso|dat|log|pdb|dbg|profraw|profdata|key|bak|lock)$|(^|/)ht_test|ht-bench", re.I)
LEAKS = [b"C:\\Users\\", b"/mnt/c/Users", b"Monscriser\\"]


def fail(text):
    sys.exit("package: " + text)


def digest(path):
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def run(*words, **options):
    return subprocess.run([str(w) for w in words], check=True, text=True, capture_output=True, **options).stdout


def binaries(folder, names):
    found = {p.name for p in folder.iterdir()}
    if found != set(names):
        fail(f"{folder}: missing {sorted(set(names) - found)}, not expected {sorted(found - set(names))}")


def content(target, programs):
    tracked = set(run("git", "-c", "safe.directory=*", "-C", REPO, "ls-files").splitlines())
    wanted = {name: name for name in CONTENT} | RENAMED
    licenses = {f"licenses/{name}" for name in tracked_licenses(tracked)}
    used = {f"licenses/{name}" for names in [*programs.values(), *CONTENT.values()] for name in names}
    if used - licenses:
        fail(f"licenses missing: {sorted(used - licenses)}")
    if unused := {n for n in licenses - used if n.split("/")[1] not in LICENSE_ONLY | set(TOOLCHAIN)}:
        # A license that belongs only to the other system is fine, one nobody asks for is a forgotten program.
        every = {f"licenses/{n}" for names in [*WINDOWS.values(), *LINUX.values(), *CONTENT.values()] for n in names}
        if unused - every:
            fail(f"licenses of nothing in the package: {sorted(unused - every)}")
    wanted |= {name: name for name in used}
    if left := {n for n in tracked if n.startswith(("ui/", "translations/"))} - set(CONTENT):
        fail(f"in Git and not in the package: {sorted(left)}")  # a text or a picture the game would miss
    for source, name in wanted.items():
        if source not in tracked:
            fail(f"not in Git: {source}")
        data = (REPO / source).read_bytes()
        if pathlib.Path(name).suffix in {".md", ".txt", ".toml", ""}:
            data = data.replace(b"\r\n", b"\n")  # the same text from any checkout
        (target / name).parent.mkdir(parents=True, exist_ok=True)
        (target / name).write_bytes(data)


def tracked_licenses(tracked):
    return {name.split("/", 1)[1] for name in tracked if name.startswith("licenses/")}


def check(folder, stamp, main):
    for path in folder.rglob("*"):
        name = path.relative_to(folder).as_posix()
        if path.is_symlink() or FORBIDDEN.search(name):
            fail(f"does not belong in a package: {name}")
        if path.is_file():
            data = path.read_bytes()
            for text in LEAKS:
                if text in data or text.decode().encode("utf-16-le") in data:
                    fail(f"{name} contains {text.decode()}")
    if stamp.encode() not in main.read_bytes():
        fail(f"{main.name} is not the build {stamp}")


def imports(path):
    """Names of the DLLs a PE file asks for at load."""
    data = path.read_bytes()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    count, optional = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    if struct.unpack_from("<H", data, pe + 4)[0] != 0x8664 or struct.unpack_from("<H", data, pe + 24)[0] != 0x20B:
        fail(f"{path.name} is not a 64-bit program")
    sections = [struct.unpack_from("<IIII", data, pe + 24 + optional + 40 * i + 8) for i in range(count)]

    def offset(address):
        for size, start, raw_size, raw in sections:
            if start <= address < start + max(size, raw_size):
                return address - start + raw
        fail(f"{path.name}: bad import table")

    at = struct.unpack_from("<I", data, pe + 24 + 112 + 8)[0]
    names = []
    if at:
        at = offset(at)
        while (name := struct.unpack_from("<I", data, at + 12)[0]):
            start = offset(name)
            names.append(data[start:data.index(b"\0", start)].decode())
            at += 20
    return names


def recomplauncher(folder):
    # RecompLauncher reads it at the top of the ZIP and of the AppImage.
    text = (REPO / "tools/recomplauncher/recomplauncher.json").read_bytes().replace(b"\r\n", b"\n")
    json.loads(text)
    (folder / "recomplauncher.json").write_bytes(text)


def windows(source, out, version, stamp):
    binaries(source, WINDOWS)
    for name in ('HydroThunder.exe', 'Launcher-Config.exe', 'hydrothunder.exe', 'ht-import.exe'):  # the Properties window
        if f'FileVersion\0{version}\0'.encode('utf-16le') not in (source / name).read_bytes().replace(b'\0\0\0\0', b'\0\0'):
            fail(f'{name}: its version is not {version}, see app/src/ht_version.h')
    folder = out / f"HydroThunderPORT-{version}-Windows"
    data = folder / "data"
    data.mkdir(parents=True)
    for name in WINDOWS:
        shutil.copyfile(source / name, (folder if name in ('HydroThunder.exe', 'Launcher-Config.exe') else data) / name)
    content(data, WINDOWS)
    recomplauncher(folder)
    here = {p.name.lower() for p in data.iterdir()}
    for path in [*folder.glob("*.exe"), *data.glob("*.exe"), *data.glob("*.dll")]:
        for name in imports(path):
            if SYSTEM_DLL.match(name) or (name.lower() in here and path.parent == data):
                continue
            if not (MSVC.match(name) and path.name in SCALERS):
                fail(f"{path.name} needs {name}, which is not in the package")
    check(folder, stamp, data / "hydrothunder.exe")
    lines = ["hydrothunder-package 1", f"version {version}"]
    for path in sorted(p for p in folder.rglob("*") if p.is_file()):
        lines.append(f"{digest(path)} {path.stat().st_size} {path.relative_to(folder).as_posix()}")
    (data / "package.txt").write_text("\n".join(lines) + "\n", newline="\n")
    target = out / f"HydroThunderPORT-{version}-windows-x64.zip"
    with zipfile.ZipFile(target, "x", zipfile.ZIP_DEFLATED, compresslevel=9) as package:
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            package.write(path, path.relative_to(folder).as_posix())
    with zipfile.ZipFile(target) as package:
        if package.testzip():
            fail("the ZIP is damaged")
        if {n.split("/")[0] for n in package.namelist()} != {'HydroThunder.exe', 'Launcher-Config.exe', 'data', 'recomplauncher.json'}:
            fail("the top of the ZIP holds only the two programs, recomplauncher.json and data/")
        for name in package.namelist():
            if hashlib.sha256(package.read(name)).hexdigest() != digest(folder / name):
                fail(f"the ZIP changed {name}")
    return target


def linux(source, out, version, stamp, runtime):
    binaries(source, LINUX)
    root = out / f"HydroThunderPORT-{version}-Linux.AppDir"
    data = root / "usr/bin"
    data.mkdir(parents=True)
    glibc = (0,)
    for name in LINUX:
        path = data / name
        shutil.copyfile(source / name, path)
        if name in (SHADERS, EFFECTS):
            continue
        path.chmod(0o755)
        dynamic = run("readelf", "-d", path)
        if "PATH)" in dynamic and "[$ORIGIN]" not in dynamic:
            run("patchelf", "--set-rpath", "$ORIGIN", path)  # a build folder must not be searched on the player's computer
            dynamic = run("readelf", "-d", path)
        for need in re.findall(r"\(NEEDED\).*\[(.+)\]", dynamic):
            if need not in SYSTEM_SO and need not in LINUX:
                fail(f"{name} needs {need}, which is not in the package")
            if need in LINUX and "[$ORIGIN]" not in dynamic:
                fail(f"{name} would not find {need}")
        versions = re.findall(r"GLIBC_(\d+(?:\.\d+)+)", run("readelf", "-V", path))
        glibc = max([glibc, *(tuple(map(int, v.split("."))) for v in versions)])
    content(data, LINUX)
    for source_name, name in {"tools/AppRun": "AppRun", "tools/hydrothunder.desktop": "hydrothunder.desktop",
                              "assets/hydrothunder.svg": "hydrothunder.svg"}.items():
        (root / name).write_bytes((REPO / source_name).read_bytes().replace(b"\r\n", b"\n"))
    shutil.copyfile(REPO / "assets/appimage.png", root / ".DirIcon")  # file managers show nothing for an SVG here
    (root / "AppRun").chmod(0o755)
    recomplauncher(root)
    check(root, stamp, data / "hydrothunder")
    kind = "MEDICAO-" if stamp.endswith("-medicao") else ""  # never to be taken for the one of the players
    target = out / f"HydroThunderPORT-{version}-{kind}linux-x64.AppImage"
    loader = runtime.read_bytes()
    at, size, count = struct.unpack_from("<Q", loader, 0x28)[0], *struct.unpack_from("<HH", loader, 0x3A)
    image = out / "image.squashfs"
    run("mksquashfs", root, image, "-quiet", "-no-progress", "-all-root", "-comp", "zstd", "-Xcompression-level", "19",
        "-mkfs-time", "0", "-all-time", "0")  # the same content always gives the same file
    target.write_bytes(loader[:at + size * count] + image.read_bytes())
    target.chmod(0o755)
    image.unlink()
    opened = out / "opened"
    opened.mkdir()
    run(target, "--appimage-extract", cwd=opened)
    run("diff", "-r", "--no-dereference", root, opened / "squashfs-root")
    shutil.rmtree(opened)
    return target, ".".join(map(str, glibc))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out", type=pathlib.Path)
    for name in ("version", "id"):
        parser.add_argument("--" + name, required=True)
    for name in ("windows", "linux", "runtime"):
        parser.add_argument("--" + name, type=pathlib.Path)
    args = parser.parse_args()
    if not (args.windows or args.linux) or bool(args.linux) != bool(args.runtime):
        parser.error("give --windows, or --linux with --runtime, or all")
    args.out.mkdir(parents=True)  # never over an earlier package
    stamp = f"{args.version}-{args.id}"
    report = {"version": args.version, "build": stamp, "packages": {}, "programs": {}}
    files = []
    if args.windows:
        files.append(windows(args.windows, args.out, args.version, stamp))
        report["programs"]["windows"] = {n: digest(args.windows / n) for n in sorted(WINDOWS)}
    if args.linux:
        target, report["glibc"] = linux(args.linux, args.out, args.version, stamp, args.runtime)
        files.append(target)
        report["programs"]["linux"] = {n: digest(args.linux / n) for n in sorted(LINUX)}
    report["packages"] = {p.name: {"bytes": p.stat().st_size, "sha256": digest(p)} for p in files}
    (args.out / "SHA256.txt").write_text("".join(f"{digest(p)}  {p.name}\n" for p in files), newline="\n")
    (args.out / "package.json").write_text(json.dumps(report, indent=2) + "\n", newline="\n")
    print(json.dumps(report["packages"], indent=2), "glibc", report.get("glibc", "-"))


if __name__ == "__main__":
    main()
